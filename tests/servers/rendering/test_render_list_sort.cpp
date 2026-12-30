/**************************************************************************/
/*  test_render_list_sort.cpp                                             */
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

TEST_FORCE_LINK(test_render_list_sort)

#include "core/math/random_pcg.h"
#include "core/templates/local_vector.h"
#include "servers/rendering/render_list_sort.h"

namespace TestRenderListSort {

struct Element {
	struct {
		uint64_t sort_key1;
		uint64_t sort_key2;
	} sort;
	uint32_t id;
};

static bool key_less(const Element *A, const Element *B) {
	return (A->sort.sort_key2 == B->sort.sort_key2) ? (A->sort.sort_key1 < B->sort.sort_key1) : (A->sort.sort_key2 < B->sort.sort_key2);
}

// Fills `count` elements with keys of the given shape, sorts them and checks order, permutation and that equal keys keep their order.
static void check(uint32_t p_count, int p_shape) {
	RandomPCG rng(1234 + p_count * 7 + p_shape);
	LocalVector<Element> storage;
	storage.resize(p_count);
	LocalVector<Element *> list;
	for (uint32_t i = 0; i < p_count; i++) {
		uint64_t r1 = (uint64_t(rng.rand()) << 32) | rng.rand();
		uint64_t r2 = (uint64_t(rng.rand()) << 32) | rng.rand();
		Element &e = storage[i];
		e.id = i;
		switch (p_shape) {
			case 0: // Fully random keys.
				e.sort.sort_key1 = r1;
				e.sort.sort_key2 = r2;
				break;
			case 1: // Few distinct keys, many ties.
				e.sort.sort_key1 = r1 % 7;
				e.sort.sort_key2 = r2 % 5;
				break;
			case 2: // All equal.
				e.sort.sort_key1 = 42;
				e.sort.sort_key2 = 42;
				break;
			default: // High bits set, a few varying bytes only.
				e.sort.sort_key1 = ~uint64_t(0) - (r1 % 3);
				e.sort.sort_key2 = (uint64_t(1) << 63) | (r2 % 4);
				break;
		}
		list.push_back(&e);
	}

	RenderListKeySort::sort(list.ptr(), list.size());

	LocalVector<uint32_t> seen;
	seen.resize(p_count);
	for (uint32_t i = 0; i < p_count; i++) {
		seen[i] = 0;
	}
	for (uint32_t i = 0; i < p_count; i++) {
		seen[list[i]->id]++;
		if (i > 0) {
			CHECK_FALSE(key_less(list[i], list[i - 1]));
			if (p_count >= 192 && !key_less(list[i - 1], list[i])) {
				// Equal keys: the radix path is stable.
				CHECK(list[i - 1]->id < list[i]->id);
			}
		}
	}
	for (uint32_t i = 0; i < p_count; i++) {
		CHECK(seen[i] == 1);
	}
}

TEST_CASE("[RenderListKeySort] Sorts by the 128 bit key") {
	for (uint32_t count : { 0u, 1u, 2u, 50u, 191u, 192u, 193u, 1000u, 20000u }) {
		for (int shape = 0; shape < 4; shape++) {
			check(count, shape);
		}
	}
}

} // namespace TestRenderListSort
