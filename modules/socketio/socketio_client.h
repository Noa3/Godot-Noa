/**************************************************************************/
/*  socketio_client.h                                                     */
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

#include "socketio_namespace.h"
#include "socketio_packet.h"

#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "core/variant/type_info.h"

#include "modules/websocket/websocket_peer.h"

// The Socket.IO client: one WebSocket carrying Engine.IO (revision 4) and, inside it, Socket.IO (revision 5).
//   Engine.IO packet = one text frame: a type character, then the payload.
//   0 open ({"sid", "pingInterval", "pingTimeout", "maxPayload"}), 1 close, 2 ping (answered with 3 pong),
//   4 message (payload = one Socket.IO packet), binary frames carry the attachments of binary packets.
class SocketIOClient : public Object {
	GDCLASS(SocketIOClient, Object);

	static SocketIOClient *singleton;

public:
	enum ConnectionState {
		STATE_DISCONNECTED,
		STATE_CONNECTING,
		STATE_CONNECTED,
	};

private:
	Ref<WebSocketPeer> socket;
	ConnectionState state = STATE_DISCONNECTED;
	String url;
	String engine_session_id;
	bool engine_open = false;
	double last_heard = 0.0; // seconds
	double silence_limit = 0.0; // seconds; 0 until the server said
	HashMap<String, Ref<SocketIONamespace>> namespaces;

	// A binary packet waits here for the frames that belong to it.
	bool waiting_for_frames = false;
	SocketIOPacket waiting_packet;

	void _read_frames();
	void _handle_engine_text(const String &p_text);
	void _handle_socket_packet(SocketIOPacket &p_packet);
	void _handle_open(const String &p_json);
	void _send_text(const String &p_text);
	void _send_connect(const String &p_path);
	void _transport_closed(const String &p_reason);
	void _drop_socket();
	double _now() const;

protected:
	static void _bind_methods();

public:
	static SocketIOClient *get_singleton() { return singleton; }
	// "http://" and "https://" become "ws://" and "wss://"; anything else is left alone (spaces around it are cut).
	static String to_websocket_url(const String &p_url);

	Error connect_to_url(const String &p_url, const Dictionary &p_auth = Dictionary(), const Ref<TLSOptions> &p_tls_options = Ref<TLSOptions>());
	void close();
	void poll();

	Ref<SocketIONamespace> get_namespace(const String &p_namespace = "/");
	Ref<SocketIONamespace> create_namespace(const String &p_namespace);
	bool has_namespace(const String &p_namespace) const { return namespaces.has(p_namespace); }

	bool is_socket_connected() const;
	ConnectionState get_connection_state() const { return state; }
	String get_connection_url() const { return url; }
	String get_engine_io_session_id() const { return engine_session_id; }

	// For SocketIONamespace.
	Error _open_namespace(const String &p_path);
	void _close_namespace(const String &p_path);
	void _send_event(const String &p_path, const String &p_event, const Array &p_data, int p_ack_id);

	SocketIOClient();
	~SocketIOClient();
};

VARIANT_ENUM_CAST(SocketIOClient::ConnectionState);
