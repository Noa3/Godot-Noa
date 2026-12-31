/**************************************************************************/
/*  memory_budget.cpp                                                     */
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

#include "memory_budget.h"

#include "core/config/project_settings.h"
#include "core/templates/sort_array.h"
#ifdef RD_ENABLED
#include "servers/rendering/rendering_device.h"
#endif

BinaryMutex MemoryBudget::mutex;
Vector<MemoryBudget::Consumer *> MemoryBudget::consumers;
HashMap<MemoryBudget::Consumer *, MemoryBudget::Promise> MemoryBudget::promises;
uint64_t MemoryBudget::last_update_msec = 0;
std::atomic<uint64_t> MemoryBudget::budget_bytes[MemoryBudget::POOL_MAX] = { 0, 0 };
std::atomic<uint64_t> MemoryBudget::others_vram_bytes = 0;
std::atomic<uint64_t> MemoryBudget::streaming_used_bytes = 0;
std::atomic<uint64_t> MemoryBudget::streaming_target_bytes = 0;

void MemoryBudget::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::INT, "godot_noa/memory/budget/vram_mb", PROPERTY_HINT_RANGE, "0,1048576,1,or_greater,suffix:MB"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "godot_noa/memory/budget/ram_mb", PROPERTY_HINT_RANGE, "0,1048576,1,or_greater,suffix:MB"), 0);
	GLOBAL_DEF("godot_noa/memory/budget/unload_idle", false);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "godot_noa/memory/budget/idle_seconds", PROPERTY_HINT_RANGE, "1,3600,1,or_greater,suffix:s"), 30);
	GLOBAL_DEF("godot_noa/memory/budget/allow_quality_loss", false);
	GLOBAL_DEF("godot_noa/memory/budget/vram_from_driver", false);
}

MemoryBudget::Settings MemoryBudget::load_settings() {
	Settings s;
	s.budget_bytes[POOL_VRAM] = uint64_t(MAX(int64_t(GLOBAL_GET("godot_noa/memory/budget/vram_mb")), 0)) * 1024ull * 1024ull;
	s.budget_bytes[POOL_RAM] = uint64_t(MAX(int64_t(GLOBAL_GET("godot_noa/memory/budget/ram_mb")), 0)) * 1024ull * 1024ull;
	s.unload_idle = GLOBAL_GET("godot_noa/memory/budget/unload_idle");
	s.idle_seconds = uint32_t(MAX(int64_t(GLOBAL_GET("godot_noa/memory/budget/idle_seconds")), 1));
	s.allow_quality_loss = GLOBAL_GET("godot_noa/memory/budget/allow_quality_loss");
	s.vram_from_driver = GLOBAL_GET("godot_noa/memory/budget/vram_from_driver");
	return s;
}

uint64_t MemoryBudget::get_vram_budget_from_driver(uint64_t p_driver_budget_bytes) {
	return p_driver_budget_bytes / 100 * 85;
}

void MemoryBudget::register_consumer(Consumer *p_consumer) {
	ERR_FAIL_NULL(p_consumer);
	MutexLock lock(mutex);
	if (!consumers.has(p_consumer)) {
		consumers.push_back(p_consumer);
	}
}

void MemoryBudget::unregister_consumer(Consumer *p_consumer) {
	MutexLock lock(mutex);
	const int64_t index = consumers.find(p_consumer);
	if (index >= 0) {
		consumers.remove_at(index);
	}
	promises.erase(p_consumer);
}

uint64_t MemoryBudget::get_used_bytes(Pool p_pool) {
	Vector<Consumer *> list;
	{
		MutexLock lock(mutex);
		list = consumers;
	}
	uint64_t total = 0;
	for (Consumer *consumer : list) {
		if (consumer->get_pool() == p_pool) {
			total += consumer->get_used_bytes();
		}
	}
	return total;
}

uint64_t MemoryBudget::get_streaming_budget_bytes() {
	const uint64_t budget = get_budget_bytes(POOL_VRAM);
	if (budget == 0) {
		return 0;
	}
	const uint64_t others = others_vram_bytes.load(std::memory_order_relaxed);
	const uint64_t rest = others < budget ? budget - others : 0;
	return MAX(rest, budget / 2);
}

namespace {
struct ConsumerOrder {
	uint64_t last_use;
	uint64_t used;
	MemoryBudget::Consumer *consumer;
};

struct ConsumerOrderComparator {
	// Used longest ago first (unknown last use = 0 goes last), then the one holding most.
	bool operator()(const ConsumerOrder &p_a, const ConsumerOrder &p_b) const {
		const uint64_t a = p_a.last_use == 0 ? UINT64_MAX : p_a.last_use;
		const uint64_t b = p_b.last_use == 0 ? UINT64_MAX : p_b.last_use;
		if (a != b) {
			return a < b;
		}
		return p_a.used > p_b.used;
	}
};
} //namespace

