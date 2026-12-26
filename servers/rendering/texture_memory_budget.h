/**************************************************************************/
/*  texture_memory_budget.h                                               */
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
#include "core/string/string_name.h"
#include "core/templates/hash_map.h"

#include <atomic>

// Godot-Noa: one VRAM budget for everything that keeps textures in memory by choice, so a developer sets one
// number (rendering/textures/streaming/memory_budget_mb).
//
// - Texture streaming publishes the budget and how much its streamed textures use (only when it is built in).
// - Other parts (for example neural texture upscaling) report the bytes they hold as an "external consumer".
// - The rule when memory is short: each side keeps at least half of the budget. Above its half, a side only gets
//   what the other one does not use. Streaming gives way first, because it can drop a mip level quickly and by
//   itself: it fits its textures into max(budget - external, budget / 2). A consumer that holds more than half and
//   sees get_external_excess_bytes() > 0 has to release that many bytes.
//
// Lives in the servers so a consumer builds and works whether or not the texture_streaming module is in the build.
// Without streaming there is no budget (get_budget_bytes() is 0): the consumer then keeps to its own number.
// See docs/godot-noa/TEXTURE_STREAMING.md. All methods are thread-safe.
class TextureMemoryBudget {
	static BinaryMutex mutex;
	static HashMap<StringName, uint64_t> consumers;
	static std::atomic<uint64_t> external_bytes;
	static std::atomic<uint64_t> budget_bytes;
	static std::atomic<uint64_t> streamed_bytes;

public:
	// For consumers: report the bytes you hold now (the total, not a change). 0 removes the entry.
	static void set_external_bytes(const StringName &p_consumer, uint64_t p_bytes);
	static uint64_t get_external_bytes();

	// For the streaming module: publish the budget (0 = no budget) and the bytes of the streamed textures.
	static void set_streaming_state(uint64_t p_budget_bytes, uint64_t p_streamed_bytes);

	static uint64_t get_budget_bytes();
	static uint64_t get_streamed_bytes();
	// Streamed plus external bytes.
	static uint64_t get_used_bytes();

	// How many more bytes an external consumer may take now. UINT64_MAX when there is no budget.
	static uint64_t get_external_room_bytes();
	// How many bytes an external consumer has to give back. 0 when there is no budget or nothing is wrong.
	static uint64_t get_external_excess_bytes();
	// What streaming may use for its textures: max(budget - external, budget / 2). 0 when there is no budget.
	static uint64_t get_streaming_budget_bytes();
};
