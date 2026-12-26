/**************************************************************************/
/*  net_simulated_peer.cpp                                                */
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

#include "net_simulated_peer.h"

#include "core/config/project_settings.h"
#include "core/core_globals.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"

bool NetSimulatedPeer::can_send_to(const Ref<MultiplayerPeer> &p_peer, int p_id) {
	Ref<MultiplayerPeer> inner = p_peer;
	while (inner.is_valid()) {
		const NetSimulatedPeer *sim = Object::cast_to<NetSimulatedPeer>(inner.ptr());
		if (!sim) {
			break;
		}
		inner = sim->get_peer();
	}
	// An ENetMultiplayerPeer has get_peer(id) with the state of the connection (used by name, the module may be absent).
	if (inner.is_null() || p_id <= 1 || !inner->has_method(SNAME("get_peer"))) {
		return true;
	}
	const Variant id = p_id;
	const Variant *args[1] = { &id };
	Callable::CallError ce;
	// A peer that was kicked at once (disconnect_peer(id, true)) is removed from ENet without the multiplayer API being told,
	// so it is still listed, and asking ENet for it prints an error.
	const bool printing = CoreGlobals::print_error_enabled;
	CoreGlobals::print_error_enabled = false;
	const Variant packet_peer = inner->callp(SNAME("get_peer"), args, 1, ce);
	CoreGlobals::print_error_enabled = printing;
	if (ce.error != Callable::CallError::CALL_OK) {
		return true;
	}
	Object *obj = Object::cast_to<Object>(packet_peer);
	if (!obj) {
		return false; // ENet does not know the peer any more.
	}
	if (!obj->has_method(SNAME("is_active"))) {
		return true;
	}
	if (!bool(obj->call(SNAME("is_active")))) {
		return false;
	}
	// Disconnecting, disconnected or zombie: the numbers of ENetPacketPeer.PeerState from "disconnect later" on.
	const int state = obj->has_method(SNAME("get_state")) ? int(obj->call(SNAME("get_state"))) : 5;
	return state == 5;
}

Ref<MultiplayerPeer> NetSimulatedPeer::wrap_with_project_settings(const Ref<MultiplayerPeer> &p_peer) {
	ERR_FAIL_COND_V_MSG(p_peer.is_null(), p_peer, "NetSimulatedPeer: wrap_with_project_settings() needs a peer.");
	// A bad connection on purpose is a test tool: it never reaches players, even if the setting is left on.
#ifndef DEBUG_ENABLED
	return p_peer; // Release template builds.
#else
	if (!GLOBAL_GET("netcode/simulation/enabled")) {
		return p_peer;
	}
	Ref<NetSimulatedPeer> sim;
	sim.instantiate();
	sim->set_peer(p_peer);
	sim->set_latency(double(GLOBAL_GET("netcode/simulation/latency_ms")) / 1000.0);
	sim->set_jitter(double(GLOBAL_GET("netcode/simulation/jitter_ms")) / 1000.0);
	sim->set_loss(double(GLOBAL_GET("netcode/simulation/loss_percent")) / 100.0);
	sim->set_duplicate(double(GLOBAL_GET("netcode/simulation/duplicate_percent")) / 100.0);
	WARN_PRINT(vformat("Netcode: a bad connection is simulated on purpose (project settings netcode/simulation): %d ms delay, %d ms jitter, %d %% loss.", int(GLOBAL_GET("netcode/simulation/latency_ms")), int(GLOBAL_GET("netcode/simulation/jitter_ms")), int(GLOBAL_GET("netcode/simulation/loss_percent"))));
	return sim;
#endif
}

