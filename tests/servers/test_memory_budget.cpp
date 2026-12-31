/**************************************************************************/
/*  test_memory_budget.cpp                                                */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_memory_budget)

#include "core/config/project_settings.h"
#include "servers/memory_budget.h"

namespace TestMemoryBudget {

// A fake consumer: holds `used` bytes, frees up to `per_level[level]` bytes on request.
class FakeConsumer : public MemoryBudget::Consumer {
public:
	String name;
	MemoryBudget::Pool pool = MemoryBudget::POOL_RAM;
	uint64_t used = 0;
	uint64_t last_use = 0;
	uint64_t can_free[MemoryBudget::LEVEL_MAX] = { 0, 0, 0 };
	uint64_t promise_instead = 0; // If set, the bytes are promised, not freed.
	int asked = 0;
	Vector<String> *log = nullptr;

	String get_name() const override { return name; }
	MemoryBudget::Pool get_pool() const override { return pool; }
	uint64_t get_used_bytes() const override { return used; }
	uint64_t get_last_use_msec() const override { return last_use; }
	MemoryBudget::Reclaim reclaim(uint64_t p_wanted, MemoryBudget::Level p_level, uint64_t p_now_msec) override {
		asked++;
		MemoryBudget::Reclaim r;
		const uint64_t give = MIN(p_wanted, can_free[p_level]);
		if (log) {
			log->push_back(vformat("%s:%d", name, int(p_level)));
		}
		if (promise_instead > 0) {
			r.promised = MIN(give, promise_instead);
			return r;
		}
		r.freed = give;
		used -= give;
		can_free[p_level] -= give;
		return r;
	}
};

TEST_CASE("[MemoryBudget] Least recently used consumer is asked first") {
	Vector<String> log;
	FakeConsumer a, b, c;
	a.name = "a";
	b.name = "b";
	c.name = "c";
	a.last_use = 3000;
	b.last_use = 1000;
	c.last_use = 0; // Unknown: asked last.
	for (FakeConsumer *f : { &a, &b, &c }) {
		f->used = 100;
		f->can_free[MemoryBudget::LEVEL_CACHE] = 100;
		f->log = &log;
		MemoryBudget::register_consumer(f);
	}
	const uint64_t given = MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 150, MemoryBudget::LEVEL_CACHE, 10000);
	CHECK_EQ(given, 150);
	REQUIRE_EQ(log.size(), 2);
	CHECK_EQ(log[0], "b:0");
	CHECK_EQ(log[1], "a:0");
	CHECK_EQ(c.asked, 0);
	for (FakeConsumer *f : { &a, &b, &c }) {
		MemoryBudget::unregister_consumer(f);
	}
}

TEST_CASE("[MemoryBudget] Levels above the allowed one are not asked") {
	Vector<String> log;
	FakeConsumer a;
	a.name = "a";
	a.used = 100;
	a.can_free[MemoryBudget::LEVEL_CACHE] = 10;
	a.can_free[MemoryBudget::LEVEL_IDLE] = 40;
	a.can_free[MemoryBudget::LEVEL_QUALITY] = 50;
	a.log = &log;
	MemoryBudget::register_consumer(&a);

	CHECK_EQ(MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 100, MemoryBudget::LEVEL_CACHE, 10000), 10);
	CHECK_EQ(log.size(), 1);
	log.clear();
	CHECK_EQ(MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 100, MemoryBudget::LEVEL_IDLE, 10000), 40);
	CHECK_EQ(log[log.size() - 1], "a:1"); // Level 0 was asked first (nothing left), then level 1.
	log.clear();
	CHECK_EQ(MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 100, MemoryBudget::LEVEL_QUALITY, 10000), 50);
	MemoryBudget::unregister_consumer(&a);
}

TEST_CASE("[MemoryBudget] Cheaper levels go first across consumers") {
	Vector<String> log;
	FakeConsumer a, b;
	a.name = "a";
	b.name = "b";
	a.last_use = 1000;
	b.last_use = 2000;
	a.can_free[MemoryBudget::LEVEL_IDLE] = 100;
	b.can_free[MemoryBudget::LEVEL_CACHE] = 100;
	a.used = b.used = 100;
	a.log = b.log = &log;
	MemoryBudget::register_consumer(&a);
	MemoryBudget::register_consumer(&b);
	MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 100, MemoryBudget::LEVEL_QUALITY, 10000);
	// b can give a cache copy, so a is not asked to unload anything, although a was used longer ago.
	REQUIRE_GE(log.size(), 1);
	CHECK_EQ(log[log.size() - 1], "b:0");
	CHECK_EQ(a.can_free[MemoryBudget::LEVEL_IDLE], 100);
	MemoryBudget::unregister_consumer(&a);
	MemoryBudget::unregister_consumer(&b);
}

TEST_CASE("[MemoryBudget] Promised bytes are not asked for again until they expire") {
	FakeConsumer a;
	a.name = "a";
	a.used = 1000;
	a.can_free[MemoryBudget::LEVEL_CACHE] = 1000;
	a.promise_instead = 500;
	MemoryBudget::register_consumer(&a);

	CHECK_EQ(MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 400, MemoryBudget::LEVEL_CACHE, 1000), 400);
	CHECK_EQ(a.asked, 1);
	// Still pending: the 400 bytes count as given, nobody is asked.
	CHECK_EQ(MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 400, MemoryBudget::LEVEL_CACHE, 1500), 400);
	CHECK_EQ(a.asked, 1);
	// After the promise ran out the consumer is asked again.
	MemoryBudget::reclaim_pool(MemoryBudget::POOL_RAM, 400, MemoryBudget::LEVEL_CACHE, 1000 + MemoryBudget::PROMISE_MSEC + 1);
	CHECK_EQ(a.asked, 2);
	MemoryBudget::unregister_consumer(&a);
}

