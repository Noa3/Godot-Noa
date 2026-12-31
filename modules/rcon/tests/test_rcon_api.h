/**************************************************************************/
/*  test_rcon_api.h                                                       */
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

#include "core/os/os.h"
#include "core/string/ustring.h"
#include "tests/test_macros.h"

#include "modules/rcon/rcon_client.h"
#include "modules/rcon/rcon_packet.h"
#include "modules/rcon/rcon_server.h"

namespace TestRCONApi {

static String utf8_of(const PackedByteArray &p_packet, int p_from, int p_length) {
	return String::utf8((const char *)p_packet.ptr() + p_from, p_length);
}

TEST_CASE("[RCONClient] A new client is idle") {
	Ref<RCONClient> client;
	client.instantiate();
	CHECK(client->get_state() == RCONClient::STATE_DISCONNECTED);
	CHECK_FALSE(client->is_authenticated());
	CHECK(client->get_protocol() == RCONClient::PROTOCOL_SOURCE);
	// polling and disconnecting an idle client are harmless
	client->poll();
	client->disconnect_from_server();
	CHECK(client->get_state() == RCONClient::STATE_DISCONNECTED);
}

TEST_CASE("[RCONClient] Connecting with bad arguments fails and changes nothing") {
	Ref<RCONClient> client;
	client.instantiate();
	ERR_PRINT_OFF;
	CHECK(client->connect_to_server("", 27015, "pw", RCONClient::PROTOCOL_SOURCE) == ERR_INVALID_PARAMETER);
	CHECK(client->connect_to_server("127.0.0.1", 0, "pw", RCONClient::PROTOCOL_SOURCE) == ERR_INVALID_PARAMETER);
	CHECK(client->connect_to_server("127.0.0.1", 65536, "pw", RCONClient::PROTOCOL_SOURCE) == ERR_INVALID_PARAMETER);
	CHECK(client->connect_to_server("127.0.0.1", 27015, "pw", (RCONClient::Protocol)7) == ERR_INVALID_PARAMETER);
	ERR_PRINT_ON;
	CHECK(client->get_state() == RCONClient::STATE_DISCONNECTED);
}

TEST_CASE("[RCONClient] The enum values are the documented ones") {
	CHECK((int)RCONClient::PROTOCOL_SOURCE == 0);
	CHECK((int)RCONClient::PROTOCOL_BATTLEYE == 1);
	CHECK((int)RCONClient::STATE_DISCONNECTED == 0);
	CHECK((int)RCONClient::STATE_CONNECTING == 1);
	CHECK((int)RCONClient::STATE_AUTHENTICATING == 2);
	CHECK((int)RCONClient::STATE_CONNECTED == 3);
	CHECK((int)RCONClient::STATE_ERROR == 4);
	CHECK((int)RCONServer::PROTOCOL_SOURCE == 0);
	CHECK((int)RCONServer::PROTOCOL_BATTLEYE == 1);
	CHECK((int)RCONServer::STATE_STOPPED == 0);
	CHECK((int)RCONServer::STATE_STARTING == 1);
	CHECK((int)RCONServer::STATE_LISTENING == 2);
	CHECK((int)RCONServer::STATE_ERROR == 3);
	CHECK((int)RCONPacket::SOURCE_SERVERDATA_AUTH == 3);
	CHECK((int)RCONPacket::SOURCE_SERVERDATA_AUTH_RESPONSE == 2);
	CHECK((int)RCONPacket::SOURCE_SERVERDATA_EXECCOMMAND == 2);
	CHECK((int)RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE == 0);
	CHECK((int)RCONPacket::BATTLEYE_LOGIN == 0);
	CHECK((int)RCONPacket::BATTLEYE_COMMAND == 1);
	CHECK((int)RCONPacket::BATTLEYE_MESSAGE == 2);
}

TEST_CASE("[RCONServer] A new server is stopped") {
	Ref<RCONServer> server;
	server.instantiate();
	CHECK(server->get_state() == RCONServer::STATE_STOPPED);
	CHECK_FALSE(server->is_running());
	CHECK(server->get_connected_clients().is_empty());
	server->poll();
	server->stop_server();
	CHECK(server->get_state() == RCONServer::STATE_STOPPED);
}

TEST_CASE("[RCONServer] Command names are one word and can be removed") {
	Ref<RCONServer> server;
	server.instantiate();
	ERR_PRINT_OFF;
	server->register_command("", Callable());
	server->register_command("two words", Callable());
	ERR_PRINT_ON;
	CHECK_FALSE(server->has_signal("command_two words"));

	server->register_command("kick", Callable());
	CHECK(server->has_signal("command_kick"));
	// registering again and removing never fail, also for names that were never registered
	server->register_command("kick", Callable());
	server->unregister_command("kick");
	server->unregister_command("kick");
	server->unregister_command("never_registered");
}

TEST_CASE("[RCONServer] Listens locally unless an address is passed") {
	const MethodBind *method = ClassDB::get_method("RCONServer", "start_server");
	REQUIRE(method);
	CHECK(method->get_argument_count() == 4);
	CHECK(method->get_default_argument(3) == Variant("127.0.0.1"));

	Ref<RCONServer> server;
	server.instantiate();
	CHECK(server->start_server(47615, "password", RCONServer::PROTOCOL_SOURCE) == OK);
	CHECK(server->get_state() == RCONServer::STATE_LISTENING);
	server->stop_server();

	ERR_PRINT_OFF;
	CHECK(server->start_server(47616, "password", RCONServer::PROTOCOL_SOURCE, "*") == OK);
	ERR_PRINT_ON;
	server->stop_server();

	ERR_PRINT_OFF;
	CHECK(server->start_server(0, "password", RCONServer::PROTOCOL_SOURCE, "not an address") == ERR_INVALID_PARAMETER);
	ERR_PRINT_ON;
	CHECK(server->get_state() == RCONServer::STATE_STOPPED);
}

TEST_CASE("[RCONPacket] Source commands carry any text, including empty and non-ASCII") {
	const String texts[] = {
		"",
		" ",
		"status",
		"say \"quoted\" and 'single' and \\backslash",
		"line one\nline two\r\ntab\there",
		"semi;colon && pipe | redirect > file",
		"umlaut \u00E4\u00F6\u00FC euro \u20AC emoji \U0001F600",
		"\u65E5\u672C\u8A9E\u306E\u30B3\u30DE\u30F3\u30C9",
	};
	int id = 10;
	for (const String &text : texts) {
		const PackedByteArray packet = RCONPacket::create_source_command(id, text);
		const Dictionary parsed = RCONPacket::parse_source_packet(packet);
		INFO(text);
		REQUIRE((bool)parsed["valid"]);
		CHECK((int)parsed["id"] == id);
		CHECK((int)parsed["type"] == RCONPacket::SOURCE_SERVERDATA_EXECCOMMAND);
		CHECK((String)parsed["body"] == text);
		// the size field counts everything after itself
		const int declared = packet[0] | (packet[1] << 8) | (packet[2] << 16) | (packet[3] << 24);
		CHECK(declared == packet.size() - 4);
		id++;
	}
}

TEST_CASE("[RCONPacket] Source passwords may be empty or non-ASCII") {
	const String passwords[] = { "", "p", "p\u00E4ssw\u00F6rd", "\u30D1\u30B9\u30EF\u30FC\u30C9", String("x").repeat(500) };
	for (const String &password : passwords) {
		const PackedByteArray packet = RCONPacket::create_source_auth(1, password);
		const Dictionary parsed = RCONPacket::parse_source_packet(packet);
		REQUIRE((bool)parsed["valid"]);
		CHECK((int)parsed["type"] == RCONPacket::SOURCE_SERVERDATA_AUTH);
		CHECK((String)parsed["body"] == password);
	}
}

TEST_CASE("[RCONPacket] Source packets up to the body limit survive, longer ones are refused") {
	const String big = String("a").repeat(RCONPacket::SOURCE_MAX_BODY);
	const PackedByteArray packet = RCONPacket::create_source_command(3, big);
	const Dictionary parsed = RCONPacket::parse_source_packet(packet);
	REQUIRE((bool)parsed["valid"]);
	CHECK(((String)parsed["body"]).length() == RCONPacket::SOURCE_MAX_BODY);

	const PackedByteArray too_big = RCONPacket::create_source_command(3, big + "b");
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(too_big)["valid"]);
}

