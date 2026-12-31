/**************************************************************************/
/*  test_headroom.h                                                       */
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

#include "../headroom.h"

#include "tests/test_macros.h"

// Simulation of the headroom controller (headroom.h, no engine dependencies). A made up machine: every rung that is on
// adds a fixed cost to its resource, the controller runs at 60 updates per second.

namespace TestHeadroom {

struct Machine {
	float gpu_base = 8.0f; // ms
	float cpu_base = 5.0f; // ms
	int64_t vram_total = 12ll * 1024 * 1024 * 1024;
	int64_t vram_base = 4ll * 1024 * 1024 * 1024;
	bool gpu_time_known = true;
	bool held_at_target = false; // vsync: the frame time never goes under the target
	LocalVector<float> costs; // ms per rung (GPU or CPU rungs)
	LocalVector<int64_t> vram_costs;
};

static HeadroomController::Rung rung(HeadroomController::Resource p_resource, bool p_hitch = false, uint64_t p_vram = 0) {
	HeadroomController::Rung r;
	r.resource = p_resource;
	r.needs_scene_change = p_hitch;
	r.vram_cost_bytes = p_vram;
	return r;
}

// Runs p_seconds. Returns the number of changes made. r_log (optional) collects "+i" / "-i" per change.
static int run(HeadroomController &p_c, const Machine &p_m, float p_seconds, bool p_scene_change = false, String *r_log = nullptr, float p_gpu_extra = 0.0f) {
	const float dt = 1.0f / 60.0f;
	int changes = 0;
	for (int step = 0; step < int(p_seconds * 60); step++) {
		float gpu = p_m.gpu_base + p_gpu_extra;
		float cpu = p_m.cpu_base;
		int64_t vram = p_m.vram_base;
		for (int i = 0; i < p_c.get_rung_count(); i++) {
			if (p_c.is_applied(i)) {
				// The rung's resource decides what it costs.
				if (i < int(p_m.costs.size())) {
					if (p_m.vram_costs[i] > 0) {
						vram += p_m.vram_costs[i];
					} else if (p_c.get_rung_count() > 0) {
						// GPU and CPU rungs are told apart by the test through the cost vector sign.
						if (p_m.costs[i] >= 0) {
							gpu += p_m.costs[i];
						} else {
							cpu += -p_m.costs[i];
						}
					}
				}
			}
		}
		HeadroomController::Sample s;
		s.delta = dt;
		s.gpu_ms = p_m.gpu_time_known ? gpu : -1.0f;
		s.cpu_ms = cpu;
		s.wall_ms = p_m.held_at_target ? MAX(gpu, 1000.0f / 60.0f) : MAX(gpu, cpu);
		s.vram_total = p_m.vram_total;
		s.vram_free = p_m.vram_total - vram;
		s.scene_change = p_scene_change;
		HeadroomController::Change change;
		if (p_c.update(s, change)) {
			changes++;
			if (r_log) {
				*r_log += (change.raised ? "+" : "-") + itos(change.rung) + " ";
			}
		}
	}
	return changes;
}

static void set_up(HeadroomController &p_c, Machine &p_m, const Vector<HeadroomController::Rung> &p_rungs, const Vector<float> &p_costs, const Vector<int64_t> &p_vram) {
	LocalVector<HeadroomController::Rung> ladder;
	for (const HeadroomController::Rung &r : p_rungs) {
		ladder.push_back(r);
	}
	p_c.set_rungs(ladder);
	for (const float c : p_costs) {
		p_m.costs.push_back(c);
	}
	for (const int64_t v : p_vram) {
		p_m.vram_costs.push_back(v);
	}
}

TEST_CASE("[Headroom] Rungs are raised one at a time in ladder order while the GPU has room") {
	HeadroomController c;
	Machine m; // GPU 8 ms of 16.7: room until 12.5 ms.
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_GPU) };
	set_up(c, m, rungs, { 3.0f, 3.0f, 3.0f }, { 0, 0, 0 });
	String log;
	run(c, m, 120.0f, false, &log);
	// 8 ms is under the reserve line (12.5): raise to 11. 11 is still under: raise to 14. 14 is over the line, so the
	// third rung stays off (14 ms is under the 16.7 limit, so nothing is taken back either).
	CHECK(log.strip_edges() == "+0 +1");
	CHECK(c.get_applied_count() == 2);
}

