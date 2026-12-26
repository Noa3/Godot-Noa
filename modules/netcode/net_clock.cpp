/**************************************************************************/
/*  net_clock.cpp                                                         */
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

#include "net_clock.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/multiplayer_peer.h"

NetClock *NetClock::active_clock = nullptr;

static constexpr int MAX_SAMPLES = 16;
static constexpr int BEST_OF = 8;
static constexpr int MAX_TICKS_PER_STEP = 8;
static constexpr uint64_t MIN_PING_GAP_USEC = 40000;

void NetClock::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_tick_rate", "rate"), &NetClock::set_tick_rate);
	ClassDB::bind_method(D_METHOD("get_tick_rate"), &NetClock::get_tick_rate);
	ClassDB::bind_method(D_METHOD("set_lead_ticks", "ticks"), &NetClock::set_lead_ticks);
	ClassDB::bind_method(D_METHOD("get_lead_ticks"), &NetClock::get_lead_ticks);
	ClassDB::bind_method(D_METHOD("set_lead_adjust", "ticks"), &NetClock::set_lead_adjust);
	ClassDB::bind_method(D_METHOD("get_lead_adjust"), &NetClock::get_lead_adjust);
	ClassDB::bind_method(D_METHOD("set_sync_interval", "seconds"), &NetClock::set_sync_interval);
	ClassDB::bind_method(D_METHOD("get_sync_interval"), &NetClock::get_sync_interval);
	ClassDB::bind_method(D_METHOD("set_auto_sync", "enable"), &NetClock::set_auto_sync);
	ClassDB::bind_method(D_METHOD("is_auto_sync"), &NetClock::is_auto_sync);

	ClassDB::bind_method(D_METHOD("is_server_clock"), &NetClock::is_server_clock);
	ClassDB::bind_method(D_METHOD("get_tick"), &NetClock::get_tick);
	ClassDB::bind_method(D_METHOD("get_tick_duration"), &NetClock::get_tick_duration);
	ClassDB::bind_method(D_METHOD("get_server_time"), &NetClock::get_server_time);
	ClassDB::bind_method(D_METHOD("get_server_tick"), &NetClock::get_server_tick);
	ClassDB::bind_method(D_METHOD("tick_to_time", "tick"), &NetClock::tick_to_time);
	ClassDB::bind_method(D_METHOD("time_to_tick", "time"), &NetClock::time_to_tick);
	ClassDB::bind_method(D_METHOD("get_tick_fraction"), &NetClock::get_tick_fraction);
	ClassDB::bind_method(D_METHOD("is_synchronized"), &NetClock::is_synchronized);
	ClassDB::bind_method(D_METHOD("get_rtt"), &NetClock::get_rtt);
	ClassDB::bind_method(D_METHOD("get_jitter"), &NetClock::get_jitter);
	ClassDB::bind_method(D_METHOD("get_recommended_lead_ticks"), &NetClock::get_recommended_lead_ticks);
	ClassDB::bind_method(D_METHOD("start_sync"), &NetClock::start_sync);
	ClassDB::bind_method(D_METHOD("submit_sync_sample", "rtt", "server_time", "local_time"), &NetClock::submit_sync_sample);
	ClassDB::bind_method(D_METHOD("reset_sync"), &NetClock::reset_sync);
	ClassDB::bind_static_method("NetClock", D_METHOD("get_local_time"), &NetClock::get_local_time);

	ClassDB::bind_method(D_METHOD("_net_ping", "client_usec"), &NetClock::_net_ping);
	ClassDB::bind_method(D_METHOD("_net_pong", "client_usec", "server_time", "server_tick"), &NetClock::_net_pong);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "tick_rate", PROPERTY_HINT_RANGE, "1,240,1,suffix:Hz"), "set_tick_rate", "get_tick_rate");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lead_ticks", PROPERTY_HINT_RANGE, "-1,60,1"), "set_lead_ticks", "get_lead_ticks");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lead_adjust", PROPERTY_HINT_RANGE, "-10,30,1"), "set_lead_adjust", "get_lead_adjust");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_sync"), "set_auto_sync", "is_auto_sync");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sync_interval", PROPERTY_HINT_RANGE, "0.1,30,0.1,suffix:s"), "set_sync_interval", "get_sync_interval");

	ADD_SIGNAL(MethodInfo("tick", PropertyInfo(Variant::INT, "tick")));
	ADD_SIGNAL(MethodInfo("tick_skipped", PropertyInfo(Variant::INT, "from_tick"), PropertyInfo(Variant::INT, "to_tick")));
	ADD_SIGNAL(MethodInfo("synchronized"));
}

