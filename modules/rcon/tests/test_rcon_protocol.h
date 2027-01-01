/**************************************************************************/
/*  test_rcon_protocol.h                                                  */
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

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/ustring.h"
#include "tests/test_macros.h"

#include "modules/rcon/rcon_client.h"
#include "modules/rcon/rcon_packet.h"
#include "modules/rcon/rcon_server.h"

namespace TestRCONProtocol {

static PackedByteArray bytes_of(std::initializer_list<int> p_values) {
	PackedByteArray out;
	for (int v : p_values) {
		out.push_back((uint8_t)v);
	}
	return out;
}

TEST_CASE("[RCONPacket] CRC32 matches the standard check value") {
	const char *text = "123456789";
	CHECK(RCONPacket::crc32((const uint8_t *)text, 9) == 0xCBF43926u);
	CHECK(RCONPacket::crc32(nullptr, 0) == 0u);
}

TEST_CASE("[RCONPacket] Source packets have the documented layout") {
	// size 14 = id (4) + type (4) + "ab" + two zero bytes... written out byte by byte
	const PackedByteArray packet = RCONPacket::create_source_command(7, "ab");
	const PackedByteArray expected = bytes_of({ 12, 0, 0, 0, 7, 0, 0, 0, 2, 0, 0, 0, 'a', 'b', 0, 0 });
	CHECK(packet == expected);

	const PackedByteArray auth = RCONPacket::create_source_auth(-1, "");
	CHECK(auth == bytes_of({ 10, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 3, 0, 0, 0, 0, 0 }));
}

TEST_CASE("[RCONPacket] Source parsing refuses what is not a whole packet") {
	const PackedByteArray good = RCONPacket::create_source_command(1, "status");
	CHECK((bool)RCONPacket::parse_source_packet(good)["valid"]);

	PackedByteArray cut = good;
	cut.resize(good.size() - 1);
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(cut)["valid"]);

	PackedByteArray longer = good;
	longer.push_back(0);
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(longer)["valid"]);

	PackedByteArray no_terminator = good;
	no_terminator.write[no_terminator.size() - 1] = 'x';
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(no_terminator)["valid"]);

	PackedByteArray huge = good;
	huge.write[3] = 0x7F; // a size of about 2 GB
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(huge)["valid"]);

	PackedByteArray negative = good;
	negative.write[3] = 0xFF; // a negative size
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(negative)["valid"]);

	CHECK_FALSE((bool)RCONPacket::parse_source_packet(PackedByteArray())["valid"]);
	CHECK_FALSE((bool)RCONPacket::parse_source_packet(bytes_of({ 10, 0, 0, 0 }))["valid"]);
}

TEST_CASE("[RCONPacket] BattlEye packets have the documented layout") {
	const PackedByteArray login = RCONPacket::create_battleye_login("pw");
	REQUIRE(login.size() == 10);
	CHECK(login[0] == 'B');
	CHECK(login[1] == 'E');
	CHECK(login[6] == 0xFF);
	CHECK(login[7] == 0x00);
	CHECK(login[8] == 'p');
	CHECK(login[9] == 'w');
	// the checksum covers the bytes from the 0xFF on
	const uint32_t crc = RCONPacket::crc32(login.ptr() + 6, login.size() - 6);
	CHECK(login[2] == (crc & 0xFF));
	CHECK(login[3] == ((crc >> 8) & 0xFF));
	CHECK(login[4] == ((crc >> 16) & 0xFF));
	CHECK(login[5] == ((crc >> 24) & 0xFF));

	const PackedByteArray command = RCONPacket::create_battleye_command(9, "players");
	CHECK(command[7] == 0x01);
	CHECK(command[8] == 9);
	CHECK(command.size() == 9 + 7);
	const PackedByteArray ack = RCONPacket::create_battleye_message_ack(200);
	CHECK(ack.size() == 9);
	CHECK(ack[7] == 0x02);
	CHECK(ack[8] == 200);
}