TEST_CASE("[Headroom] Nothing flickers once the limit is reached") {
	HeadroomController c;
	Machine m;
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_GPU) };
	set_up(c, m, rungs, { 2.0f, 2.0f, 2.0f }, { 0, 0, 0 });
	run(c, m, 120.0f);
	// The machine stays as it is for ten minutes: no further change.
	CHECK(run(c, m, 600.0f) == 0);
}

TEST_CASE("[Headroom] A rung that pushes the frame over the limit is undone and the next try waits longer") {
	HeadroomController c;
	Machine m;
	m.gpu_base = 8.0f;
	// One rung that costs 12 ms: predicted nowhere, but the controller cannot know, it only sees the result.
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU) };
	set_up(c, m, rungs, { 12.0f }, { 0 });
	String log;
	run(c, m, 20.0f, false, &log);
	CHECK(log.begins_with("+0 -0"));
	// The second attempt comes after at least twice the first delay.
	String first;
	HeadroomController c2;
	Machine m2 = m;
	m2.costs.clear();
	m2.vram_costs.clear();
	set_up(c2, m2, rungs, { 12.0f }, { 0 });
	float t_first = -1.0f, t_second = -1.0f;
	const float dt = 1.0f / 60.0f;
	int raises = 0;
	for (int i = 0; i < 60 * 80; i++) {
		float gpu = m2.gpu_base + (c2.is_applied(0) ? 12.0f : 0.0f);
		HeadroomController::Sample s;
		s.delta = dt;
		s.gpu_ms = gpu;
		s.cpu_ms = 4.0f;
		s.wall_ms = gpu;
		s.vram_total = m2.vram_total;
		s.vram_free = 8ll * 1024 * 1024 * 1024;
		HeadroomController::Change ch;
		if (c2.update(s, ch) && ch.raised) {
			raises++;
			if (raises == 1) {
				t_first = i * dt;
			} else if (raises == 2) {
				t_second = i * dt;
			}
		}
	}
	CHECK(t_first > 0.0f);
	CHECK(t_second > t_first + 2.0f * 8.0f - 0.5f);
}

TEST_CASE("[Headroom] A rung is taken back when the GPU goes over the limit later") {
	HeadroomController c;
	Machine m;
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_GPU) };
	set_up(c, m, rungs, { 2.0f, 2.0f }, { 0, 0 });
	run(c, m, 60.0f);
	CHECK(c.get_applied_count() == 2);
	// A heavy scene adds 6 ms: 8 + 4 + 6 = 18 ms is over 16.7. The latest rung goes first, then the other if still over.
	String log;
	run(c, m, 10.0f, false, &log, 6.0f);
	CHECK(log.begins_with("-1"));
	CHECK(!c.is_applied(1));
}

TEST_CASE("[Headroom] Only the resource under pressure gives rungs back") {
	HeadroomController c;
	Machine m;
	// Ladder: a CPU rung (cost 1 ms of CPU, negative = CPU), a GPU rung, a video memory rung.
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_CPU), rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_VRAM, false, 512ull * 1024 * 1024) };
	set_up(c, m, rungs, { -1.0f, 2.0f, 0.0f }, { 0, 0, 512ll * 1024 * 1024 });
	run(c, m, 60.0f);
	CHECK(c.get_applied_count() == 3);
	run(c, m, 30.0f, false, nullptr, 9.0f); // GPU pressure only: 8 + 2 + 9 = 19 ms
	CHECK(c.is_applied(0));
	CHECK(!c.is_applied(1));
	CHECK(c.is_applied(2));
}

