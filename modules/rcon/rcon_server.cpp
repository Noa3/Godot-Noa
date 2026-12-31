/**************************************************************************/
/*  rcon_server.cpp                                                       */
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

#include "rcon_server.h"
#include "rcon_server.compat.inc"

#include "rcon_packet.h"

#include "core/object/class_db.h"
#include "core/os/os.h"

namespace {

constexpr int MAX_PEERS = 64;
constexpr int MAX_INPUT_BYTES = 1 << 20; // a client that sends more than this without finishing a packet is dropped
constexpr uint64_t LOGIN_WINDOW_MS = 10000; // a client must log in within this time
constexpr uint64_t SILENCE_WARNING_MS = 35000; // BattlEye: no packet for this long gives a warning,
constexpr uint64_t SILENCE_LIMIT_MS = 45000; // and this long ends the connection
constexpr uint32_t IDLE_SLEEP_US = 1000;
constexpr uint64_t SEND_STALL_MS = 50;

// The parts a text is sent in: each at most p_max_bytes of UTF-8 and cut between characters.
Vector<String> split_text(const String &p_text, int p_max_bytes) {
	Vector<String> parts;
	String current;
	int used = 0;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		const int bytes = c < 0x80 ? 1 : (c < 0x800 ? 2 : (c < 0x10000 ? 3 : 4));
		if (used + bytes > p_max_bytes) {
			parts.push_back(current);
			current = String();
			used = 0;
		}
		current += String::chr(c);
		used += bytes;
	}
	parts.push_back(current);
	if (used == p_max_bytes) {
		parts.push_back(String()); // a last part that is shorter than a full one marks the end
	}
	return parts;
}

} // namespace

void RCONServer::_worker_entry(void *p_self) {
	RCONServer *self = static_cast<RCONServer *>(p_self);
	if (self->protocol == PROTOCOL_SOURCE) {
		self->_loop_source();
	} else {
		self->_loop_battleye();
	}
}

void RCONServer::_post(Note::Kind p_kind, int p_client, int p_number, const String &p_text, const PackedByteArray &p_raw) {
	Note note;
	note.kind = p_kind;
	note.client = p_client;
	note.number = p_number;
	note.text = p_text;
	note.raw = p_raw;
	notes.push_back(note); // the caller holds the lock
}

bool RCONServer::_password_matches(const String &p_given) const {
	// Compares every byte even after a difference, so the time taken does not tell how much was right.
	const CharString given = p_given.utf8();
	const CharString expected = password.utf8();
	const int length = MAX(given.length(), expected.length());
	uint32_t diff = (uint32_t)(given.length() ^ expected.length());
	for (int i = 0; i < length; i++) {
		const uint8_t a = i < given.length() ? (uint8_t)given[i] : 0;
		const uint8_t b = i < expected.length() ? (uint8_t)expected[i] : 0;
		diff |= (uint32_t)(a ^ b);
	}
	return diff == 0;
}

bool RCONServer::_send_to(Peer &p_peer, const PackedByteArray &p_packet) {
	if (protocol == PROTOCOL_BATTLEYE) {
		udp_socket->set_dest_address(p_peer.udp_ip, p_peer.udp_port);
		return udp_socket->put_packet(p_packet.ptr(), p_packet.size()) == OK;
	}
	int sent_total = 0;
	uint64_t last_progress = OS::get_singleton()->get_ticks_msec();
	while (sent_total < p_packet.size()) {
		int sent = 0;
		if (p_peer.tcp->put_partial_data(p_packet.ptr() + sent_total, p_packet.size() - sent_total, sent) != OK) {
			return false;
		}
		if (sent > 0) {
			sent_total += sent;
			last_progress = OS::get_singleton()->get_ticks_msec();
		} else if (OS::get_singleton()->get_ticks_msec() - last_progress > SEND_STALL_MS) {
			return false; // a client that does not read must not hold up the others
		}
	}
	return true;
}

