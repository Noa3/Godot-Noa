/**************************************************************************/
/*  renderer_scene_occlusion_cull.h                                       */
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

#include "core/io/image.h"
#include "core/math/projection.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"
#include "core/variant/dictionary.h"
#include "servers/rendering/rendering_server_enums.h"

#include <cfloat> // FLT_MIN, FLT_MAX

// Watches the cost and the benefit of occlusion culling for one viewport and
// switches it off for a while when it does not pay for itself.
// It only ever skips work (the result is "nothing is occluded"), so it can
// never make an object disappear that would be visible without it.
class OcclusionCullGuard {
public:
	enum State {
		STATE_OFF, // Guard disabled in the project settings, plain Godot behavior.
		STATE_ACTIVE, // Occlusion culling is running and being measured.
		STATE_PAUSED, // Occlusion culling is switched off, a retry is scheduled.
		STATE_NO_OCCLUDERS, // The scenario has no occluders, nothing to compute.
	};

	enum Reason {
		REASON_NONE,
		REASON_TOO_EXPENSIVE, // Cost per frame above the hard limit.
		REASON_NOT_WORTH, // Estimated saving smaller than the cost.
	};

	struct Settings {
		bool enabled = true;
		float max_cost_ms = 3.0f;
		float saved_cost_per_object_us = 8.0f;
		float retry_seconds = 5.0f;

		static Settings load();
	};

	// Rough CPU cost of one occlusion test in the culling loop in microseconds, for objects that turn out to be visible (they need the most samples). Measured with tests/occlusion_guard.
	static constexpr float TEST_COST_US = 0.5f;
	static constexpr uint32_t WINDOW_FRAMES = 30;
	static constexpr float MAX_BACKOFF_FACTOR = 12.0f;

private:
	State state = STATE_ACTIVE;
	Reason reason = REASON_NONE;

	// Filled by the culling threads.
	mutable SafeNumeric<uint32_t> frame_tested;
	mutable SafeNumeric<uint32_t> frame_culled;

	uint32_t window_frames = 0;
	uint64_t window_update_us = 0;
	uint64_t window_tested = 0;
	uint64_t window_culled = 0;

	bool ran_last_frame = false;
	uint64_t last_update_us = 0;
	uint64_t resume_at_msec = 0;
	float backoff = 1.0f;
	uint32_t pause_count = 0;
	bool no_occluders = false;

	// Last evaluated window, for the info dictionary.
	float info_cost_us = 0.0f;
	float info_saving_us = 0.0f;
	float info_tested = 0.0f;
	float info_culled = 0.0f;

	void _evaluate(const Settings &p_settings);

public:
	OcclusionCullGuard() {}
	// Buffers are kept by value in hash maps, so the guard has to be copyable. The counters of the culling threads are not copied.
	OcclusionCullGuard(const OcclusionCullGuard &p_other) { *this = p_other; }
	OcclusionCullGuard &operator=(const OcclusionCullGuard &p_other) {
		state = p_other.state;
		reason = p_other.reason;
		window_frames = p_other.window_frames;
		window_update_us = p_other.window_update_us;
		window_tested = p_other.window_tested;
		window_culled = p_other.window_culled;
		ran_last_frame = p_other.ran_last_frame;
		last_update_us = p_other.last_update_us;
		resume_at_msec = p_other.resume_at_msec;
		backoff = p_other.backoff;
		pause_count = p_other.pause_count;
		no_occluders = p_other.no_occluders;
		info_cost_us = p_other.info_cost_us;
		info_saving_us = p_other.info_saving_us;
		info_tested = p_other.info_tested;
		info_culled = p_other.info_culled;
		return *this;
	}

	// Returns true when the occlusion buffer should be updated and used this frame.
	bool begin_frame(const Settings &p_settings, uint64_t p_now_msec);
	void end_update(uint64_t p_usec);
	void set_no_occluders(bool p_none) { no_occluders = p_none; }

	// Called by the culling threads once per batch.
	void add_cull_result(uint32_t p_tested, uint32_t p_culled) const {
		frame_tested.add(p_tested);
		frame_culled.add(p_culled);
	}

	_FORCE_INLINE_ bool is_suspended() const { return state == STATE_PAUSED || state == STATE_NO_OCCLUDERS; }
	State get_state() const { return state; }
	Dictionary get_info() const;
};

