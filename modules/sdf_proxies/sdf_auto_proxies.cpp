/**************************************************************************/
/*  sdf_auto_proxies.cpp                                                  */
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

#include "sdf_auto_proxies.h"

#include "sdf_shadow_proxy_3d.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/material.h"
#include "servers/rendering/sdf_proxy_registry.h"

SDFAutoProxies *SDFAutoProxies::singleton = nullptr;

void SDFAutoProxies::create() {
	if (singleton == nullptr) {
		singleton = memnew(SDFAutoProxies);
		SceneTree::add_idle_callback(&SDFAutoProxies::idle_callback);
	}
}

void SDFAutoProxies::destroy() {
	if (singleton) {
		memdelete(singleton);
		singleton = nullptr;
	}
}

SDFAutoProxies::~SDFAutoProxies() {
	_release_all();
	_free_fields();
}

void SDFAutoProxies::_bake_task(void *p_job) {
	FieldJob *job = static_cast<FieldJob *>(p_job);
	// A field that came with the project (or was baked before) is loaded, never baked again.
	job->ok = MeshSDF::load(job->key, job->sdf);
	if (!job->ok && job->allow_bake) {
		job->ok = MeshSDF::compute(job->faces, job->sdf);
		if (job->ok) {
			job->sdf.save(job->key); // Best effort: the editor keeps it for the export.
		}
	}
	job->faces.clear();
	job->done.set();
}

// Jobs are only started where baking is allowed: in the editor (and in games started from it), or when the project asks for it.
// An exported game never bakes at first use, that would stutter; a mesh without a baked field keeps its box.
SDFAutoProxies::FieldJob *SDFAutoProxies::_field_job(MeshInstance3D *p_mesh) {
	Ref<Mesh> mesh = p_mesh->get_mesh();
	const ObjectID id = mesh->get_instance_id();
	HashMap<ObjectID, FieldJob *>::Iterator it = field_jobs.find(id);
	if (it) {
		return it->value;
	}
	if (!bool(GLOBAL_GET("rendering/global_illumination/bblight/mesh_fields"))) {
		return nullptr;
	}
	FieldJob *job = memnew(FieldJob);
	job->faces = mesh->get_faces();
	job->allow_bake = OS::get_singleton()->has_feature("editor") || bool(GLOBAL_GET("rendering/global_illumination/bblight/bake_fields_at_runtime"));
	field_jobs[id] = job;
	if (job->faces.size() > int(MeshSDF::MAX_TRIANGLES) || job->faces.is_empty()) {
		job->finished = true; // Too big or empty: keeps its box.
		job->faces.clear();
		return job;
	}
	job->key = MeshSDF::content_key(job->faces);
	job->task = WorkerThreadPool::get_singleton()->add_native_task(&SDFAutoProxies::_bake_task, job, false, "BBLight mesh field");
	return job;
}

// Takes the results of finished background jobs. A field is only kept when the mesh is far from a box (an L, a ring).
void SDFAutoProxies::_collect_fields() {
	SDFProxyRegistry *registry = SDFProxyRegistry::get_singleton();
	LocalVector<ObjectID> dead;
	for (KeyValue<ObjectID, FieldJob *> &kv : field_jobs) {
		FieldJob *job = kv.value;
		if (!job->finished && job->done.is_set()) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(job->task);
			job->finished = true;
			if (job->ok && job->sdf.fill < 0.7f) {
				job->field_id = registry->create_field(job->sdf.data, MeshSDF::SIZE, job->sdf.range, uint64_t(int(GLOBAL_GET("rendering/global_illumination/bblight/field_memory_mb"))) * 1024 * 1024);
			}
		}
		if (ObjectDB::get_instance(kv.key) == nullptr && job->finished) {
			dead.push_back(kv.key);
		}
	}
	for (ObjectID id : dead) {
		FieldJob *job = field_jobs[id];
		if (job->field_id != 0) {
			registry->free_field(job->field_id);
		}
		memdelete(job);
		field_jobs.erase(id);
	}
}

void SDFAutoProxies::_free_fields() {
	SDFProxyRegistry *registry = SDFProxyRegistry::get_singleton();
	for (KeyValue<ObjectID, FieldJob *> &kv : field_jobs) {
		FieldJob *job = kv.value;
		if (!job->finished) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(job->task);
		}
		if (job->field_id != 0) {
			registry->free_field(job->field_id);
		}
		memdelete(job);
	}
	field_jobs.clear();
}

void SDFAutoProxies::idle_callback() {
	if (singleton) {
		singleton->_update();
	}
}

void SDFAutoProxies::_track(MeshInstance3D *p_mesh) {
	for (const Entry &e : entries) {
		if (e.id == p_mesh->get_instance_id()) {
			return;
		}
	}
	Entry e;
	e.id = p_mesh->get_instance_id();
	entries.push_back(e);
}

void SDFAutoProxies::_node_added(Node *p_node) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(p_node);
	if (mesh) {
		_track(mesh);
	}
}