void RCONServer::_send_text(Peer &p_peer, int p_request, const String &p_text) {
	Vector<PackedByteArray> packets;
	if (protocol == PROTOCOL_SOURCE) {
		const Vector<String> parts = split_text(p_text, RCONPacket::SOURCE_FRAGMENT);
		for (const String &part : parts) {
			packets.push_back(RCONPacket::create_source_packet(p_request, RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE, part));
		}
	} else {
		// At most 255 parts: a longer text is cut.
		Vector<String> parts = split_text(p_text, RCONPacket::BATTLEYE_MAX_DATA);
		if (parts.size() > 255) {
			parts.resize(255);
		}
		for (int i = 0; i < parts.size(); i++) {
			packets.push_back(RCONPacket::create_battleye_response(p_request, parts[i], i, parts.size()));
		}
	}
	for (const PackedByteArray &packet : packets) {
		if (_send_to(p_peer, packet)) {
			_post(Note::PACKET_SENT, p_peer.id, 0, String(), packet);
		} else {
			_post(Note::SEND_FAILED, p_peer.id, 0, "The packet could not be sent.");
			return;
		}
	}
}

void RCONServer::_flush_replies() {
	while (!replies.is_empty()) {
		const Reply reply = replies.front()->get();
		replies.pop_front();
		if (!peers.has(reply.client)) {
			continue;
		}
		Peer &peer = peers[reply.client];
		if (reply.is_raw) {
			if (_send_to(peer, reply.raw)) {
				_post(Note::PACKET_SENT, peer.id, 0, String(), reply.raw);
			} else {
				_post(Note::SEND_FAILED, peer.id, 0, "The packet could not be sent.");
			}
		} else if (peer.authenticated) {
			_send_text(peer, reply.request, reply.text);
		}
	}
}

void RCONServer::_drop_peer(int p_id, bool p_announce) {
	if (!peers.has(p_id)) {
		return;
	}
	Peer &peer = peers[p_id];
	if (peer.tcp.is_valid()) {
		peer.tcp->disconnect_from_host();
	}
	peers.erase(p_id);
	if (p_announce) {
		_post(Note::CLIENT_DISCONNECTED, p_id);
	}
}

void RCONServer::_handle_source_packet(Peer &p_peer, const Dictionary &p_packet, const PackedByteArray &p_raw) {
	_post(Note::RAW_PACKET, p_peer.id, 0, String(), p_raw);
	const int id = p_packet["id"];
	const int type = p_packet["type"];
	const String body = p_packet["body"];
	if (!p_peer.authenticated) {
		if (type != RCONPacket::SOURCE_SERVERDATA_AUTH) {
			return;
		}
		if (_password_matches(body)) {
			p_peer.authenticated = true;
			// The wiki's order: an empty RESPONSE_VALUE first, then the AUTH_RESPONSE with the id of the login.
			_send_to(p_peer, RCONPacket::create_source_packet(id, RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE, String()));
			_send_to(p_peer, RCONPacket::create_source_packet(id, RCONPacket::SOURCE_SERVERDATA_AUTH_RESPONSE, String()));
			_post(Note::CLIENT_AUTHENTICATED, p_peer.id);
		} else {
			_send_to(p_peer, RCONPacket::create_source_packet(id, RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE, String()));
			_send_to(p_peer, RCONPacket::create_source_packet(-1, RCONPacket::SOURCE_SERVERDATA_AUTH_RESPONSE, String()));
			_post(Note::AUTH_FAILED, p_peer.id, 0, p_peer.address);
			_drop_peer(p_peer.id); // p_peer is gone after this
		}
		return;
	}
	if (type == RCONPacket::SOURCE_SERVERDATA_EXECCOMMAND) {
		_post(Note::COMMAND, p_peer.id, id, body);
	} else if (type == RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE) {
		// Clients send an empty packet of this type after a command to know where a long response ends: mirror it.
		_send_to(p_peer, RCONPacket::create_source_packet(id, RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE, String()));
	}
}

