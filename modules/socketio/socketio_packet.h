/**************************************************************************/
/*  socketio_packet.h                                                     */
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

#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// One Socket.IO packet (protocol revision 5, "Socket.IO protocol" on socket.io/docs/v4). On the wire:
//   <type> [<number of attachments>-] [<namespace>,] [<ack id>] [<JSON>]
// The namespace is left out for "/". Byte arrays travel as separate binary frames that follow the packet;
// in the JSON they are the placeholder {"_placeholder":true,"num":<index>}.
class SocketIOPacket {
public:
	enum PacketType {
		PACKET_CONNECT = 0,
		PACKET_DISCONNECT = 1,
		PACKET_EVENT = 2,
		PACKET_ACK = 3,
		PACKET_CONNECT_ERROR = 4,
		PACKET_BINARY_EVENT = 5,
		PACKET_BINARY_ACK = 6,
	};

	// Longest text and deepest nesting that are accepted from a server.
	static constexpr int MAX_TEXT_BYTES = 16 * 1024 * 1024;
	static constexpr int MAX_ATTACHMENTS = 256;

	PacketType type = PACKET_EVENT;
	String namespace_path = "/";
	// EVENT: [name, args...]; ACK: the arguments; CONNECT / CONNECT_ERROR: one Dictionary (or none).
	Array data;
	int ack_id = -1;
	// The number the header announces for a received packet, and what encode() produced for one to send.
	int num_attachments = 0;
	Vector<PackedByteArray> attachments;

	SocketIOPacket() {}
	explicit SocketIOPacket(PacketType p_type) :
			type(p_type) {}

	// Turns byte arrays in `data` into attachments (and EVENT/ACK into BINARY_EVENT/BINARY_ACK), then writes the text.
	String encode();
	// Reads the text of a packet. `valid` is false for anything that is not one. Placeholders are resolved later by resolve_attachments().
	static SocketIOPacket decode(const String &p_text, bool &r_valid);
	// Puts the received binary frames back where the placeholders are.
	// false when a placeholder points at a frame that does not exist.
	bool resolve_attachments();
	bool is_binary_type() const { return type == PACKET_BINARY_EVENT || type == PACKET_BINARY_ACK; }
};