class RendererSceneOcclusionCull {
protected:
	static RendererSceneOcclusionCull *singleton;

public:
	class HZBuffer {
	protected:
		LocalVector<float> data;
		LocalVector<Size2i> sizes;
		LocalVector<float *> mips;

		RID debug_texture;
		Ref<Image> debug_image;
		PackedByteArray debug_data;
		float debug_tex_range = 0.0f;

		uint64_t occlusion_frame = 0;
		Size2i occlusion_buffer_size;
		bool occluders_present = true;

		_FORCE_INLINE_ bool _is_occluded(const real_t p_bounds[6], const Vector3 &p_cam_position, const Transform3D &p_cam_inv_transform, const Projection &p_cam_projection, real_t p_near, bool p_is_orthogonal) const {
			if (is_empty() || !occluders_present) {
				return false;
			}

			Vector3 closest_point = p_cam_position.clamp(Vector3(p_bounds[0], p_bounds[1], p_bounds[2]), Vector3(p_bounds[3], p_bounds[4], p_bounds[5]));

			if (closest_point == p_cam_position) {
				return false;
			}

			Vector3 closest_point_view = p_cam_inv_transform.xform(closest_point);
			if (closest_point_view.z > -p_near) {
				return false;
			}

			// Force distance calculation to use double precision to avoid floating-point overflow for distant objects.
			closest_point = closest_point - p_cam_position;
			float min_depth = Math::sqrt((double)closest_point.x * (double)closest_point.x + (double)closest_point.y * (double)closest_point.y + (double)closest_point.z * (double)closest_point.z);

			Vector2 rect_min = Vector2(FLT_MAX, FLT_MAX);
			Vector2 rect_max = Vector2(FLT_MIN, FLT_MIN);

			for (int j = 0; j < 8; j++) {
				// Bitmask to cycle through the corners of the AABB.
				Vector3 corner = Vector3(
						j & 4 ? p_bounds[0] : p_bounds[3],
						j & 2 ? p_bounds[1] : p_bounds[4],
						j & 1 ? p_bounds[2] : p_bounds[5]);
				Vector3 view = p_cam_inv_transform.xform(corner);

				// When using an orthogonal camera, the closest point of an AABB to the camera is guaranteed to be a corner.
				if (p_is_orthogonal) {
					min_depth = MIN(min_depth, -view.z);
				}

				Vector3 projected = p_cam_projection.xform(view);

				if (-view.z < 0.0) {
					rect_min = Vector2(0.0f, 0.0f);
					rect_max = Vector2(1.0f, 1.0f);
					break;
				}

				Vector2 normalized = Vector2(projected.x * 0.5f + 0.5f, projected.y * 0.5f + 0.5f);
				rect_min = rect_min.min(normalized);
				rect_max = rect_max.max(normalized);
			}

			rect_max = rect_max.minf(1);
			rect_min = rect_min.maxf(0);

			int mip_count = mips.size();

			Vector2 screen_diagonal = (rect_max - rect_min) * sizes[0];
			float size = MAX(screen_diagonal.x, screen_diagonal.y);
			float l = Math::ceil(Math::log2(size));
			int lod = CLAMP(l, 0, mip_count - 1);

			const int max_samples = 512;
			int sample_count = 0;
			bool visible = true;

			for (; lod >= 0; lod--) {
				int w = sizes[lod].x;
				int h = sizes[lod].y;

				int minx = CLAMP(rect_min.x * w - 1, 0, w - 1);
				int maxx = CLAMP(rect_max.x * w + 1, 0, w - 1);

				int miny = CLAMP(rect_min.y * h - 1, 0, h - 1);
				int maxy = CLAMP(rect_max.y * h + 1, 0, h - 1);

				sample_count += (maxx - minx + 1) * (maxy - miny + 1);

				if (sample_count > max_samples) {
					return false;
				}

				visible = false;
				for (int y = miny; y <= maxy; y++) {
					for (int x = minx; x <= maxx; x++) {
						float depth = mips[lod][y * w + x];
						if (depth > min_depth) {
							visible = true;
							break;
						}
					}
					if (visible) {
						break;
					}
				}

				if (!visible) {
					return true;
				}
			}

			return !visible;
		}

	public:
		static bool occlusion_jitter_enabled;

		OcclusionCullGuard guard;

