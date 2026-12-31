/**************************************************************************/
/*  virtual_shadow_static.cpp                                             */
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

#include "virtual_shadow_static.h"

#include "core/math/math_funcs.h"
#include "servers/rendering/virtual_shadow_pages.h"

void VirtualShadowStaticLayer::configure(uint32_t p_pool_pages, uint32_t p_slots) {
	slots.clear();
	slots.resize(p_slots);
	slot_of_physical.clear();
	slot_of_physical.resize(p_pool_pages);
	for (uint32_t i = 0; i < slot_of_physical.size(); i++) {
		slot_of_physical[i] = NO_SLOT;
	}
	grid_width = MAX(1u, uint32_t(Math::ceil(Math::sqrt(double(p_slots)))));
	used = 0;
}

void VirtualShadowStaticLayer::invalidate_all() {
	for (Slot &slot : slots) {
		slot.has_content = false;
	}
}

Vector2i VirtualShadowStaticLayer::get_texel(int32_t p_slot) const {
	return Vector2i(int32_t(uint32_t(p_slot) % grid_width), int32_t(uint32_t(p_slot) / grid_width)) * VirtualShadowPages::PAGE_TEXELS;
}

int32_t VirtualShadowStaticLayer::acquire(int32_t p_physical, int32_t p_level, int32_t p_x, int32_t p_y, uint64_t p_key, uint64_t p_frame, bool &r_has_content) {
	r_has_content = false;
	if (slots.is_empty() || p_physical < 0 || uint32_t(p_physical) >= slot_of_physical.size()) {
		return NO_SLOT;
	}
	int32_t index = slot_of_physical[p_physical];
	if (index != NO_SLOT) {
		Slot &slot = slots[index];
		if (slot.physical == p_physical && slot.level == p_level && slot.x == p_x && slot.y == p_y) {
			slot.last_used = p_frame;
			r_has_content = slot.has_content && slot.key == p_key;
			return index;
		}
		// The pool page holds another page now.
		slot_of_physical[p_physical] = NO_SLOT;
		slot.physical = -1;
		slot.has_content = false;
		used--;
	}

	// A free slot, else the one that was used longest ago (and not this frame: that page is drawn in this frame's passes).
	int32_t best = NO_SLOT;
	for (uint32_t i = 0; i < slots.size(); i++) {
		const Slot &slot = slots[i];
		if (slot.physical < 0) {
			best = int32_t(i);
			break;
		}
		if (slot.last_used < p_frame && (best == NO_SLOT || slot.last_used < slots[best].last_used)) {
			best = int32_t(i);
		}
	}
	if (best == NO_SLOT) {
		return NO_SLOT;
	}
	Slot &slot = slots[best];
	if (slot.physical >= 0) {
		slot_of_physical[slot.physical] = NO_SLOT;
	} else {
		used++;
	}
	slot.physical = p_physical;
	slot.level = p_level;
	slot.x = p_x;
	slot.y = p_y;
	slot.has_content = false;
	slot.last_used = p_frame;
	slot_of_physical[p_physical] = best;
	return best;
}

void VirtualShadowStaticLayer::set_content(int32_t p_slot, uint64_t p_key) {
	if (p_slot < 0 || uint32_t(p_slot) >= slots.size()) {
		return;
	}
	slots[p_slot].key = p_key;
	slots[p_slot].has_content = true;
}