void NetSimulatedPeer::_bind_methods() {
	ClassDB::bind_static_method("NetSimulatedPeer", D_METHOD("wrap_with_project_settings", "peer"), &NetSimulatedPeer::wrap_with_project_settings);
	ClassDB::bind_method(D_METHOD("set_peer", "peer"), &NetSimulatedPeer::set_peer);
	ClassDB::bind_method(D_METHOD("get_peer"), &NetSimulatedPeer::get_peer);
	ClassDB::bind_method(D_METHOD("set_latency", "seconds"), &NetSimulatedPeer::set_latency);
	ClassDB::bind_method(D_METHOD("get_latency"), &NetSimulatedPeer::get_latency);
	ClassDB::bind_method(D_METHOD("set_jitter", "seconds"), &NetSimulatedPeer::set_jitter);
	ClassDB::bind_method(D_METHOD("get_jitter"), &NetSimulatedPeer::get_jitter);
	ClassDB::bind_method(D_METHOD("set_loss", "ratio"), &NetSimulatedPeer::set_loss);
	ClassDB::bind_method(D_METHOD("get_loss"), &NetSimulatedPeer::get_loss);
	ClassDB::bind_method(D_METHOD("set_duplicate", "ratio"), &NetSimulatedPeer::set_duplicate);
	ClassDB::bind_method(D_METHOD("get_duplicate"), &NetSimulatedPeer::get_duplicate);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &NetSimulatedPeer::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &NetSimulatedPeer::is_enabled);
	ClassDB::bind_method(D_METHOD("set_random_seed", "seed"), &NetSimulatedPeer::set_random_seed);
	ClassDB::bind_method(D_METHOD("get_statistics"), &NetSimulatedPeer::get_statistics);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "peer", PROPERTY_HINT_RESOURCE_TYPE, "MultiplayerPeer", PROPERTY_USAGE_NONE), "set_peer", "get_peer");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "latency", PROPERTY_HINT_RANGE, "0,2,0.001,or_greater,suffix:s"), "set_latency", "get_latency");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "jitter", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:s"), "set_jitter", "get_jitter");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "loss", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_loss", "get_loss");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "duplicate", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_duplicate", "get_duplicate");
}

double NetSimulatedPeer::_random() {
	// xorshift64*: small, and the same sequence for the same seed, so a test can be repeated.
	rng_state ^= rng_state >> 12;
	rng_state ^= rng_state << 25;
	rng_state ^= rng_state >> 27;
	const uint64_t r = rng_state * 0x2545F4914F6CDD1DULL;
	return double(r >> 11) / double(1ULL << 53);
}

void NetSimulatedPeer::set_random_seed(int64_t p_seed) {
	rng_state = uint64_t(p_seed) * 0x9E3779B97F4A7C15ULL + 0x1234567ULL;
	if (rng_state == 0) {
		rng_state = 1;
	}
}

void NetSimulatedPeer::set_peer(const Ref<MultiplayerPeer> &p_peer) {
	if (peer.is_valid()) {
		peer->disconnect(SNAME("peer_connected"), callable_mp(this, &NetSimulatedPeer::_on_peer_connected));
		peer->disconnect(SNAME("peer_disconnected"), callable_mp(this, &NetSimulatedPeer::_on_peer_disconnected));
	}
	ERR_FAIL_COND_MSG(p_peer.is_valid() && p_peer.ptr() == this, "A NetSimulatedPeer cannot wrap itself.");
	peer = p_peer;
	held.clear();
	ready.clear();
	last_release.clear();
	if (peer.is_valid()) {
		peer->connect(SNAME("peer_connected"), callable_mp(this, &NetSimulatedPeer::_on_peer_connected));
		peer->connect(SNAME("peer_disconnected"), callable_mp(this, &NetSimulatedPeer::_on_peer_disconnected));
	}
}

void NetSimulatedPeer::set_latency(double p_seconds) {
	latency = MAX(0.0, p_seconds);
}

void NetSimulatedPeer::set_jitter(double p_seconds) {
	jitter = MAX(0.0, p_seconds);
}

void NetSimulatedPeer::set_loss(double p_ratio) {
	loss = CLAMP(p_ratio, 0.0, 1.0);
}

void NetSimulatedPeer::set_duplicate(double p_ratio) {
	duplicate = CLAMP(p_ratio, 0.0, 1.0);
}