void RCONServer::_loop_source() {
	while (!stop_requested.is_set()) {
		bool idle = true;
		{
			MutexLock<Mutex> guard(lock);
			const uint64_t now = OS::get_singleton()->get_ticks_msec();

			while (listener->is_connection_available()) {
				idle = false;
				Ref<StreamPeerTCP> connection = listener->take_connection();
				if (connection.is_null() || peers.size() >= MAX_PEERS) {
					if (connection.is_valid()) {
						connection->disconnect_from_host();
					}
					continue;
				}
				connection->set_no_delay(true);
				Peer peer;
				peer.id = next_peer++;
				peer.tcp = connection;
				peer.address = String(connection->get_connected_host());
				peer.connected_at = now;
				peer.last_heard = now;
				peers[peer.id] = peer;
				_post(Note::CLIENT_CONNECTED, peer.id, 0, peer.address);
			}

			Vector<int> ids;
			for (const KeyValue<int, Peer> &entry : peers) {
				ids.push_back(entry.key);
			}
			for (int id : ids) {
				if (!peers.has(id)) {
					continue;
				}
				Peer &peer = peers[id];
				peer.tcp->poll();
				if (peer.tcp->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
					_drop_peer(id);
					continue;
				}
				if (!peer.authenticated && now - peer.connected_at > LOGIN_WINDOW_MS) {
					_drop_peer(id);
					continue;
				}
				const int available = peer.tcp->get_available_bytes();
				if (available > 0) {
					idle = false;
					if (peer.inbuf.size() + available > MAX_INPUT_BYTES) {
						_drop_peer(id);
						continue;
					}
					const int old = peer.inbuf.size();
					peer.inbuf.resize(old + available);
					int got = 0;
					if (peer.tcp->get_partial_data(peer.inbuf.ptrw() + old, available, got) != OK) {
						got = 0;
					}
					peer.inbuf.resize(old + got);
					peer.last_heard = now;
				}
				bool dropped = false;
				while (!dropped && peer.inbuf.size() >= 4) {
					const int64_t size = (int64_t)peer.inbuf[0] | ((int64_t)peer.inbuf[1] << 8) | ((int64_t)peer.inbuf[2] << 16) | ((int64_t)peer.inbuf[3] << 24);
					if (size < 10 || size > 10 + RCONPacket::SOURCE_MAX_BODY) {
						_drop_peer(id);
						dropped = true;
						break;
					}
					if (peer.inbuf.size() < size + 4) {
						break;
					}
					PackedByteArray frame;
					frame.resize(size + 4);
					memcpy(frame.ptrw(), peer.inbuf.ptr(), size + 4);
					peer.inbuf = peer.inbuf.slice(size + 4);
					const Dictionary packet = RCONPacket::parse_source_packet(frame);
					if (!(bool)packet.get("valid", false)) {
						_drop_peer(id);
						dropped = true;
						break;
					}
					_handle_source_packet(peer, packet, frame);
					dropped = !peers.has(id);
				}
			}
			_flush_replies();
		}
		if (idle) {
			OS::get_singleton()->delay_usec(IDLE_SLEEP_US);
		}
	}
}

RCONServer::Peer *RCONServer::_peer_for_datagram(const IPAddress &p_ip, int p_port, bool p_create) {
	for (KeyValue<int, Peer> &entry : peers) {
		if (entry.value.udp_port == p_port && entry.value.udp_ip == p_ip) {
			return &entry.value;
		}
	}
	if (!p_create || peers.size() >= MAX_PEERS) {
		return nullptr;
	}
	Peer peer;
	peer.id = next_peer++;
	peer.udp_ip = p_ip;
	peer.udp_port = p_port;
	peer.address = String(p_ip);
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	peer.connected_at = now;
	peer.last_heard = now;
	peers[peer.id] = peer;
	_post(Note::CLIENT_CONNECTED, peer.id, 0, peer.address);
	return &peers[peer.id];
}

void RCONServer::_handle_battleye_packet(const IPAddress &p_ip, int p_port, const PackedByteArray &p_datagram) {
	const Dictionary packet = RCONPacket::parse_battleye_packet(p_datagram);
	if (!(bool)packet.get("valid", false)) {
		return; // not a BattlEye packet or a damaged one: no answer, so the port does not confirm itself to scanners
	}
	const int type = packet["type"];
	Peer *peer = _peer_for_datagram(p_ip, p_port, type == RCONPacket::BATTLEYE_LOGIN);
	if (peer == nullptr) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	peer->last_heard = now;
	peer->warned = false;
	_post(Note::RAW_PACKET, peer->id, 0, String(), p_datagram);

	if (type == RCONPacket::BATTLEYE_LOGIN) {
		// The password is the payload of a login request.
		const String given = String::utf8((const char *)p_datagram.ptr() + 8, p_datagram.size() - 8);
		if (_password_matches(given)) {
			const bool fresh = !peer->authenticated;
			peer->authenticated = true;
			_send_to(*peer, RCONPacket::create_battleye_login_response(true));
			if (fresh) {
				_post(Note::CLIENT_AUTHENTICATED, peer->id);
			}
		} else {
			_send_to(*peer, RCONPacket::create_battleye_login_response(false));
			_post(Note::AUTH_FAILED, peer->id, 0, peer->address);
			_drop_peer(peer->id);
		}
		return;
	}
	if (!peer->authenticated) {
		return;
	}
	if (type == RCONPacket::BATTLEYE_COMMAND) {
		const String command = packet["data"];
		if (command.is_empty()) {
			_post(Note::KEEP_ALIVE, peer->id);
		} else {
			_post(Note::COMMAND, peer->id, (int)packet["seq"], command);
		}
	}
	// BATTLEYE_MESSAGE from a client is an acknowledgement; hearing it was all that was needed.
}

