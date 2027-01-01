/**************************************************************************/
/*  renderer_culling_debug.cpp                                            */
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

#include "renderer_culling_debug.h"

#ifdef DEBUG_ENABLED

void CullingDebug::set_config(const Config &p_config) {
	MutexLock lock(mutex);
	config = p_config;
	if (!config.freeze) {
		frozen_valid = false;
	}
	if (config.enabled) {
		enabled_flag.set();
	} else {
		enabled_flag.clear();
		// Nothing is collected any more, so do not keep the last frame around either.
		published = Snapshot();
		building = Snapshot();
		external_building.clear();
	}
}

CullingDebug::Config CullingDebug::get_config() const {
	MutexLock lock(mutex);
	return config;
}

bool CullingDebug::fetch(Snapshot &r_snapshot, uint64_t p_known_serial) const {
	MutexLock lock(mutex);
	if (published.serial == 0 || published.serial == p_known_serial) {
		return false;
	}
	r_snapshot = published;
	return true;
}

void CullingDebug::report_counter(const StringName &p_group, const StringName &p_reason, uint64_t p_count) {
	if (!enabled_flag.is_set()) {
		return;
	}
	MutexLock lock(mutex);
	for (External &E : external_building) {
		if (E.group == p_group && E.reason == p_reason) {
			E.count += p_count;
			return;
		}
	}
	External entry;
	entry.group = p_group;
	entry.reason = p_reason;
	entry.count = p_count;
	external_building.push_back(entry);
}

CullingDebug::Pass CullingDebug::begin_pass(RID p_viewport, const Transform3D &p_live_transform, const Projection &p_live_projection) {
	Pass pass;
	if (!enabled_flag.is_set()) {
		return pass;
	}
	MutexLock lock(mutex);
	if (!config.enabled || p_viewport != config.viewport) {
		return pass;
	}
	pass.active = true;
	pass.box_reason_mask = config.box_reason_mask;
	pass.depth_mip = config.depth_mip;
	if (config.freeze) {
		if (!frozen_valid) {
			// The camera of the first frame after freezing is the one that stays.
			frozen_valid = true;
			frozen_transform = p_live_transform;
			frozen_projection = p_live_projection;
		}
		pass.frozen = true;
		pass.cull_transform = frozen_transform;
		pass.cull_projection = frozen_projection;
	} else {
		frozen_valid = false;
		pass.cull_transform = p_live_transform;
		pass.cull_projection = p_live_projection;
	}
	building = Snapshot();
	pass_open = true;
	return pass;
}

void CullingDebug::merge_batch(Batch &r_batch) {
	MutexLock lock(mutex);
	if (!pass_open) {
		return;
	}
	building.counters.add(r_batch.counters);
	const uint32_t room = building.boxes.size() < MAX_BOXES ? MAX_BOXES - building.boxes.size() : 0;
	const uint32_t take = MIN(room, r_batch.boxes.size());
	for (uint32_t i = 0; i < take; i++) {
		building.boxes.push_back(r_batch.boxes[i]);
	}
	building.boxes_dropped += r_batch.boxes_dropped + (r_batch.boxes.size() - take);
}

void CullingDebug::set_depth_image(const Ref<Image> &p_image, int p_mip, int p_mip_count) {
	MutexLock lock(mutex);
	if (!pass_open) {
		return;
	}
	building.depth_image = p_image;
	building.depth_mip = p_mip;
	building.depth_mip_count = p_mip_count;
}

void CullingDebug::end_pass(const Pass &p_pass, uint64_t p_frame) {
	if (!p_pass.active) {
		return;
	}
	MutexLock lock(mutex);
	if (!pass_open) {
		return;
	}
	pass_open = false;
	building.serial = ++serial_counter;
	building.frame = p_frame;
	building.frozen = p_pass.frozen;
	building.cull_transform = p_pass.cull_transform;
	building.cull_projection = p_pass.cull_projection;
	building.external = external_building;
	external_building.clear();
	published = building;
}

CullingDebug::CullingDebug() {
	singleton = this;
}

CullingDebug::~CullingDebug() {
	singleton = nullptr;
}

#endif // DEBUG_ENABLED
