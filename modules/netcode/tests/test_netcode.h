/**************************************************************************/
/*  test_netcode.h                                                        */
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

#include "../net_bit_stream.h"
#include "../net_clock.h"
#include "../net_interpolator.h"
#include "../net_lag_compensator.h"
#include "../net_predictor.h"
#include "../net_simulated_peer.h"
#include "../net_snapshot_buffer.h"
#include "../net_state_schema.h"
#include "../net_world.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "scene/2d/node_2d.h"
#ifndef _3D_DISABLED
#include "scene/3d/node_3d.h"
#endif // _3D_DISABLED
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestNetcode {

static Array make_values(const Variant &p_a) {
	Array a;
	a.push_back(p_a);
	return a;
}

TEST_CASE("[NetSnapshotBuffer] interpolates between two states") {
	Ref<NetSnapshotBuffer> buf;
	buf.instantiate();
	buf->push(1.0, make_values(Vector3(0, 0, 0)));
	buf->push(2.0, make_values(Vector3(10, 0, 0)));
	CHECK(buf->has_samples_around(1.5));
	Vector3 v = buf->sample(1.25)[0];
	CHECK(v.x == doctest::Approx(2.5));
	// Before the first state: hold. Pushed out of order: still sorted.
	buf->push(0.0, make_values(Vector3(-10, 0, 0)));
	CHECK(buf->get_oldest_time() == doctest::Approx(0.0));
	v = buf->sample(0.5)[0];
	CHECK(v.x == doctest::Approx(-5.0));
	v = buf->sample(-3.0)[0];
	CHECK(v.x == doctest::Approx(-10.0));
}

TEST_CASE("[NetSnapshotBuffer] extrapolates only for a limited time") {
	Ref<NetSnapshotBuffer> buf;
	buf.instantiate();
	buf->set_max_extrapolation(0.5);
	buf->push(0.0, make_values(0.0));
	buf->push(1.0, make_values(10.0));
	CHECK(double(buf->sample(1.25)[0]) == doctest::Approx(12.5));
	// Past the limit it stays where the limit puts it.
	CHECK(double(buf->sample(5.0)[0]) == doctest::Approx(15.0));
	buf->set_max_extrapolation(0.0);
	CHECK(double(buf->sample(1.25)[0]) == doctest::Approx(10.0));
}

TEST_CASE("[NetSnapshotBuffer] rotations take the short way, other types switch") {
	Ref<NetSnapshotBuffer> buf;
	buf.instantiate();
	Array a;
	a.push_back(Quaternion(Vector3(0, 1, 0), 0.0));
	a.push_back(3.0);
	a.push_back(true);
	Array b;
	b.push_back(Quaternion(Vector3(0, 1, 0), Math::PI / 2));
	b.push_back(-3.0);
	b.push_back(false);
	PackedInt32Array angles;
	angles.push_back(1);
	buf->set_angle_indices(angles);
	buf->push(0.0, a);
	buf->push(1.0, b);
	const Array mid = buf->sample(0.5);
	const Quaternion q = mid[0];
	CHECK(q.is_equal_approx(Quaternion(Vector3(0, 1, 0), Math::PI / 4)));
	// 3.0 and -3.0 are close on the circle: the middle is near pi, not 0.
	CHECK(Math::abs(double(mid[1])) > 3.0);
	CHECK(mid[2] == Variant(true));
	CHECK(buf->sample(1.0)[2] == Variant(false));
}

TEST_CASE("[NetSnapshotBuffer] a teleport is not interpolated") {
	Ref<NetSnapshotBuffer> buf;
	buf.instantiate();
	buf->set_teleport_distance(50.0);
	buf->push(0.0, make_values(Vector3(0, 0, 0)));
	buf->push(1.0, make_values(Vector3(1000, 0, 0)));
	Vector3 v = buf->sample(0.5)[0];
	CHECK(v.x == doctest::Approx(0.0));
	v = buf->sample(1.0)[0];
	CHECK(v.x == doctest::Approx(1000.0));
}

TEST_CASE("[NetSnapshotBuffer] capacity, duplicates and trimming") {
	Ref<NetSnapshotBuffer> buf;
	buf.instantiate();
	buf->set_capacity(4);
	for (int i = 0; i < 10; i++) {
		buf->push(i, make_values(double(i)));
	}
	CHECK(buf->get_size() == 4);
	CHECK(buf->get_oldest_time() == doctest::Approx(6.0));
	buf->push(9.0, make_values(99.0));
	CHECK(buf->get_size() == 4);
	CHECK(double(buf->sample(9.0)[0]) == doctest::Approx(99.0));
	buf->trim_before(8.5);
	CHECK(buf->get_size() == 2);
	CHECK(double(buf->sample(8.5)[0]) == doctest::Approx(53.5));
}

TEST_CASE("[NetClock] estimates the server time from the answer with the shortest round trip") {
	NetClock *clock = memnew(NetClock);
	clock->set_tick_rate(30);
	// Local time 100 s, the server said 50 s when its answer was made, round trip 0.2 s: the server is at 50.1 now.
	clock->submit_sync_sample(0.2, 50.0, 100.0);
	CHECK(clock->get_server_time_at(100.0) == doctest::Approx(50.1));
	// More samples: the good one (short round trip) wins over the noisy one, the estimate settles near it.
	for (int i = 1; i <= 30; i++) {
		clock->submit_sync_sample(i == 15 ? 0.5 : 0.02, 50.0 + i * 10.0 + 0.0, 100.0 + i * 10.0);
	}
	// Local 400 s, server 350 s + half the round trip.
	CHECK(clock->get_server_time_at(400.0) == doctest::Approx(350.01).epsilon(0.001));
	CHECK(clock->get_rtt() >= 0.0);
	// Nonsense is ignored.
	const double before = clock->get_server_time_at(0.0);
	clock->submit_sync_sample(-1.0, 1.0, 1.0);
	clock->submit_sync_sample(99.0, 1.0, 1.0);
	CHECK(clock->get_server_time_at(0.0) == doctest::Approx(before));
	CHECK(clock->time_to_tick(1.0) == 30);
	CHECK(clock->time_to_tick(0.99) == 29);
	CHECK(clock->tick_to_time(60) == doctest::Approx(2.0));
	memdelete(clock);
}

TEST_CASE("[SceneTree][NetClock] counts ticks in the physics step without a connection") {
	NetClock *clock = memnew(NetClock);
	clock->set_tick_rate(30);
	SceneTree::get_singleton()->get_root()->add_child(clock);
	CHECK(clock->is_server_clock());
	CHECK(clock->is_synchronized());
	CHECK(clock->get_tick() == 0);
	memdelete(clock);
}

// A peer that hands its sent packets to a list, to test the wrapper without a real network.
class FakePeer : public MultiplayerPeer {
	GDCLASS(FakePeer, MultiplayerPeer);

public:
	struct Packet {
		PackedByteArray data;
		int from = 2;
		TransferMode mode = TRANSFER_MODE_RELIABLE;
	};
	LocalVector<Packet> incoming;
	Packet current;
	TransferMode mode = TRANSFER_MODE_RELIABLE;
	int sent = 0;

	virtual Error get_packet(const uint8_t **r_buffer, int &r_size) override {
		ERR_FAIL_COND_V(incoming.is_empty(), ERR_UNAVAILABLE);
		current = incoming[0];
		incoming.remove_at(0);
		*r_buffer = current.data.ptr();
		r_size = current.data.size();
		return OK;
	}
	virtual Error put_packet(const uint8_t *, int) override {
		sent++;
		return OK;
	}
	virtual int get_available_packet_count() const override { return incoming.size(); }
	virtual int get_max_packet_size() const override { return 1000; }
	virtual void set_target_peer(int) override {}
	// Like ENet: describes the next packet, so it must be read before get_packet().
	virtual int get_packet_peer() const override {
		ERR_FAIL_COND_V(incoming.is_empty(), 0);
		return incoming[0].from;
	}
	virtual TransferMode get_packet_mode() const override {
		ERR_FAIL_COND_V(incoming.is_empty(), TRANSFER_MODE_RELIABLE);
		return incoming[0].mode;
	}
	virtual int get_packet_channel() const override { return 0; }
	virtual void set_transfer_mode(TransferMode p_mode) override { mode = p_mode; }
	virtual TransferMode get_transfer_mode() const override { return mode; }
	virtual void disconnect_peer(int, bool) override {}
	virtual bool is_server() const override { return false; }
	virtual void poll() override {}
	virtual void close() override {}
	virtual int get_unique_id() const override { return 7; }
	virtual ConnectionStatus get_connection_status() const override { return CONNECTION_CONNECTED; }

	void add(int p_value, TransferMode p_mode) {
		Packet p;
		p.data.push_back(uint8_t(p_value));
		p.mode = p_mode;
		incoming.push_back(p);
	}
};

static int drain(const Ref<NetSimulatedPeer> &p_peer, Vector<int> *r_values = nullptr) {
	int n = 0;
	while (p_peer->get_available_packet_count() > 0) {
		const uint8_t *buf = nullptr;
		int len = 0;
		REQUIRE(p_peer->get_packet(&buf, len) == OK);
		if (r_values && len > 0) {
			r_values->push_back(buf[0]);
		}
		n++;
	}
	return n;
}

TEST_CASE("[NetSimulatedPeer] passes packets through when everything is off") {
	Ref<FakePeer> fake;
	fake.instantiate();
	Ref<NetSimulatedPeer> sim;
	sim.instantiate();
	sim->set_peer(fake);
	for (int i = 0; i < 5; i++) {
		fake->add(i, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	}
	fake->incoming[3].from = 9;
	sim->poll();
	Vector<int> got;
	// The sender and mode of the next packet are known before it is read.
	CHECK(sim->get_packet_peer() == 2);
	CHECK(sim->get_packet_mode() == MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	CHECK(drain(sim, &got) == 5);
	CHECK(got[0] == 0);
	CHECK(got[4] == 4);
	CHECK(sim->get_unique_id() == 7);
	const uint8_t b = 1;
	CHECK(sim->put_packet(&b, 1) == OK);
	CHECK(fake->sent == 1);
}

TEST_CASE("[NetSimulatedPeer] delays packets") {
	Ref<FakePeer> fake;
	fake.instantiate();
	Ref<NetSimulatedPeer> sim;
	sim.instantiate();
	sim->set_peer(fake);
	sim->set_latency(0.05);
	fake->add(1, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	sim->poll();
	CHECK(sim->get_available_packet_count() == 0);
	OS::get_singleton()->delay_usec(70000);
	sim->poll();
	CHECK(sim->get_available_packet_count() == 1);
}

TEST_CASE("[NetSimulatedPeer] loses unreliable packets but never reliable ones") {
	Ref<FakePeer> fake;
	fake.instantiate();
	Ref<NetSimulatedPeer> sim;
	sim.instantiate();
	sim->set_peer(fake);
	sim->set_loss(1.0);
	for (int i = 0; i < 10; i++) {
		fake->add(i, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED);
	}
	for (int i = 0; i < 3; i++) {
		fake->add(100 + i, MultiplayerPeer::TRANSFER_MODE_RELIABLE);
	}
	sim->poll();
	OS::get_singleton()->delay_usec(200000);
	sim->poll();
	Vector<int> got;
	CHECK(drain(sim, &got) == 3);
	// Reliable packets keep their order.
	CHECK(got[0] == 100);
	CHECK(got[2] == 102);
	CHECK(int64_t(sim->get_statistics()["dropped"]) == 10);
}

TEST_CASE("[NetSimulatedPeer] same seed, same lost packets") {
	Vector<int> results[2];
	for (int run = 0; run < 2; run++) {
		Ref<FakePeer> fake;
		fake.instantiate();
		Ref<NetSimulatedPeer> sim;
		sim.instantiate();
		sim->set_peer(fake);
		sim->set_random_seed(42);
		sim->set_loss(0.5);
		for (int i = 0; i < 40; i++) {
			fake->add(i, MultiplayerPeer::TRANSFER_MODE_UNRELIABLE_ORDERED);
		}
		sim->poll();
		drain(sim, &results[run]);
	}
	CHECK(results[0].size() == results[1].size());
	CHECK(results[0].size() > 5);
	CHECK(results[0].size() < 35);
	for (int i = 0; i < results[0].size() && i < results[1].size(); i++) {
		CHECK(results[0][i] == results[1][i]);
	}
}

TEST_CASE("[SceneTree][NetInterpolator] draws the target between two received states") {
	Node2D *target = memnew(Node2D);
	NetInterpolator *interp = memnew(NetInterpolator);
	target->add_child(interp);
	SceneTree::get_singleton()->get_root()->add_child(target);
	interp->set_target_path(NodePath(".."));
	PackedStringArray props;
	props.push_back("position");
	interp->set_properties(props);
	interp->set_interpolation_delay(0.1);

	interp->push_values(make_values(Vector2(0, 0)), 10.0);
	interp->push_values(make_values(Vector2(10, 0)), 11.0);
	interp->apply_at(10.5);
	CHECK(target->get_position().x == doctest::Approx(5.0));
	interp->apply_at(11.0);
	CHECK(target->get_position().x == doctest::Approx(10.0));

	// capture_target: what the network wrote is a new state, what we wrote ourselves is not.
	target->set_position(Vector2(20, 0));
	interp->capture_target(12.0);
	interp->apply_at(11.5);
	CHECK(target->get_position().x == doctest::Approx(15.0));
	interp->apply_at(12.0);
	CHECK(target->get_position().x == doctest::Approx(20.0));
	// Nothing changed from outside: capturing again does not make a new value.
	interp->capture_target(13.0);
	interp->apply_at(13.0);
	CHECK(target->get_position().x == doctest::Approx(20.0));

	memdelete(target);
}

TEST_CASE("[NetBitStream] bits, varints and zigzag round trip") {
	Ref<NetBitWriter> w;
	w.instantiate();
	w->write_bool(true);
	w->write_uint(5, 3);
	w->write_bits(0xABCDEF123456ULL, 48);
	w->write_varint(300);
	w->write_zigzag(-70000);
	w->write_zigzag(12);
	w->write_bits(UINT64_MAX, 64);
	CHECK(w->get_bit_count() == 1 + 3 + 48 + 16 + 24 + 8 + 64);
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(w->get_bytes());
	CHECK(r->read_bool() == true);
	CHECK(r->read_uint(3) == 5);
	CHECK(r->read_bits(48) == 0xABCDEF123456ULL);
	CHECK(r->read_varint() == 300);
	CHECK(r->read_zigzag() == -70000);
	CHECK(r->read_zigzag() == 12);
	CHECK(r->read_bits(64) == UINT64_MAX);
	CHECK(r->is_valid());
	// Reading past the end makes the reader invalid, it does not crash.
	r->read_bits(9);
	CHECK_FALSE(r->is_valid());
}

TEST_CASE("[NetBitStream] quantized floats, vectors, angles and rotations stay within their step") {
	Ref<NetBitWriter> w;
	w.instantiate();
	w->write_float(12.345, -100, 100, 16);
	w->write_vector3(Vector3(1.5, -20.25, 99.0), -128, 128, 16);
	w->write_angle(-Math::PI / 2, 12);
	const Quaternion q = Quaternion(Vector3(1, 2, 3).normalized(), 1.1);
	w->write_quaternion(q, 10);
	Ref<NetBitReader> r;
	r.instantiate();
	r->set_bytes(w->get_bytes());
	CHECK(r->read_float(-100, 100, 16) == doctest::Approx(12.345).epsilon(0.0005));
	const Vector3 v = r->read_vector3(-128, 128, 16);
	CHECK(v.distance_to(Vector3(1.5, -20.25, 99.0)) < 0.01);
	CHECK(Math::angle_difference(r->read_angle(12), -Math::PI / 2) == doctest::Approx(0.0).epsilon(0.01));
	const Quaternion q2 = r->read_quaternion(10);
	CHECK(q.angle_to(q2) < 0.01);
	CHECK(r->is_valid());
	CHECK(NetBitWriter::quantize_float(0.5, 0, 1, 8) == doctest::Approx(0.5).epsilon(0.01));
	// A quaternion and its negative are the same rotation.
	Ref<NetBitWriter> w2;
	w2.instantiate();
	w2->write_quaternion(Quaternion(-q.x, -q.y, -q.z, -q.w), 10);
	r->set_bytes(w2->get_bytes());
	CHECK(q.angle_to(r->read_quaternion(10)) < 0.01);
}

static Ref<NetStateSchema> make_schema() {
	Ref<NetStateSchema> s;
	s.instantiate();
	s->add_vector3("position", -1000, 1000, 20);
	s->add_quaternion("rotation");
	s->add_int("health", 0, 100);
	s->add_bool("crouching");
	s->add_variant("name");
	return s;
}

static Array make_state(const Vector3 &p_pos, int p_health, bool p_crouch, const String &p_name) {
	Array a;
	a.push_back(p_pos);
	a.push_back(Quaternion(Vector3(0, 1, 0), 0.5));
	a.push_back(p_health);
	a.push_back(p_crouch);
	a.push_back(p_name);
	return a;
}

TEST_CASE("[NetStateSchema] full state round trip") {
	Ref<NetStateSchema> s = make_schema();
	const Array state = make_state(Vector3(10.5, 2, -300), 77, true, "Anna");
	const PackedByteArray bytes = s->encode(state);
	const Array back = s->decode(bytes);
	REQUIRE(back.size() == 5);
	CHECK(Vector3(back[0]).distance_to(Vector3(10.5, 2, -300)) < 0.01);
	CHECK(int(back[2]) == 77);
	CHECK(bool(back[3]) == true);
	CHECK(String(back[4]) == "Anna");
	// The sender can know what the receiver sees.
	const Array q = s->quantize(state);
	CHECK(Vector3(q[0]).is_equal_approx(Vector3(back[0])));
}

TEST_CASE("[NetStateSchema] a delta is smaller and applies on the baseline") {
	Ref<NetStateSchema> s = make_schema();
	const Array a = make_state(Vector3(10, 2, -300), 77, false, "Anna");
	Array b = a.duplicate();
	b[0] = Vector3(10.2, 2, -300);
	const PackedByteArray full = s->encode(b);
	const Array base = s->quantize(a);
	const PackedByteArray delta = s->encode(b, base);
	CHECK(delta.size() < full.size());
	const Array decoded = s->decode(delta, base);
	REQUIRE(decoded.size() == 5);
	CHECK(Vector3(decoded[0]).distance_to(Vector3(10.2, 2, -300)) < 0.01);
	CHECK(int(decoded[2]) == 77);
	CHECK(String(decoded[4]) == "Anna");
	// Nothing changed (apart from noise below the step size): only the header and the change bits.
	Array same = a.duplicate();
	same[0] = Vector3(10.0000001, 2, -300);
	const PackedByteArray nothing = s->encode(same, base);
	CHECK(nothing.size() <= 2);
	// A delta without its baseline is refused, not guessed.
	CHECK(s->decode(delta).is_empty());
	CHECK(s->decode(delta, Array()).is_empty());
}

TEST_CASE("[NetStateSchema] damaged data never crashes") {
	Ref<NetStateSchema> s = make_schema();
	const Array base = s->quantize(make_state(Vector3(1, 2, 3), 5, false, "x"));
	uint64_t seed = 12345;
	for (int round = 0; round < 500; round++) {
		PackedByteArray junk;
		const int n = round % 40;
		for (int i = 0; i < n; i++) {
			seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
			junk.push_back(uint8_t(seed >> 56));
		}
		s->decode(junk);
		s->decode(junk, base);
	}
	// Truncated real data is refused.
	PackedByteArray good = s->encode(make_state(Vector3(1, 2, 3), 5, true, "Tom"));
	PackedByteArray cut = good.slice(0, good.size() - 3);
	CHECK(s->decode(cut).is_empty());
}

TEST_CASE("[NetStateSchema] fields can be saved as data") {
	Ref<NetStateSchema> s = make_schema();
	Ref<NetStateSchema> t;
	t.instantiate();
	t->set_fields(s->get_fields());
	CHECK(t->get_field_count() == 5);
	CHECK(t->find_field("health") == 2);
	const Array state = make_state(Vector3(1, 1, 1), 9, false, "x");
	CHECK(t->encode(state) == s->encode(state));
}

TEST_CASE("[NetSnapshotBuffer] exact world positions are interpolated exactly (needs the large world module)") {
	if (!ClassDB::class_exists("WorldPosition")) {
		return;
	}
	auto make = [](const Vector3i &p_cell, const Vector3 &p_offset, int p_space) {
		Variant v = ClassDB::instantiate("WorldPosition");
		Object *o = v;
		o->set("space_id", p_space);
		o->set("cell", p_cell);
		o->set("offset", p_offset);
		return v;
	};
	Ref<NetSnapshotBuffer> buf;
	buf.instantiate();
	// 3 million meters from the origin, where a float cannot tell 1 m steps apart reliably.
	buf->push(0.0, make_values(make(Vector3i(3000, 0, 0), Vector3(0.25, 0, 0), 0)));
	buf->push(1.0, make_values(make(Vector3i(3000, 0, 0), Vector3(4.25, 0, 0), 0)));
	const Array mid_sample = buf->sample(0.5);
	Object *mid = mid_sample[0];
	REQUIRE(mid != nullptr);
	CHECK(Vector3i(mid->get("cell")) == Vector3i(3000, 0, 0));
	CHECK(Vector3(mid->get("offset")).x == doctest::Approx(2.25));
	// A jump into another space is not interpolated.
	buf->push(2.0, make_values(make(Vector3i(0, 0, 0), Vector3(1, 0, 0), 5)));
	const Array held_sample = buf->sample(1.5);
	Object *held = held_sample[0];
	REQUIRE(held != nullptr);
	CHECK(int(held->get("space_id")) == 0);
	CHECK(Vector3(held->get("offset")).x == doctest::Approx(4.25));
}

TEST_CASE("[NetStateSchema] exact world positions (needs the large world module)") {
	if (!ClassDB::class_exists("WorldPosition")) {
		return; // Not part of this build.
	}
	Ref<NetStateSchema> s;
	s.instantiate();
	s->add_world_position("where");
	s->add_bool("flag");
	Variant created = ClassDB::instantiate("WorldPosition");
	Object *wp = created;
	wp->set("space_id", 3);
	wp->set("cell", Vector3i(-1500000, 7, 123456));
	wp->set("offset", Vector3(12.25, -300.5, 400.125));
	Array state;
	state.push_back(created);
	state.push_back(true);
	const PackedByteArray bytes = s->encode(state);
	// Cell and space are exact, the offset is exact to about 1 mm.
	CHECK(bytes.size() < 20);
	const Array back = s->decode(bytes);
	REQUIRE(back.size() == 2);
	Object *b = back[0];
	REQUIRE(b != nullptr);
	CHECK(int(b->get("space_id")) == 3);
	CHECK(Vector3i(b->get("cell")) == Vector3i(-1500000, 7, 123456));
	CHECK(Vector3(b->get("offset")).distance_to(Vector3(12.25, -300.5, 400.125)) < 0.005);
	// A delta in which only the flag changed does not carry the position again.
	Array next = state.duplicate();
	next[1] = false;
	const PackedByteArray delta = s->encode(next, s->quantize(state));
	CHECK(delta.size() <= 2);
	const Array applied = s->decode(delta, s->quantize(state));
	REQUIRE(applied.size() == 2);
	CHECK(bool(applied[1]) == false);
	Object *kept = applied[0];
	REQUIRE(kept != nullptr);
	CHECK(Vector3i(kept->get("cell")) == Vector3i(-1500000, 7, 123456));
}

TEST_CASE("[NetLagCompensator] hit shapes: sphere, capsule and box") {
	const Vector3 forward(1, 0, 0);
	Vector3 n;
	// Sphere: the ray from x = -10 meets a sphere of radius 1 at the origin at x = -1.
	CHECK(NetHitMath::ray_sphere(Vector3(-10, 0, 0), forward, Vector3(), 1.0, &n) == doctest::Approx(9.0));
	CHECK(n.x == doctest::Approx(-1.0));
	CHECK(NetHitMath::ray_sphere(Vector3(-10, 2, 0), forward, Vector3(), 1.0) < 0);
	CHECK(NetHitMath::ray_sphere(Vector3(10, 0, 0), forward, Vector3(), 1.0) < 0); // Behind the ray.
	CHECK(NetHitMath::ray_sphere(Vector3(0.2, 0, 0), forward, Vector3(), 1.0) == doctest::Approx(0.0)); // Starts inside.

	// Capsule: radius 0.5, height 2, standing: side hit, hit on the round top, and a miss above it.
	const Transform3D stand;
	CHECK(NetHitMath::ray_capsule(Vector3(-5, 0, 0), forward, stand, 0.5, 2.0, &n) == doctest::Approx(4.5));
	CHECK(n.x == doctest::Approx(-1.0));
	CHECK(NetHitMath::ray_capsule(Vector3(0, 5, 0), Vector3(0, -1, 0), stand, 0.5, 2.0, &n) == doctest::Approx(4.0));
	CHECK(n.y == doctest::Approx(1.0));
	CHECK(NetHitMath::ray_capsule(Vector3(-5, 1.2, 0), forward, stand, 0.5, 2.0) < 0);
	CHECK(NetHitMath::ray_capsule(Vector3(-5, 0.9, 0), forward, stand, 0.5, 2.0) >= 0); // Just below the rim of the top.
	// The same capsule lying down (rotated about Z by 90 degrees) now lies along X.
	const Transform3D lying(Basis(Vector3(0, 0, 1), Math::PI * 0.5), Vector3());
	CHECK(NetHitMath::ray_capsule(Vector3(-5, 0, 0), forward, lying, 0.5, 2.0) == doctest::Approx(4.0));

	// Box 2 x 2 x 2: from the side and from a rotated side; a miss.
	CHECK(NetHitMath::ray_box(Vector3(-5, 0, 0), forward, stand, Vector3(2, 2, 2), &n) == doctest::Approx(4.0));
	CHECK(n.x == doctest::Approx(-1.0));
	CHECK(NetHitMath::ray_box(Vector3(-5, 1.5, 0), forward, stand, Vector3(2, 2, 2)) < 0);
	CHECK(NetHitMath::ray_box(Vector3(0, 0, 0), forward, stand, Vector3(2, 2, 2)) == doctest::Approx(0.0));
}

TEST_CASE("[SceneTree][NetLagCompensator] a shot is tested against where the target was") {
	Node2D *target = memnew(Node2D);
	SceneTree::get_singleton()->get_root()->add_child(target);
	NetLagCompensator *lag = memnew(NetLagCompensator);
	SceneTree::get_singleton()->get_root()->add_child(lag);
	lag->add_hitbox(target, "body", NetLagCompensator::SHAPE_SPHERE, Vector3(1, 0, 0));

	// The target runs along X at 10 units per tick.
	for (int tick = 10; tick <= 14; tick++) {
		target->set_position(Vector2((tick - 10) * 10, 0));
		lag->record_frame(tick);
	}
	// Now it stands at x = 40. The shooter fired from (0, -10) straight up (+Y... into the screen is -Y: use +Y).
	// At tick 12 the target was at x = 20.
	const Dictionary at12 = lag->raycast(Vector2(20, -10), Vector2(0, 1), 100.0, 12);
	CHECK(bool(at12["hit"]));
	CHECK(StringName(at12["hitbox"]) == StringName("body"));
	CHECK(double(at12["distance"]) == doctest::Approx(9.0));
	CHECK(Vector2(at12["position"]).y == doctest::Approx(-1.0));
	// The same shot against the present misses: the target is no longer there.
	CHECK_FALSE(bool(lag->raycast(Vector2(20, -10), Vector2(0, 1), 100.0, -1)["hit"]));
	// A shot at its present place misses in the past.
	CHECK_FALSE(bool(lag->raycast(Vector2(40, -10), Vector2(0, 1), 100.0, 11)["hit"]));
	// Too far away.
	CHECK_FALSE(bool(lag->raycast(Vector2(20, -10), Vector2(0, 1), 5.0, 12)["hit"]));
	// A tick between two remembered ones uses the older one.
	CHECK(bool(lag->raycast(Vector2(20, -10), Vector2(0, 1), 100.0, 12)["hit"]));
	// Ignoring the node (the shooter's own body).
	CHECK_FALSE(bool(lag->raycast(Vector2(20, -10), Vector2(0, 1), 100.0, 12, target)["hit"]));
	// Bad input does not crash.
	CHECK_FALSE(bool(lag->raycast(Vector3(NAN, 0, 0), Vector3(1, 0, 0))["hit"]));
	CHECK_FALSE(bool(lag->raycast(Vector3(), Vector3())["hit"]));
	// A sphere around a point: the target at tick 12 is within 5 of (22, 0).
	CHECK(lag->overlap_sphere(Vector2(22, 0), 5.0, 12).size() == 1);
	CHECK(lag->overlap_sphere(Vector2(22, 0), 5.0, 14).size() == 0);

	memdelete(lag);
	memdelete(target);
}

TEST_CASE("[SceneTree][NetLagCompensator] shot rules: default interval, host shot without a character") {
	NetClock *clock = memnew(NetClock);
	SceneTree::get_singleton()->get_root()->add_child(clock);
	NetLagCompensator *lag = memnew(NetLagCompensator);
	SceneTree::get_singleton()->get_root()->add_child(lag);
	CHECK(lag->get_min_shot_interval() == doctest::Approx(0.01));
	CHECK(lag->get_max_origin_distance() == doctest::Approx(4.0));

	// The host has no registered character and still shoots (max_origin_distance is on).
	lag->fire(Vector3(0, 0, 0), Vector3(1, 0, 0), 10.0);
	CHECK(int(lag->get_statistics()["shots"]) == 1);
	CHECK(int(lag->get_statistics()["rejected"]) == 0);
	// The next shot in the same instant is faster than the default interval allows.
	lag->fire(Vector3(0, 0, 0), Vector3(1, 0, 0), 10.0);
	CHECK(int(lag->get_statistics()["shots"]) == 2);
	CHECK(int(lag->get_statistics()["rejected"]) == 1);
	// A remote shot without a sender id is dropped without being counted.
	lag->call("_net_shot", Vector3(), Vector3(1, 0, 0), 10.0, 0);
	CHECK(int(lag->get_statistics()["shots"]) == 2);

	memdelete(lag);
	memdelete(clock);
}

TEST_CASE("[NetSimulatedPeer] wrap_with_project_settings follows the project settings") {
	Ref<FakePeer> fake;
	fake.instantiate();
	// Off by default: the same peer comes back.
	CHECK(NetSimulatedPeer::wrap_with_project_settings(fake) == Ref<MultiplayerPeer>(fake));
	ProjectSettings::get_singleton()->set_setting("netcode/simulation/enabled", true);
	ProjectSettings::get_singleton()->set_setting("netcode/simulation/latency_ms", 80.0);
	ProjectSettings::get_singleton()->set_setting("netcode/simulation/loss_percent", 5.0);
	ERR_PRINT_OFF; // The warning that tells the developer that a bad connection is simulated.
	Ref<MultiplayerPeer> wrapped = NetSimulatedPeer::wrap_with_project_settings(fake);
	ERR_PRINT_ON;
	NetSimulatedPeer *sim = Object::cast_to<NetSimulatedPeer>(wrapped.ptr());
	REQUIRE(sim != nullptr);
	CHECK(sim->get_latency() == doctest::Approx(0.08));
	CHECK(sim->get_loss() == doctest::Approx(0.05));
	ProjectSettings::get_singleton()->set_setting("netcode/simulation/enabled", false);
	ProjectSettings::get_singleton()->set_setting("netcode/simulation/latency_ms", 0.0);
	ProjectSettings::get_singleton()->set_setting("netcode/simulation/loss_percent", 0.0);
}

TEST_CASE("[NetWorld] exact positions far from the zero point (needs the large world module)") {
	if (!ClassDB::class_exists("WorldPosition")) {
		return; // Not part of this build.
	}
	// Without an origin the zero point is the middle of cell (0, 0, 0).
	const Variant a = NetWorld::to_world(nullptr, Vector3(100000.0, 2.0, -50.0));
	REQUIRE(NetWorld::is_world_position(a));
	const Variant b = NetWorld::moved_by(a, Vector3(0.001, 0, 0));
	Vector3 delta;
	REQUIRE(NetWorld::relative_to(b, a, delta));
	// 100 km away a 32-bit float knows only 8 mm; the position knows the millimeter.
	CHECK(delta.x == doctest::Approx(0.001).epsilon(0.01));
	Vector3 local;
	REQUIRE(NetWorld::to_local(nullptr, a, local));
	CHECK(local.distance_to(Vector3(100000.0, 2.0, -50.0)) < 0.01);
	// The frame around the cell: small numbers.
	const Variant center = NetWorld::cell_center(a);
	Vector3 in_frame;
	REQUIRE(NetWorld::relative_to(a, center, in_frame));
	CHECK(in_frame.length() < 1024.0);
	const Variant again = NetWorld::moved_by(center, in_frame);
	REQUIRE(NetWorld::relative_to(again, a, delta));
	CHECK(delta.length() < 0.0001);
	// A copy does not follow changes of the original.
	Variant copy = NetWorld::duplicate(a);
	Object::cast_to<Object>(copy)->set("offset", Vector3());
	REQUIRE(NetWorld::relative_to(copy, a, delta));
	CHECK(delta.length() > 1.0);
	// A world position is shown as a Vector3 where the property is one, and passes unchanged where it is not.
	CHECK(NetWorld::value_for_property(nullptr, Vector3(), a).get_type() == Variant::VECTOR3);
	CHECK(NetWorld::value_for_property(nullptr, 5, a).get_type() == Variant::OBJECT);
	CHECK(NetWorld::value_for_property(nullptr, Vector3(), Vector3(1, 2, 3)) == Variant(Vector3(1, 2, 3)));
}

#ifndef _3D_DISABLED
TEST_CASE("[SceneTree][NetPredictor] keeps an exact position for a character far from the zero point (needs the large world module)") {
	if (!ClassDB::class_exists("WorldPosition")) {
		return;
	}
	Node3D *character = memnew(Node3D);
	NetPredictor *predictor = memnew(NetPredictor);
	predictor->set_state_properties(PackedStringArray({ "global_position" }));
	character->add_child(predictor);
	SceneTree::get_singleton()->get_root()->add_child(character);
	const Variant far = NetWorld::to_world(nullptr, Vector3(250000.0, 0, 0));
	const Variant near_far = NetWorld::moved_by(far, Vector3(0.0123, 0, 0));
	// Chosen before the first tick: the node is put there, and the exact position is what the predictor keeps.
	predictor->set_world_position(near_far);
	Vector3 delta;
	Variant got = predictor->get_world_position();
	REQUIRE(NetWorld::is_world_position(got));
	REQUIRE(NetWorld::relative_to(got, near_far, delta));
	CHECK(delta.length() < 0.00001);
	CHECK(character->get_global_position().distance_to(Vector3(250000.0123, 0, 0)) < 0.05);
	// The node may not hold what the exact position says (32-bit rounding at 250 km is 16 mm), the exact one stays.
	got = predictor->get_world_position();
	REQUIRE(NetWorld::relative_to(got, near_far, delta));
	CHECK(delta.length() < 0.00001);
	// A teleport by the game (the node is moved on its own) is taken over.
	character->set_global_position(Vector3(10, 0, 0));
	got = predictor->get_world_position();
	REQUIRE(NetWorld::relative_to(got, NetWorld::to_world(nullptr, Vector3(10, 0, 0)), delta));
	CHECK(delta.length() < 0.001);
	memdelete(character);
}
#endif // _3D_DISABLED

TEST_CASE("[NetSimulatedPeer] can_send_to treats peers of other kinds as connected") {
	Ref<FakePeer> fake;
	fake.instantiate();
	CHECK(NetSimulatedPeer::can_send_to(fake, 5));
	CHECK(NetSimulatedPeer::can_send_to(Ref<MultiplayerPeer>(), 5));
	Ref<NetSimulatedPeer> sim;
	sim.instantiate();
	sim->set_peer(fake);
	CHECK(NetSimulatedPeer::can_send_to(sim, 5));
}

} // namespace TestNetcode