NetClock::NetClock() {
	// The ping goes from any client to the server, the answer only from the server. Both may get lost.
	Dictionary ping_config;
	ping_config["rpc_mode"] = MultiplayerAPI::RPC_MODE_ANY_PEER;
	ping_config["transfer_mode"] = MultiplayerPeer::TRANSFER_MODE_UNRELIABLE;
	ping_config["call_local"] = false;
	ping_config["channel"] = 0;
	rpc_config(SNAME("_net_ping"), ping_config);
	Dictionary pong_config = ping_config.duplicate();
	pong_config["rpc_mode"] = MultiplayerAPI::RPC_MODE_AUTHORITY;
	rpc_config(SNAME("_net_pong"), pong_config);
	set_physics_process_priority(-1000); // Count the tick before game code runs its physics step.
}

NetClock::~NetClock() {
	if (active_clock == this) {
		active_clock = nullptr;
	}
}

double NetClock::get_local_time() {
	return double(OS::get_singleton()->get_ticks_usec()) / 1000000.0;
}

bool NetClock::is_server_clock() const {
	if (!is_inside_tree()) {
		return true;
	}
	Ref<MultiplayerAPI> api = get_multiplayer();
	// Without a connection the clock is its own master: single player and local tests count ticks too.
	if (api.is_null() || !api->has_multiplayer_peer()) {
		return true;
	}
	// A peer that was closed (the host left, this client was kicked) is still set; asking it for its id prints an error
	// every frame. The clock then stays what it was.
	if (api->get_multiplayer_peer()->get_connection_status() == MultiplayerPeer::CONNECTION_DISCONNECTED) {
		return was_server_clock;
	}
	was_server_clock = api->is_server();
	return was_server_clock;
}

void NetClock::set_tick_rate(int p_rate) {
	tick_rate = CLAMP(p_rate, 1, 240);
}

void NetClock::set_lead_ticks(int p_ticks) {
	lead_ticks = CLAMP(p_ticks, -1, 60);
}

void NetClock::set_lead_adjust(int p_ticks) {
	lead_adjust = CLAMP(p_ticks, -10, 30);
}

void NetClock::set_sync_interval(double p_seconds) {
	sync_interval = CLAMP(p_seconds, 0.1, 30.0);
}

void NetClock::set_auto_sync(bool p_enable) {
	auto_sync = p_enable;
}

double NetClock::get_tick_fraction() const {
	const double t = get_server_time() * tick_rate;
	return t - Math::floor(t);
}

double NetClock::get_server_time_at(double p_local_time) const {
	return p_local_time + offset;
}

double NetClock::get_server_time() const {
	if (is_server_clock()) {
		// The server's own real time since the clock started. It does not depend on the frame rate.
		return get_local_time() - start_time;
	}
	NetClock *self = const_cast<NetClock *>(this);
	// Never run backwards when the estimate is corrected a little.
	const double t = get_server_time_at(get_local_time());
	if (t < last_returned_time && last_returned_time - t < 0.25) {
		return last_returned_time;
	}
	self->last_returned_time = t;
	return t;
}

int64_t NetClock::get_server_tick() const {
	return time_to_tick(get_server_time());
}

int64_t NetClock::time_to_tick(double p_time) const {
	return int64_t(Math::floor(p_time * tick_rate));
}

int NetClock::get_recommended_lead_ticks() const {
	if (is_server_clock()) {
		return 0;
	}
	// Half the round trip, so that the input is there when the server needs it, plus room for jitter and one tick.
	return int(Math::ceil((rtt * 0.5 + 2.0 * jitter) * tick_rate)) + 1;
}

void NetClock::start_sync() {
	if (!is_inside_tree() || is_server_clock()) {
		return;
	}
	started_sync = true;
	pings_sent = 0;
	next_ping_time = 0.0;
}

void NetClock::reset_sync() {
	samples.clear();
	offset = 0.0;
	synchronized_once = false;
	rtt = 0.0;
	jitter = 0.0;
	pings_sent = 0;
	next_ping_time = 0.0;
	last_returned_time = 0.0;
	tick_initialized = false;
	tick = 0;
}

void NetClock::submit_sync_sample(double p_rtt, double p_server_time, double p_local_time) {
	ERR_FAIL_COND(!Math::is_finite(p_rtt) || !Math::is_finite(p_server_time) || !Math::is_finite(p_local_time));
	if (p_rtt < 0.0 || p_rtt > 5.0) {
		return;
	}
	SyncSample s;
	s.rtt = p_rtt;
	// The answer was made about half a round trip ago.
	s.offset = (p_server_time + p_rtt * 0.5) - p_local_time;
	s.local_time = p_local_time;
	samples.push_back(s);
	while (samples.size() > MAX_SAMPLES) {
		samples.remove_at(0);
	}
	_update_estimate(p_local_time);
}

