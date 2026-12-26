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
#include "core/io/ip_address.h"
#include "core/io/stream_peer_tcp.h"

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


// Minimal HTTP/1.1 POST over a plain socket ("Connection: close", read to the end). The engine's HTTPClient
// returned an empty body for the server's event-stream answers, and this client only talks to 127.0.0.1.
static bool _stdio_http_post(int p_port, const Vector<String> &p_headers, const String &p_body, int p_timeout_ms, int &r_status, Dictionary &r_headers, String &r_body, String &r_error) {
	Ref<StreamPeerTCP> tcp;
	tcp.instantiate();
	if (tcp->connect_to_host(IPAddress("127.0.0.1"), p_port) != OK) {
		r_error = "Cannot connect to the editor on port " + itos(p_port);
		return false;
	}
	const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + (uint64_t)p_timeout_ms;
	while (true) {
		tcp->poll();
		if (tcp->get_status() == StreamPeerTCP::STATUS_CONNECTED) {
			break;
		}
		if (tcp->get_status() == StreamPeerTCP::STATUS_ERROR || tcp->get_status() == StreamPeerTCP::STATUS_NONE || OS::get_singleton()->get_ticks_msec() > deadline) {
			r_error = "Cannot connect to the editor on port " + itos(p_port) + " (is it running with --enable-mcp?)";
			return false;
		}
		OS::get_singleton()->delay_usec(2000);
	}
	const CharString body = p_body.utf8();
	String request = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + itos(p_port) + "\r\nConnection: close\r\nContent-Length: " + itos(body.length()) + "\r\n";
	for (const String &h : p_headers) {
		request += h + "\r\n";
	}
	request += "\r\n";
	const CharString head = request.utf8();
	Vector<uint8_t> out;
	out.resize(head.length() + body.length());
	memcpy(out.ptrw(), head.get_data(), head.length());
	memcpy(out.ptrw() + head.length(), body.get_data(), body.length());
	if (tcp->put_data(out.ptr(), out.size()) != OK) {
		r_error = "Cannot send the request to the editor";
		return false;
	}
	Vector<uint8_t> in;
	uint8_t buf[8192];
	while (OS::get_singleton()->get_ticks_msec() <= deadline) {
		tcp->poll();
		const int avail = tcp->get_status() == StreamPeerTCP::STATUS_CONNECTED ? tcp->get_available_bytes() : 0;
		if (avail > 0) {
			int got = 0;
			if (tcp->get_partial_data(buf, MIN(avail, (int)sizeof(buf)), got) == OK && got > 0) {
				const int old = in.size();
				in.resize(old + got);
				memcpy(in.ptrw() + old, buf, got);
			}
			continue;
		}
		if (tcp->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
			break; // the server closed the connection: the answer is complete
		}
		OS::get_singleton()->delay_usec(2000);
	}
	const String text = String::utf8((const char *)in.ptr(), in.size());
	const int split = text.find("\r\n\r\n");
	if (split < 0) {
		r_error = "The editor sent no answer";
		return false;
	}
	const Vector<String> lines = text.substr(0, split).split("\r\n");
	r_status = lines.size() > 0 && lines[0].split(" ").size() > 1 ? lines[0].split(" ")[1].to_int() : 0;
	bool chunked = false;
	for (int i = 1; i < lines.size(); i++) {
		const int c = lines[i].find(":");
		if (c > 0) {
			const String name = lines[i].substr(0, c).strip_edges();
			const String value = lines[i].substr(c + 1).strip_edges();
			r_headers[name.to_lower()] = value;
			if (name.to_lower() == "transfer-encoding" && value.to_lower().contains("chunked")) {
				chunked = true;
			}
		}
	}
	String payload = text.substr(split + 4);
	if (chunked) {
		String decoded;
		int pos = 0;
		while (pos < payload.length()) {
			const int eol = payload.find("\r\n", pos);
			if (eol < 0) {
				break;
			}
			const int size = payload.substr(pos, eol - pos).strip_edges().hex_to_int();
			if (size <= 0) {
				break;
			}
			decoded += payload.substr(eol + 2, size);
			pos = eol + 2 + size + 2;
		}
		payload = decoded;
	}
	r_body = payload;
	return true;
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
			int status = 0;
			Dictionary reply_headers;
			String body;
			String http_error;
			if (!_stdio_http_post(port, headers, line, 600000, status, reply_headers, body, http_error)) {
				if (has_id) {
					_stdio_write_error(request["id"], -32000, http_error);
				}
				continue;
			}
			if (status == 401) {
				if (has_id) {
					_stdio_write_error(request["id"], -32001, "unauthorized: wrong BLAZIUM_MCP_TOKEN");
				}
				continue;
			}
			if (reply_headers.has("mcp-session-id")) {
				session_id = String(reply_headers["mcp-session-id"]);
			}
			if (OS::get_singleton()->get_environment("JUSTAMCP_PROXY_DEBUG") == "1") {
				fprintf(stderr, "[proxy] status %d body %d bytes\n", status, body.length());
			}
			body = body.strip_edges();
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