TEST_CASE("[Headroom] Video memory keeps a reserve free for other programs") {
	HeadroomController c;
	Machine m;
	m.vram_total = 8ll * 1024 * 1024 * 1024;
	m.vram_base = 5ll * 1024 * 1024 * 1024; // 3 GiB free, the reserve is 1.2 GiB (15 % of 8).
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_VRAM, false, 1024ull * 1024 * 1024), rung(HeadroomController::RESOURCE_VRAM, false, 1024ull * 1024 * 1024), rung(HeadroomController::RESOURCE_VRAM, false, 1024ull * 1024 * 1024) };
	set_up(c, m, rungs, { 0, 0, 0 }, { 1024ll * 1024 * 1024, 1024ll * 1024 * 1024, 1024ll * 1024 * 1024 });
	run(c, m, 120.0f);
	// 3 GiB free: the first rung leaves 2 GiB (above 1.2), the second 1 GiB (below the reserve), so only one.
	CHECK(c.get_applied_count() == 1);
	CHECK(c.is_applied(0));
	// Another program takes 2 GiB: free memory falls under 60 % of the reserve and the rung goes back.
	m.vram_base += 2ll * 1024 * 1024 * 1024;
	run(c, m, 10.0f);
	CHECK(c.get_applied_count() == 0);
}

TEST_CASE("[Headroom] A rung that hitches waits for a scene change") {
	HeadroomController c;
	Machine m;
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU, true) };
	set_up(c, m, rungs, { 2.0f }, { 0 });
	run(c, m, 60.0f, false);
	CHECK(c.get_applied_count() == 0);
	run(c, m, 1.0f, true);
	CHECK(c.get_applied_count() == 1);
	// Taking it back needs no scene change.
	run(c, m, 30.0f, false, nullptr, 12.0f);
	CHECK(c.get_applied_count() == 0);
}

TEST_CASE("[Headroom] Without a GPU time a game held at the refresh rate is never raised") {
	HeadroomController c;
	Machine m;
	m.gpu_time_known = false;
	m.held_at_target = true;
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU) };
	set_up(c, m, rungs, { 2.0f }, { 0 });
	run(c, m, 300.0f);
	CHECK(c.get_applied_count() == 0);
	// Not held (no vsync, no limit): the frame time shows the room.
	HeadroomController c2;
	Machine m2;
	m2.gpu_time_known = false;
	set_up(c2, m2, rungs, { 2.0f }, { 0 });
	run(c2, m2, 60.0f);
	CHECK(c2.get_applied_count() == 1);
}

TEST_CASE("[Headroom] Without a video memory size no memory rung is raised") {
	HeadroomController c;
	LocalVector<HeadroomController::Rung> ladder;
	ladder.push_back(rung(HeadroomController::RESOURCE_VRAM, false, 1024));
	c.set_rungs(ladder);
	HeadroomController::Change ch;
	for (int i = 0; i < 60 * 120; i++) {
		HeadroomController::Sample s;
		s.delta = 1.0f / 60.0f;
		s.wall_ms = 8.0f;
		s.cpu_ms = 3.0f;
		s.gpu_ms = 6.0f;
		CHECK(!c.update(s, ch));
	}
}

TEST_CASE("[Headroom] The ceiling takes rungs off and keeps them off") {
	HeadroomController c;
	Machine m;
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_GPU) };
	set_up(c, m, rungs, { 1.0f, 1.0f }, { 0, 0 });
	run(c, m, 60.0f);
	CHECK(c.get_applied_count() == 2);
	c.set_ceiling(1);
	run(c, m, 5.0f);
	CHECK(c.get_applied_count() == 1);
	CHECK(c.is_applied(0));
	run(c, m, 120.0f);
	CHECK(c.get_applied_count() == 1);
	c.set_ceiling(0);
	run(c, m, 5.0f);
	CHECK(c.get_applied_count() == 0);
	c.set_ceiling(-1);
	run(c, m, 120.0f);
	CHECK(c.get_applied_count() == 2);
}

