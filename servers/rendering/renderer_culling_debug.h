/**************************************************************************/
/*  renderer_culling_debug.h                                              */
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

#ifdef DEBUG_ENABLED

#include "core/io/image.h"
#include "core/math/projection.h"
#include "core/math/transform_3d.h"
#include "core/os/mutex.h"
#include "core/string/string_name.h"
#include "core/templates/local_vector.h"
#include "core/templates/rid.h"
#include "core/templates/safe_refcount.h"

// Godot-Noa: the data behind the culling view of the Frame Debugger (docs/godot-noa/CULLING_VIEW.md).
//
// The renderer culls in RendererSceneCull::_scene_cull. While the culling view is switched on, that function notes for every
// geometry instance that it threw out the reason (and optionally its bounding box), and this class collects the counts. It also
// holds the frozen culling camera. Editor and debug builds only: in a release template this file is empty and the culling code
// is exactly the code of an engine without it. The Frame Debugger module (modules/frame_debugger) draws and sends the result.
//
// Threads: the renderer fills it on the rendering thread (and on culling worker threads, once per batch), the module reads it
// on the main thread. Everything is behind one mutex that is taken a few times per frame, never per instance.
class CullingDebug {
public:
	// Why a geometry instance was not drawn. The numbers stay as they are (scripts and the editor use them). The order of the
	// tests in the renderer: layer, room, outside of the view, far plane, visibility range, too small, occluded.
	enum Reason : uint8_t {
		REASON_LAYER, // The camera's cull mask does not contain the object's layer.
		REASON_ROOM, // Hidden by room culling or by instance_set_cull_hidden().
		REASON_FRUSTUM, // Outside of the left, right, top, bottom or near plane.
		REASON_FAR_PLANE, // Behind the far plane of the camera.
		REASON_VISIBILITY_RANGE, // visibility_range_begin/end or a visibility parent.
		REASON_SMALL, // Smaller than rendering/limits/small_object_culling/min_pixels.
		REASON_OCCLUSION, // Behind an occluder (CPU occlusion culling).
		REASON_MAX,
	};

	// Boxes that are kept per frame. More are counted but not kept.
	static constexpr uint32_t MAX_BOXES = 20000;

	struct Box {
		float bounds[6]; // Minimum x, y, z, then maximum x, y, z (world space).
		uint8_t reason;
	};

	struct Counters {
		uint32_t geometry = 0; // Geometry instances looked at (meshes, multimeshes, particles; not shadow-only ones).
		uint32_t drawn = 0; // Of those, the ones that went on to be drawn.
		uint32_t hidden[REASON_MAX] = {};

		void add(const Counters &p_other) {
			geometry += p_other.geometry;
			drawn += p_other.drawn;
			for (uint32_t i = 0; i < REASON_MAX; i++) {
				hidden[i] += p_other.hidden[i];
			}
		}
	};

	// Counts of other culling systems (for example the GPU culling of BBMesh, in clusters), under their own group and reason name.
	// They are added up per frame with report_counter() and sent to the editor as they are.
	struct External {
		StringName group;
		StringName reason;
		uint64_t count = 0;
	};

	// What one call of _scene_cull (one culling batch) found. Merged into the frame with merge_batch().
	struct Batch {
		Counters counters;
		LocalVector<Box> boxes;
		uint32_t boxes_dropped = 0;
	};

	// The result of one camera render of the watched viewport.
	struct Snapshot {
		uint64_t serial = 0; // Grows with every published frame, 0 = nothing yet.
		uint64_t frame = 0;
		Counters counters;
		LocalVector<Box> boxes;
		uint32_t boxes_dropped = 0;
		LocalVector<External> external;
		bool frozen = false;
		Transform3D cull_transform; // The camera that was used for culling (the frozen one while frozen).
		Projection cull_projection;
		Ref<Image> depth_image; // A mip of the CPU occlusion buffer, when one was asked for.
		int depth_mip = -1;
		int depth_mip_count = 0;
	};

	struct Config {
		bool enabled = false;
		RID viewport;
		uint32_t box_reason_mask = 0; // Reasons whose boxes are kept. 0 = no boxes.
		bool freeze = false;
		int depth_mip = -1; // -1 = no picture of the occlusion buffer.
	};

	// What the renderer does for one camera render. Made by begin_pass() and read without the lock.
	struct Pass {
		bool active = false;
		uint32_t box_reason_mask = 0;
		bool frozen = false;
		Transform3D cull_transform;
		Projection cull_projection;
		int depth_mip = -1;
	};

private:
	static inline CullingDebug *singleton = nullptr;

	mutable Mutex mutex;
	Config config;
	bool frozen_valid = false;
	Transform3D frozen_transform;
	Projection frozen_projection;
	bool pass_open = false;
	Snapshot building;
	Snapshot published;
	LocalVector<External> external_building;
	SafeFlag enabled_flag;
	uint64_t serial_counter = 0;
	// The instances of the view itself (boxes, frustum). They are drawn with culling off and must not be counted.
	SafeNumeric<uint64_t> overlay_ids[2];

public:
	static CullingDebug *get_singleton() { return singleton; }

	// Main thread.
	void set_config(const Config &p_config);
	Config get_config() const;
	// Copies the last published frame into r_snapshot. Returns false when there is nothing newer than p_known_serial.
	bool fetch(Snapshot &r_snapshot, uint64_t p_known_serial) const;

	// Anywhere: cheap test for code that reports counters (no lock).
	bool is_enabled() const { return enabled_flag.is_set(); }
	void report_counter(const StringName &p_group, const StringName &p_reason, uint64_t p_count);
	void set_overlay_instance(int p_slot, RID p_instance) { overlay_ids[p_slot].set(p_instance.get_id()); }
	bool is_overlay_instance(RID p_instance) const {
		const uint64_t id = p_instance.get_id();
		return id != 0 && (overlay_ids[0].get() == id || overlay_ids[1].get() == id);
	}

	// Rendering thread. begin_pass() returns an inactive Pass when the culling view is off or p_viewport is not the watched one.
	Pass begin_pass(RID p_viewport, const Transform3D &p_live_transform, const Projection &p_live_projection);
	void merge_batch(Batch &r_batch);
	void set_depth_image(const Ref<Image> &p_image, int p_mip, int p_mip_count);
	void end_pass(const Pass &p_pass, uint64_t p_frame);

	CullingDebug();
	~CullingDebug();
};

#endif // DEBUG_ENABLED