TEST_CASE("[RCONPacket] BattlEye replies parse, also in several parts") {
	const Dictionary accepted = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_login_response(true));
	CHECK((bool)accepted["valid"]);
	CHECK((int)accepted["type"] == RCONPacket::BATTLEYE_LOGIN);
	CHECK((bool)accepted["success"]);
	const Dictionary refused = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_login_response(false));
	CHECK((bool)refused["valid"]);
	CHECK_FALSE((bool)refused["success"]);

	const Dictionary single = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_response(3, "one part"));
	CHECK((String)single["data"] == "one part");
	CHECK((int)single["seq"] == 3);
	CHECK_FALSE((bool)single["multi_packet"]);

	const Dictionary part = RCONPacket::parse_battleye_packet(RCONPacket::create_battleye_response(3, "second", 1, 4));
	CHECK((bool)part["valid"]);
	CHECK((bool)part["multi_packet"]);
	CHECK((int)part["total_packets"] == 4);
	CHECK((int)part["packet_index"] == 1);
	CHECK((String)part["data"] == "second");
}

TEST_CASE("[RCONPacket] BattlEye parsing refuses damaged datagrams") {
	const PackedByteArray good = RCONPacket::create_battleye_command(1, "say hi");
	for (int i = 0; i < good.size(); i++) {
		PackedByteArray damaged = good;
		damaged.write[i] ^= 0x01;
		CHECK_FALSE((bool)RCONPacket::parse_battleye_packet(damaged)["valid"]);
	}
	PackedByteArray cut = good;
	cut.resize(7);
	CHECK_FALSE((bool)RCONPacket::parse_battleye_packet(cut)["valid"]);
	CHECK_FALSE((bool)RCONPacket::parse_battleye_packet(PackedByteArray())["valid"]);

	// a packet with a correct checksum but an unknown type
	PackedByteArray odd = bytes_of({ 'B', 'E', 0, 0, 0, 0, 0xFF, 0x09, 1 });
	const uint32_t crc = RCONPacket::crc32(odd.ptr() + 6, 3);
	odd.write[2] = crc & 0xFF;
	odd.write[3] = (crc >> 8) & 0xFF;
	odd.write[4] = (crc >> 16) & 0xFF;
	odd.write[5] = (crc >> 24) & 0xFF;
	CHECK(RCONPacket::verify_battleye_crc32(odd));
	CHECK_FALSE((bool)RCONPacket::parse_battleye_packet(odd)["valid"]);
}

// ---- a server and a client talking over the loopback interface ----

struct Session : public Object {
	Ref<RCONServer> server;
	Ref<RCONClient> client;
	Vector<String> responses;
	int commands_seen = 0;
	Vector<int> failed_clients;
	bool client_authenticated = false;
	bool auth_failed = false;
	bool client_closed = false;
	String dynamic_args;

	void on_response(const String &p_response) { responses.push_back(p_response); }
	void on_failed(int p_client, const String &p_address) { failed_clients.push_back(p_client); }
	void on_command_say(int p_client, const String &p_args, int p_request) { dynamic_args = p_args; }
	void on_handler(int p_client, const String &p_args, int p_request) {
		commands_seen++;
		if (p_args == "long") {
			server->send_response(p_client, p_request, String("x").repeat(9500)); // several Source fragments
		} else if (p_args == "lots") {
			String text;
			for (int i = 0; i < 400; i++) {
				text += vformat("line %d of a long answer\n", i); // several BattlEye parts
			}
			server->send_response(p_client, p_request, text);
		} else if (p_args == "umlaut") {
			server->send_response(p_client, p_request, String("Gr\u00FC\u00DFe \u20AC ").repeat(700)); // multi-byte characters across cuts
		} else {
			server->send_response(p_client, p_request, "got " + p_args);
		}
	}
	void on_client_refused() { auth_failed = true; }
	template <typename Done>
	bool pump_until(Done p_done, int p_ms = 10000) {
		const uint64_t start = OS::get_singleton()->get_ticks_msec();
		while (!p_done() && OS::get_singleton()->get_ticks_msec() - start < (uint64_t)p_ms) {
			server->poll();
			client->poll();
			OS::get_singleton()->delay_usec(1000);
		}
		return p_done();
	}
};

static bool open_session(Session &r_session, RCONServer::Protocol p_server, RCONClient::Protocol p_client, int p_port, const String &p_client_password = "secret") {
	r_session.server.instantiate();
	r_session.client.instantiate();
	r_session.server->register_command("say", callable_mp(&r_session, &Session::on_handler));
	r_session.server->connect("command_say", callable_mp(&r_session, &Session::on_command_say));
	r_session.server->connect("authentication_failed", callable_mp(&r_session, &Session::on_failed));
	if (r_session.server->start_server(p_port, "secret", p_server) != OK) {
		return false;
	}
	return r_session.client->connect_to_server("127.0.0.1", p_port, p_client_password, p_client) == OK;
}

