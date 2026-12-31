/**************************************************************************/
/*  test_socketio.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/io/json.h"
#include "core/io/tcp_server.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

#include "modules/socketio/socketio_client.h"
#include "modules/socketio/socketio_packet.h"
#include "modules/websocket/websocket_peer.h"

namespace TestSocketIO {

// ---- addresses ----

TEST_CASE("[SocketIO] http and https addresses become ws and wss") {
	CHECK(SocketIOClient::to_websocket_url("http://localhost:3000") == "ws://localhost:3000");
	CHECK(SocketIOClient::to_websocket_url("https://example.com/app") == "wss://example.com/app");
	CHECK(SocketIOClient::to_websocket_url("HTTP://Example.com") == "ws://Example.com");
	CHECK(SocketIOClient::to_websocket_url("  https://example.com ") == "wss://example.com");
	CHECK(SocketIOClient::to_websocket_url("ws://localhost:3000") == "ws://localhost:3000");
	CHECK(SocketIOClient::to_websocket_url("wss://example.com") == "wss://example.com");
	CHECK(SocketIOClient::to_websocket_url("localhost:3000") == "localhost:3000");
	CHECK(SocketIOClient::to_websocket_url("") == "");
}

// ---- the packet text ----

static SocketIOPacket decoded(const String &p_text, bool &r_valid) {
	return SocketIOPacket::decode(p_text, r_valid);
}

TEST_CASE("[SocketIO] Packets are written as the protocol describes") {
	SocketIOPacket event(SocketIOPacket::PACKET_EVENT);
	event.data.push_back("hello");
	event.data.push_back(1);
	CHECK(event.encode() == "2[\"hello\",1]");

	SocketIOPacket in_space(SocketIOPacket::PACKET_EVENT);
	in_space.namespace_path = "/admin";
	in_space.ack_id = 12;
	in_space.data.push_back("hello");
	CHECK(in_space.encode() == "2/admin,12[\"hello\"]");

	SocketIOPacket ack(SocketIOPacket::PACKET_ACK);
	ack.ack_id = 3;
	ack.data.push_back("ok");
	CHECK(ack.encode() == "33[\"ok\"]");

	SocketIOPacket connect_main(SocketIOPacket::PACKET_CONNECT);
	CHECK(connect_main.encode() == "0");
	SocketIOPacket connect_auth(SocketIOPacket::PACKET_CONNECT);
	connect_auth.namespace_path = "/chat";
	Dictionary auth;
	auth["token"] = "abc";
	connect_auth.data.push_back(auth);
	CHECK(connect_auth.encode() == "0/chat,{\"token\":\"abc\"}");

	SocketIOPacket leave(SocketIOPacket::PACKET_DISCONNECT);
	leave.namespace_path = "/chat";
	CHECK(leave.encode() == "1/chat,");
}

TEST_CASE("[SocketIO] Byte arrays are sent as separate attachments") {
	PackedByteArray blob;
	blob.push_back(1);
	blob.push_back(2);
	Dictionary inner;
	inner["file"] = blob;
	SocketIOPacket event(SocketIOPacket::PACKET_EVENT);
	event.data.push_back("upload");
	event.data.push_back(inner);
	event.data.push_back(blob);
	const String text = event.encode();
	CHECK(text.begins_with("52-[\"upload\","));
	CHECK(text.contains("\"_placeholder\":true"));
	CHECK(event.attachments.size() == 2);
	CHECK(event.type == SocketIOPacket::PACKET_BINARY_EVENT);

	bool valid = false;
	SocketIOPacket back = decoded(text, valid);
	REQUIRE(valid);
	CHECK(back.num_attachments == 2);
	back.attachments = event.attachments;
	REQUIRE(back.resolve_attachments());
	CHECK(back.data[0] == Variant("upload"));
	CHECK(((Dictionary)back.data[1])["file"] == Variant(blob));
	CHECK(back.data[2] == Variant(blob));
}

TEST_CASE("[SocketIO] Packets are read back, also with a namespace and an acknowledgement id") {
	bool valid = false;
	SocketIOPacket a = decoded("2[\"msg\",{\"x\":1}]", valid);
	REQUIRE(valid);
	CHECK(a.type == SocketIOPacket::PACKET_EVENT);
	CHECK(a.namespace_path == "/");
	CHECK(a.ack_id == -1);
	CHECK(a.data[0] == Variant("msg"));

	SocketIOPacket b = decoded("2/admin,105[\"msg\"]", valid);
	REQUIRE(valid);
	CHECK(b.namespace_path == "/admin");
	CHECK(b.ack_id == 105);

	SocketIOPacket c = decoded("0{\"sid\":\"abc\"}", valid);
	REQUIRE(valid);
	CHECK(c.type == SocketIOPacket::PACKET_CONNECT);
	CHECK(((Dictionary)c.data[0])["sid"] == Variant("abc"));

	SocketIOPacket d = decoded("0/chat,{\"sid\":\"z\"}", valid);
	REQUIRE(valid);
	CHECK(d.namespace_path == "/chat");

	SocketIOPacket e = decoded("1/chat", valid); // a namespace without a comma
	REQUIRE(valid);
	CHECK(e.type == SocketIOPacket::PACKET_DISCONNECT);
	CHECK(e.namespace_path == "/chat");

	SocketIOPacket f = decoded("4{\"message\":\"no\"}", valid);
	REQUIRE(valid);
	CHECK(f.type == SocketIOPacket::PACKET_CONNECT_ERROR);

	SocketIOPacket g = decoded("37[\"yes\"]", valid);
	REQUIRE(valid);
	CHECK(g.ack_id == 7);
}

TEST_CASE("[SocketIO] Text that is not a packet is refused") {
	const char *bad[] = {
		"",
		"x",
		"9[]",
		"2",
		"2{\"a\":1}",
		"2[1,2]",
		"2[",
		"3[\"no id\"]",
		"51[\"a\"]",
		"5x-[]",
		"50000000-[]",
		"2/ns",
		"4[\"not an object\"]",
		"0[\"not an object\"]",
		"2[\"a\"]]",
		"212345678901[\"ack id too long\"]",
	};
	for (const char *text : bad) {
		bool valid = true;
		decoded(text, valid);
		CHECK_MESSAGE(valid == false, text);
	}
}

TEST_CASE("[SocketIO] A binary packet whose placeholder points nowhere is refused") {
	bool valid = false;
	SocketIOPacket p = decoded("51-[\"a\",{\"_placeholder\":true,\"num\":4}]", valid);
	REQUIRE(valid);
	PackedByteArray one;
	one.push_back(1);
	p.attachments.push_back(one);
	CHECK_FALSE(p.resolve_attachments());
}

// ---- a small Engine.IO / Socket.IO server to talk to ----

struct MockServer {
	Ref<TCPServer> listener;
	Ref<WebSocketPeer> peer;
	bool greeted = false;
	int pongs = 0;
	uint64_t last_ping = 0;
	Dictionary last_auth;
	String pending_binary_text; // a binary event waits for its frame
	int ping_ms = 200;
	bool stay_silent = false; // no pings, no answers

	bool start(int p_port) {
		listener.instantiate();
		return listener->listen(p_port, IPAddress("127.0.0.1")) == OK;
	}

	void send(const String &p_text) { peer->send_text(p_text); }

	void handle(const String &p_text) {
		if (p_text == "3") {
			pongs++;
			return;
		}
		if (p_text.is_empty() || p_text[0] != '4') {
			return;
		}
		const String body = p_text.substr(1);
		bool valid = false;
		SocketIOPacket packet = SocketIOPacket::decode(body, valid);
		if (!valid) {
			return;
		}
		const String space = packet.namespace_path;
		const String prefix = space == "/" ? String() : space + ",";
		switch (packet.type) {
			case SocketIOPacket::PACKET_CONNECT: {
				last_auth = packet.data.is_empty() ? Dictionary() : Dictionary(packet.data[0]);
				if (space == "/admin" && last_auth.get("token", "") != Variant("good")) {
					send("44" + prefix + "{\"message\":\"not allowed\"}");
				} else {
					send("40" + prefix + "{\"sid\":\"sid-" + space.trim_prefix("/") + "\"}");
				}
			} break;
			case SocketIOPacket::PACKET_EVENT: {
				const String event = packet.data[0];
				Array args = packet.data.slice(1);
				if (event == "echo") {
					Array reply;
					reply.push_back("echoed");
					reply.append_array(args);
					SocketIOPacket out(SocketIOPacket::PACKET_EVENT);
					out.namespace_path = space;
					out.data = reply;
					send("4" + out.encode());
				} else if (event == "ask" && packet.ack_id >= 0) {
					Array reply;
					reply.push_back("answer");
					reply.append_array(args);
					SocketIOPacket out(SocketIOPacket::PACKET_ACK);
					out.namespace_path = space;
					out.ack_id = packet.ack_id;
					out.data = reply;
					send("4" + out.encode());
				} else if (event == "kick") {
					send("41" + prefix);
				}
				// "never" is not answered
			} break;
			case SocketIOPacket::PACKET_BINARY_EVENT: {
				pending_binary_text = body;
			} break;
			default:
				break;
		}
	}

	void poll() {
		if (listener.is_valid() && peer.is_null() && listener->is_connection_available()) {
			peer = Ref<WebSocketPeer>(WebSocketPeer::create());
			peer->accept_stream(listener->take_connection());
		}
		if (peer.is_null()) {
			return;
		}
		peer->poll();
		if (peer->get_ready_state() == WebSocketPeer::STATE_OPEN) {
			if (!greeted) {
				greeted = true;
				last_ping = OS::get_singleton()->get_ticks_msec();
				send(vformat("0{\"sid\":\"eio-1\",\"upgrades\":[],\"pingInterval\":%d,\"pingTimeout\":%d,\"maxPayload\":1000000}", ping_ms, ping_ms));
			}
			if (!stay_silent && OS::get_singleton()->get_ticks_msec() - last_ping > (uint64_t)ping_ms) {
				last_ping = OS::get_singleton()->get_ticks_msec();
				send("2");
			}
			while (peer->get_available_packet_count() > 0) {
				const uint8_t *data = nullptr;
				int size = 0;
				if (peer->get_packet(&data, size) != OK) {
					break;
				}
				if (stay_silent) {
					continue;
				}
				if (peer->was_string_packet()) {
					handle(String::utf8((const char *)data, size));
				} else if (!pending_binary_text.is_empty()) {
					// echo the binary event back: same text, then the frame
					send("4" + pending_binary_text);
					peer->send(data, size, WebSocketPeer::WRITE_MODE_BINARY);
					pending_binary_text = String();
				}
			}
		}
	}

	void stop() {
		if (peer.is_valid()) {
			peer->close();
			for (int i = 0; i < 20; i++) {
				peer->poll();
			}
		}
		if (listener.is_valid()) {
			listener->stop();
		}
	}
};

struct Listener : public Object {
	String connected_id;
	int connected_count = 0;
	Vector<String> disconnected_reasons;
	Vector<String> errors;
	Vector<String> namespaces_up;
	Array last_echo;
	Array last_answer;
	String seen_event;
	String namespace_reason;

	void on_connected(const String &p_id) {
		connected_id = p_id;
		connected_count++;
	}
	void on_disconnected(const String &p_reason) { disconnected_reasons.push_back(p_reason); }
	void on_error(const Dictionary &p_error) { errors.push_back(p_error.get("message", "")); }
	void on_ns_up(const String &p_path) { namespaces_up.push_back(p_path); }
	void on_ns_down(const String &p_path) {}
	void on_echo(const Array &p_args) { last_echo = p_args; }
	void on_answer(const Array &p_args) { last_answer = p_args; }
	void on_any(const String &p_event, const Array &p_args) { seen_event = p_event; }
	void on_ns_disconnected(const String &p_reason) { namespace_reason = p_reason; }
};

template <typename Done>
static bool run_until(MockServer &p_server, SocketIOClient &p_client, Done p_done, int p_ms = 8000) {
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	while (!p_done() && OS::get_singleton()->get_ticks_msec() - start < (uint64_t)p_ms) {
		p_server.poll();
		p_client.poll();
		OS::get_singleton()->delay_usec(1000);
	}
	return p_done();
}

static void wire(SocketIOClient &p_client, Listener &p_listener) {
	p_client.connect("connected", callable_mp(&p_listener, &Listener::on_connected));
	p_client.connect("disconnected", callable_mp(&p_listener, &Listener::on_disconnected));
	p_client.connect("connect_error", callable_mp(&p_listener, &Listener::on_error));
	p_client.connect("namespace_connected", callable_mp(&p_listener, &Listener::on_ns_up));
	p_client.connect("namespace_disconnected", callable_mp(&p_listener, &Listener::on_ns_down));
}

TEST_CASE("[SocketIO] Connects, answers pings, exchanges events and acknowledgements") {
	MockServer server;
	REQUIRE(server.start(47641));
	SocketIOClient *client = memnew(SocketIOClient);
	Listener listener;
	wire(*client, listener);

	Dictionary auth;
	auth["token"] = "main-token";
	REQUIRE(client->connect_to_url("http://127.0.0.1:47641", auth) == OK);
	CHECK(client->get_connection_state() == SocketIOClient::STATE_CONNECTING);
	ERR_PRINT_OFF;
	CHECK(client->connect_to_url("http://127.0.0.1:47641") == ERR_ALREADY_IN_USE);
	ERR_PRINT_ON;
	REQUIRE(run_until(server, *client, [&]() { return listener.connected_count == 1; }));
	CHECK(listener.connected_id == "sid-");
	CHECK(client->get_connection_state() == SocketIOClient::STATE_CONNECTED);
	CHECK(client->get_engine_io_session_id() == "eio-1");
	CHECK(client->is_socket_connected());
	CHECK(server.last_auth.get("token", "") == Variant("main-token"));
	CHECK(client->get_namespace("/")->get_session_id() == "sid-");
	CHECK(listener.namespaces_up.has("/"));

	Ref<SocketIONamespace> main = client->get_namespace("/");
	main->on("echoed", callable_mp(&listener, &Listener::on_echo));
	main->connect("event_received", callable_mp(&listener, &Listener::on_any));
	Array args;
	args.push_back("hi");
	args.push_back(Dictionary());
	main->emit("echo", args);
	REQUIRE(run_until(server, *client, [&]() { return listener.last_echo.size() == 2; }));
	CHECK(listener.last_echo[0] == Variant("hi"));
	CHECK(listener.seen_event == "echoed");

	// off() removes a listener
	main->off("echoed", callable_mp(&listener, &Listener::on_echo));
	listener.last_echo = Array();
	listener.seen_event = String();
	main->emit("echo", args);
	run_until(server, *client, [&]() { return listener.seen_event == "echoed"; }, 2000);
	CHECK(listener.seen_event == "echoed"); // the catch-all signal still fires
	CHECK(listener.last_echo.is_empty());

	// acknowledgement and timeout
	Array question;
	question.push_back(42);
	main->emit_with_ack("ask", question, callable_mp(&listener, &Listener::on_answer), 5.0f);
	REQUIRE(run_until(server, *client, [&]() { return listener.last_answer.size() == 2; }));
	CHECK(listener.last_answer[0] == Variant("answer"));
	listener.last_answer = Array();
	main->emit_with_ack("never", Array(), callable_mp(&listener, &Listener::on_answer), 0.3f);
	REQUIRE(run_until(server, *client, [&]() { return listener.last_answer.size() == 1; }));
	CHECK(listener.last_answer[0] == Variant("timeout"));

	// the heartbeat: the server pinged, the client answered
	CHECK(run_until(server, *client, [&]() { return server.pongs >= 2; }));

	// close() says so
	client->close();
	CHECK(client->get_connection_state() == SocketIOClient::STATE_DISCONNECTED);
	CHECK_FALSE(client->is_socket_connected());
	REQUIRE(listener.disconnected_reasons.size() == 1);
	CHECK(listener.disconnected_reasons[0] == "client disconnect");
	CHECK(main->get_connection_state() == SocketIONamespace::STATE_DISCONNECTED);
	server.stop();
	memdelete(client);
}

TEST_CASE("[SocketIO] A second namespace with authentication, and its refusal") {
	MockServer server;
	REQUIRE(server.start(47642));
	SocketIOClient *client = memnew(SocketIOClient);
	Listener listener;
	wire(*client, listener);
	REQUIRE(client->connect_to_url("ws://127.0.0.1:47642") == OK);
	REQUIRE(run_until(server, *client, [&]() { return listener.connected_count == 1; }));

	Ref<SocketIONamespace> admin = client->create_namespace("/admin");
	CHECK(client->has_namespace("/admin"));
	CHECK(admin == client->create_namespace("/admin"));
	Dictionary wrong;
	wrong["token"] = "nope";
	CHECK(admin->connect_to_namespace(wrong) == OK);
	CHECK(admin->get_connection_state() == SocketIONamespace::STATE_CONNECTING);
	REQUIRE(run_until(server, *client, [&]() { return !listener.errors.is_empty(); }));
	CHECK(listener.errors[0] == "not allowed");
	CHECK(admin->get_connection_state() == SocketIONamespace::STATE_DISCONNECTED);
	CHECK(client->get_connection_state() == SocketIOClient::STATE_CONNECTED); // the main namespace is unaffected

	Dictionary right;
	right["token"] = "good";
	CHECK(admin->connect_to_namespace(right) == OK);
	REQUIRE(run_until(server, *client, [&]() { return admin->is_namespace_connected(); }));
	CHECK(admin->get_session_id() == "sid-admin");
	CHECK(admin->get_namespace_path() == "/admin");
	admin->connect("disconnected", callable_mp(&listener, &Listener::on_ns_disconnected));
	admin->on("echoed", callable_mp(&listener, &Listener::on_echo));
	Array args;
	args.push_back("in admin");
	admin->emit("echo", args);
	REQUIRE(run_until(server, *client, [&]() { return listener.last_echo.size() == 1; }));

	// a namespace name must start with a slash
	ERR_PRINT_OFF;
	CHECK(client->create_namespace("admin").is_null());
	ERR_PRINT_ON;

	admin->disconnect_from_namespace();
	CHECK_FALSE(admin->is_namespace_connected());
	CHECK(listener.namespace_reason == "client namespace disconnect");
	CHECK(client->get_connection_state() == SocketIOClient::STATE_CONNECTED);

	// emitting into a namespace that is not connected is an error and sends nothing
	ERR_PRINT_OFF;
	admin->emit("echo", args);
	ERR_PRINT_ON;
	client->close();
	server.stop();
	memdelete(client);
}

TEST_CASE("[SocketIO] Binary data goes out and comes back") {
	MockServer server;
	REQUIRE(server.start(47643));
	SocketIOClient *client = memnew(SocketIOClient);
	Listener listener;
	wire(*client, listener);
	REQUIRE(client->connect_to_url("ws://127.0.0.1:47643") == OK);
	REQUIRE(run_until(server, *client, [&]() { return listener.connected_count == 1; }));

	Ref<SocketIONamespace> main = client->get_namespace("/");
	main->on("blob", callable_mp(&listener, &Listener::on_echo));
	PackedByteArray blob;
	for (int i = 0; i < 1000; i++) {
		blob.push_back(i & 0xFF);
	}
	Array args;
	args.push_back("name.bin");
	args.push_back(blob);
	main->emit("blob", args);
	REQUIRE(run_until(server, *client, [&]() { return listener.last_echo.size() == 2; }));
	CHECK(listener.last_echo[0] == Variant("name.bin"));
	CHECK(listener.last_echo[1] == Variant(blob));
	client->close();
	server.stop();
	memdelete(client);
}

TEST_CASE("[SocketIO] The server can end the connection") {
	MockServer server;
	REQUIRE(server.start(47644));
	SocketIOClient *client = memnew(SocketIOClient);
	Listener listener;
	wire(*client, listener);
	REQUIRE(client->connect_to_url("ws://127.0.0.1:47644") == OK);
	REQUIRE(run_until(server, *client, [&]() { return listener.connected_count == 1; }));
	client->get_namespace("/")->emit("kick");
	REQUIRE(run_until(server, *client, [&]() { return !listener.disconnected_reasons.is_empty(); }));
	CHECK(listener.disconnected_reasons[0] == "server disconnect");
	CHECK(client->get_connection_state() == SocketIOClient::STATE_DISCONNECTED);
	CHECK(client->get_namespace("/")->get_connection_state() == SocketIONamespace::STATE_DISCONNECTED);
	server.stop();

	// and it can connect again afterwards
	MockServer again;
	REQUIRE(again.start(47645));
	REQUIRE(client->connect_to_url("ws://127.0.0.1:47645") == OK);
	REQUIRE(run_until(again, *client, [&]() { return listener.connected_count == 2; }));
	client->close();
	again.stop();
	memdelete(client);
}

TEST_CASE("[SocketIO] A server that goes silent is noticed") {
	MockServer server;
	server.ping_ms = 200;
	REQUIRE(server.start(47646));
	SocketIOClient *client = memnew(SocketIOClient);
	Listener listener;
	wire(*client, listener);
	REQUIRE(client->connect_to_url("ws://127.0.0.1:47646") == OK);
	REQUIRE(run_until(server, *client, [&]() { return listener.connected_count == 1; }));
	server.stay_silent = true; // no more pings; the client allows at least 1 s for the interval and 1 s for the timeout
	REQUIRE(run_until(server, *client, [&]() { return !listener.disconnected_reasons.is_empty(); }, 6000));
	CHECK(listener.disconnected_reasons[0] == "ping timeout");
	server.stop();
	memdelete(client);
}

TEST_CASE("[SocketIO] A server that is not there gives an error and a disconnect") {
	SocketIOClient *client = memnew(SocketIOClient);
	Listener listener;
	wire(*client, listener);
	ERR_PRINT_OFF;
	CHECK(client->connect_to_url("not a url") == ERR_INVALID_PARAMETER);
	ERR_PRINT_ON;
	CHECK(client->get_connection_state() == SocketIOClient::STATE_DISCONNECTED);
	REQUIRE(client->connect_to_url("ws://127.0.0.1:47659") == OK); // nothing listens there
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	while (listener.disconnected_reasons.is_empty() && OS::get_singleton()->get_ticks_msec() - start < 8000) {
		client->poll();
		OS::get_singleton()->delay_usec(1000);
	}
	REQUIRE(listener.disconnected_reasons.size() == 1);
	CHECK(listener.errors.size() == 1);
	CHECK(client->get_connection_state() == SocketIOClient::STATE_DISCONNECTED);
	memdelete(client);
}

} // namespace TestSocketIO
