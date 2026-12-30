/**************************************************************************/
/*  texture_upscale_queue.h                                               */
/**************************************************************************/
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

#include "texture_upscaler.h"

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/node.h"
#include "scene/resources/material.h"
#include "servers/memory_budget.h"

// Keeps the textures of the 3D scene sharp when the camera comes close, and gives the memory back when it moves away.
//
// Every half second or so the node looks at the meshes in the scene, works out how many screen pixels each texel of
// their material textures covers, and asks the TextureUpscaler (one texture at a time, in the background) for a
// 2x or 4x version of the ones that are blown up. The finished texture replaces the original in the material.
// Textures that are no longer needed close up are put back and the upscaled copy is freed. The copies together stay
// inside a memory budget; when it is full, the ones nearest the camera win.
class TextureUpscaleQueue : public Node {
	GDCLASS(TextureUpscaleQueue, Node);

	// The queue's share in the shared memory budget (servers/memory_budget.h, docs/godot-noa/MEMORY_BUDGET.md).
	class BudgetConsumer : public MemoryBudget::Consumer {
		TextureUpscaleQueue *queue;

	public:
		virtual String get_name() const override { return "texture upscale queue"; }
		virtual MemoryBudget::Pool get_pool() const override { return MemoryBudget::POOL_VRAM; }
		virtual uint64_t get_used_bytes() const override { return queue->_get_used_bytes(); }
		virtual uint64_t get_last_use_msec() const override { return queue->last_use_msec; }
		virtual MemoryBudget::Reclaim reclaim(uint64_t p_wanted, MemoryBudget::Level p_level, uint64_t p_now_msec) override { return queue->_reclaim(p_wanted, p_level); }
		BudgetConsumer(TextureUpscaleQueue *p_queue) :
				queue(p_queue) {}
	};

	struct Slot {
		ObjectID material;
		BaseMaterial3D::TextureParam param = BaseMaterial3D::TEXTURE_ALBEDO;
		Ref<Texture2D> original;
		Ref<Texture2D> applied; // The upscaled texture put into the material, if any.
		String path;
		TextureUpscaler::Kind kind = TextureUpscaler::KIND_COLOR;
		Size2 size; // The pixels that are really stored (less than the texture reports if it was exported smaller).
		int current_scale = 1;
		int target_scale = 1;
		float magnification = 0.0f; // How many screen pixels one texel covers, nearest and largest in this scan.
		double last_needed = 0.0;
		double blocked_until = 0.0;
	};

	struct Result {
		Ref<Texture2D> texture;
		int64_t bytes = 0;
		int users = 0;
		float magnification = 0.0f;
	};

	struct Job {
		bool active = false;
		String path;
		TextureUpscaler::Kind kind = TextureUpscaler::KIND_COLOR;
		int scale = 2;
		float magnification = 0.0f;
	};

	struct CameraInfo {
		Vector3 position;
		Vector<Plane> frustum;
		bool orthogonal = false;
		float pixels_per_unit_at_one = 1.0f; // Perspective: screen pixels per world unit at distance 1.
		float pixels_per_unit_ortho = 1.0f;
	};

	TextureUpscaler *upscaler = nullptr;
	NodePath scan_root;
	float scan_interval = 0.25f;
	int memory_budget_mb = 0;
	int max_scale = 4;
	float upscale_threshold = 1.25f;
	float release_delay = 5.0f;

	HashMap<ObjectID, LocalVector<Slot>> slots;
	HashMap<String, Result> results;
	HashSet<String> failed_paths;
	Job job;
	double clock = 0.0;
	double next_scan = 0.0;
	bool rescan_requested = false;
	uint64_t last_use_msec = 0; // When an enlarged texture was last still needed (OS ticks).
	BudgetConsumer *budget_consumer = nullptr;
	bool budget_registered = false;

	static String _result_key(const String &p_path, TextureUpscaler::Kind p_kind, int p_scale);
	static bool _is_eligible(const Ref<Texture2D> &p_texture);
	static Size2 _get_stored_size(const Ref<Texture2D> &p_texture);
	static bool _aabb_in_frustum(const AABB &p_aabb, const Vector<Plane> &p_frustum);

	bool _get_camera_info(CameraInfo &r_info) const;
	void _collect(const CameraInfo &p_camera);
	void _visit_instance(MeshInstance3D *p_instance, const CameraInfo &p_camera);
	Slot *_find_or_create_slot(BaseMaterial3D *p_material, BaseMaterial3D::TextureParam p_param, TextureUpscaler::Kind p_kind);
	void _scan();
	void _update_targets();
	void _apply(Slot &r_slot, BaseMaterial3D *p_material, int p_scale, const Ref<Texture2D> &p_texture);
	void _restore(Slot &r_slot, BaseMaterial3D *p_material);
	void _count_users();
	void _start_next_job();
	void _on_upscaler_finished();
	bool _make_room(int64_t p_bytes, float p_magnification);
	void _evict(const String &p_key);
	MemoryBudget::Reclaim _reclaim(uint64_t p_wanted, MemoryBudget::Level p_level);
	int64_t _estimate_bytes(const Size2 &p_size, int p_scale) const;
	int _scale_for(const Slot &p_slot) const;
	float _hold_threshold(int p_scale) const;

	// The memory accounting is in these functions only.
	int64_t _get_budget_bytes() const;
	int64_t _get_used_bytes() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	TextureUpscaler *get_upscaler() const { return upscaler; }

	void set_scan_root(const NodePath &p_path) { scan_root = p_path; }
	NodePath get_scan_root() const { return scan_root; }
	void set_scan_interval(float p_seconds) { scan_interval = MAX(0.02f, p_seconds); }
	float get_scan_interval() const { return scan_interval; }
	void set_memory_budget_mb(int p_mb) { memory_budget_mb = MAX(0, p_mb); }
	int get_memory_budget_mb() const { return memory_budget_mb; }
	void set_max_scale(int p_scale) { max_scale = p_scale >= 4 ? 4 : 2; }
	int get_max_scale() const { return max_scale; }
	void set_upscale_threshold(float p_threshold) { upscale_threshold = MAX(0.5f, p_threshold); }
	float get_upscale_threshold() const { return upscale_threshold; }
	void set_release_delay(float p_seconds) { release_delay = MAX(0.0f, p_seconds); }
	float get_release_delay() const { return release_delay; }

	void rescan();
	void release_all();
	int64_t get_used_bytes() const { return _get_used_bytes(); }
	int64_t get_budget_bytes() const { return _get_budget_bytes(); }
	int get_upscaled_count() const;
	int get_pending_count() const;
	int get_scale_for_path(const String &p_path) const;

	TextureUpscaleQueue();
	~TextureUpscaleQueue();
};
