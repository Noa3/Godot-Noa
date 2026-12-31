/**************************************************************************/
/*  socketio_packet.cpp                                                   */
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

#include "socketio_packet.h"

#include "core/io/json.h"

namespace {

bool is_ascii_digit_char(char32_t p_c) {
	return p_c >= '0' && p_c <= '9';
}

Variant detach_bytes(const Variant &p_value, Vector<PackedByteArray> &r_out, int p_depth) {
	if (p_depth > 64) {
		return Variant();
	}
	switch (p_value.get_type()) {
		case Variant::PACKED_BYTE_ARRAY: {
			Dictionary placeholder;
			placeholder["_placeholder"] = true;
			placeholder["num"] = r_out.size();
			r_out.push_back(p_value);
			return placeholder;
		}
		case Variant::ARRAY: {
			const Array source = p_value;
			Array out;
			for (int i = 0; i < source.size(); i++) {
				out.push_back(detach_bytes(source[i], r_out, p_depth + 1));
			}
			return out;
		}
		case Variant::DICTIONARY: {
			const Dictionary source = p_value;
			Dictionary out;
			for (const Variant &key : source.keys()) {
				out[key] = detach_bytes(source[key], r_out, p_depth + 1);
			}
			return out;
		}
		default:
			return p_value;
	}
}

bool holds_bytes(const Variant &p_value, int p_depth) {
	if (p_depth > 64) {
		return false;
	}
	switch (p_value.get_type()) {
		case Variant::PACKED_BYTE_ARRAY:
			return true;
		case Variant::ARRAY: {
			const Array source = p_value;
			for (int i = 0; i < source.size(); i++) {
				if (holds_bytes(source[i], p_depth + 1)) {
					return true;
				}
			}
			return false;
		}
		case Variant::DICTIONARY: {
			const Dictionary source = p_value;
			for (const Variant &key : source.keys()) {
				if (holds_bytes(source[key], p_depth + 1)) {
					return true;
				}
			}
			return false;
		}
		default:
			return false;
	}
}

Variant attach_bytes(const Variant &p_value, const Vector<PackedByteArray> &p_attachments, int p_depth, bool &r_ok) {
	if (p_depth > 64) {
		r_ok = false;
		return Variant();
	}
	if (p_value.get_type() == Variant::DICTIONARY) {
		const Dictionary source = p_value;
		if (source.has("_placeholder") && source.has("num") && (bool)source["_placeholder"] == true && source.size() == 2) {
			const Variant number = source["num"];
			if (number.get_type() != Variant::INT && number.get_type() != Variant::FLOAT) {
				r_ok = false;
				return Variant();
			}
			const int index = number;
			if (index < 0 || index >= p_attachments.size()) {
				r_ok = false;
				return Variant();
			}
			return p_attachments[index];
		}
		Dictionary out;
		for (const Variant &key : source.keys()) {
			out[key] = attach_bytes(source[key], p_attachments, p_depth + 1, r_ok);
		}
		return out;
	}
	if (p_value.get_type() == Variant::ARRAY) {
		const Array source = p_value;
		Array out;
		for (int i = 0; i < source.size(); i++) {
			out.push_back(attach_bytes(source[i], p_attachments, p_depth + 1, r_ok));
		}
		return out;
	}
	return p_value;
}

} // namespace

String SocketIOPacket::encode() {
	if (type == PACKET_EVENT || type == PACKET_ACK || type == PACKET_BINARY_EVENT || type == PACKET_BINARY_ACK) {
		attachments.clear();
		const bool binary = holds_bytes(data, 0);
		if (binary) {
			data = detach_bytes(data, attachments, 0);
			type = (type == PACKET_ACK || type == PACKET_BINARY_ACK) ? PACKET_BINARY_ACK : PACKET_BINARY_EVENT;
		} else {
			type = (type == PACKET_BINARY_ACK) ? PACKET_ACK : (type == PACKET_BINARY_EVENT ? PACKET_EVENT : type);
		}
		num_attachments = attachments.size();
	}
	String out = String::num_int64((int)type);
	if (is_binary_type()) {
		out += String::num_int64(num_attachments) + "-";
	}
	if (namespace_path != "/") {
		out += namespace_path + ",";
	}
	if (ack_id >= 0) {
		out += String::num_int64(ack_id);
	}
	if (type == PACKET_CONNECT || type == PACKET_CONNECT_ERROR) {
		// one object, left out when there is nothing to say
		if (data.size() > 0 && data[0].get_type() == Variant::DICTIONARY && !((Dictionary)data[0]).is_empty()) {
			out += JSON::stringify(data[0]);
		}
	} else if (type != PACKET_DISCONNECT) {
		out += JSON::stringify(data);
	}
	return out;
}

SocketIOPacket SocketIOPacket::decode(const String &p_text, bool &r_valid) {
	r_valid = false;
	SocketIOPacket packet;
	if (p_text.is_empty() || p_text.length() > MAX_TEXT_BYTES) {
		return packet;
	}
	int at = 0;
	const int length = p_text.length();
	if (!is_ascii_digit_char(p_text[0])) {
		return packet;
	}
	const int type = p_text[0] - '0';
	if (type > PACKET_BINARY_ACK) {
		return packet;
	}
	packet.type = (PacketType)type;
	at = 1;

	if (packet.is_binary_type()) {
		int count = 0;
		int digits = 0;
		while (at < length && is_ascii_digit_char(p_text[at])) {
			count = count * 10 + (p_text[at] - '0');
			at++;
			digits++;
			if (digits > 4) {
				return packet;
			}
		}
		if (digits == 0 || at >= length || p_text[at] != '-' || count > MAX_ATTACHMENTS) {
			return packet;
		}
		at++;
		packet.num_attachments = count;
	}

	if (at < length && p_text[at] == '/') {
		const int comma = p_text.find_char(',', at);
		if (comma < 0) {
			// a namespace and nothing after it (a connect or disconnect packet)
			packet.namespace_path = p_text.substr(at);
			at = length;
		} else {
			packet.namespace_path = p_text.substr(at, comma - at);
			at = comma + 1;
		}
	}

	int ack = -1;
	int digits = 0;
	while (at < length && is_ascii_digit_char(p_text[at])) {
		ack = (digits == 0 ? 0 : ack) * 10 + (p_text[at] - '0');
		at++;
		digits++;
		if (digits > 9) {
			return packet;
		}
	}
	packet.ack_id = digits > 0 ? ack : -1;

	if (at < length) {
		Variant json;
		{
			JSON parser;
			if (parser.parse(p_text.substr(at)) != OK) {
				return packet;
			}
			json = parser.get_data();
		}
		if (packet.type == PACKET_CONNECT || packet.type == PACKET_CONNECT_ERROR) {
			if (json.get_type() != Variant::DICTIONARY) {
				return packet;
			}
			packet.data.push_back(json);
		} else {
			if (json.get_type() != Variant::ARRAY) {
				return packet;
			}
			packet.data = json;
		}
	}
	if ((packet.type == PACKET_EVENT || packet.type == PACKET_BINARY_EVENT) && (packet.data.is_empty() || packet.data[0].get_type() != Variant::STRING)) {
		return packet; // an event starts with its name
	}
	if ((packet.type == PACKET_ACK || packet.type == PACKET_BINARY_ACK) && packet.ack_id < 0) {
		return packet;
	}
	r_valid = true;
	return packet;
}

bool SocketIOPacket::resolve_attachments() {
	bool ok = true;
	data = attach_bytes(data, attachments, 0, ok);
	return ok;
}