TEST_CASE("[RCONPacket] Source ids keep their sign and all 32 bits") {
	const int ids[] = { 0, 1, 2, 255, 256, 65535, 65536, 0x7FFFFFFF, -1, -2, (int)0x80000000 };
	for (int id : ids) {
		const Dictionary parsed = RCONPacket::parse_source_packet(RCONPacket::create_source_packet(id, 0, "x"));
		REQUIRE((bool)parsed["valid"]);
		CHECK((int)parsed["id"] == id);
	}
}

TEST_CASE("[RCONPacket] Source packet types other than the four known ones pass through") {
	for (int type = 0; type < 12; type++) {
		const Dictionary parsed = RCONPacket::parse_source_packet(RCONPacket::create_source_packet(5, type, "body"));
		REQUIRE((bool)parsed["valid"]);
		CHECK((int)parsed["type"] == type);
		CHECK((String)parsed["body"] == "body");
	}
}

TEST_CASE("[RCONPacket] BattlEye sequence numbers use one byte") {
	for (int seq = 0; seq < 300; seq++) {
		const PackedByteArray packet = RCONPacket::create_battleye_command(seq, "x");
		CHECK(RCONPacket::verify_battleye_crc32(packet));
		CHECK(packet[8] == (seq & 0xFF));
		const Dictionary parsed = RCONPacket::parse_battleye_packet(packet);
		REQUIRE((bool)parsed["valid"]);
		CHECK((int)parsed["seq"] == (seq & 0xFF));
	}
}

