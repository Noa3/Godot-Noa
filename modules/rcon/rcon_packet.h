/**************************************************************************/
/*  rcon_packet.h                                                         */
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

#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

// Builds and reads the two RCON wire formats. Nothing here touches a socket.
//
// Source RCON (Valve developer wiki, "Source RCON Protocol"): a TCP stream of packets, each
//   int32 size (bytes after this field) | int32 id | int32 type | body (UTF-8) | 0x00 | 0x00
// all integers little endian.
//
// BattlEye RCON (BattlEye "BattlEye Rcon Protocol" document): UDP datagrams,
//   'B' 'E' | uint32 CRC32 (little endian) of everything from byte 6 on | 0xFF | type | payload
class RCONPacket : public RefCounted {
	GDCLASS(RCONPacket, RefCounted);

public:
	enum SourcePacketType {
		SOURCE_SERVERDATA_AUTH = 3,
		SOURCE_SERVERDATA_AUTH_RESPONSE = 2,
		SOURCE_SERVERDATA_EXECCOMMAND = 2,
		SOURCE_SERVERDATA_RESPONSE_VALUE = 0,
	};

	enum BattlEyePacketType {
		BATTLEYE_LOGIN = 0x00,
		BATTLEYE_COMMAND = 0x01,
		BATTLEYE_MESSAGE = 0x02,
	};

	// The largest body of one Source packet that is read. The wiki says 4096 for what a server sends, but
	// commands from games are longer in practice, so this is a safety limit and not a protocol rule.
	static constexpr int SOURCE_MAX_BODY = 65536;
	// A Source response longer than this is sent in parts of this size; a part shorter than this ends the response.
	static constexpr int SOURCE_FRAGMENT = 4000;
	// What a BattlEye datagram can carry safely (one UDP packet without IP fragmentation).
	static constexpr int BATTLEYE_MAX_DATA = 1000;

protected:
	static void _bind_methods();

public:
	static uint32_t crc32(const uint8_t *p_data, int p_size);

	static PackedByteArray create_source_auth(int p_id, const String &p_password);
	static PackedByteArray create_source_command(int p_id, const String &p_command);
	// A packet of any type (the server side builds responses with it).
	static PackedByteArray create_source_packet(int p_id, int p_type, const String &p_body);
	static Dictionary parse_source_packet(const PackedByteArray &p_data);

	static PackedByteArray create_battleye_login(const String &p_password);
	static PackedByteArray create_battleye_command(int p_seq, const String &p_command);
	static PackedByteArray create_battleye_message_ack(int p_seq);
	// Server side: login result, one command response (a part of a multi packet response when p_total > 1).
	static PackedByteArray create_battleye_login_response(bool p_success);
	static PackedByteArray create_battleye_response(int p_seq, const String &p_data, int p_index = 0, int p_total = 1);
	static Dictionary parse_battleye_packet(const PackedByteArray &p_data);
	static bool verify_battleye_crc32(const PackedByteArray &p_packet);

	RCONPacket() {}
};

VARIANT_ENUM_CAST(RCONPacket::SourcePacketType);
VARIANT_ENUM_CAST(RCONPacket::BattlEyePacketType);