void NetSimulatedPeer::set_enabled(bool p_enabled) {
	enabled = p_enabled;
}

Dictionary NetSimulatedPeer::get_statistics() const {
	Dictionary d;
	d["delivered"] = stat_delivered;
	d["dropped"] = stat_dropped;
	d["duplicated"] = stat_duplicated;
	d["waiting"] = int64_t(held.size() + ready.size());
	return d;
}

void NetSimulatedPeer::_on_peer_connected(int p_id) {
	emit_signal(SNAME("peer_connected"), p_id);
}

void NetSimulatedPeer::_on_peer_disconnected(int p_id) {
	// What the peer sent before it left but has not been delivered yet is gone with it: a real network does not
	// hand out packets of a peer that the game has already been told about as gone.
	for (int i = int(held.size()) - 1; i >= 0; i--) {
		if (held[i].from == p_id) {
			held.remove_at(i);
		}
	}
	for (int i = int(ready.size()) - 1; i >= 0; i--) {
		if (ready[i].from == p_id) {
			ready.remove_at(i);
		}
	}
	emit_signal(SNAME("peer_disconnected"), p_id);
}

void NetSimulatedPeer::_pull_from_peer() {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	while (peer->get_available_packet_count() > 0) {
		// Like a real peer, the sender, mode and channel are read before the packet itself.
		Held h;
		h.from = peer->get_packet_peer();
		h.mode = peer->get_packet_mode();
		h.channel = peer->get_packet_channel();
		const uint8_t *buf = nullptr;
		int len = 0;
		if (peer->get_packet(&buf, len) != OK) {
			break;
		}
		h.data.resize(len);
		if (len > 0) {
			memcpy(h.data.ptrw(), buf, len);
		}
		h.order = counter++;

		double delay = 0.0;
		bool copy = false;
		if (enabled) {
			const bool lossy = h.mode != TRANSFER_MODE_RELIABLE;
			if (loss > 0.0 && _random() < loss) {
				if (lossy) {
					stat_dropped++;
					continue;
				}
				// A reliable packet is sent again after a while: nothing is lost, but it arrives late.
				delay += 2.0 * latency + jitter + 0.05;
			}
			delay += latency + _random() * jitter;
			copy = lossy && duplicate > 0.0 && _random() < duplicate;
		}
		h.release_usec = now + uint64_t(delay * 1000000.0);
		if (h.mode != TRANSFER_MODE_UNRELIABLE) {
			// Same stream: never overtake an earlier packet.
			const uint64_t key = (uint64_t(uint32_t(h.from)) << 8) ^ uint64_t(h.channel) ^ (uint64_t(h.mode) << 40);
			uint64_t *last = last_release.getptr(key);
			if (last && *last > h.release_usec) {
				h.release_usec = *last;
			}
			last_release[key] = h.release_usec;
		}
		if (copy) {
			Held c = h;
			c.order = counter++;
			c.release_usec += uint64_t((0.5 * latency + _random() * jitter + 0.001) * 1000000.0);
			held.push_back(c);
			stat_duplicated++;
		}
		held.push_back(h);
	}
}

void NetSimulatedPeer::_release_due() {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	LocalVector<Held> due;
	for (uint32_t i = 0; i < held.size();) {
		if (held[i].release_usec <= now) {
			due.push_back(held[i]);
			held.remove_at_unordered(i);
		} else {
			i++;
		}
	}
	if (due.is_empty()) {
		return;
	}
	due.sort_custom<Comparator>();
	for (const Held &h : due) {
		ready.push_back(h);
	}
}

Error NetSimulatedPeer::get_packet(const uint8_t **r_buffer, int &r_buffer_size) {
	ERR_FAIL_COND_V(peer.is_null(), ERR_UNCONFIGURED);
	if (ready.is_empty()) {
		return ERR_UNAVAILABLE;
	}
	current = ready[0];
	ready.remove_at(0);
	stat_delivered++;
	*r_buffer = current.data.ptr();
	r_buffer_size = current.data.size();
	return OK;
}