void RCONServer::_check_idle_peers() {
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	Vector<int> late;
	for (KeyValue<int, Peer> &entry : peers) {
		Peer &peer = entry.value;
		if (!peer.authenticated && now - peer.connected_at > LOGIN_WINDOW_MS) {
			late.push_back(entry.key);
			continue;
		}
		const uint64_t silent = now - peer.last_heard;
		if (silent >= SILENCE_LIMIT_MS) {
			_post(Note::KEEP_ALIVE_TIMEOUT, peer.id);
			late.push_back(entry.key);
		} else if (silent >= SILENCE_WARNING_MS && !peer.warned) {
			peer.warned = true;
			_post(Note::TIMEOUT_WARNING, peer.id, (int)((SILENCE_LIMIT_MS - silent) / 1000));
		}
	}
	for (int id : late) {
		_drop_peer(id);
	}
}

void RCONServer::_loop_battleye() {
	while (!stop_requested.is_set()) {
		bool idle = true;
		{
			MutexLock<Mutex> guard(lock);
			while (udp_socket->get_available_packet_count() > 0) {
				idle = false;
				const uint8_t *data = nullptr;
				int size = 0;
				if (udp_socket->get_packet(&data, size) != OK) {
					continue;
				}
				PackedByteArray datagram;
				datagram.resize(size);
				memcpy(datagram.ptrw(), data, size);
				_handle_battleye_packet(udp_socket->get_packet_address(), udp_socket->get_packet_port(), datagram);
			}
			_check_idle_peers();
			_flush_replies();
		}
		if (idle) {
			OS::get_singleton()->delay_usec(IDLE_SLEEP_US);
		}
	}
}

void RCONServer::_stop_worker() {
	if (worker.is_started()) {
		stop_requested.set();
		worker.wait_to_finish();
	}
	stop_requested.clear();
}

Error RCONServer::start_server(int p_port, const String &p_password, Protocol p_protocol, const String &p_bind_address) {
	if (p_password.is_empty()) {
		return ERR_INVALID_PARAMETER; // a server without a password would let anyone in
	}
	ERR_FAIL_COND_V_MSG(p_protocol != PROTOCOL_SOURCE && p_protocol != PROTOCOL_BATTLEYE, ERR_INVALID_PARAMETER, "Unknown RCON protocol.");
	ERR_FAIL_COND_V_MSG(p_port < 0 || p_port > 65535, ERR_INVALID_PARAMETER, "The port must be 0 to 65535.");
	const bool everywhere = p_bind_address == "*";
	ERR_FAIL_COND_V_MSG(!everywhere && !IPAddress::is_valid_ip_address(p_bind_address), ERR_INVALID_PARAMETER, vformat("\"%s\" is not an IP address.", p_bind_address));
	{
		MutexLock<Mutex> guard(lock);
		ERR_FAIL_COND_V_MSG(state == STATE_STARTING || state == STATE_LISTENING, ERR_ALREADY_IN_USE, "The RCON server is already running.");
	}
	_stop_worker();

	const IPAddress address = everywhere ? IPAddress("*") : IPAddress(p_bind_address);
	Ref<TCPServer> new_listener;
	Ref<PacketPeerUDP> new_socket;
	if (p_protocol == PROTOCOL_SOURCE) {
		new_listener.instantiate();
		const Error err = new_listener->listen(p_port, address);
		if (err != OK) {
			return err;
		}
	} else {
		new_socket.instantiate();
		const Error err = new_socket->bind(p_port, address);
		if (err != OK) {
			return err;
		}
	}
	if (everywhere || (p_bind_address != "127.0.0.1" && p_bind_address != "::1")) {
		WARN_PRINT("The RCON server listens beyond this computer. Its password travels in plain text: use a VPN or a tunnel, and a long password.");
	}
	{
		MutexLock<Mutex> guard(lock);
		protocol = p_protocol;
		password = p_password;
		listener = new_listener;
		udp_socket = new_socket;
		peers.clear();
		notes.clear();
		replies.clear();
		next_peer = 1;
		state = STATE_LISTENING;
		_post(Note::STARTED);
	}
	worker.start(&RCONServer::_worker_entry, this);
	return OK;
}

