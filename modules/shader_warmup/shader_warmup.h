/**************************************************************************/
/*  shader_warmup.h                                                       */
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

#include "core/io/resource.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/main/node.h"

class Camera3D;
class Node2D;
class Node3D;
class PackedScene;
class SceneState;
class SubViewport;

// Compiles the shaders and pipelines of chosen scenes and resources behind a loading screen, and loads
// resources ahead of time while the player waits.
//
// The scenes are not run. The node reads what they contain (meshes, materials, particles, lights, 2D sprites,
// environments) and draws one copy of each in a small hidden viewport that has the same settings as the game's
// main viewport. Scripts, physics and audio of the scenes are never touched.
class ShaderWarmup : public Node {
	GDCLASS(ShaderWarmup, Node);

public:
	enum State {
		STATE_IDLE,
		STATE_RUNNING,
		STATE_FINISHED,
	};

private:
	// One node to draw in the warm-up viewport: its class and the properties to copy onto it.
	struct NodeDesc {
		StringName type;
		Dictionary properties;
		uint32_t hash = 0;
	};

	struct Item {
		String path;
		Ref<Resource> resource;
		bool warm_up = true;
		bool loaded = false;
		bool failed = false;
		bool requested = false;
		bool is_trace = false; // A recorded `.psotrace` file instead of a resource.
	};

	PackedStringArray warm_up_paths;
	PackedStringArray preload_paths;
	bool autostart = true;
	bool skip_when_cached = false;
	bool keep_loaded = true;
	int settle_frames = 2;
	int batch_size = 48;
	float timeout_seconds = 0.0; // 0: use the project setting.

	State state = STATE_IDLE;
	bool skipped = false;
	bool run_skip_warm_up = false;
	LocalVector<Item> items;
	LocalVector<Ref<Resource>> extra_resources;
	uint32_t current_item = 0;
	uint32_t items_done = 0;
	String status;

	// Warm-up viewport and the batch in flight.
	SubViewport *viewport = nullptr;
	Node3D *root_3d = nullptr;
	Node2D *root_2d = nullptr;
	Camera3D *camera = nullptr;
	LocalVector<NodeDesc> descs;
	LocalVector<NodeDesc> world_descs; // Lights and the environment: they stay for the whole run.
	uint32_t world_created = 0;
	HashSet<uint32_t> seen_hashes;
	Dictionary camera_properties;
	Ref<Resource> helper_sphere;
	Ref<Resource> helper_quad;
	bool timed_out = false;
	uint32_t desc_pos = 0;
	LocalVector<Node *> batch_nodes;
	LocalVector<RID> batch_rids; // Instances and meshes made for recorded surfaces.
	LocalVector<Ref<Resource>> batch_resources;
	int settle_left = 0;
	uint64_t settle_start_msec = 0;
	bool item_started = false;
	bool finishing = false;
	uint64_t finishing_start_msec = 0;

	void _ensure_viewport();
	void _free_viewport();
	void _clear_batch();
	void _step();
	void _finish();
	void _set_urgent(bool p_urgent);
	bool urgent_held = false;

	static bool _skip_property(const String &p_name, bool p_control);
	static int _node_kind(const StringName &p_type);
	void _add_desc(const StringName &p_type, const Dictionary &p_properties);
	void _collect_state(const Ref<SceneState> &p_state, int p_depth, HashSet<SceneState *> &r_visited);
	void _collect_resource(const Ref<Resource> &p_resource);
	void _collect_trace(const String &p_path);
	RID _make_trace_mesh(uint64_t p_format, int p_primitive) const;
	void _start_batch();
	bool _pipelines_pending() const;
	float _get_timeout() const;

	PackedStringArray _get_warm_up_list() const;
	String _compute_stamp() const;
	bool _is_cache_stamp_current() const;
	void _write_stamp() const;
	bool _uses_pipeline_cache() const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_warm_up_paths(const PackedStringArray &p_paths) { warm_up_paths = p_paths; }
	PackedStringArray get_warm_up_paths() const { return warm_up_paths; }
	void set_preload_paths(const PackedStringArray &p_paths) { preload_paths = p_paths; }
	PackedStringArray get_preload_paths() const { return preload_paths; }
	void set_autostart(bool p_enable) { autostart = p_enable; }
	bool get_autostart() const { return autostart; }
	void set_skip_when_cached(bool p_enable) { skip_when_cached = p_enable; }
	bool get_skip_when_cached() const { return skip_when_cached; }
	void set_keep_loaded(bool p_enable) { keep_loaded = p_enable; }
	bool get_keep_loaded() const { return keep_loaded; }
	void set_settle_frames(int p_frames) { settle_frames = MAX(p_frames, 1); }
	int get_settle_frames() const { return settle_frames; }
	void set_batch_size(int p_size) { batch_size = CLAMP(p_size, 1, 64); }
	int get_batch_size() const { return batch_size; }
	void set_timeout_seconds(float p_seconds) { timeout_seconds = MAX(p_seconds, 0.0f); }
	float get_timeout_seconds() const { return timeout_seconds; }

	void start(bool p_force = false);
	void cancel();
	bool is_running() const { return state == STATE_RUNNING; }
	bool is_finished() const { return state == STATE_FINISHED; }
	bool was_skipped() const { return skipped; }
	float get_progress() const;
	String get_status() const { return status; }
	void warm_up_resource(const Ref<Resource> &p_resource);
	Ref<Resource> get_loaded(const String &p_path) const;
	void release_loaded();
	bool is_cache_current() const;

	ShaderWarmup();
	~ShaderWarmup();
};