		// False when the scenario has no occluders: nothing can be occluded and the buffer is not computed.
		void set_occluders_present(bool p_present) {
			occluders_present = p_present;
			guard.set_no_occluders(!p_present);
		}
		bool has_occluders() const { return occluders_present; }

		_FORCE_INLINE_ bool is_empty() const {
			return sizes.is_empty();
		}

		virtual void clear();
		virtual void resize(const Size2i &p_size);

		void update_mips();

		// Thin wrapper around _is_occluded(),
		// allowing occlusion timers to delay the disappearance
		// of objects to prevent flickering when using jittering.
		_FORCE_INLINE_ bool is_occluded(const real_t p_bounds[6], const Vector3 &p_cam_position, const Transform3D &p_cam_inv_transform, const Projection &p_cam_projection, real_t p_near, bool p_is_orthogonal, uint64_t &r_occlusion_timeout) const {
			bool occluded = _is_occluded(p_bounds, p_cam_position, p_cam_inv_transform, p_cam_projection, p_near, p_is_orthogonal);

			// Special case, temporal jitter disabled,
			// so we don't use occlusion timers.
			if (!occlusion_jitter_enabled) {
				return occluded;
			}

			if (!occluded) {
//#define DEBUG_RASTER_OCCLUSION_JITTER
#ifdef DEBUG_RASTER_OCCLUSION_JITTER
				r_occlusion_timeout = occlusion_frame + 1;
#else
				r_occlusion_timeout = occlusion_frame + 9;
#endif
			} else if (r_occlusion_timeout) {
				// Regular timeout, allow occlusion culling
				// to proceed as normal after the delay.
				if (occlusion_frame >= r_occlusion_timeout) {
					r_occlusion_timeout = 0;
				}
			}

			return occluded && !r_occlusion_timeout;
		}

		RID get_debug_texture();
		const Size2i &get_occlusion_buffer_size() const { return occlusion_buffer_size; }

#ifdef DEBUG_ENABLED
		// Godot-Noa: a picture of one mip of the buffer for the culling view of the Frame Debugger. The buffer holds distances from
		// the camera; near is dark, far and empty (nothing drawn there) is white. p_range is the distance shown as white.
		int get_mip_count() const { return mips.size(); }
		Ref<Image> make_debug_image(int p_mip, float p_range) const;
#endif

		virtual ~HZBuffer() {}
	};

	static RendererSceneOcclusionCull *get_singleton() { return singleton; }

	void _print_warning() {
		WARN_PRINT_ONCE("Occlusion culling is disabled at build-time.");
	}

	virtual bool is_occluder(RID p_rid) { return false; }
	virtual RID occluder_allocate() { return RID(); }
	virtual void occluder_initialize(RID p_occluder) {}
	virtual void free_occluder(RID p_occluder) { _print_warning(); }
	virtual void occluder_set_mesh(RID p_occluder, const PackedVector3Array &p_vertices, const PackedInt32Array &p_indices) { _print_warning(); }

	virtual void add_scenario(RID p_scenario) {}
	virtual void remove_scenario(RID p_scenario) {}
	virtual void scenario_set_instance(RID p_scenario, RID p_instance, RID p_occluder, const Transform3D &p_xform, bool p_enabled) { _print_warning(); }
	virtual void scenario_remove_instance(RID p_scenario, RID p_instance) { _print_warning(); }

	virtual void add_buffer(RID p_buffer) { _print_warning(); }
	virtual void remove_buffer(RID p_buffer) { _print_warning(); }
	virtual HZBuffer *buffer_get_ptr(RID p_buffer) {
		return nullptr;
	}
	virtual void buffer_set_scenario(RID p_buffer, RID p_scenario) { _print_warning(); }
	virtual void buffer_set_size(RID p_buffer, const Vector2i &p_size) { _print_warning(); }
	virtual void buffer_update(RID p_buffer, const Transform3D &p_cam_transform, const Projection &p_cam_projection, bool p_cam_orthogonal) {}

	virtual RID buffer_get_debug_texture(RID p_buffer) {
		_print_warning();
		return RID();
	}

	virtual void set_build_quality(RSE::ViewportOcclusionCullingBuildQuality p_quality) {}

	RendererSceneOcclusionCull() {
		singleton = this;
	}

	virtual ~RendererSceneOcclusionCull() {
		singleton = nullptr;
	}
};
