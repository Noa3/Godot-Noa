/**************************************************************************/
/*  test_texture_memory_budget.cpp                                        */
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

TEST_FORCE_LINK(test_texture_memory_budget)

#include "servers/rendering/texture_memory_budget.h"

namespace TestTextureMemoryBudget {

static constexpr uint64_t MB = 1024 * 1024;

static void reset() {
	TextureMemoryBudget::set_streaming_state(0, 0);
	TextureMemoryBudget::set_external_bytes("a", 0);
	TextureMemoryBudget::set_external_bytes("b", 0);
}

TEST_CASE("[TextureMemoryBudget] Without a budget consumers are not limited") {
	reset();
	TextureMemoryBudget::set_external_bytes("a", 100 * MB);
	CHECK(TextureMemoryBudget::get_budget_bytes() == 0);
	CHECK(TextureMemoryBudget::get_external_room_bytes() == UINT64_MAX);
	CHECK(TextureMemoryBudget::get_external_excess_bytes() == 0);
	CHECK(TextureMemoryBudget::get_streaming_budget_bytes() == 0);
	reset();
}

TEST_CASE("[TextureMemoryBudget] Consumers add up and are counted as used") {
	reset();
	TextureMemoryBudget::set_streaming_state(512 * MB, 100 * MB);
	TextureMemoryBudget::set_external_bytes("a", 30 * MB);
	TextureMemoryBudget::set_external_bytes("b", 20 * MB);
	CHECK(TextureMemoryBudget::get_external_bytes() == 50 * MB);
	CHECK(TextureMemoryBudget::get_used_bytes() == 150 * MB);
	TextureMemoryBudget::set_external_bytes("a", 10 * MB); // A total, not a change.
	CHECK(TextureMemoryBudget::get_external_bytes() == 30 * MB);
	reset();
}

TEST_CASE("[TextureMemoryBudget] Free memory goes to the consumer, its half is guaranteed") {
	reset();
	TextureMemoryBudget::set_streaming_state(512 * MB, 100 * MB);
	CHECK(TextureMemoryBudget::get_external_room_bytes() == 412 * MB);

	// Streaming wants everything: the consumer still gets its half.
	TextureMemoryBudget::set_streaming_state(512 * MB, 512 * MB);
	CHECK(TextureMemoryBudget::get_external_room_bytes() == 256 * MB);

	// Above its half it only gets free memory.
	TextureMemoryBudget::set_external_bytes("a", 300 * MB);
	TextureMemoryBudget::set_streaming_state(512 * MB, 100 * MB);
	CHECK(TextureMemoryBudget::get_external_room_bytes() == 112 * MB);
	reset();
}

TEST_CASE("[TextureMemoryBudget] Streaming gives way first, down to half the budget") {
	reset();
	TextureMemoryBudget::set_streaming_state(512 * MB, 0);
	CHECK(TextureMemoryBudget::get_streaming_budget_bytes() == 512 * MB);
	TextureMemoryBudget::set_external_bytes("a", 100 * MB);
	CHECK(TextureMemoryBudget::get_streaming_budget_bytes() == 412 * MB);
	TextureMemoryBudget::set_external_bytes("a", 400 * MB);
	CHECK(TextureMemoryBudget::get_streaming_budget_bytes() == 256 * MB);
	reset();
}

TEST_CASE("[TextureMemoryBudget] A consumer only has to give back what is above its half and over the budget") {
	reset();
	TextureMemoryBudget::set_streaming_state(512 * MB, 256 * MB);
	TextureMemoryBudget::set_external_bytes("a", 200 * MB); // Below its half, total 456: fine.
	CHECK(TextureMemoryBudget::get_external_excess_bytes() == 0);
	TextureMemoryBudget::set_external_bytes("a", 300 * MB); // Total 556, 44 over, 44 above its half.
	CHECK(TextureMemoryBudget::get_external_excess_bytes() == 44 * MB);
	TextureMemoryBudget::set_streaming_state(512 * MB, 400 * MB); // Streaming did not shrink yet: 188 over, 44 above its half.
	CHECK(TextureMemoryBudget::get_external_excess_bytes() == 44 * MB);
	TextureMemoryBudget::set_external_bytes("a", 200 * MB); // Below its half: never has to give back.
	CHECK(TextureMemoryBudget::get_external_excess_bytes() == 0);
	reset();
}

} // namespace TestTextureMemoryBudget