TEST_CASE("[RCONPacket] BattlEye text and passwords may be empty or non-ASCII") {
	const String texts[] = { "", "players", "say -1 gr\u00FC\u00DFe \u20AC", "\u65E5\u672C\u8A9E" };
	for (const String &text : texts) {
		const PackedByteArray login = RCONPacket::create_battleye_login(text);
		CHECK(RCONPacket::verify_battleye_crc32(login));
		CHECK(utf8_of(login, 8, login.size() - 8) == text);

		const Dictionary parsed = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_command(4, text));
		REQUIRE((bool)parsed["valid"]);
		CHECK((String)parsed["data"] == text);
	}
}

TEST_CASE("[RCONPacket] BattlEye checksums reject a flipped bit anywhere after the header") {
	const PackedByteArray packet = RCONPacket::create_battleye_response(7, "some answer text", 0, 1);
	REQUIRE(RCONPacket::verify_battleye_crc32(packet));
	for (int i = 6; i < packet.size(); i++) {
		for (int bit = 0; bit < 8; bit++) {
			PackedByteArray damaged = packet;
			damaged.write[i] ^= (1 << bit);
			CHECK_FALSE(RCONPacket::verify_battleye_crc32(damaged));
		}
	}
	CHECK_FALSE(RCONPacket::verify_battleye_crc32(PackedByteArray()));
}

TEST_CASE("[RCONPacket] BattlEye login replies say whether the password was right") {
	const Dictionary yes = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_login_response(true));
	const Dictionary no = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_login_response(false));
	REQUIRE((bool)yes["valid"]);
	REQUIRE((bool)no["valid"]);
	CHECK((bool)yes["success"]);
	CHECK_FALSE((bool)no["success"]);
}

TEST_CASE("[RCONPacket] Packets of a client and a server read back the same") {
	// Source, every combination of a few ids and bodies
	const int ids[] = { 1, 99, 4096 };
	const String bodies[] = { "", "a", "status", String("long ").repeat(200) };
	for (int id : ids) {
		for (const String &body : bodies) {
			const Dictionary c = RCONPacket::parse_source_packet(RCONPacket::create_source_command(id, body));
			REQUIRE((bool)c["valid"]);
			CHECK((int)c["id"] == id);
			CHECK((String)c["body"] == body);
			const Dictionary r = RCONPacket::parse_source_packet(RCONPacket::create_source_packet(id, RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE, body));
			REQUIRE((bool)r["valid"]);
			CHECK((int)r["type"] == RCONPacket::SOURCE_SERVERDATA_RESPONSE_VALUE);
			CHECK((String)r["body"] == body);
		}
	}
	// BattlEye, command and reply
	for (int seq : { 0, 1, 127, 255 }) {
		for (const String &body : bodies) {
			const Dictionary c = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_command(seq, body));
			REQUIRE((bool)c["valid"]);
			CHECK((int)c["seq"] == seq);
			CHECK((String)c["data"] == body);
			const Dictionary r = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_response(seq, body));
			REQUIRE((bool)r["valid"]);
			CHECK((int)r["seq"] == seq);
			CHECK((String)r["data"] == body);
		}
	}
}

TEST_CASE("[RCONPacket] Random bytes never crash the parsers") {
	uint32_t state = 12345;
	for (int round = 0; round < 3000; round++) {
		PackedByteArray data;
		state = state * 1664525u + 1013904223u;
		const int size = (state >> 16) % 40;
		for (int i = 0; i < size; i++) {
			state = state * 1664525u + 1013904223u;
			data.push_back((state >> 24) & 0xFF);
		}
		if (round % 3 == 0 && size > 2) {
			data.write[0] = 'B';
			data.write[1] = 'E';
		}
		RCONPacket::parse_source_packet(data);
		RCONPacket::parse_battleye_packet(data);
		RCONPacket::verify_battleye_crc32(data);
	}
}

} // namespace TestRCONApi