static void close_session(Session &r_session) {
	r_session.client->disconnect_from_server();
	r_session.server->stop_server();
}

TEST_CASE("[RCONServer] Both protocols: commands, long responses, signals") {
	struct Case {
		RCONServer::Protocol server;
		RCONClient::Protocol client;
		int port;
		const char *name;
	};
	const Case cases[] = {
		{ RCONServer::PROTOCOL_SOURCE, RCONClient::PROTOCOL_SOURCE, 47631, "Source" },
		{ RCONServer::PROTOCOL_BATTLEYE, RCONClient::PROTOCOL_BATTLEYE, 47632, "BattlEye" },
	};
	for (const Case &c : cases) {
		SUBCASE(c.name) {
			Session s;
			REQUIRE(open_session(s, c.server, c.client, c.port));
			REQUIRE(s.pump_until([&]() { return s.client->is_authenticated(); }));
			CHECK(s.server->get_connected_clients().size() == 1);

			// a command with a callback, in the order they were sent
			s.client->send_command("say one", callable_mp(&s, &Session::on_response));
			s.client->send_command("say two", callable_mp(&s, &Session::on_response));
			REQUIRE(s.pump_until([&]() { return s.responses.size() == 2; }));
			CHECK(s.responses[0] == "got one");
			CHECK(s.responses[1] == "got two");
			CHECK(s.dynamic_args == "two"); // the dynamic signal command_say

			// a response that does not fit in one packet
			s.responses.clear();
			s.client->send_command(c.client == RCONClient::PROTOCOL_SOURCE ? "say long" : "say lots", callable_mp(&s, &Session::on_response));
			REQUIRE(s.pump_until([&]() { return s.responses.size() == 1; }));
			if (c.client == RCONClient::PROTOCOL_SOURCE) {
				CHECK(s.responses[0] == String("x").repeat(9500));
			} else {
				CHECK(s.responses[0].begins_with("line 0 of a long answer\n"));
				CHECK(s.responses[0].ends_with("line 399 of a long answer\n"));
				CHECK(s.responses[0].length() > 10000);
			}

			// characters that take several bytes survive being cut into parts
			s.responses.clear();
			s.client->send_command("say umlaut", callable_mp(&s, &Session::on_response));
			REQUIRE(s.pump_until([&]() { return s.responses.size() == 1; }));
			CHECK(s.responses[0] == String("Gr\u00FC\u00DFe \u20AC ").repeat(700));

			// a command nobody registered gets no handler call, only the catch-all signal
			const int before = s.commands_seen;
			s.client->send_command("unknown thing");
			for (int i = 0; i < 100; i++) {
				s.server->poll();
				s.client->poll();
				OS::get_singleton()->delay_usec(1000);
			}
			CHECK(s.commands_seen == before);

			close_session(s);
			CHECK_FALSE(s.client->is_authenticated());
			CHECK(s.client->get_state() == RCONClient::STATE_DISCONNECTED);
			CHECK(s.server->get_state() == RCONServer::STATE_STOPPED);
		}
	}
}

TEST_CASE("[RCONClient] send_command_sync waits for the answer and gives up after the timeout") {
	Session s;
	REQUIRE(open_session(s, RCONServer::PROTOCOL_SOURCE, RCONClient::PROTOCOL_SOURCE, 47633));
	REQUIRE(s.pump_until([&]() { return s.client->is_authenticated(); }));

	// The server only answers when it is polled, so the server side runs on this thread between two client polls.
	// send_command_sync polls the client only; poll the server from a callback-free helper loop first.
	s.client->send_command("say warm up", callable_mp(&s, &Session::on_response));
	REQUIRE(s.pump_until([&]() { return s.responses.size() == 1; }));

	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	const String silent = s.client->send_command_sync("unknown thing", 0.3f); // nobody answers it
	CHECK(silent == String());
	CHECK(OS::get_singleton()->get_ticks_msec() - start >= 250);
	close_session(s);

	// not connected: returns at once
	Ref<RCONClient> alone;
	alone.instantiate();
	ERR_PRINT_OFF;
	CHECK(alone->send_command_sync("status", 5.0f) == String());
	ERR_PRINT_ON;
}

