/**************************************************************************/
/*  bb_mesh_budget.cpp                                                    */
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

#include "bb_mesh_budget.h"

#include "core/os/thread.h"

BBMeshBudget *BBMeshBudget::singleton = nullptr;

void BBMeshBudget::create() {
	singleton = memnew(BBMeshBudget);
	MemoryBudget::register_consumer(singleton);
}

void BBMeshBudget::destroy() {
	if (singleton) {
		MemoryBudget::unregister_consumer(singleton);
		memdelete(singleton);
		singleton = nullptr;
	}
}

void BBMeshBudget::track(BBMeshData *p_data) {
	if (singleton) {
		MutexLock lock(singleton->mutex);
		singleton->list.push_back(p_data);
	}
}

void BBMeshBudget::untrack(BBMeshData *p_data) {
	if (singleton) {
		MutexLock lock(singleton->mutex);
		const int64_t index = singleton->list.find(p_data);
		if (index >= 0) {
			singleton->list.remove_at(index);
		}
	}
}

uint64_t BBMeshBudget::get_used_bytes() const {
	DEV_ASSERT(Thread::is_main_thread()); // The cache fields are read without a lock.
	MutexLock lock(const_cast<BBMeshBudget *>(this)->mutex);
	uint64_t total = 0;
	for (const BBMeshData *data : list) {
		total += data->get_cache_bytes();
	}
	return total;
}

uint64_t BBMeshBudget::get_last_use_msec() const {
	MutexLock lock(const_cast<BBMeshBudget *>(this)->mutex);
	uint64_t last = 0;
	for (const BBMeshData *data : list) {
		if (data->get_cache_bytes() > 0) {
			last = MAX(last, data->get_cache_last_use_msec());
		}
	}
	return last;
}

MemoryBudget::Reclaim BBMeshBudget::reclaim(uint64_t p_wanted, MemoryBudget::Level p_level, uint64_t p_now_msec) {
	DEV_ASSERT(Thread::is_main_thread()); // An instance may be creating its surface on the main thread; never clear in parallel.
	MemoryBudget::Reclaim result;
	if (p_level != MemoryBudget::LEVEL_CACHE) {
		return result;
	}
	MutexLock lock(mutex);
	// The cache that was not used for the longest time first.
	Vector<BBMeshData *> candidates;
	for (BBMeshData *data : list) {
		if (data->get_cache_bytes() > 0 && p_now_msec >= data->get_cache_last_use_msec() + MIN_IDLE_MSEC) {
			candidates.push_back(data);
		}
	}
	struct Older {
		bool operator()(const BBMeshData *p_a, const BBMeshData *p_b) const { return p_a->get_cache_last_use_msec() < p_b->get_cache_last_use_msec(); }
	};
	candidates.sort_custom<Older>();
	for (BBMeshData *data : candidates) {
		if (result.freed >= p_wanted) {
			break;
		}
		result.freed += data->clear_cache();
	}
	return result;
}
