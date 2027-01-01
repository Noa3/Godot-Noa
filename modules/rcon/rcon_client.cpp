/**************************************************************************/
/*  rcon_client.cpp                                                       */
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

#include "rcon_client.h"

#include "rcon_packet.h"

#include "core/io/ip.h"
#include "core/io/packet_peer_udp.h"
#include "core/io/stream_peer_tcp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"

namespace {

constexpr uint64_t CONNECT_TIMEOUT_MS = 10000;
constexpr uint64_t LOGIN_RETRY_MS = 2000;
constexpr uint64_t KEEP_ALIVE_MS = 30000; // BattlEye drops a client that is silent for 45 s
constexpr uint32_t IDLE_SLEEP_US = 1000;

bool resolve(const String &p_host, IPAddress &r_ip) {
	r_ip = IPAddress::is_valid_ip_address(p_host) ? IPAddress(p_host) : IP::get_singleton()->resolve_hostname(p_host);
	return r_ip.is_valid();
}

} // namespace

void RCONClient::_worker_entry(void *p_self) {
	RCONClient *self = static_cast<RCONClient *>(p_self);
	if (self->protocol == PROTOCOL_SOURCE) {
		self->_run_source();
	} else {
		self->_run_battleye();
	}
	if (!self->stop_requested.is_set()) {
		self->_post(Note::CLOSED);
	}
}

void RCONClient::_post(Note::Kind p_kind, int p_key, const String &p_text, const PackedByteArray &p_raw) {
	Note note;
	note.kind = p_kind;
	note.key = p_key;
	note.text = p_text;
	note.raw = p_raw;
	MutexLock<Mutex> guard(lock);
	notes.push_back(note);
}

void RCONClient::_set_state(State p_state) {
	MutexLock<Mutex> guard(lock);
	state = p_state;
}

bool RCONClient::_take_outgoing(PackedByteArray &r_packet) {
	MutexLock<Mutex> guard(lock);
	if (outbox.is_empty()) {
		return false;
	}
	r_packet = outbox.front()->get();
	outbox.pop_front();
	return true;
}

int RCONClient::_take_seq() {
	MutexLock<Mutex> guard(lock);
	const int seq = next_seq;
	next_seq = (next_seq + 1) & 0xFF;
	return seq;
}