uint64_t MemoryBudget::reclaim_pool(Pool p_pool, uint64_t p_wanted, Level p_max_level, uint64_t p_now_msec) {
	Vector<Consumer *> list;
	HashMap<Consumer *, Promise> pending;
	{
		MutexLock lock(mutex);
		list = consumers;
		pending = promises;
	}

	// What was promised earlier counts as given back, and those consumers are not asked again for now.
	uint64_t wanted = p_wanted;
	for (const KeyValue<Consumer *, Promise> &E : pending) {
		if (E.value.until_msec > p_now_msec) {
			wanted = wanted > E.value.bytes ? wanted - E.value.bytes : 0;
		}
	}

	LocalVector<ConsumerOrder> order;
	for (Consumer *consumer : list) {
		if (consumer->get_pool() != p_pool) {
			continue;
		}
		HashMap<Consumer *, Promise>::Iterator it = pending.find(consumer);
		if (it && it->value.until_msec > p_now_msec) {
			continue;
		}
		order.push_back({ consumer->get_last_use_msec(), consumer->get_used_bytes(), consumer });
	}
	SortArray<ConsumerOrder, ConsumerOrderComparator> sorter;
	sorter.sort(order.ptr(), order.size());

	uint64_t given = p_wanted - MIN(wanted, p_wanted);
	for (int level = 0; level <= int(p_max_level) && wanted > 0; level++) {
		for (const ConsumerOrder &entry : order) {
			if (wanted == 0) {
				break;
			}
			const Reclaim r = entry.consumer->reclaim(wanted, Level(level), p_now_msec);
			const uint64_t got = r.freed + r.promised;
			wanted = wanted > got ? wanted - got : 0;
			given += got;
			if (r.promised > 0) {
				MutexLock lock(mutex);
				Promise &promise = promises[entry.consumer];
				promise.bytes = r.promised;
				promise.until_msec = p_now_msec + PROMISE_MSEC;
			}
		}
	}
	return given;
}

void MemoryBudget::update(uint64_t p_now_msec) {
	// A clock that went back (or a caller that passes its own time) must not block the update until it catches up.
	if (p_now_msec >= last_update_msec && p_now_msec < last_update_msec + UPDATE_INTERVAL_MSEC) {
		return;
	}
	last_update_msec = p_now_msec;

	Settings settings = load_settings();
	if (settings.vram_from_driver && settings.budget_bytes[POOL_VRAM] == 0) {
		// An explicit vram_mb wins. The driver's number changes while other programs use the GPU, so it is read every update.
#ifdef RD_ENABLED
		// Builds without a RenderingDevice (web) have no driver budget: it stays 0.
		const RenderingDevice *rd = RenderingDevice::get_singleton();
		if (rd != nullptr) {
			settings.budget_bytes[POOL_VRAM] = get_vram_budget_from_driver(rd->get_device_memory_budget());
		}
#endif
	}
	for (int p = 0; p < POOL_MAX; p++) {
		budget_bytes[p].store(settings.budget_bytes[p], std::memory_order_relaxed);
	}
	if (settings.budget_bytes[POOL_VRAM] == 0 && settings.budget_bytes[POOL_RAM] == 0) {
		others_vram_bytes.store(0, std::memory_order_relaxed);
		return;
	}

	Level max_level = LEVEL_CACHE;
	if (settings.unload_idle) {
		max_level = LEVEL_IDLE;
	}
	if (settings.allow_quality_loss) {
		max_level = LEVEL_QUALITY;
	}

	const uint64_t vram_used = get_used_bytes(POOL_VRAM);
	others_vram_bytes.store(vram_used, std::memory_order_relaxed);
	if (settings.budget_bytes[POOL_VRAM] > 0) {
		// The consumers keep at least half of the budget; above that they only get what streaming does not hold.
		const uint64_t budget = settings.budget_bytes[POOL_VRAM];
		// Streaming that is still shrinking counts with the size it shrinks to.
		const uint64_t streaming = MIN(streaming_used_bytes.load(std::memory_order_relaxed), streaming_target_bytes.load(std::memory_order_relaxed));
		const uint64_t allowed = MAX(budget > streaming ? budget - streaming : 0, budget / 2);
		if (vram_used > allowed) {
			reclaim_pool(POOL_VRAM, vram_used - allowed, max_level, p_now_msec);
		}
	}
	if (settings.budget_bytes[POOL_RAM] > 0) {
		const uint64_t ram_used = get_used_bytes(POOL_RAM);
		if (ram_used > settings.budget_bytes[POOL_RAM]) {
			reclaim_pool(POOL_RAM, ram_used - settings.budget_bytes[POOL_RAM], max_level, p_now_msec);
		}
	}
}

String MemoryBudget::get_report() {
	Vector<Consumer *> list;
	{
		MutexLock lock(mutex);
		list = consumers;
	}
	String report;
	for (Consumer *consumer : list) {
		report += vformat("%s (%s): %s\n", consumer->get_name(), consumer->get_pool() == POOL_VRAM ? "VRAM" : "RAM", String::humanize_size(consumer->get_used_bytes()));
	}
	report += vformat("texture streaming (VRAM): %s\n", String::humanize_size(streaming_used_bytes.load(std::memory_order_relaxed)));
	return report;
}
