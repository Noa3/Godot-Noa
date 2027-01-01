/**************************************************************************/
/*  socketio_namespace.cpp                                                */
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

#include "socketio_namespace.h"

#include "socketio_client.h"

#include "core/object/class_db.h"
#include "core/os/os.h"

void SocketIONamespace::_became_connected(const String &p_session_id) {
	state = STATE_CONNECTED;
	session_id = p_session_id;
	emit_signal(SNAME("connected"), p_session_id);
}

void SocketIONamespace::_became_disconnected(const String &p_reason) {
	const bool was_active = state != STATE_DISCONNECTED;
	state = STATE_DISCONNECTED;
	session_id = String();
	// Nobody will answer these any more: tell their callers the same thing a timeout would.
	const Vector<Ack> open = acks;
	acks.clear();
	for (const Ack &ack : open) {
		if (ack.callback.is_valid()) {
			Array timeout;
			timeout.push_back("timeout");
			ack.callback.call(timeout);
		}
	}
	if (was_active) {
		emit_signal(SNAME("disconnected"), p_reason);
	}
}

void SocketIONamespace::_received_event(const String &p_event, const Array &p_args) {
	emit_signal(SNAME("event_received"), p_event, p_args);
	if (!listeners.has(p_event)) {
		return;
	}
	const Vector<Callable> copy = listeners[p_event]; // a listener may add or remove listeners
	for (const Callable &callback : copy) {
		if (callback.is_valid()) {
			callback.call(p_args);
		}
	}
}

void SocketIONamespace::_received_ack(int p_id, const Array &p_args) {
	for (int i = 0; i < acks.size(); i++) {
		if (acks[i].id == p_id) {
			const Callable callback = acks[i].callback;
			acks.remove_at(i);
			if (callback.is_valid()) {
				callback.call(p_args);
			}
			return;
		}
	}
}

void SocketIONamespace::_check_timeouts(double p_now_seconds) {
	for (int i = 0; i < acks.size();) {
		if (acks[i].deadline <= p_now_seconds) {
			const Callable callback = acks[i].callback;
			acks.remove_at(i);
			if (callback.is_valid()) {
				Array timeout;
				timeout.push_back("timeout");
				callback.call(timeout);
			}
		} else {
			i++;
		}
	}
}

void SocketIONamespace::emit(const String &p_event, const Array &p_data) {
	ERR_FAIL_NULL_MSG(client, "This namespace is not attached to a SocketIOClient.");
	ERR_FAIL_COND_MSG(state != STATE_CONNECTED, vformat("Cannot emit \"%s\": namespace %s is not connected.", p_event, path));
	client->_send_event(path, p_event, p_data, -1);
}

void SocketIONamespace::emit_with_ack(const String &p_event, const Array &p_data, const Callable &p_callback, float p_timeout) {
	ERR_FAIL_NULL_MSG(client, "This namespace is not attached to a SocketIOClient.");
	ERR_FAIL_COND_MSG(state != STATE_CONNECTED, vformat("Cannot emit \"%s\": namespace %s is not connected.", p_event, path));
	Ack ack;
	ack.id = next_ack;
	next_ack = next_ack >= 0x3FFFFFFF ? 0 : next_ack + 1;
	ack.callback = p_callback;
	ack.deadline = OS::get_singleton()->get_ticks_msec() / 1000.0 + MAX(p_timeout, 0.0f);
	acks.push_back(ack);
	client->_send_event(path, p_event, p_data, ack.id);
}

void SocketIONamespace::on(const String &p_event, const Callable &p_callback) {
	listeners[p_event].push_back(p_callback);
}

void SocketIONamespace::off(const String &p_event, const Callable &p_callback) {
	if (!listeners.has(p_event)) {
		return;
	}
	Vector<Callable> &list = listeners[p_event];
	const int at = list.find(p_callback);
	if (at >= 0) {
		list.remove_at(at);
	}
	if (list.is_empty()) {
		listeners.erase(p_event);
	}
}

Error SocketIONamespace::connect_to_namespace(const Dictionary &p_auth) {
	ERR_FAIL_NULL_V_MSG(client, ERR_UNCONFIGURED, "This namespace is not attached to a SocketIOClient.");
	if (state != STATE_DISCONNECTED) {
		return OK; // already connecting or connected
	}
	auth = p_auth;
	return client->_open_namespace(path);
}

void SocketIONamespace::disconnect_from_namespace() {
	if (state == STATE_DISCONNECTED || client == nullptr) {
		return;
	}
	client->_close_namespace(path);
}

void SocketIONamespace::_bind_methods() {
	ClassDB::bind_method(D_METHOD("emit", "event", "data"), &SocketIONamespace::emit, DEFVAL(Array()));
	ClassDB::bind_method(D_METHOD("emit_with_ack", "event", "data", "callback", "timeout"), &SocketIONamespace::emit_with_ack, DEFVAL(5.0));
	ClassDB::bind_method(D_METHOD("on", "event", "callback"), &SocketIONamespace::on);
	ClassDB::bind_method(D_METHOD("off", "event", "callback"), &SocketIONamespace::off);
	ClassDB::bind_method(D_METHOD("connect_to_namespace", "auth"), &SocketIONamespace::connect_to_namespace, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("disconnect_from_namespace"), &SocketIONamespace::disconnect_from_namespace);
	ClassDB::bind_method(D_METHOD("is_namespace_connected"), &SocketIONamespace::is_namespace_connected);
	ClassDB::bind_method(D_METHOD("get_namespace_path"), &SocketIONamespace::get_namespace_path);
	ClassDB::bind_method(D_METHOD("get_connection_state"), &SocketIONamespace::get_connection_state);
	ClassDB::bind_method(D_METHOD("get_session_id"), &SocketIONamespace::get_session_id);

	ADD_SIGNAL(MethodInfo("connected", PropertyInfo(Variant::STRING, "session_id")));
	ADD_SIGNAL(MethodInfo("disconnected", PropertyInfo(Variant::STRING, "reason")));
	ADD_SIGNAL(MethodInfo("event_received", PropertyInfo(Variant::STRING, "event_name"), PropertyInfo(Variant::ARRAY, "data")));

	BIND_ENUM_CONSTANT(STATE_DISCONNECTED);
	BIND_ENUM_CONSTANT(STATE_CONNECTING);
	BIND_ENUM_CONSTANT(STATE_CONNECTED);
}