void RCONClient::_run_source() {
	IPAddress ip;
	if (!resolve(host, ip)) {
		_set_state(STATE_ERROR);
		_post(Note::FAILURE, 0, vformat("Cannot resolve host \"%s\".", host));
		return;
	}
	Ref<StreamPeerTCP> tcp;
	tcp.instantiate();
	if (tcp->connect_to_host(ip, port) != OK) {
		_set_state(STATE_ERROR);
		_post(Note::FAILURE, 0, vformat("Cannot connect to %s:%d.", host, port));
		return;
	}
	uint64_t started = OS::get_singleton()->get_ticks_msec();
	while (!stop_requested.is_set()) {
		tcp->poll();
		const StreamPeerTCP::Status status = tcp->get_status();
		if (status == StreamPeerTCP::STATUS_CONNECTED) {
			break;
		}
		if (status == StreamPeerTCP::STATUS_ERROR || status == StreamPeerTCP::STATUS_NONE || OS::get_singleton()->get_ticks_msec() - started > CONNECT_TIMEOUT_MS) {
			_set_state(STATE_ERROR);
			_post(Note::FAILURE, 0, vformat("Cannot connect to %s:%d.", host, port));
			return;
		}
		OS::get_singleton()->delay_usec(IDLE_SLEEP_US);
	}
	if (stop_requested.is_set()) {
		return;
	}
	tcp->set_no_delay(true);
	_set_state(STATE_AUTHENTICATING);
	_post(Note::CONNECTED);

	const PackedByteArray login = RCONPacket::create_source_packet(1, RCONPacket::SOURCE_SERVERDATA_AUTH, password);
	if (tcp->put_data(login.ptr(), login.size()) != OK) {
		_set_state(STATE_ERROR);
		_post(Note::FAILURE, 0, "Cannot send the login.");
		return;
	}
	started = OS::get_singleton()->get_ticks_msec();

	Vector<uint8_t> buffer;
	HashMap<int, String> partial; // a response that comes in parts, by request id
	bool authenticated = false;
	while (!stop_requested.is_set()) {
		tcp->poll();
		if (tcp->get_status() != StreamPeerTCP::STATUS_CONNECTED) {
			_post(Note::FAILURE, 0, "The server closed the connection.");
			_set_state(STATE_DISCONNECTED);
			return;
		}
		if (!authenticated && OS::get_singleton()->get_ticks_msec() - started > CONNECT_TIMEOUT_MS) {
			_set_state(STATE_ERROR);
			_post(Note::FAILURE, 0, "The server did not answer the login.");
			return;
		}

		// Send what the script queued.
		PackedByteArray out;
		while (authenticated && _take_outgoing(out)) {
			if (tcp->put_data(out.ptr(), out.size()) != OK) {
				_set_state(STATE_ERROR);
				_post(Note::FAILURE, 0, "Cannot send to the server.");
				return;
			}
		}

		// Read what came in and cut it into packets.
		const int available = tcp->get_available_bytes();
		if (available > 0) {
			const int old = buffer.size();
			buffer.resize(old + available);
			int got = 0;
			if (tcp->get_partial_data(buffer.ptrw() + old, available, got) != OK) {
				got = 0;
			}
			buffer.resize(old + got);
		} else {
			OS::get_singleton()->delay_usec(IDLE_SLEEP_US);
		}
		while (buffer.size() >= 4) {
			const int64_t size = (int64_t)buffer[0] | ((int64_t)buffer[1] << 8) | ((int64_t)buffer[2] << 16) | ((int64_t)buffer[3] << 24);
			if (size < 10 || size > 10 + RCONPacket::SOURCE_MAX_BODY) {
				_set_state(STATE_ERROR);
				_post(Note::FAILURE, 0, "The server sent data that is not an RCON packet.");
				return;
			}
			if (buffer.size() < size + 4) {
				break;
			}
			PackedByteArray frame;
			frame.resize(size + 4);
			memcpy(frame.ptrw(), buffer.ptr(), size + 4);
			buffer = buffer.slice(size + 4);

			const Dictionary packet = RCONPacket::parse_source_packet(frame);
			if (!(bool)packet.get("valid", false)) {
				_set_state(STATE_ERROR);
				_post(Note::FAILURE, 0, "The server sent a damaged RCON packet.");
				return;
			}
			_post(Note::RAW_PACKET, 0, String(), frame);
			const int id = packet["id"];
			const int type = packet["type"];
			const String body = packet["body"];
			if (!authenticated) {
				if (type == RCONPacket::SOURCE_SERVERDATA_AUTH_RESPONSE) {
					if (id == -1) {
						_set_state(STATE_DISCONNECTED);
						_post(Note::AUTH_FAILED);
						return;
					}
					authenticated = true;
					_set_state(STATE_CONNECTED);
					_post(Note::AUTHENTICATED);
				}
				// The empty RESPONSE_VALUE that some servers send before the answer is skipped.
			} else if (type == RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE) {
				String &text = partial[id];
				text += body;
				if (body.to_utf8_buffer().size() < RCONPacket::SOURCE_FRAGMENT) {
					_post(Note::RESPONSE, id, text);
					partial.erase(id);
				}
			}
		}
	}
}