void NetClock::_update_estimate(double p_local_time) {
	// Of the latest samples the one with the shortest round trip is the most exact (least queueing delay).
	const int count = samples.size();
	const int first = MAX(0, count - BEST_OF);
	int best = first;
	double mean = 0.0;
	for (int i = first; i < count; i++) {
		mean += samples[i].rtt;
		if (samples[i].rtt < samples[best].rtt) {
			best = i;
		}
	}
	const int n = count - first;
	mean /= n;
	double deviation = 0.0;
	for (int i = first; i < count; i++) {
		deviation += Math::abs(samples[i].rtt - mean);
	}
	rtt = mean;
	jitter = deviation / n;

	const double target = samples[best].offset;
	if (!synchronized_once || Math::abs(target - offset) > 0.25) {
		offset = target;
		last_returned_time = 0.0;
	} else {
		offset += (target - offset) * 0.2;
	}
	if (!synchronized_once) {
		synchronized_once = true;
		emit_signal(SNAME("synchronized"));
	}
	(void)p_local_time;
}

void NetClock::_send_ping() {
	Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null() || !api->has_multiplayer_peer()) {
		return;
	}
	if (api->get_multiplayer_peer()->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED) {
		return;
	}
	rpc_id(MultiplayerPeer::TARGET_PEER_SERVER, SNAME("_net_ping"), int64_t(OS::get_singleton()->get_ticks_usec()));
	pings_sent++;
}

void NetClock::_net_ping(int64_t p_client_usec) {
	Ref<MultiplayerAPI> api = get_multiplayer();
	ERR_FAIL_COND(api.is_null());
	const int from = api->get_remote_sender_id();
	if (from == 0 || !is_server_clock()) {
		return;
	}
	// A client cannot make the server do more than a few answers per second each.
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	uint64_t *last = last_ping_usec.getptr(from);
	if (last && now - *last < MIN_PING_GAP_USEC) {
		return;
	}
	last_ping_usec[from] = now;
	rpc_id(from, SNAME("_net_pong"), p_client_usec, get_server_time(), get_server_tick());
}

void NetClock::_net_pong(int64_t p_client_usec, double p_server_time, int64_t p_server_tick) {
	if (is_server_clock()) {
		return;
	}
	const uint64_t now_usec = OS::get_singleton()->get_ticks_usec();
	if (p_client_usec < 0 || uint64_t(p_client_usec) > now_usec) {
		return; // Not an answer to one of our pings.
	}
	const double rtt_sample = double(now_usec - uint64_t(p_client_usec)) / 1000000.0;
	submit_sync_sample(rtt_sample, p_server_time, double(now_usec) / 1000000.0);
	(void)p_server_tick;
}

void NetClock::_emit_ticks(int64_t p_new_tick) {
	if (p_new_tick <= tick) {
		return;
	}
	if (p_new_tick - tick > MAX_TICKS_PER_STEP) {
		// The game stalled or the estimate jumped: do not run a long catch-up.
		const int64_t from = tick;
		tick = p_new_tick;
		emit_signal(SNAME("tick_skipped"), from, tick);
		emit_signal(SNAME("tick"), tick);
		return;
	}
	while (tick < p_new_tick) {
		tick++;
		emit_signal(SNAME("tick"), tick);
	}
}

void NetClock::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			if (!active_clock) {
				active_clock = this;
			}
			start_time = get_local_time();
			set_physics_process_internal(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (active_clock == this) {
				active_clock = nullptr;
			}
			set_physics_process_internal(false);
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			if (is_server_clock()) {
				_emit_ticks(time_to_tick(get_server_time()));
				return;
			}
			// Client.
			const double local = get_local_time();
			if (auto_sync || started_sync) {
				if (local >= next_ping_time) {
					_send_ping();
					// Quick at the start for a fast first estimate, then slowly.
					next_ping_time = local + (pings_sent < BEST_OF ? 0.1 : sync_interval);
				}
			}
			if (synchronized_once) {
				const int lead = MAX(0, (lead_ticks < 0 ? get_recommended_lead_ticks() : lead_ticks) + lead_adjust);
				const int64_t wanted = time_to_tick(get_server_time()) + lead;
				if (!tick_initialized) {
					tick = wanted - 1;
					tick_initialized = true;
				}
				_emit_ticks(wanted);
			}
		} break;
	}
}