void RCONServer::stop_server() {
	_stop_worker();
	Vector<int> gone;
	bool was_running = false;
	{
		MutexLock<Mutex> guard(lock);
		was_running = state != STATE_STOPPED;
		for (const KeyValue<int, Peer> &entry : peers) {
			gone.push_back(entry.key);
			if (entry.value.tcp.is_valid()) {
				entry.value.tcp->disconnect_from_host();
			}
		}
		peers.clear();
		if (listener.is_valid()) {
			listener->stop();
		}
		if (udp_socket.is_valid()) {
			udp_socket->close();
		}
		listener.unref();
		udp_socket.unref();
		notes.clear();
		replies.clear();
		state = STATE_STOPPED;
	}
	if (was_running) {
		for (int id : gone) {
			emit_signal(SNAME("client_disconnected"), id);
		}
		emit_signal(SNAME("server_stopped"));
	}
}

void RCONServer::register_command(const String &p_command, const Callable &p_callback) {
	ERR_FAIL_COND_MSG(p_command.is_empty() || p_command.contains_char(' ') || p_command.contains_char('\t'), "A command name is one word.");
	commands[p_command] = p_callback;
	const StringName signal_name = "command_" + p_command;
	if (!has_signal(signal_name)) {
		MethodInfo info(signal_name);
		info.arguments.push_back(PropertyInfo(Variant::INT, "client_id"));
		info.arguments.push_back(PropertyInfo(Variant::STRING, "args"));
		info.arguments.push_back(PropertyInfo(Variant::INT, "request_id"));
		add_user_signal(info);
	}
}

void RCONServer::unregister_command(const String &p_command) {
	commands.erase(p_command);
}

void RCONServer::send_response(int p_client_id, int p_request_id, const String &p_response) {
	Reply reply;
	reply.client = p_client_id;
	reply.request = p_request_id;
	reply.text = p_response;
	MutexLock<Mutex> guard(lock);
	replies.push_back(reply);
}

void RCONServer::send_raw_packet(int p_client_id, const PackedByteArray &p_packet) {
	Reply reply;
	reply.client = p_client_id;
	reply.raw = p_packet;
	reply.is_raw = true;
	MutexLock<Mutex> guard(lock);
	replies.push_back(reply);
}

bool RCONServer::is_running() const {
	MutexLock<Mutex> guard(lock);
	return state == STATE_LISTENING;
}

RCONServer::State RCONServer::get_state() const {
	MutexLock<Mutex> guard(lock);
	return state;
}

RCONServer::Protocol RCONServer::get_protocol() const {
	MutexLock<Mutex> guard(lock);
	return protocol;
}

Array RCONServer::get_connected_clients() const {
	Array ids;
	MutexLock<Mutex> guard(lock);
	for (const KeyValue<int, Peer> &entry : peers) {
		ids.push_back(entry.key);
	}
	return ids;
}

void RCONServer::poll() {
	List<Note> batch;
	{
		MutexLock<Mutex> guard(lock);
		while (!notes.is_empty()) {
			batch.push_back(notes.front()->get());
			notes.pop_front();
		}
	}
	for (const Note &note : batch) {
		_dispatch(note);
	}
}

void RCONServer::_dispatch(const Note &p_note) {
	switch (p_note.kind) {
		case Note::STARTED:
			emit_signal(SNAME("server_started"));
			break;
		case Note::ERROR_TEXT:
			emit_signal(SNAME("server_error"), p_note.text);
			break;
		case Note::CLIENT_CONNECTED:
			emit_signal(SNAME("client_connected"), p_note.client, p_note.text);
			break;
		case Note::CLIENT_DISCONNECTED:
			emit_signal(SNAME("client_disconnected"), p_note.client);
			break;
		case Note::CLIENT_AUTHENTICATED:
			emit_signal(SNAME("client_authenticated"), p_note.client);
			break;
		case Note::AUTH_FAILED:
			emit_signal(SNAME("authentication_failed"), p_note.client, p_note.text);
			break;
		case Note::RAW_PACKET:
			emit_signal(SNAME("raw_packet_received"), p_note.client, p_note.raw);
			break;
		case Note::PACKET_SENT:
			emit_signal(SNAME("packet_sent"), p_note.client, p_note.raw);
			break;
		case Note::SEND_FAILED:
			emit_signal(SNAME("packet_send_failed"), p_note.client, p_note.text);
			break;
		case Note::KEEP_ALIVE:
			emit_signal(SNAME("keep_alive_sent"), p_note.client);
			break;
		case Note::KEEP_ALIVE_TIMEOUT:
			emit_signal(SNAME("keep_alive_timeout"), p_note.client);
			break;
		case Note::TIMEOUT_WARNING:
			emit_signal(SNAME("client_timeout_warning"), p_note.client, p_note.number);
			break;
		case Note::COMMAND: {
			emit_signal(SNAME("command_received"), p_note.client, p_note.text, p_note.number);
			// The first word names the command, the rest is its argument.
			const String line = p_note.text.strip_edges();
			const int space = line.find_char(' ');
			const String name = space < 0 ? line : line.substr(0, space);
			const String args = space < 0 ? String() : line.substr(space + 1).strip_edges();
			if (commands.has(name)) {
				const Callable callback = commands[name];
				if (callback.is_valid()) {
					callback.call(p_note.client, args, p_note.number);
				}
				const StringName signal_name = "command_" + name;
				if (has_signal(signal_name)) {
					emit_signal(signal_name, p_note.client, args, p_note.number);
				}
			}
		} break;
	}
}