void RCONClient::_run_battleye() {
	IPAddress ip;
	if (!resolve(host, ip)) {
		_set_state(STATE_ERROR);
		_post(Note::FAILURE, 0, vformat("Cannot resolve host \"%s\".", host));
		return;
	}
	Ref<PacketPeerUDP> udp;
	udp.instantiate();
	if (udp->connect_to_host(ip, port) != OK) {
		_set_state(STATE_ERROR);
		_post(Note::FAILURE, 0, vformat("Cannot open a connection to %s:%d.", host, port));
		return;
	}
	_set_state(STATE_AUTHENTICATING);
	_post(Note::CONNECTED);

	struct Parts {
		int total = 0;
		HashMap<int, String> pieces;
	};
	HashMap<int, Parts> assembling;
	int last_message_seq = -1;

	const PackedByteArray login = RCONPacket::create_battleye_login(password);
	bool authenticated = false;
	const uint64_t started = OS::get_singleton()->get_ticks_msec();
	uint64_t last_login = 0;
	uint64_t last_sent = OS::get_singleton()->get_ticks_msec();
	bool first_login = true;

	while (!stop_requested.is_set()) {
		const uint64_t now = OS::get_singleton()->get_ticks_msec();
		if (!authenticated) {
			// UDP loses packets: ask again until the server answers.
			if (first_login || now - last_login >= LOGIN_RETRY_MS) {
				udp->put_packet(login.ptr(), login.size());
				last_login = now;
				first_login = false;
			}
			if (now - started > CONNECT_TIMEOUT_MS) {
				_set_state(STATE_ERROR);
				_post(Note::FAILURE, 0, "The server did not answer the login.");
				return;
			}
		} else {
			PackedByteArray out;
			while (_take_outgoing(out)) {
				udp->put_packet(out.ptr(), out.size());
				last_sent = now;
			}
			if (now - last_sent >= KEEP_ALIVE_MS) {
				const PackedByteArray ping = RCONPacket::create_battleye_command(_take_seq(), String());
				udp->put_packet(ping.ptr(), ping.size());
				last_sent = now;
			}
		}

		bool idle = true;
		while (udp->get_available_packet_count() > 0) {
			idle = false;
			const uint8_t *data = nullptr;
			int size = 0;
			if (udp->get_packet(&data, size) != OK) {
				continue;
			}
			PackedByteArray datagram;
			datagram.resize(size);
			memcpy(datagram.ptrw(), data, size);
			const Dictionary packet = RCONPacket::parse_battleye_packet(datagram);
			if (!(bool)packet.get("valid", false)) {
				continue; // UDP: a damaged or foreign datagram is dropped
			}
			_post(Note::RAW_PACKET, 0, String(), datagram);
			const int type = packet["type"];
			if (type == RCONPacket::BATTLEYE_LOGIN) {
				if ((bool)packet["success"]) {
					authenticated = true;
					last_sent = now;
					_set_state(STATE_CONNECTED);
					_post(Note::AUTHENTICATED);
				} else if (!authenticated) {
					_set_state(STATE_DISCONNECTED);
					_post(Note::AUTH_FAILED);
					return;
				}
			} else if (type == RCONPacket::BATTLEYE_MESSAGE && authenticated) {
				const int seq = packet["seq"];
				const PackedByteArray ack = RCONPacket::create_battleye_message_ack(seq);
				udp->put_packet(ack.ptr(), ack.size()); // the server repeats a message until it is acknowledged
				if (seq != last_message_seq) {
					last_message_seq = seq;
					_post(Note::SERVER_MESSAGE, seq, packet["message"]);
				}
			} else if (type == RCONPacket::BATTLEYE_COMMAND && authenticated) {
				const int seq = packet["seq"];
				if (!(bool)packet["multi_packet"]) {
					_post(Note::RESPONSE, seq, packet["data"]);
					continue;
				}
				Parts &parts = assembling[seq];
				parts.total = packet["total_packets"];
				parts.pieces[(int)packet["packet_index"]] = packet["data"];
				if (parts.total > 0 && parts.pieces.size() >= parts.total) {
					String whole;
					for (int i = 0; i < parts.total; i++) {
						whole += parts.pieces.has(i) ? parts.pieces[i] : String();
					}
					assembling.erase(seq);
					_post(Note::RESPONSE, seq, whole);
				}
			}
		}
		if (idle) {
			OS::get_singleton()->delay_usec(IDLE_SLEEP_US);
		}
	}
}

void RCONClient::_stop_worker() {
	if (worker.is_started()) {
		stop_requested.set();
		worker.wait_to_finish();
	}
	stop_requested.clear();
}

