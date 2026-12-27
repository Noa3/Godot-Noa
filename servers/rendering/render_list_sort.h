/**************************************************************************/
/*  render_list_sort.h                                                    */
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

#include <cstdlib>

#include "core/os/memory.h"
#include "core/templates/local_vector.h"
#include "core/templates/sort_array.h"

// Sorts the elements of a render list (opaque, shadow, motion) by their 128 bit sort key: sort_key2 first, then
// sort_key1. All three renderers store the key as `element->sort.sort_key1` / `sort_key2`.
//
// The elements were sorted with an introsort that read the key through the element pointer in every comparison,
// which is a cache miss per comparison on big lists. This copies the keys next to the pointers once and sorts
// those copies with an LSD radix sort. Key bytes that are the same in every element are skipped, so a typical
// list needs only a few passes. The result is ordered by the key exactly as before; elements with equal keys keep
// their order (they draw the same thing, the old sort left their order unspecified).
class RenderListKeySort {
	struct Item {
		uint64_t key2;
		uint64_t key1;
		void *element;
	};

	template <typename T>
	struct Less {
		_FORCE_INLINE_ bool operator()(const T *A, const T *B) const {
			return (A->sort.sort_key2 == B->sort.sort_key2) ? (A->sort.sort_key1 < B->sort.sort_key1) : (A->sort.sort_key2 < B->sort.sort_key2);
		}
	};

	// Below this the introsort wins (no histograms to set up).
	static constexpr uint32_t RADIX_MIN_COUNT = 192;

	static _FORCE_INLINE_ uint32_t _digit(const Item &p_item, uint32_t p_byte) {
		return uint32_t((p_byte < 8 ? p_item.key1 >> (p_byte * 8) : p_item.key2 >> ((p_byte - 8) * 8)) & 0xFF);
	}

	static void _radix(Item *p_items, Item *p_scratch, uint32_t p_count);

public:
	template <typename T>
	static void sort(T **p_elements, uint32_t p_count) {
		if (p_count < RADIX_MIN_COUNT) {
			SortArray<T *, Less<T>> sorter;
			sorter.sort(p_elements, p_count);
			return;
		}
		// Rendering runs on one thread per renderer, thread_local keeps this safe if more than one render.
		thread_local LocalVector<Item> items;
		thread_local LocalVector<Item> scratch;
		items.resize(p_count);
		scratch.resize(p_count);
		// TEST ONLY (branch claude/sort-tie-test, never merge): GODOT_SORT_TIES=reverse feeds the sort in reverse
		// order, so surfaces with equal keys end up in the opposite order. A picture that changes with it depends
		// on the order of equal keys.
		static const bool reverse_ties = getenv("GODOT_SORT_TIES") != nullptr;
		for (uint32_t i = 0; i < p_count; i++) {
			const uint32_t src = reverse_ties ? p_count - 1 - i : i;
			const T *e = p_elements[src];
			items[i] = { e->sort.sort_key2, e->sort.sort_key1, (void *)p_elements[src] };
		}
		_radix(items.ptr(), scratch.ptr(), p_count);
		for (uint32_t i = 0; i < p_count; i++) {
			p_elements[i] = static_cast<T *>(items[i].element);
		}
	}
};

inline void RenderListKeySort::_radix(Item *p_items, Item *p_scratch, uint32_t p_count) {
	uint64_t or1 = 0, and1 = ~uint64_t(0), or2 = 0, and2 = ~uint64_t(0);
	for (uint32_t i = 0; i < p_count; i++) {
		or1 |= p_items[i].key1;
		and1 &= p_items[i].key1;
		or2 |= p_items[i].key2;
		and2 &= p_items[i].key2;
	}
	// Bytes that differ somewhere need a pass, the others are the same for every element.
	uint64_t varying1 = or1 ^ and1;
	uint64_t varying2 = or2 ^ and2;
	uint32_t passes[16];
	uint32_t pass_count = 0;
	for (uint32_t b = 0; b < 16; b++) {
		uint64_t v = b < 8 ? varying1 >> (b * 8) : varying2 >> ((b - 8) * 8);
		if (v & 0xFF) {
			passes[pass_count++] = b;
		}
	}
	if (pass_count == 0) {
		return;
	}

	uint32_t histogram[16][256] = {};
	for (uint32_t i = 0; i < p_count; i++) {
		for (uint32_t p = 0; p < pass_count; p++) {
			histogram[p][_digit(p_items[i], passes[p])]++;
		}
	}

	Item *src = p_items;
	Item *dst = p_scratch;
	for (uint32_t p = 0; p < pass_count; p++) {
		uint32_t offset[256];
		uint32_t sum = 0;
		for (uint32_t d = 0; d < 256; d++) {
			offset[d] = sum;
			sum += histogram[p][d];
		}
		const uint32_t byte = passes[p];
		for (uint32_t i = 0; i < p_count; i++) {
			dst[offset[_digit(src[i], byte)]++] = src[i];
		}
		SWAP(src, dst);
	}
	if (src != p_items) {
		memcpy(p_items, src, sizeof(Item) * p_count);
	}
}
