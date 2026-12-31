/**************************************************************************/
/*  socketio_client.cpp                                                   */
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

#include "socketio_client.h"

#include "core/io/json.h"
#include "core/object/class_db.h"
#include "core/os/os.h"

SocketIOClient *SocketIOClient::singleton = nullptr;

String SocketIOClient::to_websocket_url(const String &p_url) {
	const String trimmed = p_url.strip_edges();
	const String lower = trimmed.to_lower();
	if (lower.begins_with("https://")) {
		return "wss://" + trimmed.substr(8);
	}
	if (lower.begins_with("http://")) {
		return "ws://" + trimmed.substr(7);
	}
	return trimmed;
}

double SocketIOClient::_now() const {
	return OS::get_singleton()->get_ticks_msec() / 1000.0;
}

Error SocketIOClient::connect_to_url(const String &p_url, const Dictionary &p_auth, const Ref<TLSOptions> &p_tls_options) {
	ERR_FAIL_COND_V_MSG(state != STATE_DISCONNECTED, ERR_ALREADY_IN_USE, "Already connected or connecting. Call close() first.");
	const String base = to_websocket_url(p_url);
	ERR_FAIL_COND_V_MSG(!base.begins_with("ws://") && !base.begins_with("wss://"), ERR_INVALID_PARAMETER, vformat("\"%s\" is not a ws://, wss://, http:// or https:// address.", p_url));

	// <address>/socket.io/?EIO=4&transport=websocket, keeping a query the caller gave.
	String address = base;
	String query;
	const int question = address.find_char('?');
	if (question >= 0) {
		query = address.substr(question + 1);
		address = address.substr(0, question);
	}
	while (address.ends_with("/")) {
		address = address.left(-1);
	}
	if (!address.contains("/socket.io")) {
		address += "/socket.io";
	}
	address += "/?" + (query.is_empty() ? String() : query + "&") + "EIO=4&transport=websocket";

	Ref<WebSocketPeer> peer = Ref<WebSocketPeer>(WebSocketPeer::create());
	ERR_FAIL_COND_V(peer.is_null(), ERR_UNAVAILABLE);
	const Error err = peer->connect_to_url(address, p_tls_options);
	if (err != OK) {
		return err;
	}
	socket = peer;
	url = p_url.strip_edges();
	state = STATE_CONNECTING;
	engine_open = false;
	engine_session_id = String();
	silence_limit = 0.0;
	waiting_for_frames = false;

	Ref<SocketIONamespace> main = create_namespace("/");
	main->auth = p_auth;
	main->_became_connecting();
	return OK;
}

void SocketIOClient::_send_text(const String &p_text) {
	if (socket.is_valid() && socket->get_ready_state() == WebSocketPeer::STATE_OPEN) {
		socket->send_text(p_text);
	}
}

void SocketIOClient::_send_connect(const String &p_path) {
	if (!namespaces.has(p_path)) {
		return;
	}
	SocketIOPacket packet(SocketIOPacket::PACKET_CONNECT);
	packet.namespace_path = p_path;
	const Dictionary &auth = namespaces[p_path]->auth;
	if (!auth.is_empty()) {
		packet.data.push_back(auth);
	}
	_send_text("4" + packet.encode());
}

Error SocketIOClient::_open_namespace(const String &p_path) {
	ERR_FAIL_COND_V_MSG(state == STATE_DISCONNECTED, ERR_CONNECTION_ERROR, "Connect to a server with connect_to_url() first.");
	ERR_FAIL_COND_V(!namespaces.has(p_path), ERR_DOES_NOT_EXIST);
	namespaces[p_path]->_became_connecting();
	if (engine_open) {
		_send_connect(p_path); // otherwise it goes out when the server has said hello
	}
	return OK;
}

void SocketIOClient::_close_namespace(const String &p_path) {
	if (!namespaces.has(p_path)) {
		return;
	}
	Ref<SocketIONamespace> space = namespaces[p_path];
	if (engine_open && space->state == SocketIONamespace::STATE_CONNECTED) {
		SocketIOPacket packet(SocketIOPacket::PACKET_DISCONNECT);
		packet.namespace_path = p_path;
		_send_text("4" + packet.encode());
	}
	space->_became_disconnected("client namespace disconnect");
	emit_signal(SNAME("namespace_disconnected"), p_path);
}