TEST_CASE("[RCONServer] A wrong password is refused") {
	struct Case {
		RCONServer::Protocol server;
		RCONClient::Protocol client;
		int port;
	};
	const Case cases[] = {
		{ RCONServer::PROTOCOL_SOURCE, RCONClient::PROTOCOL_SOURCE, 47634 },
		{ RCONServer::PROTOCOL_BATTLEYE, RCONClient::PROTOCOL_BATTLEYE, 47635 },
	};
	for (const Case &c : cases) {
		Session s;
		REQUIRE(open_session(s, c.server, c.client, c.port, "wrong"));
		s.client->connect("authentication_failed", callable_mp(&s, &Session::on_client_refused));
		CHECK(s.pump_until([&]() { return s.auth_failed && !s.failed_clients.is_empty(); }));
		CHECK_FALSE(s.client->is_authenticated());
		CHECK(s.server->get_connected_clients().is_empty());
		close_session(s);
	}
}

TEST_CASE("[RCONServer] Bad starts and double starts") {
	Ref<RCONServer> first;
	first.instantiate();
	REQUIRE(first->start_server(47636, "pw", RCONServer::PROTOCOL_SOURCE) == OK);
	CHECK(first->is_running());

	ERR_PRINT_OFF;
	CHECK(first->start_server(47637, "pw", RCONServer::PROTOCOL_SOURCE) == ERR_ALREADY_IN_USE);
	CHECK(first->start_server(70000, "pw", RCONServer::PROTOCOL_SOURCE) != OK);
	Ref<RCONServer> second;
	second.instantiate();
	CHECK(second->start_server(47636, "pw", RCONServer::PROTOCOL_SOURCE) != OK); // the port is taken
	CHECK(second->get_state() == RCONServer::STATE_STOPPED);
	ERR_PRINT_ON;
	first->stop_server();
	CHECK_FALSE(first->is_running());
	CHECK(first->start_server(47636, "pw", RCONServer::PROTOCOL_SOURCE) == OK); // can start again
	first->stop_server();
}

TEST_CASE("[RCONServer] Garbage on the port does not hurt") {
	// BattlEye: datagrams that are not packets get no answer and no client
	Ref<RCONServer> server;
	server.instantiate();
	REQUIRE(server->start_server(47638, "pw", RCONServer::PROTOCOL_BATTLEYE) == OK);
	Ref<PacketPeerUDP> udp;
	udp.instantiate();
	REQUIRE(udp->connect_to_host(IPAddress("127.0.0.1"), 47638) == OK);
	const PackedByteArray junk = bytes_of({ 1, 2, 3, 4, 5 });
	udp->put_packet(junk.ptr(), junk.size());
	const PackedByteArray command_without_login = RCONPacket::create_battleye_command(1, "status");
	udp->put_packet(command_without_login.ptr(), command_without_login.size());
	for (int i = 0; i < 100; i++) {
		server->poll();
		OS::get_singleton()->delay_usec(1000);
	}
	CHECK(server->get_connected_clients().is_empty());
	CHECK(udp->get_available_packet_count() == 0);
	server->stop_server();

	// Source: a stream that is not RCON is closed
	REQUIRE(server->start_server(47639, "pw", RCONServer::PROTOCOL_SOURCE) == OK);
	Ref<StreamPeerTCP> tcp;
	tcp.instantiate();
	REQUIRE(tcp->connect_to_host(IPAddress("127.0.0.1"), 47639) == OK);
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	bool connected = false;
	while (OS::get_singleton()->get_ticks_msec() - start < 3000) {
		tcp->poll();
		if (tcp->get_status() == StreamPeerTCP::STATUS_CONNECTED) {
			connected = true;
			break;
		}
		OS::get_singleton()->delay_usec(1000);
	}
	REQUIRE(connected);
	const PackedByteArray not_rcon = bytes_of({ 0xFF, 0xFF, 0xFF, 0x7F, 1, 2, 3, 4 });
	tcp->put_data(not_rcon.ptr(), not_rcon.size());
	bool closed = false;
	for (int i = 0; i < 2000 && !closed; i++) {
		server->poll();
		tcp->poll();
		closed = tcp->get_status() != StreamPeerTCP::STATUS_CONNECTED;
		OS::get_singleton()->delay_usec(1000);
	}
	CHECK(closed);
	CHECK(server->get_connected_clients().is_empty());
	server->stop_server();
}

} // namespace TestRCONProtocol
