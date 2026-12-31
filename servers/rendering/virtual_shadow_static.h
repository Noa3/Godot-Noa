/**************************************************************************/
/*  virtual_shadow_static.h                                               */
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

#include "core/math/vector2i.h"
#include "core/templates/local_vector.h"

// Godot-Noa: the static layer of the sun's virtual shadow map (design: docs/godot-noa/VIRTUAL_SHADOW_MAPS.md, stage 6).
// A page that holds casters that stand still and casters that move would be drawn from scratch every frame. Its still part is
// kept instead in a slot of a second, smaller texture (the layer); the page is then made by copying the slot back and drawing
// only the casters that move. Slots belong to physical pages of the pool and are taken from the page that used one longest
// ago when they run out; a page without a slot is drawn the old way. No graphics API in here.
class VirtualShadowStaticLayer {
public:
	static constexpr int32_t NO_SLOT = -1;

private:
	struct Slot {
		int32_t physical = -1; // The pool page that owns the slot, -1: free.
		int32_t level = 0;
		int32_t x = 0;
		int32_t y = 0;
		uint64_t key = 0; // What the slot holds, valid only with has_content.
		bool has_content = false;
		uint64_t last_used = 0;
	};

	LocalVector<Slot> slots;
	LocalVector<int32_t> slot_of_physical; // Per pool page, NO_SLOT if it has none.
	uint32_t grid_width = 1;
	uint32_t used = 0;

public:
	// Forgets everything; p_slots may be 0 (no layer).
	void configure(uint32_t p_pool_pages, uint32_t p_slots);
	// The content of all slots is no good (the sun turned, the levels moved), the slots stay with their pages.
	void invalidate_all();

	uint32_t get_slot_count() const { return slots.size(); }
	uint32_t get_used() const { return used; }
	// The layer is one texture with slots in rows: this many per row, and the texel of a slot's corner (page texels).
	uint32_t get_grid_width() const { return grid_width; }
	Vector2i get_texel(int32_t p_slot) const;

	// A page of the pool wants a slot for its still casters, whose state is p_key. Returns the slot, or NO_SLOT if all are
	// taken by pages used this frame. r_has_content: the slot holds p_key already (copy it back); otherwise draw the still casters,
	// copy them to the slot and call set_content().
	int32_t acquire(int32_t p_physical, int32_t p_level, int32_t p_x, int32_t p_y, uint64_t p_key, uint64_t p_frame, bool &r_has_content);
	void set_content(int32_t p_slot, uint64_t p_key);
};