void SDFAutoProxies::_scan(Node *p_node) {
	_node_added(p_node);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_scan(p_node->get_child(i));
	}
}

void SDFAutoProxies::_release(Entry &p_entry) {
	SDFProxyRegistry *registry = SDFProxyRegistry::get_singleton();
	if (registry) {
		for (uint32_t h : p_entry.handles) {
			registry->free_proxy(h);
		}
	}
	p_entry.handles.clear();
}

void SDFAutoProxies::_release_all() {
	for (Entry &e : entries) {
		_release(e);
		e.wanted = false;
	}
}

// The skeleton the mesh is skinned to: its skeleton path, or its parent when no path is set.
static Skeleton3D *_get_skeleton(MeshInstance3D *p_mesh) {
	Skeleton3D *skeleton = nullptr;
	if (!p_mesh->get_skeleton_path().is_empty()) {
		skeleton = Object::cast_to<Skeleton3D>(p_mesh->get_node_or_null(p_mesh->get_skeleton_path()));
	}
	if (skeleton == nullptr) {
		skeleton = Object::cast_to<Skeleton3D>(p_mesh->get_parent());
	}
	return skeleton;
}

bool SDFAutoProxies::wants_field(MeshInstance3D *p_mesh) {
	if (p_mesh->get_mesh().is_null() || p_mesh->get_gi_mode() != GeometryInstance3D::GI_MODE_DYNAMIC || p_mesh->has_meta("bblight_no_proxy") || p_mesh->get_skin().is_valid() || _get_skeleton(p_mesh) != nullptr) {
		return false;
	}
	for (int c = 0; c < p_mesh->get_child_count(); c++) {
		if (Object::cast_to<SDFShadowProxy3D>(p_mesh->get_child(c))) {
			return false;
		}
	}
	return true;
}

// The slow check: does this mesh need a proxy at all? Runs for every tracked mesh once every CHECK_INTERVAL frames.
bool SDFAutoProxies::_check(MeshInstance3D *p_mesh, const Vector3 &p_camera, bool &r_skeleton) const {
	static const real_t MAX_DISTANCE = 500.0; // Beyond the reach of the SDFGI cascades.
	r_skeleton = false;
	if (!p_mesh->is_inside_tree() || !p_mesh->is_visible_in_tree() || p_mesh->get_gi_mode() != GeometryInstance3D::GI_MODE_DYNAMIC || p_mesh->get_mesh().is_null() || p_mesh->has_meta("bblight_no_proxy")) {
		return false;
	}
	if (p_mesh->get_global_transform().origin.distance_to(p_camera) > MAX_DISTANCE) {
		return false;
	}
	for (int c = 0; c < p_mesh->get_child_count(); c++) {
		if (Object::cast_to<SDFShadowProxy3D>(p_mesh->get_child(c))) {
			return false; // The developer placed a proxy by hand.
		}
	}
	r_skeleton = _get_skeleton(p_mesh) != nullptr;
	return true;
}

