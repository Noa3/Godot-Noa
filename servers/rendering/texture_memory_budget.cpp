/**************************************************************************/
/*  texture_memory_budget.cpp                                             */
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

#include "texture_memory_budget.h"

BinaryMutex TextureMemoryBudget::mutex;
HashMap<StringName, uint64_t> TextureMemoryBudget::consumers;
std::atomic<uint64_t> TextureMemoryBudget::external_bytes{ 0 };
std::atomic<uint64_t> TextureMemoryBudget::budget_bytes{ 0 };
std::atomic<uint64_t> TextureMemoryBudget::streamed_bytes{ 0 };

void TextureMemoryBudget::set_external_bytes(const StringName &p_consumer, uint64_t p_bytes) {
	MutexLock lock(mutex);
	if (p_bytes == 0) {
		consumers.erase(p_consumer);
	} else {
		consumers[p_consumer] = p_bytes;
	}
	uint64_t total = 0;
	for (const KeyValue<StringName, uint64_t> &kv : consumers) {
		total += kv.value;
	}
	external_bytes.store(total, std::memory_order_relaxed);
}

uint64_t TextureMemoryBudget::get_external_bytes() {
	return external_bytes.load(std::memory_order_relaxed);
}

void TextureMemoryBudget::set_streaming_state(uint64_t p_budget_bytes, uint64_t p_streamed_bytes) {
	budget_bytes.store(p_budget_bytes, std::memory_order_relaxed);
	streamed_bytes.store(p_streamed_bytes, std::memory_order_relaxed);
}

uint64_t TextureMemoryBudget::get_budget_bytes() {
	return budget_bytes.load(std::memory_order_relaxed);
}

uint64_t TextureMemoryBudget::get_streamed_bytes() {
	return streamed_bytes.load(std::memory_order_relaxed);
}

uint64_t TextureMemoryBudget::get_used_bytes() {
	return get_streamed_bytes() + get_external_bytes();
}

uint64_t TextureMemoryBudget::get_external_room_bytes() {
	const uint64_t budget = get_budget_bytes();
	if (budget == 0) {
		return UINT64_MAX;
	}
	const uint64_t external = get_external_bytes();
	const uint64_t used = get_used_bytes();
	const uint64_t own_share = budget / 2;
	// Up to its half a consumer may take memory even if streaming has to shrink for it; above that only free memory.
	const uint64_t from_share = own_share > external ? own_share - external : 0;
	const uint64_t from_free = budget > used ? budget - used : 0;
	return MAX(from_share, from_free);
}

uint64_t TextureMemoryBudget::get_external_excess_bytes() {
	const uint64_t budget = get_budget_bytes();
	if (budget == 0) {
		return 0;
	}
	const uint64_t external = get_external_bytes();
	const uint64_t used = get_used_bytes();
	const uint64_t own_share = budget / 2;
	const uint64_t over_budget = used > budget ? used - budget : 0;
	const uint64_t above_share = external > own_share ? external - own_share : 0;
	return MIN(over_budget, above_share);
}

uint64_t TextureMemoryBudget::get_streaming_budget_bytes() {
	const uint64_t budget = get_budget_bytes();
	if (budget == 0) {
		return 0;
	}
	const uint64_t external = get_external_bytes();
	return MAX(budget > external ? budget - external : 0, budget / 2);
}
