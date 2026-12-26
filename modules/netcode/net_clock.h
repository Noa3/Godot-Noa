/**************************************************************************/
/*  net_clock.h                                                           */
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

#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"

// A shared game clock for networked games.
// The server counts fixed ticks. Clients measure the round trip time to the server and keep an estimate of the
// server's time, so that both sides can talk about "tick 1234" and "0.35 seconds ago".
class NetClock : public Node {
	GDCLASS(NetClock, Node);

public:
	struct SyncSample {
		double rtt = 0.0;
		double offset = 0.0; // Server time minus local time, at the moment the answer arrived.
		double local_time = 0.0;
	};

private:
	int tick_rate = 30;
	int lead_ticks = 0;
	int lead_adjust = 0;
	double sync_interval = 1.0;
	bool auto_sync = true;

	// The tick that was last announced with the signal. On a client this is the estimated server tick plus the lead.
	int64_t tick = 0;
	bool tick_initialized = false;
	// Local time at which the clock started; the server's time is the time since then.
	double start_time = 0.0;
	bool started_sync = false;

	LocalVector<SyncSample> samples;
	double offset = 0.0;
	bool synchronized_once = false;
	mutable bool was_server_clock = false; // What the clock was while a connection existed (see is_server_clock()).
	double rtt = 0.0;
	double jitter = 0.0;
	double next_ping_time = 0.0;
	int pings_sent = 0;
	double last_returned_time = 0.0;
	HashMap<int, uint64_t> last_ping_usec; // Server: per peer, to ignore ping floods.

	static NetClock *active_clock;

	void _update_estimate(double p_local_time);
	void _send_ping();
	void _emit_ticks(int64_t p_new_tick);

	void _net_ping(int64_t p_client_usec);
	void _net_pong(int64_t p_client_usec, double p_server_time, int64_t p_server_tick);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	static double get_local_time();
	static NetClock *get_active() { return active_clock; }

	void set_tick_rate(int p_rate);
	int get_tick_rate() const { return tick_rate; }
	void set_lead_ticks(int p_ticks);
	int get_lead_ticks() const { return lead_ticks; }
	void set_lead_adjust(int p_ticks);
	int get_lead_adjust() const { return lead_adjust; }
	void set_sync_interval(double p_seconds);
	double get_sync_interval() const { return sync_interval; }
	void set_auto_sync(bool p_enable);
	bool is_auto_sync() const { return auto_sync; }

	bool is_server_clock() const;
	int64_t get_tick() const { return tick; }
	double get_tick_duration() const { return 1.0 / tick_rate; }
	double get_server_time() const;
	double get_server_time_at(double p_local_time) const;
	int64_t get_server_tick() const;
	double tick_to_time(int64_t p_tick) const { return double(p_tick) / tick_rate; }
	int64_t time_to_tick(double p_time) const;
	double get_tick_fraction() const;
	bool is_synchronized() const { return is_server_clock() || synchronized_once; }
	double get_rtt() const { return is_server_clock() ? 0.0 : rtt; }
	double get_jitter() const { return is_server_clock() ? 0.0 : jitter; }
	int get_recommended_lead_ticks() const;

	void start_sync();
	void submit_sync_sample(double p_rtt, double p_server_time, double p_local_time);
	void reset_sync();

	NetClock();
	~NetClock();
};