void SocketIOClient::_send_event(const String &p_path, const String &p_event, const Array &p_data, int p_ack_id) {
	if (socket.is_null() || !engine_open) {
		return;
	}
	SocketIOPacket packet(SocketIOPacket::PACKET_EVENT);
	packet.namespace_path = p_path;
	packet.ack_id = p_ack_id;
	packet.data.push_back(p_event);
	packet.data.append_array(p_data);
	const String text = packet.encode();
	_send_text("4" + text);
	for (const PackedByteArray &bytes : packet.attachments) {
		socket->send(bytes.ptr(), bytes.size(), WebSocketPeer::WRITE_MODE_BINARY);
	}
}

void SocketIOClient::close() {
	if (state == STATE_DISCONNECTED && socket.is_null()) {
		return;
	}
	if (engine_open) {
		for (const KeyValue<String, Ref<SocketIONamespace>> &entry : namespaces) {
			if (entry.value->state == SocketIONamespace::STATE_CONNECTED) {
				SocketIOPacket packet(SocketIOPacket::PACKET_DISCONNECT);
				packet.namespace_path = entry.key;
				_send_text("4" + packet.encode());
			}
		}
		_send_text("1");
	}
	if (socket.is_valid()) {
		socket->poll(); // pushes the last frames out
		socket->close(1000, "client disconnect");
	}
	_transport_closed("client disconnect");
}

void SocketIOClient::_drop_socket() {
	socket.unref();
	engine_open = false;
	waiting_for_frames = false;
	waiting_packet = SocketIOPacket();
	engine_session_id = String();
}

void SocketIOClient::_transport_closed(const String &p_reason) {
	const bool was_connecting = state == STATE_CONNECTING && !engine_open;
	const bool was_active = state != STATE_DISCONNECTED;
	state = STATE_DISCONNECTED;
	_drop_socket();
	Vector<String> paths;
	for (const KeyValue<String, Ref<SocketIONamespace>> &entry : namespaces) {
		paths.push_back(entry.key);
	}
	for (const String &path : paths) {
		Ref<SocketIONamespace> space = namespaces[path];
		if (space->state != SocketIONamespace::STATE_DISCONNECTED) {
			space->_became_disconnected(p_reason);
			emit_signal(SNAME("namespace_disconnected"), path);
		}
	}
	if (was_connecting) {
		Dictionary error;
		error["message"] = p_reason.is_empty() || p_reason == "client disconnect" ? String("Cannot connect to the server.") : p_reason;
		if (p_reason != "client disconnect") {
			emit_signal(SNAME("connect_error"), error);
		}
	}
	if (was_active) {
		emit_signal(SNAME("disconnected"), p_reason);
	}
}

void SocketIOClient::poll() {
	if (socket.is_null()) {
		return;
	}
	socket->poll();
	switch (socket->get_ready_state()) {
		case WebSocketPeer::STATE_CONNECTING:
			break;
		case WebSocketPeer::STATE_OPEN:
			_read_frames();
			if (socket.is_valid() && engine_open && silence_limit > 0.0 && _now() - last_heard > silence_limit) {
				socket->close(1000, "ping timeout");
				_transport_closed("ping timeout");
			}
			break;
		case WebSocketPeer::STATE_CLOSING:
			break;
		case WebSocketPeer::STATE_CLOSED: {
			String reason = socket->get_close_reason();
			if (reason.is_empty()) {
				reason = engine_open ? "transport close" : "Cannot connect to the server.";
			}
			_transport_closed(reason);
		} break;
	}
	const double now = _now();
	Vector<Ref<SocketIONamespace>> all;
	for (const KeyValue<String, Ref<SocketIONamespace>> &entry : namespaces) {
		all.push_back(entry.value);
	}
	for (const Ref<SocketIONamespace> &space : all) {
		space->_check_timeouts(now);
	}
}