Error RCONClient::connect_to_server(const String &p_host, int p_port, const String &p_password, Protocol p_protocol) {
	ERR_FAIL_COND_V_MSG(p_protocol != PROTOCOL_SOURCE && p_protocol != PROTOCOL_BATTLEYE, ERR_INVALID_PARAMETER, "Unknown RCON protocol.");
	ERR_FAIL_COND_V_MSG(p_host.is_empty(), ERR_INVALID_PARAMETER, "The host is empty.");
	ERR_FAIL_COND_V_MSG(p_port < 1 || p_port > 65535, ERR_INVALID_PARAMETER, "The port must be 1 to 65535.");
	{
		MutexLock<Mutex> guard(lock);
		ERR_FAIL_COND_V_MSG(state == STATE_CONNECTING || state == STATE_AUTHENTICATING || state == STATE_CONNECTED, ERR_ALREADY_IN_USE, "Already connected. Call disconnect_from_server() first.");
	}
	_stop_worker(); // a worker that ended by itself still has to be joined
	{
		MutexLock<Mutex> guard(lock);
		protocol = p_protocol;
		host = p_host;
		port = p_port;
		password = p_password;
		next_id = 2;
		next_seq = 0;
		outbox.clear();
		notes.clear();
		state = STATE_CONNECTING;
	}
	waiting.clear();
	announced_close = false;
	worker.start(&RCONClient::_worker_entry, this);
	return OK;
}

void RCONClient::disconnect_from_server() {
	_stop_worker();
	{
		MutexLock<Mutex> guard(lock);
		state = STATE_DISCONNECTED;
		outbox.clear();
		notes.clear();
	}
	waiting.clear();
	if (!announced_close) {
		announced_close = true;
		emit_signal(SNAME("disconnected"));
	}
}

int RCONClient::_enqueue(const String &p_command, const Callable &p_callback, bool p_sync) {
	Waiting entry;
	entry.command = p_command;
	entry.callback = p_callback;
	entry.sync = p_sync;
	{
		MutexLock<Mutex> guard(lock);
		ERR_FAIL_COND_V_MSG(state != STATE_CONNECTED, -1, "Cannot send a command: the client is not connected and authenticated.");
		if (protocol == PROTOCOL_SOURCE) {
			entry.key = next_id;
			next_id = next_id >= 0x7FFFFFF0 ? 2 : next_id + 1;
			outbox.push_back(RCONPacket::create_source_command(entry.key, p_command));
		} else {
			entry.key = next_seq;
			next_seq = (next_seq + 1) & 0xFF;
			outbox.push_back(RCONPacket::create_battleye_command(entry.key, p_command));
		}
	}
	for (int i = waiting.size() - 1; i >= 0; i--) {
		if (waiting[i].key == entry.key) {
			waiting.remove_at(i); // a BattlEye sequence number came round again: the old command is lost
		}
	}
	waiting.push_back(entry);
	return entry.key;
}

void RCONClient::send_command(const String &p_command, const Callable &p_callback) {
	_enqueue(p_command, p_callback, false);
}

String RCONClient::send_command_sync(const String &p_command, float p_timeout) {
	const int key = _enqueue(p_command, Callable(), true);
	if (key < 0) {
		return String();
	}
	const uint64_t limit = OS::get_singleton()->get_ticks_msec() + (uint64_t)(MAX(p_timeout, 0.0f) * 1000.0f);
	while (true) {
		poll();
		bool found = false;
		for (int i = 0; i < waiting.size(); i++) {
			if (waiting[i].key == key && waiting[i].sync) {
				found = true;
				if (waiting[i].done) {
					const String result = waiting[i].result;
					waiting.remove_at(i);
					return result;
				}
			}
		}
		if (!found || OS::get_singleton()->get_ticks_msec() >= limit) {
			break;
		}
		OS::get_singleton()->delay_usec(IDLE_SLEEP_US);
	}
	for (int i = 0; i < waiting.size(); i++) {
		if (waiting[i].key == key && waiting[i].sync) {
			waiting.remove_at(i);
			break;
		}
	}
	return String();
}

void RCONClient::send_raw_packet(const PackedByteArray &p_packet) {
	MutexLock<Mutex> guard(lock);
	ERR_FAIL_COND_MSG(state != STATE_CONNECTED, "Cannot send a packet: the client is not connected and authenticated.");
	outbox.push_back(p_packet);
}

bool RCONClient::is_authenticated() const {
	MutexLock<Mutex> guard(lock);
	return state == STATE_CONNECTED;
}

RCONClient::State RCONClient::get_state() const {
	MutexLock<Mutex> guard(lock);
	return state;
}

RCONClient::Protocol RCONClient::get_protocol() const {
	MutexLock<Mutex> guard(lock);
	return protocol;
}