TEST_CASE("[Headroom] Frames that are not judged and hitches change nothing") {
	HeadroomController c;
	LocalVector<HeadroomController::Rung> ladder;
	ladder.push_back(rung(HeadroomController::RESOURCE_GPU));
	c.set_rungs(ladder);
	HeadroomController::Change ch;
	for (int i = 0; i < 60 * 60; i++) {
		HeadroomController::Sample s;
		s.delta = 1.0f / 60.0f;
		s.wall_ms = 6.0f;
		s.cpu_ms = 3.0f;
		s.gpu_ms = 4.0f;
		s.judged = false; // the window is in the background
		CHECK(!c.update(s, ch));
	}
	for (int i = 0; i < 60 * 60; i++) {
		HeadroomController::Sample s;
		s.delta = 1.0f / 60.0f;
		s.wall_ms = 400.0f; // a loading hitch
		s.cpu_ms = 3.0f;
		s.gpu_ms = 4.0f;
		CHECK(!c.update(s, ch));
	}
}

TEST_CASE("[Headroom] CPU rungs follow the CPU time, not the GPU time") {
	HeadroomController c;
	Machine m;
	m.gpu_base = 15.0f; // GPU nearly full: no GPU room.
	m.cpu_base = 3.0f;
	Vector<HeadroomController::Rung> rungs = { rung(HeadroomController::RESOURCE_GPU), rung(HeadroomController::RESOURCE_CPU) };
	set_up(c, m, rungs, { 2.0f, -2.0f }, { 0, 0 });
	run(c, m, 120.0f);
	CHECK(!c.is_applied(0));
	CHECK(c.is_applied(1));
}

TEST_CASE("[Headroom] A good average with stutter does not raise anything") {
	HeadroomController c;
	LocalVector<HeadroomController::Rung> ladder;
	ladder.push_back(rung(HeadroomController::RESOURCE_GPU));
	c.set_rungs(ladder);
	HeadroomController::Change ch;
	// 7 ms on average, but every 20th frame takes 40 ms (5 % of the frames miss the target).
	for (int i = 0; i < 60 * 120; i++) {
		HeadroomController::Sample s;
		s.delta = 1.0f / 60.0f;
		const bool stutter = i % 20 == 0;
		s.wall_ms = stutter ? 40.0f : 6.0f;
		s.cpu_ms = 3.0f;
		s.gpu_ms = stutter ? 38.0f : 5.0f;
		CHECK(!c.update(s, ch));
	}
	// The same machine without the stutter raises.
	HeadroomController c2;
	c2.set_rungs(ladder);
	int raised = 0;
	for (int i = 0; i < 60 * 120; i++) {
		HeadroomController::Sample s;
		s.delta = 1.0f / 60.0f;
		s.wall_ms = 6.0f;
		s.cpu_ms = 3.0f;
		s.gpu_ms = 5.0f;
		raised += c2.update(s, ch) ? 1 : 0;
	}
	CHECK(raised == 1);
}

TEST_CASE("[Headroom] A memory rung that also costs GPU time waits for GPU room") {
	HeadroomController c;
	Machine m;
	m.gpu_base = 15.0f; // no GPU room
	HeadroomController::Rung shadow = rung(HeadroomController::RESOURCE_VRAM, false, 256ull * 1024 * 1024);
	shadow.also_needs_gpu_room = true;
	HeadroomController::Rung texture = rung(HeadroomController::RESOURCE_VRAM, false, 256ull * 1024 * 1024);
	Vector<HeadroomController::Rung> rungs = { shadow };
	set_up(c, m, rungs, { 0.0f }, { 256ll * 1024 * 1024 });
	run(c, m, 120.0f);
	CHECK(c.get_applied_count() == 0);
	HeadroomController c2;
	Machine m2;
	m2.gpu_base = 15.0f;
	Vector<HeadroomController::Rung> rungs2 = { texture };
	set_up(c2, m2, rungs2, { 0.0f }, { 256ll * 1024 * 1024 });
	run(c2, m2, 120.0f);
	CHECK(c2.get_applied_count() == 1); // textures do not cost GPU time
}

} // namespace TestHeadroom