void SocketIOClient::_read_frames() {
	while (socket.is_valid() && socket->get_ready_state() == WebSocketPeer::STATE_OPEN && socket->get_available_packet_count() > 0) {
		const uint8_t *data = nullptr;
		int size = 0;
		if (socket->get_packet(&data, size) != OK) {
			break;
		}
		if (size > SocketIOPacket::MAX_TEXT_BYTES) {
			continue; // far more than any server sends
		}
		last_heard = _now();
		if (socket->was_string_packet()) {
			_handle_engine_text(String::utf8((const char *)data, size));
		} else if (waiting_for_frames) {
			PackedByteArray bytes;
			bytes.resize(size);
			if (size > 0) {
				memcpy(bytes.ptrw(), data, size);
			}
			waiting_packet.attachments.push_back(bytes);
			if (waiting_packet.attachments.size() >= waiting_packet.num_attachments) {
				waiting_for_frames = false;
				SocketIOPacket whole = waiting_packet;
				waiting_packet = SocketIOPacket();
				if (whole.resolve_attachments()) {
					_handle_socket_packet(whole);
				}
			}
		}
	}
}

void SocketIOClient::_handle_open(const String &p_json) {
	JSON parser;
	Dictionary info;
	if (parser.parse(p_json) == OK && parser.get_data().get_type() == Variant::DICTIONARY) {
		info = parser.get_data();
	}
	engine_session_id = info.get("sid", String());
	const double interval = info.get("pingInterval", 25000.0);
	const double timeout = info.get("pingTimeout", 20000.0);
	silence_limit = (MAX(interval, 1000.0) + MAX(timeout, 1000.0)) / 1000.0;
	engine_open = true;
	// Every namespace that wanted to connect before the server said hello does it now.
	Vector<String> paths;
	for (const KeyValue<String, Ref<SocketIONamespace>> &entry : namespaces) {
		if (entry.value->state == SocketIONamespace::STATE_CONNECTING) {
			paths.push_back(entry.key);
		}
	}
	for (const String &path : paths) {
		_send_connect(path);
	}
}

void SocketIOClient::_handle_engine_text(const String &p_text) {
	if (p_text.is_empty()) {
		return;
	}
	switch (p_text[0]) {
		case '0':
			if (!engine_open) {
				_handle_open(p_text.substr(1));
			}
			break;
		case '1':
			socket->close(1000, "transport close");
			_transport_closed("transport close");
			break;
		case '2':
			_send_text("3" + p_text.substr(1));
			break;
		case '4': {
			waiting_for_frames = false; // a new packet starts: frames of an unfinished one will not come
			bool valid = false;
			SocketIOPacket packet = SocketIOPacket::decode(p_text.substr(1), valid);
			if (!valid) {
				return;
			}
			if (packet.is_binary_type() && packet.num_attachments > 0) {
				waiting_for_frames = true;
				waiting_packet = packet;
				return;
			}
			_handle_socket_packet(packet);
		} break;
		default:
			break; // pong, noop and upgrade packets need nothing
	}
}

void SocketIOClient::_handle_socket_packet(SocketIOPacket &p_packet) {
	if (!namespaces.has(p_packet.namespace_path)) {
		return; // a namespace we never asked for
	}
	Ref<SocketIONamespace> space = namespaces[p_packet.namespace_path];
	const String path = p_packet.namespace_path;
	switch (p_packet.type) {
		case SocketIOPacket::PACKET_CONNECT: {
			const Dictionary info = p_packet.data.is_empty() ? Dictionary() : Dictionary(p_packet.data[0]);
			const String sid = info.get("sid", String());
			space->_became_connected(sid);
			emit_signal(SNAME("namespace_connected"), path);
			if (path == "/") {
				state = STATE_CONNECTED;
				emit_signal(SNAME("connected"), sid);
			}
		} break;
		case SocketIOPacket::PACKET_DISCONNECT: {
			space->_became_disconnected("io server disconnect");
			emit_signal(SNAME("namespace_disconnected"), path);
			if (path == "/") {
				if (socket.is_valid()) {
					socket->close(1000, "server disconnect");
				}
				_transport_closed("server disconnect");
			}
		} break;
		case SocketIOPacket::PACKET_EVENT:
		case SocketIOPacket::PACKET_BINARY_EVENT: {
			Array args = p_packet.data;
			const String event = args[0];
			args.remove_at(0);
			space->_received_event(event, args);
		} break;
		case SocketIOPacket::PACKET_ACK:
		case SocketIOPacket::PACKET_BINARY_ACK:
			space->_received_ack(p_packet.ack_id, p_packet.data);
			break;
		case SocketIOPacket::PACKET_CONNECT_ERROR: {
			Dictionary error = p_packet.data.is_empty() ? Dictionary() : Dictionary(p_packet.data[0]);
			emit_signal(SNAME("connect_error"), error);
			const String message = error.get("message", "connect error");
			space->_became_disconnected(message);
			emit_signal(SNAME("namespace_disconnected"), path);
			if (path == "/" && socket.is_valid()) {
				socket->close(1000, "connect error");
				_transport_closed(message);
			}
		} break;
	}
}