void RCONClient::poll() {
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

void RCONClient::_dispatch(const Note &p_note) {
	switch (p_note.kind) {
		case Note::CONNECTED:
			emit_signal(SNAME("connected"));
			break;
		case Note::AUTHENTICATED:
			emit_signal(SNAME("authenticated"));
			break;
		case Note::AUTH_FAILED:
			emit_signal(SNAME("authentication_failed"));
			break;
		case Note::RESPONSE: {
			for (int i = 0; i < waiting.size(); i++) {
				if (waiting[i].key != p_note.key) {
					continue;
				}
				if (waiting[i].sync) {
					waiting.write[i].done = true;
					waiting.write[i].result = p_note.text;
					return;
				}
				const Waiting entry = waiting[i];
				waiting.remove_at(i);
				emit_signal(SNAME("command_response"), entry.command, p_note.text);
				if (entry.callback.is_valid()) {
					entry.callback.call(p_note.text);
				}
				return;
			}
			if (!p_note.text.is_empty()) {
				emit_signal(SNAME("command_response"), String(), p_note.text); // a response to nothing we are waiting for
			}
		} break;
		case Note::SERVER_MESSAGE:
			emit_signal(SNAME("server_message"), p_note.text);
			break;
		case Note::RAW_PACKET:
			emit_signal(SNAME("raw_packet_received"), p_note.raw);
			break;
		case Note::FAILURE:
			emit_signal(SNAME("connection_error"), p_note.text);
			break;
		case Note::CLOSED:
			if (worker.is_started()) {
				worker.wait_to_finish();
			}
			waiting.clear();
			if (!announced_close) {
				announced_close = true;
				emit_signal(SNAME("disconnected"));
			}
			break;
	}
}

void RCONClient::_bind_methods() {
	ClassDB::bind_method(D_METHOD("connect_to_server", "host", "port", "password", "protocol"), &RCONClient::connect_to_server);
	ClassDB::bind_method(D_METHOD("disconnect_from_server"), &RCONClient::disconnect_from_server);
	ClassDB::bind_method(D_METHOD("send_command", "command", "callback"), &RCONClient::send_command, DEFVAL(Callable()));
	ClassDB::bind_method(D_METHOD("send_command_sync", "command", "timeout"), &RCONClient::send_command_sync, DEFVAL(5.0));
	ClassDB::bind_method(D_METHOD("send_raw_packet", "packet"), &RCONClient::send_raw_packet);
	ClassDB::bind_method(D_METHOD("is_authenticated"), &RCONClient::is_authenticated);
	ClassDB::bind_method(D_METHOD("get_state"), &RCONClient::get_state);
	ClassDB::bind_method(D_METHOD("get_protocol"), &RCONClient::get_protocol);
	ClassDB::bind_method(D_METHOD("poll"), &RCONClient::poll);

	ADD_SIGNAL(MethodInfo("connected"));
	ADD_SIGNAL(MethodInfo("authenticated"));
	ADD_SIGNAL(MethodInfo("authentication_failed"));
	ADD_SIGNAL(MethodInfo("disconnected"));
	ADD_SIGNAL(MethodInfo("command_response", PropertyInfo(Variant::STRING, "command"), PropertyInfo(Variant::STRING, "response")));
	ADD_SIGNAL(MethodInfo("server_message", PropertyInfo(Variant::STRING, "message")));
	ADD_SIGNAL(MethodInfo("raw_packet_received", PropertyInfo(Variant::PACKED_BYTE_ARRAY, "packet")));
	ADD_SIGNAL(MethodInfo("connection_error", PropertyInfo(Variant::STRING, "error")));

	BIND_ENUM_CONSTANT(PROTOCOL_SOURCE);
	BIND_ENUM_CONSTANT(PROTOCOL_BATTLEYE);
	BIND_ENUM_CONSTANT(STATE_DISCONNECTED);
	BIND_ENUM_CONSTANT(STATE_CONNECTING);
	BIND_ENUM_CONSTANT(STATE_AUTHENTICATING);
	BIND_ENUM_CONSTANT(STATE_CONNECTED);
	BIND_ENUM_CONSTANT(STATE_ERROR);
}

RCONClient::~RCONClient() {
	_stop_worker();
}
