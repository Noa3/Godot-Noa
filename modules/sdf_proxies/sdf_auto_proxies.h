/**************************************************************************/
/*  sdf_auto_proxies.h                                                    */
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

#include "mesh_sdf.h"

#include "core/object/object.h"
#include "core/object/worker_thread_pool.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"

class MeshInstance3D;
class Node;

// BBLight (Godot-Noa): gives every moving mesh a proxy without the developer placing one.
// A MeshInstance3D whose GI mode is "Dynamic" (the setting Godot already uses for objects that move) gets an oriented box
// that follows its mesh bounds; with a skeleton it gets capsules along its long bones instead (a box around a figure blocks too much). Opt out per object: set the GI mode to something else, add the meta "bblight_no_proxy",
// or give it an SDFShadowProxy3D of its own (that one is used instead).
// Only active while rendering/global_illumination/bblight/dynamic_objects is on, otherwise no proxy exists and nothing is tracked.
class SDFAutoProxies : public Object {
	GDCLASS(SDFAutoProxies, Object);

	struct Entry {
		ObjectID id;
		LocalVector<uint32_t> handles; // Registry handles: one box, or several capsules for a skeleton.
		bool wanted = false; // Result of the last (slow) check.
		bool skeleton = false;
	};

	static constexpr uint32_t CHECK_INTERVAL = 30; // Frames between two full checks of one mesh.
	static constexpr uint32_t MAX_CAPSULES_PER_MESH = 8;

	// A mesh field being baked or baked. One per Mesh resource, shared by all instances.
	struct FieldJob {
		Vector<Face3> faces;
		MeshSDF sdf;
		WorkerThreadPool::TaskID task = WorkerThreadPool::INVALID_TASK_ID;
		SafeFlag done;
		String key; // Content key of the mesh: a changed mesh gets a new field.
		bool allow_bake = false; // False in an exported game: the job can only load a field that was shipped with the game.
		bool ok = false;
		bool finished = false; // Result collected.
		uint32_t field_id = 0; // 0: use the box (not baked yet, not worth it, or failed).
	};
	HashMap<ObjectID, FieldJob *> field_jobs;

	static void _bake_task(void *p_job);
	FieldJob *_field_job(MeshInstance3D *p_mesh);
	void _collect_fields();
	void _free_fields();

	uint32_t frame = 0;

	static SDFAutoProxies *singleton;

	LocalVector<Entry> entries;
	bool connected = false;
	bool active = false;

	void _node_added(Node *p_node);
	void _scan(Node *p_node);
	void _track(MeshInstance3D *p_mesh);
	void _release_all();
	void _release(Entry &p_entry);
	bool _check(MeshInstance3D *p_mesh, const Vector3 &p_camera, bool &r_skeleton) const;
	void _write(Entry &p_entry, MeshInstance3D *p_mesh);
	void _update();

protected:
	static void _bind_methods() {}

public:
	// Can this mesh instance use a baked distance field? (Moving, not skinned, not opted out, not given a proxy by hand.)
	// Shared with the export plugin, which bakes and ships the fields of exactly these meshes.
	static bool wants_field(MeshInstance3D *p_mesh);

	static void idle_callback();
	static void create();
	static void destroy();
	~SDFAutoProxies();
};
