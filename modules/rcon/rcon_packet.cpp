/**************************************************************************/
/*  rcon_packet.cpp                                                       */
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

#include "rcon_packet.h"

#include "core/string/ustring.h"

namespace {

struct CrcTable {
	uint32_t entry[256];
	CrcTable() {
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t c = i;
			for (int k = 0; k < 8; k++) {
				c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
			}
			entry[i] = c;
		}
	}
};

void put_i32(Vector<uint8_t> &r_out, int32_t p_value) {
	const uint32_t v = (uint32_t)p_value;
	r_out.push_back(v & 0xFF);
	r_out.push_back((v >> 8) & 0xFF);
	r_out.push_back((v >> 16) & 0xFF);
	r_out.push_back((v >> 24) & 0xFF);
}

int32_t get_i32(const uint8_t *p_at) {
	return (int32_t)((uint32_t)p_at[0] | ((uint32_t)p_at[1] << 8) | ((uint32_t)p_at[2] << 16) | ((uint32_t)p_at[3] << 24));
}

PackedByteArray to_packed(const Vector<uint8_t> &p_bytes) {
	PackedByteArray out;
	out.resize(p_bytes.size());
	if (p_bytes.size() > 0) {
		memcpy(out.ptrw(), p_bytes.ptr(), p_bytes.size());
	}
	return out;
}

// A BattlEye packet from its type byte and payload: the header and the checksum are added here.
PackedByteArray make_battleye(uint8_t p_type, const Vector<uint8_t> &p_payload) {
	Vector<uint8_t> body;
	body.push_back(0xFF);
	body.push_back(p_type);
	body.append_array(p_payload);

	Vector<uint8_t> out;
	out.push_back('B');
	out.push_back('E');
	put_i32(out, (int32_t)RCONPacket::crc32(body.ptr(), body.size()));
	out.append_array(body);
	return to_packed(out);
}

Vector<uint8_t> text_bytes(const String &p_text) {
	const CharString utf8 = p_text.utf8();
	Vector<uint8_t> out;
	out.resize(utf8.length());
	if (utf8.length() > 0) {
		memcpy(out.ptrw(), utf8.get_data(), utf8.length());
	}
	return out;
}

String bytes_text(const uint8_t *p_data, int p_size) {
	if (p_size <= 0) {
		return String();
	}
	return String::utf8((const char *)p_data, p_size);
}

} // namespace

uint32_t RCONPacket::crc32(const uint8_t *p_data, int p_size) {
	static const CrcTable table;
	uint32_t c = 0xFFFFFFFFu;
	for (int i = 0; i < p_size; i++) {
		c = table.entry[(c ^ p_data[i]) & 0xFF] ^ (c >> 8);
	}
	return c ^ 0xFFFFFFFFu;
}

PackedByteArray RCONPacket::create_source_packet(int p_id, int p_type, const String &p_body) {
	const Vector<uint8_t> body = text_bytes(p_body);
	Vector<uint8_t> out;
	put_i32(out, 10 + body.size());
	put_i32(out, p_id);
	put_i32(out, p_type);
	out.append_array(body);
	out.push_back(0);
	out.push_back(0);
	return to_packed(out);
}

PackedByteArray RCONPacket::create_source_auth(int p_id, const String &p_password) {
	return create_source_packet(p_id, SOURCE_SERVERDATA_AUTH, p_password);
}

PackedByteArray RCONPacket::create_source_command(int p_id, const String &p_command) {
	return create_source_packet(p_id, SOURCE_SERVERDATA_EXECCOMMAND, p_command);
}

Dictionary RCONPacket::parse_source_packet(const PackedByteArray &p_data) {
	Dictionary result;
	result["valid"] = false;
	const int length = p_data.size();
	if (length < 14) { // size, id, type and the two terminators
		return result;
	}
	const uint8_t *bytes = p_data.ptr();
	const int32_t size = get_i32(bytes);
	if (size < 10 || size > 10 + SOURCE_MAX_BODY || (int64_t)size + 4 != length) {
		return result;
	}
	if (bytes[length - 1] != 0 || bytes[length - 2] != 0) {
		return result;
	}
	result["valid"] = true;
	result["size"] = size;
	result["id"] = get_i32(bytes + 4);
	result["type"] = get_i32(bytes + 8);
	result["body"] = bytes_text(bytes + 12, length - 14);
	return result;
}

PackedByteArray RCONPacket::create_battleye_login(const String &p_password) {
	return make_battleye(BATTLEYE_LOGIN, text_bytes(p_password));
}

PackedByteArray RCONPacket::create_battleye_command(int p_seq, const String &p_command) {
	Vector<uint8_t> payload;
	payload.push_back((uint8_t)(p_seq & 0xFF));
	payload.append_array(text_bytes(p_command));
	return make_battleye(BATTLEYE_COMMAND, payload);
}

