/**************************************************************************/
/*  rcon_client.h                                                         */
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

#include "core/object/ref_counted.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/templates/hash_map.h"
#include "core/templates/list.h"
#include "core/templates/safe_refcount.h"
#include "core/templates/vector.h"
#include "core/variant/callable.h"
#include "core/variant/type_info.h"

// An RCON client for Source RCON (TCP) and BattlEye RCON (UDP). A worker thread owns the socket; everything the
// script sees (signals, callbacks) happens inside poll() on the calling thread.
class RCONClient : public RefCounted {
	GDCLASS(RCONClient, RefCounted);

public:
	enum Protocol {
		PROTOCOL_SOURCE,
		PROTOCOL_BATTLEYE,
	};

	enum State {
		STATE_DISCONNECTED,
		STATE_CONNECTING,
		STATE_AUTHENTICATING,
		STATE_CONNECTED,
		STATE_ERROR,
	};

private:
	// What the worker tells the calling thread.
	struct Note {
		enum Kind {
			CONNECTED,
			AUTHENTICATED,
			AUTH_FAILED,
			RESPONSE, // key = request id (Source) or sequence number (BattlEye)
			SERVER_MESSAGE,
			RAW_PACKET,
			FAILURE, // text = what went wrong
			CLOSED, // the worker has ended by itself
		};
		Kind kind = CLOSED;
		int key = 0;
		String text;
		PackedByteArray raw;
	};

	// A command that waits for its response; only the calling thread touches these.
	struct Waiting {
		int key = 0;
		String command;
		Callable callback;
		bool sync = false;
		bool done = false;
		String result;
	};

	mutable Mutex lock; // guards everything between "protocol" and "notes"
	Thread worker;
	SafeFlag stop_requested;

	Protocol protocol = PROTOCOL_SOURCE;
	State state = STATE_DISCONNECTED;
	String host;
	int port = 0;
	String password;
	int next_id = 2; // Source request ids; 1 is the login
	int next_seq = 0; // BattlEye sequence numbers, 0 to 255
	List<PackedByteArray> outbox;
	List<Note> notes;

	Vector<Waiting> waiting;
	bool announced_close = true; // "disconnected" was emitted for the current connection

	static void _worker_entry(void *p_self);
	void _run_source();
	void _run_battleye();
	void _post(Note::Kind p_kind, int p_key = 0, const String &p_text = String(), const PackedByteArray &p_raw = PackedByteArray());
	void _set_state(State p_state);
	bool _take_outgoing(PackedByteArray &r_packet);
	int _take_seq();
	void _stop_worker();
	void _dispatch(const Note &p_note);
	int _enqueue(const String &p_command, const Callable &p_callback, bool p_sync);

protected:
	static void _bind_methods();

public:
	Error connect_to_server(const String &p_host, int p_port, const String &p_password, Protocol p_protocol);
	void disconnect_from_server();
	void send_command(const String &p_command, const Callable &p_callback = Callable());
	String send_command_sync(const String &p_command, float p_timeout = 5.0);
	void send_raw_packet(const PackedByteArray &p_packet);

	bool is_authenticated() const;
	State get_state() const;
	Protocol get_protocol() const;

	void poll();

	~RCONClient();
};

VARIANT_ENUM_CAST(RCONClient::Protocol);
VARIANT_ENUM_CAST(RCONClient::State);
