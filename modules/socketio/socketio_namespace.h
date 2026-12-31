/**************************************************************************/
/*  socketio_namespace.h                                                  */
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
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "core/variant/type_info.h"

class SocketIOClient;

// One namespace of a Socket.IO connection: its own events, acknowledgements and session id.
class SocketIONamespace : public RefCounted {
	GDCLASS(SocketIONamespace, RefCounted);

public:
	enum ConnectionState {
		STATE_DISCONNECTED,
		STATE_CONNECTING,
		STATE_CONNECTED,
	};

private:
	friend class SocketIOClient;

	struct Ack {
		int id = 0;
		Callable callback;
		double deadline = 0.0; // seconds
	};

	SocketIOClient *client = nullptr;
	String path = "/";
	ConnectionState state = STATE_DISCONNECTED;
	String session_id;
	Dictionary auth; // what the connect packet carries
	HashMap<String, Vector<Callable>> listeners;
	Vector<Ack> acks;
	int next_ack = 0;

	// Called by SocketIOClient.
	void _attach(SocketIOClient *p_client) { client = p_client; }
	void _became_connecting() { state = STATE_CONNECTING; }
	void _became_connected(const String &p_session_id);
	void _became_disconnected(const String &p_reason);
	void _received_event(const String &p_event, const Array &p_args);
	void _received_ack(int p_id, const Array &p_args);
	void _check_timeouts(double p_now_seconds);

protected:
	static void _bind_methods();

public:
	void emit(const String &p_event, const Array &p_data = Array());
	void emit_with_ack(const String &p_event, const Array &p_data, const Callable &p_callback, float p_timeout = 5.0);
	void on(const String &p_event, const Callable &p_callback);
	void off(const String &p_event, const Callable &p_callback);

	Error connect_to_namespace(const Dictionary &p_auth = Dictionary());
	void disconnect_from_namespace();
	bool is_namespace_connected() const { return state == STATE_CONNECTED; }
	String get_namespace_path() const { return path; }
	ConnectionState get_connection_state() const { return state; }
	String get_session_id() const { return session_id; }

	SocketIONamespace() {}
	explicit SocketIONamespace(const String &p_path) :
			path(p_path) {}
};

VARIANT_ENUM_CAST(SocketIONamespace::ConnectionState);
