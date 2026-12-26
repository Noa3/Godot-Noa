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

#include "../net_clock.h"
#include "../net_interpolator.h"
#include "../net_simulated_peer.h"
#include "../net_snapshot_buffer.h"

#include "core/os/os.h"
#include "scene/2d/node_2d.h"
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

} // namespace TestNetcode