TEST_CASE("[MemoryBudget] Nothing happens without a budget, and with one the pool is brought under it") {
	FakeConsumer a;
	a.name = "a";
	a.used = 5 * 1024 * 1024;
	a.can_free[MemoryBudget::LEVEL_CACHE] = a.used;
	MemoryBudget::register_consumer(&a);

	MemoryBudget::update(100000);
	CHECK_EQ(a.asked, 0);
	CHECK_EQ(MemoryBudget::get_streaming_budget_bytes(), 0);

	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/ram_mb", 2);
	MemoryBudget::update(200000);
	CHECK_EQ(a.asked, 1);
	CHECK_EQ(a.used, 2 * 1024 * 1024);
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/ram_mb", 0);
	MemoryBudget::unregister_consumer(&a);
}

TEST_CASE("[MemoryBudget] An update with an earlier time than the last one still runs") {
	FakeConsumer a;
	a.name = "a";
	a.used = 5 * 1024 * 1024;
	a.can_free[MemoryBudget::LEVEL_CACHE] = a.used;
	MemoryBudget::register_consumer(&a);

	// The scene tree calls update() with the real clock; a later call with a smaller time must not be skipped.
	MemoryBudget::update(900000000);
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/ram_mb", 2);
	MemoryBudget::update(1000);
	CHECK_EQ(a.asked, 1);
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/ram_mb", 0);
	MemoryBudget::unregister_consumer(&a);
}

TEST_CASE("[MemoryBudget] Texture streaming keeps half of the VRAM budget and gets what the others do not hold") {
	FakeConsumer others;
	others.name = "others";
	others.pool = MemoryBudget::POOL_VRAM;
	MemoryBudget::register_consumer(&others);
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/vram_mb", 100);
	const uint64_t mb = 1024ull * 1024ull;

	others.used = 30 * mb;
	MemoryBudget::update(300000);
	CHECK_EQ(MemoryBudget::get_streaming_budget_bytes(), 70 * mb);

	others.used = 80 * mb;
	MemoryBudget::update(400000);
	CHECK_EQ(MemoryBudget::get_streaming_budget_bytes(), 50 * mb); // The floor.

	// Streaming that is shrinking counts with its target: others above their half are asked for less.
	others.used = 80 * mb;
	MemoryBudget::set_streaming_bytes(60 * mb, 20 * mb);
	others.can_free[MemoryBudget::LEVEL_CACHE] = 80 * mb;
	MemoryBudget::update(450000);
	CHECK_EQ(others.asked, 0); // 80 MB is the most the others may hold next to 20 MB of streaming, so nothing is asked.
	MemoryBudget::set_streaming_bytes(60 * mb, 60 * mb);
	MemoryBudget::update(460000);
	CHECK_EQ(others.asked, 1); // Streaming really holds 60 MB: the others have to go down to 50 MB.
	CHECK_EQ(others.used, 50 * mb);
	MemoryBudget::set_streaming_bytes(0, 0);

	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/vram_mb", 0);
	MemoryBudget::update(500000);
	CHECK_EQ(MemoryBudget::get_streaming_budget_bytes(), 0);
	MemoryBudget::unregister_consumer(&others);
}

} //namespace TestMemoryBudget

TEST_CASE("[MemoryBudget] The driver budget is only used when asked for and keeps a safety margin") {
	const uint64_t gb = 1024ull * 1024ull * 1024ull;
	CHECK_EQ(MemoryBudget::get_vram_budget_from_driver(0), 0);
	CHECK_EQ(MemoryBudget::get_vram_budget_from_driver(10 * gb), 10 * gb / 100 * 85);

	// Off by default: nothing is set, even though the setting exists.
	CHECK_FALSE(bool(ProjectSettings::get_singleton()->get_setting("godot_noa/memory/budget/vram_from_driver")));
	MemoryBudget::update(600000);
	CHECK_EQ(MemoryBudget::get_budget_bytes(MemoryBudget::POOL_VRAM), 0);

	// On, but no GPU device here (tests run without a rendering device): still no budget, and no crash.
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/vram_from_driver", true);
	MemoryBudget::update(700000);
	CHECK_EQ(MemoryBudget::get_budget_bytes(MemoryBudget::POOL_VRAM), 0);

	// An explicit vram_mb wins over the driver.
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/vram_mb", 64);
	MemoryBudget::update(800000);
	CHECK_EQ(MemoryBudget::get_budget_bytes(MemoryBudget::POOL_VRAM), 64ull * 1024ull * 1024ull);

	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/vram_mb", 0);
	ProjectSettings::get_singleton()->set_setting("godot_noa/memory/budget/vram_from_driver", false);
	MemoryBudget::update(900000);
	CHECK_EQ(MemoryBudget::get_budget_bytes(MemoryBudget::POOL_VRAM), 0);
}
