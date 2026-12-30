/**************************************************************************/
/*  memory_budget.h                                                       */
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

#include "core/os/mutex.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

#include <atomic>

// Godot-Noa: one place that knows how much memory the parts of the engine hold by choice and can ask them to give
// some back. Design and rules: docs/godot-noa/MEMORY_BUDGET.md.
//
// - Nothing happens while no budget is set (godot_noa/memory/budget/vram_mb and ram_mb are 0).
// - A pool is over budget when its consumers hold more than the budget. Consumers are asked to give back what they can,
//   level by level: CACHE (rebuildable copies, always allowed, same result), IDLE (resources that can be loaded again,
//   only with unload_idle), QUALITY (visible loss, only with allow_quality_loss). Inside a level the consumer used
//   longest ago goes first.
// - Texture streaming is not a callback consumer: it publishes the bytes it holds with atomics and asks for its share
//   (get_streaming_budget_bytes()), so the registry never waits for its threads.
class MemoryBudget {
public:
	enum Pool {
		POOL_VRAM,
		POOL_RAM,
		POOL_MAX,
	};

	enum Level {
		LEVEL_CACHE,
		LEVEL_IDLE,
		LEVEL_QUALITY,
		LEVEL_MAX,
	};

	struct Reclaim {
		uint64_t freed = 0; // Bytes given back now.
		uint64_t promised = 0; // Bytes that will be given back soon (for example by a loader thread). Not asked for again meanwhile.
	};

	struct Settings {
		uint64_t budget_bytes[POOL_MAX] = { 0, 0 }; // 0 = no budget.
		bool unload_idle = false;
		uint32_t idle_seconds = 30;
		bool allow_quality_loss = false;
		// Take the VRAM budget from the driver while `vram_mb` is 0 (needs Vulkan; VK_EXT_memory_budget).
		bool vram_from_driver = false;
	};

	class Consumer {
	public:
		virtual ~Consumer() {}
		virtual String get_name() const = 0;
		virtual Pool get_pool() const = 0;
		// Bytes held now. Called on the main thread.
		virtual uint64_t get_used_bytes() const = 0;
		// Pull instead of a touch() call on every use: when was it used last (OS ticks in msec)? 0 = unknown, asked last.
		virtual uint64_t get_last_use_msec() const { return 0; }
		// Called on the main thread when the pool is over budget. Give back up to p_wanted bytes, only what belongs to p_level.
		virtual Reclaim reclaim(uint64_t p_wanted, Level p_level, uint64_t p_now_msec) = 0;
	};

private:
	struct Promise {
		uint64_t bytes = 0;
		uint64_t until_msec = 0;
	};

	static BinaryMutex mutex;
	static Vector<Consumer *> consumers;
	static HashMap<Consumer *, Promise> promises;
	static uint64_t last_update_msec;
	static std::atomic<uint64_t> budget_bytes[POOL_MAX];
	static std::atomic<uint64_t> others_vram_bytes;
	static std::atomic<uint64_t> streaming_used_bytes;
	static std::atomic<uint64_t> streaming_target_bytes;

public:
	static constexpr uint64_t UPDATE_INTERVAL_MSEC = 250;
	static constexpr uint64_t PROMISE_MSEC = 2000;

	static void register_settings();
	static Settings load_settings();

	// The share of the driver's budget (what the OS lets this process use of the largest device-local heap) that is used as
	// the VRAM budget. The rest stays free for what is not tracked here (swapchain, render targets, driver internals).
	// Returns 0 when the driver reports nothing.
	static uint64_t get_vram_budget_from_driver(uint64_t p_driver_budget_bytes);

	static void register_consumer(Consumer *p_consumer);
	static void unregister_consumer(Consumer *p_consumer);

	// Main thread, every frame. Does nothing while no budget is set; looks at the pools at most every 250 ms.
	static void update(uint64_t p_now_msec);

	// One pass over a pool: asks consumers (level by level up to p_max_level) for p_wanted bytes. Returns the bytes
	// freed or promised. Also used by update() and the tests.
	static uint64_t reclaim_pool(Pool p_pool, uint64_t p_wanted, Level p_max_level, uint64_t p_now_msec);

	static uint64_t get_used_bytes(Pool p_pool);
	static uint64_t get_budget_bytes(Pool p_pool) { return budget_bytes[p_pool].load(std::memory_order_relaxed); }

	// Texture streaming (any thread, lock-free): publish what it holds, ask what it may hold.
	// p_used_bytes: what it holds now. p_target_bytes: what it is shrinking to (equal to p_used_bytes when it is not shrinking).
	// The difference counts as promised: other consumers are not asked to give back for bytes that streaming is already freeing.
	static void set_streaming_bytes(uint64_t p_used_bytes, uint64_t p_target_bytes) {
		streaming_used_bytes.store(p_used_bytes, std::memory_order_relaxed);
		streaming_target_bytes.store(p_target_bytes, std::memory_order_relaxed);
	}
	// The VRAM share of texture streaming: max(budget - what the other consumers hold, budget / 2). 0 = no shared budget.
	static uint64_t get_streaming_budget_bytes();

	static String get_report();
};