void RCONServer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start_server", "port", "password", "protocol", "bind_address"), &RCONServer::start_server, DEFVAL("127.0.0.1"));
	ClassDB::bind_method(D_METHOD("stop_server"), &RCONServer::stop_server);
	ClassDB::bind_method(D_METHOD("register_command", "command", "callback"), &RCONServer::register_command);
	ClassDB::bind_method(D_METHOD("unregister_command", "command"), &RCONServer::unregister_command);
	ClassDB::bind_method(D_METHOD("send_response", "client_id", "request_id", "response"), &RCONServer::send_response);
	ClassDB::bind_method(D_METHOD("send_raw_packet", "client_id", "packet"), &RCONServer::send_raw_packet);
	ClassDB::bind_method(D_METHOD("is_running"), &RCONServer::is_running);
	ClassDB::bind_method(D_METHOD("get_state"), &RCONServer::get_state);
	ClassDB::bind_method(D_METHOD("get_protocol"), &RCONServer::get_protocol);
	ClassDB::bind_method(D_METHOD("get_connected_clients"), &RCONServer::get_connected_clients);
	ClassDB::bind_method(D_METHOD("poll"), &RCONServer::poll);

	ADD_SIGNAL(MethodInfo("server_started"));
	ADD_SIGNAL(MethodInfo("server_stopped"));
	ADD_SIGNAL(MethodInfo("server_error", PropertyInfo(Variant::STRING, "error")));
	ADD_SIGNAL(MethodInfo("client_connected", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::STRING, "address")));
	ADD_SIGNAL(MethodInfo("client_disconnected", PropertyInfo(Variant::INT, "client_id")));
	ADD_SIGNAL(MethodInfo("client_authenticated", PropertyInfo(Variant::INT, "client_id")));
	ADD_SIGNAL(MethodInfo("authentication_failed", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::STRING, "address")));
	ADD_SIGNAL(MethodInfo("command_received", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::STRING, "command"), PropertyInfo(Variant::INT, "request_id")));
	ADD_SIGNAL(MethodInfo("raw_packet_received", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::PACKED_BYTE_ARRAY, "packet")));
	ADD_SIGNAL(MethodInfo("packet_sent", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::PACKED_BYTE_ARRAY, "packet")));
	ADD_SIGNAL(MethodInfo("packet_send_failed", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::STRING, "error")));
	ADD_SIGNAL(MethodInfo("keep_alive_sent", PropertyInfo(Variant::INT, "client_id")));
	ADD_SIGNAL(MethodInfo("keep_alive_timeout", PropertyInfo(Variant::INT, "client_id")));
	ADD_SIGNAL(MethodInfo("client_timeout_warning", PropertyInfo(Variant::INT, "client_id"), PropertyInfo(Variant::INT, "seconds_remaining")));

	BIND_ENUM_CONSTANT(PROTOCOL_SOURCE);
	BIND_ENUM_CONSTANT(PROTOCOL_BATTLEYE);
	BIND_ENUM_CONSTANT(STATE_STOPPED);
	BIND_ENUM_CONSTANT(STATE_STARTING);
	BIND_ENUM_CONSTANT(STATE_LISTENING);
	BIND_ENUM_CONSTANT(STATE_ERROR);
}

RCONServer::~RCONServer() {
	_stop_worker();
}