Error NetSimulatedPeer::put_packet(const uint8_t *p_buffer, int p_buffer_size) {
	ERR_FAIL_COND_V(peer.is_null(), ERR_UNCONFIGURED);
	return peer->put_packet(p_buffer, p_buffer_size);
}

int NetSimulatedPeer::get_available_packet_count() const {
	return ready.size();
}

int NetSimulatedPeer::get_max_packet_size() const {
	if (peer.is_null()) {
		return 0; // Without a peer (documentation, editor) the getters are quietly empty.
	}
	return peer->get_max_packet_size();
}

void NetSimulatedPeer::set_transfer_channel(int p_channel) {
	ERR_FAIL_COND(peer.is_null());
	peer->set_transfer_channel(p_channel);
}

int NetSimulatedPeer::get_transfer_channel() const {
	if (peer.is_null()) {
		return 0; // Without a peer (documentation, editor) the getters are quietly empty.
	}
	return peer->get_transfer_channel();
}

void NetSimulatedPeer::set_transfer_mode(TransferMode p_mode) {
	ERR_FAIL_COND(peer.is_null());
	peer->set_transfer_mode(p_mode);
}

MultiplayerPeer::TransferMode NetSimulatedPeer::get_transfer_mode() const {
	if (peer.is_null()) {
		return TRANSFER_MODE_RELIABLE; // Without a peer (documentation, editor) the getters are quietly empty.
	}
	return peer->get_transfer_mode();
}

void NetSimulatedPeer::set_refuse_new_connections(bool p_enable) {
	ERR_FAIL_COND(peer.is_null());
	peer->set_refuse_new_connections(p_enable);
}

bool NetSimulatedPeer::is_refusing_new_connections() const {
	if (peer.is_null()) {
		return false; // Without a peer (documentation, editor) the getters are quietly empty.
	}
	return peer->is_refusing_new_connections();
}

bool NetSimulatedPeer::is_server_relay_supported() const {
	return peer.is_valid() && peer->is_server_relay_supported();
}

void NetSimulatedPeer::set_target_peer(int p_peer_id) {
	ERR_FAIL_COND(peer.is_null());
	peer->set_target_peer(p_peer_id);
}

// Like ENet: these describe the packet that the next get_packet() returns.
int NetSimulatedPeer::get_packet_peer() const {
	if (ready.is_empty()) {
		return 0; // No packet is waiting.
	}
	return ready[0].from;
}

MultiplayerPeer::TransferMode NetSimulatedPeer::get_packet_mode() const {
	if (ready.is_empty()) {
		return TRANSFER_MODE_RELIABLE; // No packet is waiting.
	}
	return ready[0].mode;
}

int NetSimulatedPeer::get_packet_channel() const {
	if (ready.is_empty()) {
		return 0; // No packet is waiting.
	}
	return ready[0].channel;
}

void NetSimulatedPeer::disconnect_peer(int p_peer, bool p_force) {
	ERR_FAIL_COND(peer.is_null());
	peer->disconnect_peer(p_peer, p_force);
}

bool NetSimulatedPeer::is_server() const {
	if (peer.is_null()) {
		return false; // Without a peer (documentation, editor) the getters are quietly empty.
	}
	return peer->is_server();
}

void NetSimulatedPeer::poll() {
	ERR_FAIL_COND(peer.is_null());
	peer->poll();
	_pull_from_peer();
	_release_due();
}

void NetSimulatedPeer::close() {
	if (peer.is_valid()) {
		peer->close();
	}
	held.clear();
	ready.clear();
	last_release.clear();
}

int NetSimulatedPeer::get_unique_id() const {
	if (peer.is_null()) {
		return 0; // Without a peer (documentation, editor) the getters are quietly empty.
	}
	return peer->get_unique_id();
}

MultiplayerPeer::ConnectionStatus NetSimulatedPeer::get_connection_status() const {
	if (peer.is_null()) {
		return CONNECTION_DISCONNECTED;
	}
	return peer->get_connection_status();
}