PackedByteArray RCONPacket::create_battleye_message_ack(int p_seq) {
	Vector<uint8_t> payload;
	payload.push_back((uint8_t)(p_seq & 0xFF));
	return make_battleye(BATTLEYE_MESSAGE, payload);
}

PackedByteArray RCONPacket::create_battleye_login_response(bool p_success) {
	Vector<uint8_t> payload;
	payload.push_back(p_success ? 1 : 0);
	return make_battleye(BATTLEYE_LOGIN, payload);
}

PackedByteArray RCONPacket::create_battleye_response(int p_seq, const String &p_data, int p_index, int p_total) {
	Vector<uint8_t> payload;
	payload.push_back((uint8_t)(p_seq & 0xFF));
	if (p_total > 1) {
		payload.push_back(0);
		payload.push_back((uint8_t)p_total);
		payload.push_back((uint8_t)p_index);
	}
	payload.append_array(text_bytes(p_data));
	return make_battleye(BATTLEYE_COMMAND, payload);
}

bool RCONPacket::verify_battleye_crc32(const PackedByteArray &p_packet) {
	if (p_packet.size() < 8 || p_packet[0] != 'B' || p_packet[1] != 'E' || p_packet[6] != 0xFF) {
		return false;
	}
	const uint32_t stored = (uint32_t)get_i32(p_packet.ptr() + 2);
	return stored == crc32(p_packet.ptr() + 6, p_packet.size() - 6);
}

Dictionary RCONPacket::parse_battleye_packet(const PackedByteArray &p_data) {
	Dictionary result;
	result["valid"] = false;
	if (!verify_battleye_crc32(p_data)) {
		return result;
	}
	const uint8_t *bytes = p_data.ptr();
	const int length = p_data.size();
	const int type = bytes[7];
	const uint8_t *payload = bytes + 8;
	const int payload_size = length - 8;

	result["type"] = type;
	result["data"] = String();
	result["message"] = String();
	result["success"] = false;
	result["seq"] = 0;
	result["multi_packet"] = false;
	result["total_packets"] = 1;
	result["packet_index"] = 0;

	switch (type) {
		case BATTLEYE_LOGIN: {
			// A login request carries the password, the answer one byte: 1 accepted, 0 refused.
			result["success"] = payload_size == 1 && payload[0] == 1;
		} break;
		case BATTLEYE_COMMAND:
		case BATTLEYE_MESSAGE: {
			if (payload_size < 1) {
				return result; // no sequence byte: not valid
			}
			result["seq"] = (int)payload[0];
			const uint8_t *text = payload + 1;
			int text_size = payload_size - 1;
			if (type == BATTLEYE_COMMAND && text_size >= 3 && text[0] == 0) {
				result["multi_packet"] = true;
				result["total_packets"] = (int)text[1];
				result["packet_index"] = (int)text[2];
				text += 3;
				text_size -= 3;
			}
			const String string = bytes_text(text, text_size);
			if (type == BATTLEYE_COMMAND) {
				result["data"] = string;
			} else {
				result["message"] = string;
			}
		} break;
		default:
			return result;
	}
	result["valid"] = true;
	return result;
}

void RCONPacket::_bind_methods() {
	ClassDB::bind_static_method("RCONPacket", D_METHOD("create_source_auth", "id", "password"), &RCONPacket::create_source_auth);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("create_source_command", "id", "command"), &RCONPacket::create_source_command);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("parse_source_packet", "data"), &RCONPacket::parse_source_packet);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("create_battleye_login", "password"), &RCONPacket::create_battleye_login);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("create_battleye_command", "seq", "command"), &RCONPacket::create_battleye_command);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("create_battleye_message_ack", "seq"), &RCONPacket::create_battleye_message_ack);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("parse_battleye_packet", "data"), &RCONPacket::parse_battleye_packet);
	ClassDB::bind_static_method("RCONPacket", D_METHOD("verify_battleye_crc32", "packet"), &RCONPacket::verify_battleye_crc32);

	BIND_ENUM_CONSTANT(SOURCE_SERVERDATA_AUTH);
	BIND_ENUM_CONSTANT(SOURCE_SERVERDATA_AUTH_RESPONSE);
	BIND_ENUM_CONSTANT(SOURCE_SERVERDATA_EXECCOMMAND);
	BIND_ENUM_CONSTANT(SOURCE_SERVERDATA_RESPONSE_VALUE);
	BIND_ENUM_CONSTANT(BATTLEYE_LOGIN);
	BIND_ENUM_CONSTANT(BATTLEYE_COMMAND);
	BIND_ENUM_CONSTANT(BATTLEYE_MESSAGE);
}