Ref<SocketIONamespace> SocketIOClient::get_namespace(const String &p_namespace) {
	return namespaces.has(p_namespace) ? namespaces[p_namespace] : Ref<SocketIONamespace>();
}

Ref<SocketIONamespace> SocketIOClient::create_namespace(const String &p_namespace) {
	ERR_FAIL_COND_V_MSG(!p_namespace.begins_with("/") || p_namespace.contains_char(','), Ref<SocketIONamespace>(), "A namespace starts with \"/\" and has no comma.");
	if (namespaces.has(p_namespace)) {
		return namespaces[p_namespace];
	}
	Ref<SocketIONamespace> space;
	space.instantiate();
	space->path = p_namespace;
	space->_attach(this);
	namespaces[p_namespace] = space;
	return space;
}

bool SocketIOClient::is_socket_connected() const {
	return socket.is_valid() && socket->get_ready_state() == WebSocketPeer::STATE_OPEN;
}

void SocketIOClient::_bind_methods() {
	ClassDB::bind_method(D_METHOD("connect_to_url", "url", "auth", "tls_options"), &SocketIOClient::connect_to_url, DEFVAL(Dictionary()), DEFVAL(Ref<TLSOptions>()));
	ClassDB::bind_method(D_METHOD("close"), &SocketIOClient::close);
	ClassDB::bind_method(D_METHOD("poll"), &SocketIOClient::poll);
	ClassDB::bind_method(D_METHOD("get_namespace", "namespace"), &SocketIOClient::get_namespace, DEFVAL("/"));
	ClassDB::bind_method(D_METHOD("create_namespace", "namespace"), &SocketIOClient::create_namespace);
	ClassDB::bind_method(D_METHOD("has_namespace", "namespace"), &SocketIOClient::has_namespace);
	ClassDB::bind_method(D_METHOD("is_socket_connected"), &SocketIOClient::is_socket_connected);
	ClassDB::bind_method(D_METHOD("get_connection_state"), &SocketIOClient::get_connection_state);
	ClassDB::bind_method(D_METHOD("get_connection_url"), &SocketIOClient::get_connection_url);
	ClassDB::bind_method(D_METHOD("get_engine_io_session_id"), &SocketIOClient::get_engine_io_session_id);

	ADD_SIGNAL(MethodInfo("connected", PropertyInfo(Variant::STRING, "session_id")));
	ADD_SIGNAL(MethodInfo("disconnected", PropertyInfo(Variant::STRING, "reason")));
	ADD_SIGNAL(MethodInfo("connect_error", PropertyInfo(Variant::DICTIONARY, "error")));
	ADD_SIGNAL(MethodInfo("namespace_connected", PropertyInfo(Variant::STRING, "namespace_path")));
	ADD_SIGNAL(MethodInfo("namespace_disconnected", PropertyInfo(Variant::STRING, "namespace_path")));

	BIND_ENUM_CONSTANT(STATE_DISCONNECTED);
	BIND_ENUM_CONSTANT(STATE_CONNECTING);
	BIND_ENUM_CONSTANT(STATE_CONNECTED);
}

SocketIOClient::SocketIOClient() {
	if (singleton == nullptr) {
		singleton = this;
	}
}

SocketIOClient::~SocketIOClient() {
	for (const KeyValue<String, Ref<SocketIONamespace>> &entry : namespaces) {
		entry.value->_attach(nullptr);
	}
	if (socket.is_valid()) {
		socket->close(1000, "client disconnect");
	}
	if (singleton == this) {
		singleton = nullptr;
	}
}
