/**************************************************************************/
/*  rcon_server.h                                                         */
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

#include "core/io/ip_address.h"
#include "core/io/packet_peer_udp.h"
#include "core/io/stream_peer_tcp.h"
#include "core/io/tcp_server.h"
#include "core/object/ref_counted.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/templates/hash_map.h"
#include "core/templates/list.h"
#include "core/templates/safe_refcount.h"
#include "core/templates/vector.h"
#include "core/variant/callable.h"
#include "core/variant/type_info.h"

// An RCON server for Source RCON (TCP) and BattlEye RCON (UDP). A worker thread owns the sockets and
// the clients; the script sees signals and runs command handlers inside poll() on the calling thread.
class RCONServer : public RefCounted {
	GDCLASS(RCONServer, RefCounted);

public:
	enum Protocol {
		PROTOCOL_SOURCE,
		PROTOCOL_BATTLEYE,
	};

	enum State {
		STATE_STOPPED,
		STATE_STARTING,
		STATE_LISTENING,
		STATE_ERROR,
	};

private:
	struct Peer {
		int id = 0;
		bool authenticated = false;
		String address;
		Ref<StreamPeerTCP> tcp; // Source
		IPAddress udp_ip; // BattlEye: a client is the address and port its datagrams come from
		int udp_port = 0;
		Vector<uint8_t> inbuf;
		uint64_t connected_at = 0;
		uint64_t last_heard = 0;
		bool warned = false;
	};

	// What the worker tells the calling thread.
	struct Note {
		enum Kind {
			STARTED,
			ERROR_TEXT,
			CLIENT_CONNECTED,
			CLIENT_DISCONNECTED,
			CLIENT_AUTHENTICATED,
			AUTH_FAILED,
			COMMAND,
			RAW_PACKET,
			PACKET_SENT,
			SEND_FAILED,
			KEEP_ALIVE,
			KEEP_ALIVE_TIMEOUT,
			TIMEOUT_WARNING,
		};
		Kind kind = STARTED;
		int client = 0;
		int number = 0; // request id, sequence number or seconds
		String text;
		PackedByteArray raw;
	};

	// What the calling thread wants sent.
	struct Reply {
		int client = 0;
		int request = 0;
		String text;
		PackedByteArray raw;
		bool is_raw = false;
	};

	mutable Mutex lock; // guards everything from "protocol" to "replies"
	Thread worker;
	SafeFlag stop_requested;

	Protocol protocol = PROTOCOL_SOURCE;
	State state = STATE_STOPPED;
	String password;
	Ref<TCPServer> listener;
	Ref<PacketPeerUDP> udp_socket;
	HashMap<int, Peer> peers;
	int next_peer = 1;
	List<Note> notes;
	List<Reply> replies;

	HashMap<String, Callable> commands; // the calling thread only

	static void _worker_entry(void *p_self);
	void _loop_source();
	void _loop_battleye();
	void _post(Note::Kind p_kind, int p_client = 0, int p_number = 0, const String &p_text = String(), const PackedByteArray &p_raw = PackedByteArray());
	void _handle_source_packet(Peer &p_peer, const Dictionary &p_packet, const PackedByteArray &p_raw);
	void _handle_battleye_packet(const IPAddress &p_ip, int p_port, const PackedByteArray &p_datagram);
	Peer *_peer_for_datagram(const IPAddress &p_ip, int p_port, bool p_create);
	bool _password_matches(const String &p_given) const;
	void _drop_peer(int p_id, bool p_announce = true);
	void _flush_replies();
	bool _send_to(Peer &p_peer, const PackedByteArray &p_packet);
	void _send_text(Peer &p_peer, int p_request, const String &p_text);
	void _check_idle_peers();
	void _stop_worker();
	void _dispatch(const Note &p_note);

protected:
	static void _bind_methods();

#ifndef DISABLE_DEPRECATED
	Error _start_server_bind_compat_983(int p_port, const String &p_password, Protocol p_protocol);
	static void _bind_compatibility_methods();
#endif

public:
	Error start_server(int p_port, const String &p_password, Protocol p_protocol, const String &p_bind_address = "127.0.0.1");
	void stop_server();
	void register_command(const String &p_command, const Callable &p_callback);
	void unregister_command(const String &p_command);
	void send_response(int p_client_id, int p_request_id, const String &p_response);
	void send_raw_packet(int p_client_id, const PackedByteArray &p_packet);

	bool is_running() const;
	State get_state() const;
	Protocol get_protocol() const;
	Array get_connected_clients() const;

	void poll();

	~RCONServer();
};

VARIANT_ENUM_CAST(RCONServer::Protocol);
VARIANT_ENUM_CAST(RCONServer::State);
