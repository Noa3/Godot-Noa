/**************************************************************************/
/*  justamcp_stdio_proxy.cpp                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/

#include "justamcp_stdio_proxy.h"

#ifdef TOOLS_ENABLED

#include "justamcp_cli_args.h"
#include "justamcp_mcp_client_http.h"

#include "core/io/json.h"
#include "core/math/math_funcs.h"
#include "core/os/os.h"

#include <cstdio>

// Some MCP clients only start programs and talk to them over stdin and stdout. This mode turns the
// engine binary into that program: it reads one JSON-RPC message per line from stdin, posts it to the
// MCP server of an editor that is already running on this computer (127.0.0.1 only, bearer token from
// BLAZIUM_MCP_TOKEN) and writes every answer as one line to stdout.

static void _stdio_write_line(const String &p_line) {
	// Write with the C library: --quiet silences OS::print and print_line, and the client needs the lines.
	fputs(p_line.utf8().get_data(), stdout);
	fputc('\n', stdout);
	fflush(stdout);
}

// JSON::parse_string reads every number as a float; ids must come back as the client sent them.
static Variant _stdio_fix_id(const Variant &p_id) {
	if (p_id.get_type() == Variant::FLOAT) {
		const double d = p_id;
		if (d == Math::floor(d) && Math::abs(d) < 9007199254740992.0) {
			return (int64_t)d;
		}
	}
	return p_id;
}

static String _stdio_stringify(const Variant &p_message) {
	Variant message = p_message;
	if (message.get_type() == Variant::DICTIONARY) {
		Dictionary dict = message;
		if (dict.has("id")) {
			dict["id"] = _stdio_fix_id(dict["id"]);
		}
		message = dict;
	}
	return JSON::stringify(message);
}

static void _stdio_write_error(const Variant &p_id, int p_code, const String &p_message) {
	Dictionary err;
	err["code"] = p_code;
	err["message"] = p_message;
	Dictionary msg;
	msg["jsonrpc"] = "2.0";
	msg["id"] = p_id;
	msg["error"] = err;
	_stdio_write_line(_stdio_stringify(msg));
}

bool JustAMCPStdioProxy::is_requested() {
	for (const String &arg : OS::get_singleton()->get_cmdline_args()) {
		if (arg == "--mcp-stdio-proxy") {
			return true;
		}
	}
	return false;
}

int JustAMCPStdioProxy::run() {
	int port = JustAMCPCliArgs::mcp_port();
	if (port < 0) {
		port = 6506;
	}
	const String token = OS::get_singleton()->get_environment("BLAZIUM_MCP_TOKEN").strip_edges();
	if (token.is_empty()) {
		ERR_PRINT("--mcp-stdio-proxy: set BLAZIUM_MCP_TOKEN to the token of the running editor.");
		return 2;
	}
	const String url = "http://127.0.0.1:" + itos(port) + "/mcp";

	String session_id;
	String buffer;
	Vector<char> chunk_buffer;
	chunk_buffer.resize(1 << 16);
	while (true) {
		// Read a line with the C library: OS::get_stdin_string cannot tell an empty line from the end of the input.
		if (!fgets(chunk_buffer.ptrw(), chunk_buffer.size(), stdin)) {
			return 0; // stdin was closed
		}
		buffer += String::utf8(chunk_buffer.ptr());
		while (true) {
			const int nl = buffer.find_char('\n');
			if (nl < 0) {
				break;
			}
			const String line = buffer.substr(0, nl).strip_edges();
			buffer = buffer.substr(nl + 1);
			if (line.is_empty()) {
				continue;
			}
			const Variant parsed = JSON::parse_string(line);
			if (parsed.get_type() != Variant::DICTIONARY) {
				_stdio_write_error(Variant(), -32700, "Parse error");
				continue;
			}
			const Dictionary request = parsed;
			const bool has_id = request.has("id");

			Vector<String> headers;
			headers.push_back("Content-Type: application/json");
			headers.push_back("Accept: application/json, text/event-stream");
			headers.push_back("Authorization: Bearer " + token);
			if (!session_id.is_empty()) {
				headers.push_back("MCP-Session-Id: " + session_id);
			}
			const Dictionary reply = JustAMCPMCPClientHTTP::request(url, HTTPClient::METHOD_POST, headers, line, 600000);
			if (!bool(reply.get("ok", false))) {
				if (has_id) {
					_stdio_write_error(request["id"], -32000, String(reply.get("error", "request failed")));
				}
				continue;
			}
			const Dictionary reply_headers = reply.get("headers", Dictionary());
			for (const Variant &key : reply_headers.keys()) {
				if (String(key).to_lower() == "mcp-session-id") {
					session_id = String(reply_headers[key]);
				}
			}
			// The server answers with JSON or with an event stream: write every message on its own line.
			const String body = String(reply.get("body", ""));
			if (OS::get_singleton()->get_environment("JUSTAMCP_PROXY_DEBUG") == "1") {
				fprintf(stderr, "[proxy] status %d type %s body %d bytes\n", int(reply.get("status", 0)), String(reply.get("content_type", "")).utf8().get_data(), body.length());
			}
			if (body.begins_with("{")) {
				_stdio_write_line(_stdio_stringify(JSON::parse_string(body)));
				continue;
			}
			for (const String &body_line : body.split("\n")) {
				if (!body_line.begins_with("data:")) {
					continue;
				}
				const String data = body_line.substr(5).strip_edges();
				if (data.is_empty()) {
					continue;
				}
				const Variant message = JSON::parse_string(data);
				if (message.get_type() == Variant::DICTIONARY) {
					_stdio_write_line(_stdio_stringify(message));
				}
			}
		}
	}
}

#endif // TOOLS_ENABLED