// Writes the proxies of one mesh: a box, or capsules from the long bones of its skeleton.
void SDFAutoProxies::_write(Entry &p_entry, MeshInstance3D *p_mesh) {
	SDFProxyRegistry *registry = SDFProxyRegistry::get_singleton();
	const AABB aabb = p_mesh->get_aabb();
	const Transform3D global = p_mesh->get_global_transform();
	const Vector3 scale = global.basis.get_scale_abs();

	LocalVector<Transform3D> capsule_transforms;
	LocalVector<Vector3> capsule_sizes;
	if (p_entry.skeleton) {
		Skeleton3D *skeleton = _get_skeleton(p_mesh);
		if (skeleton) {
			const Transform3D to_world = skeleton->get_global_transform();
			const real_t world_scale = to_world.basis.get_scale_abs().y;
			const real_t height = aabb.size.y * scale.y;
			const real_t min_length = 0.12 * height;
			const real_t radius = 0.06 * height;
			const int bones = skeleton->get_bone_count();
			// The longest bones first: they are the limbs and the spine, the parts that block light.
			LocalVector<Pair<real_t, int>> candidates;
			for (int b = 0; b < bones; b++) {
				const int parent = skeleton->get_bone_parent(b);
				if (parent < 0) {
					continue;
				}
				const real_t length = (skeleton->get_bone_global_pose(b).origin - skeleton->get_bone_global_pose(parent).origin).length() * world_scale;
				if (length >= min_length) {
					candidates.push_back(Pair<real_t, int>(length, b));
				}
			}
			struct LongerFirst {
				bool operator()(const Pair<real_t, int> &p_a, const Pair<real_t, int> &p_b) const { return p_a.first > p_b.first; }
			};
			candidates.sort_custom<LongerFirst>();
			for (uint32_t i = 0; i < candidates.size() && capsule_transforms.size() < MAX_CAPSULES_PER_MESH; i++) {
				const int b = candidates[i].second;
				const Vector3 from = to_world.xform(skeleton->get_bone_global_pose(skeleton->get_bone_parent(b)).origin);
				const Vector3 to = to_world.xform(skeleton->get_bone_global_pose(b).origin);
				const Vector3 axis = to - from;
				const real_t length = axis.length();
				Transform3D t;
				t.basis = Basis(Quaternion(Vector3(0, 1, 0), axis / length));
				t.origin = (from + to) * 0.5;
				capsule_transforms.push_back(t);
				capsule_sizes.push_back(Vector3(radius, MAX(0.0, length * 0.5 - radius), 0));
			}
		}
	}

	// The color of the light that the object throws back: the albedo of the first surface (gray when it has no simple material).
	Color albedo(0.5, 0.5, 0.5);
	{
		Ref<Material> material = p_mesh->get_material_override();
		if (material.is_null() && p_mesh->get_mesh().is_valid() && p_mesh->get_mesh()->get_surface_count() > 0) {
			material = p_mesh->get_active_material(0);
		}
		Ref<BaseMaterial3D> base = material;
		if (base.is_valid()) {
			albedo = base->get_albedo().srgb_to_linear();
		}
	}

	uint32_t count = 0;
	if (capsule_transforms.is_empty()) {
		Transform3D t;
		t.basis = global.basis.orthonormalized();
		t.origin = global.xform(aabb.get_center());
		if (p_entry.handles.is_empty()) {
			p_entry.handles.push_back(registry->create_proxy());
		}
		FieldJob *job = wants_field(p_mesh) ? _field_job(p_mesh) : nullptr;
		if (job != nullptr && job->field_id != 0) {
			// The baked field of the mesh: its box is the mesh bounds plus a margin.
			t.origin = global.xform(job->sdf.box.get_center());
			const real_t min_scale = MIN(scale.x, MIN(scale.y, scale.z)); // Never overestimate a distance when the object is scaled unevenly.
			registry->update_proxy(p_entry.handles[0], t, SDFProxyRegistry::SHAPE_FIELD, job->sdf.box.size * 0.5 * scale, job->field_id, job->sdf.range * min_scale, albedo);
		} else {
			registry->update_proxy(p_entry.handles[0], t, SDFProxyRegistry::SHAPE_BOX, aabb.size * 0.5 * scale, 0, 1.0, albedo);
		}
		count = 1;
	} else {
		for (uint32_t i = 0; i < capsule_transforms.size(); i++) {
			if (i >= p_entry.handles.size()) {
				p_entry.handles.push_back(registry->create_proxy());
			}
			registry->update_proxy(p_entry.handles[i], capsule_transforms[i], SDFProxyRegistry::SHAPE_CAPSULE, capsule_sizes[i], 0, 1.0, albedo);
		}
		count = capsule_transforms.size();
	}
	// Drop handles that are not needed any more (a box became capsules or the other way round).
	while (p_entry.handles.size() > count) {
		registry->free_proxy(p_entry.handles[p_entry.handles.size() - 1]);
		p_entry.handles.resize(p_entry.handles.size() - 1);
	}
}

void SDFAutoProxies::_update() {
	SceneTree *tree = SceneTree::get_singleton();
	if (tree == nullptr || tree->get_root() == nullptr) {
		return;
	}

	const bool want_active = bool(GLOBAL_GET("rendering/global_illumination/bblight/enabled")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/dynamic_objects")) &&
			bool(GLOBAL_GET("rendering/global_illumination/bblight/auto_proxies"));
	if (!want_active) {
		if (active) {
			_release_all();
			_free_fields();
			active = false;
		}
		return;
	}
	if (!active) {
		active = true;
		if (!connected) {
			tree->connect("node_added", callable_mp(this, &SDFAutoProxies::_node_added));
			connected = true;
		}
		// Meshes that were added while the feature was off.
		entries.clear();
		_scan(tree->get_root());
	}

	_collect_fields();

	Vector3 camera;
	if (Camera3D *cam = tree->get_root()->get_camera_3d()) {
		camera = cam->get_global_transform().origin;
	}

	// Every mesh is checked once per CHECK_INTERVAL frames (spread over the frames); only meshes that need a proxy
	// are looked at every frame, to follow their movement.
	frame++;
	for (uint32_t i = 0; i < entries.size();) {
		Entry &e = entries[i];
		const bool slow = (i % CHECK_INTERVAL) == (frame % CHECK_INTERVAL);
		if (!e.wanted && !slow) {
			i++;
			continue;
		}
		MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(ObjectDB::get_instance(e.id));
		if (mesh == nullptr) {
			_release(e);
			entries.remove_at_unordered(i);
			continue;
		}
		if (slow) {
			e.wanted = _check(mesh, camera, e.skeleton);
		}
		if (e.wanted) {
			_write(e, mesh);
		} else if (!e.handles.is_empty()) {
			_release(e);
		}
		i++;
	}
}
