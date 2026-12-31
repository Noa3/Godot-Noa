/**************************************************************************/
/*  hair_groom_simulation.cpp                                             */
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

#include "hair_groom_simulation.h"

#include "hair_groom.h"
#include "hair_groom_3d.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/time.h"
#include "core/templates/hash_map.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/resources/3d/capsule_shape_3d.h"
#include "scene/resources/3d/sphere_shape_3d.h"
#include "scene/resources/mesh.h"
#include "servers/rendering/rendering_server.h"

void HairGroomSimulation::_clear() {
	active = false;
	solver.unref();
	guides.clear();
	root_particles.clear();
	rest_roots.clear();
	rest_particles.clear();
	offsets.clear();
	bindings.clear();
	strand_first_vertex.clear();
	strand_point_count.clear();
	rest_vertices.clear();
	upload.clear();
	mesh.unref();
}

void HairGroomSimulation::_queue_setup() {
	if (setup_queued || !is_inside_tree()) {
		return;
	}
	setup_queued = true;
	callable_mp(this, &HairGroomSimulation::_setup).call_deferred();
}

void HairGroomSimulation::_on_hair_rebuilt() {
	_queue_setup();
}

void HairGroomSimulation::_apply_parameters() {
	if (solver.is_null()) {
		return;
	}
	solver->set("gravity", gravity);
	solver->set("damping", damping);
	solver->set("bending", bending);
	solver->set("bend_compliance", bend_compliance);
	solver->set("substeps", substeps);
	solver->call("set_wind", wind, wind_drag);
}

// The three guides nearest to each root, by a grid over the roots of the guides.
static void bind_to_guides(const PackedVector3Array &p_guide_roots, const PackedVector3Array &p_roots, LocalVector<int32_t> &r_guide, LocalVector<float> &r_weight) {
	const int guide_total = p_guide_roots.size();
	AABB box(p_guide_roots[0], Vector3());
	for (const Vector3 &p : p_guide_roots) {
		box.expand_to(p);
	}
	const float longest = MAX(box.get_longest_axis_size(), 0.001f);
	const Vector3 size = box.size.max(Vector3(longest, longest, longest) * 0.1f);
	const float cell = MAX(Math::pow(size.x * size.y * size.z / guide_total, 1.0f / 3.0f) * 1.5f, longest * 0.001f);
	const float inv_cell = 1.0f / cell;
	auto key = [&](const Vector3 &p_position) {
		const Vector3 q = (p_position - box.position) * inv_cell;
		return (uint64_t)((int64_t)Math::floor(q.x) + (1 << 20)) | ((uint64_t)((int64_t)Math::floor(q.y) + (1 << 20)) << 21) | ((uint64_t)((int64_t)Math::floor(q.z) + (1 << 20)) << 42);
	};
	HashMap<uint64_t, LocalVector<int>> grid;
	for (int g = 0; g < guide_total; g++) {
		grid[key(p_guide_roots[g])].push_back(g);
	}

	const int count = p_roots.size();
	r_guide.resize(count * 3);
	r_weight.resize(count * 3);
	LocalVector<Pair<float, int>> found;
	for (int s = 0; s < count; s++) {
		const Vector3 root = p_roots[s];
		found.clear();
		for (int ring = 1; ring <= 4 && found.size() < 3; ring++) {
			found.clear();
			const Vector3 q = (root - box.position) * inv_cell;
			const int cx = (int)Math::floor(q.x);
			const int cy = (int)Math::floor(q.y);
			const int cz = (int)Math::floor(q.z);
			for (int dx = -ring; dx <= ring; dx++) {
				for (int dy = -ring; dy <= ring; dy++) {
					for (int dz = -ring; dz <= ring; dz++) {
						const uint64_t k = (uint64_t)((int64_t)(cx + dx) + (1 << 20)) | ((uint64_t)((int64_t)(cy + dy) + (1 << 20)) << 21) | ((uint64_t)((int64_t)(cz + dz) + (1 << 20)) << 42);
						const LocalVector<int> *list = grid.getptr(k);
						if (list) {
							for (const int g : *list) {
								found.push_back(Pair<float, int>(root.distance_squared_to(p_guide_roots[g]), g));
							}
						}
					}
				}
			}
		}
		if (found.size() < 3) {
			// A lone strand far from every guide: look at all of them.
			found.clear();
			for (int g = 0; g < guide_total; g++) {
				found.push_back(Pair<float, int>(root.distance_squared_to(p_guide_roots[g]), g));
			}
		}
		const int use = MIN(3, (int)found.size());
		for (int a = 0; a < use; a++) {
			int best = a;
			for (int b = a + 1; b < (int)found.size(); b++) {
				if (found[b].first < found[best].first) {
					best = b;
				}
			}
			SWAP(found[a], found[best]);
		}
		float total = 0.0f;
		float w[3] = { 0, 0, 0 };
		for (int a = 0; a < use; a++) {
			w[a] = 1.0f / (Math::sqrt(found[a].first) + 0.25f * cell);
			if (found[a].first < CMP_EPSILON2) {
				// The strand is a guide: it follows itself.
				w[0] = 1.0f;
				w[1] = 0.0f;
				w[2] = 0.0f;
				SWAP(found[0], found[a]);
				total = 1.0f;
				break;
			}
			total += w[a];
		}
		for (int a = 0; a < 3; a++) {
			r_guide[s * 3 + a] = a < use ? found[a].second : found[0].second;
			r_weight[s * 3 + a] = a < use ? w[a] / total : 0.0f;
		}
	}
}

void HairGroomSimulation::_setup() {
	setup_queued = false;
	_clear();
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	HairGroom3D *found_hair = Object::cast_to<HairGroom3D>(hair_path.is_empty() ? get_parent() : get_node_or_null(hair_path));
	if (found_hair != hair) {
		if (hair) {
			hair->disconnect(SNAME("rebuilt"), callable_mp(this, &HairGroomSimulation::_on_hair_rebuilt));
		}
		hair = found_hair;
		if (hair) {
			hair->connect(SNAME("rebuilt"), callable_mp(this, &HairGroomSimulation::_on_hair_rebuilt));
		}
	}
	ERR_FAIL_NULL_MSG(hair, "HairGroomSimulation needs a HairGroom3D: make it a child of one or set hair_path.");
	const Ref<HairGroom> groom = hair->get_groom();
	if (groom.is_null() || !groom->is_valid() || groom->get_strand_count() == 0) {
		return;
	}
	if (!ClassDB::class_exists("StrandSolver")) {
		WARN_PRINT_ONCE("HairGroomSimulation needs the StrandSolver class (module strand_solver), which this build does not have. The hair stays at rest.");
		return;
	}
	if (!hair->is_dynamic_mesh()) {
		// The meshes are made again with a vertex buffer that can be updated; this comes back through the "rebuilt" signal.
		hair->set_dynamic_mesh(true);
		return;
	}
	MeshInstance3D *level = hair->get_level_instance(0);
	ERR_FAIL_NULL(level);
	mesh = level->get_mesh();
	ERR_FAIL_COND_MSG(mesh.is_null() || mesh->get_surface_count() < 1, "The first level of the hair has no mesh.");

	// The strands of the first level, in mesh order: all with two points or more.
	const PackedInt32Array strand_offsets = groom->get_strand_offsets();
	const PackedVector3Array points = groom->get_points();
	const int strands = groom->get_strand_count();
	LocalVector<int> included; // Strand numbers.
	int point_total = 0;
	for (int s = 0; s < strands; s++) {
		const int n = strand_offsets[s + 1] - strand_offsets[s];
		if (n >= 2) {
			included.push_back(s);
			strand_first_vertex.push_back(2 * point_total);
			strand_point_count.push_back(n);
			point_total += n;
		}
	}
	const Array arrays = mesh->surface_get_arrays(0);
	rest_vertices = arrays[Mesh::ARRAY_VERTEX];
	ERR_FAIL_COND_MSG(rest_vertices.size() != 2 * point_total, "The mesh of the hair does not match its groom.");

	// The format of the vertex buffer: positions come first, three floats each.
	uint32_t surface_offsets[RSE::ARRAY_MAX];
	uint32_t vertex_stride, normal_tangent_stride, attrib_stride, skin_stride;
	RS::get_singleton()->mesh_surface_make_offsets_from_format(mesh->surface_get_format(0), rest_vertices.size(), mesh->surface_get_array_index_len(0), surface_offsets, vertex_stride, normal_tangent_stride, attrib_stride, skin_stride);
	ERR_FAIL_COND_MSG(vertex_stride != sizeof(float) * 3 || surface_offsets[RSE::ARRAY_VERTEX] != 0, "The vertex buffer of the hair has an unexpected layout.");
	upload.resize(rest_vertices.size() * sizeof(float) * 3);
	rest_aabb = mesh->get_aabb();

	// Guides: strands spread evenly over the head, put into the solver with their roots pinned.
	PackedInt32Array chosen = groom->get_strand_selection(MIN(guide_count, strands));
	LocalVector<int> guide_strand;
	for (const int s : chosen) {
		if (strand_offsets[s + 1] - strand_offsets[s] >= 2) {
			guide_strand.push_back(s);
		}
	}
	ERR_FAIL_COND(guide_strand.is_empty());
	const Transform3D to_world = hair->get_global_transform();
	solver = Ref<RefCounted>(Object::cast_to<RefCounted>(ClassDB::instantiate("StrandSolver")));
	ERR_FAIL_COND_MSG(solver.is_null(), "StrandSolver could not be created.");
	_apply_parameters();

	PackedVector3Array guide_roots;
	int particle = 0;
	for (const int s : guide_strand) {
		const int a = strand_offsets[s];
		const int n = strand_offsets[s + 1] - a;
		PackedVector3Array world;
		PackedFloat32Array inverse_masses;
		world.resize(n);
		inverse_masses.resize(n);
		for (int k = 0; k < n; k++) {
			world.write[k] = to_world.xform(points[a + k]);
			inverse_masses.write[k] = k == 0 ? 0.0f : 1.0f;
			rest_particles.push_back(points[a + k]);
		}
		solver->call("add_strand", world, inverse_masses);
		Guide guide;
		guide.particle = particle;
		guide.count = n;
		guides.push_back(guide);
		root_particles.push_back(particle);
		rest_roots.push_back(points[a]);
		guide_roots.push_back(points[a]);
		particle += n;
	}
	offsets.resize(particle);

	// Every strand follows its three nearest guides.
	PackedVector3Array roots;
	roots.resize(included.size());
	for (int i = 0; i < (int)included.size(); i++) {
		roots.write[i] = points[strand_offsets[included[i]]];
	}
	LocalVector<int32_t> nearest;
	LocalVector<float> weights;
	bind_to_guides(guide_roots, roots, nearest, weights);
	bindings.resize(included.size());
	for (int i = 0; i < (int)included.size(); i++) {
		for (int a = 0; a < 3; a++) {
			bindings[i].guide[a] = nearest[i * 3 + a];
			bindings[i].weight[a] = weights[i * 3 + a];
		}
	}
	active = true;
}

void HairGroomSimulation::_deform_chunk(uint32_t p_chunk, void *p_unused) {
	const int first = (int)p_chunk * CHUNK;
	const int last = MIN(first + CHUNK, (int)bindings.size());
	float *out = reinterpret_cast<float *>(upload.ptrw());
	const Vector3 *rest = rest_vertices.ptr();
	const Vector3 *move = offsets.ptr();
	int vertex = strand_first_vertex[first];
	for (int s = first; s < last; s++) {
		const Binding &binding = bindings[s];
		const int n = strand_point_count[s];
		for (int k = 0; k < n; k++) {
			const float t = (float)k / (n - 1);
			Vector3 offset;
			for (int a = 0; a < 3; a++) {
				if (binding.weight[a] <= 0.0f) {
					continue;
				}
				const Guide &guide = guides[binding.guide[a]];
				const float at = t * (guide.count - 1);
				const int i0 = MIN((int)at, guide.count - 2);
				offset += binding.weight[a] * move[guide.particle + i0].lerp(move[guide.particle + i0 + 1], at - i0);
			}
			for (int j = 0; j < 2; j++) {
				const Vector3 v = rest[vertex] + offset;
				float *p = out + 3 * vertex;
				p[0] = v.x;
				p[1] = v.y;
				p[2] = v.z;
				vertex++;
			}
		}
	}
}

void HairGroomSimulation::_collect_colliders(const Transform3D &p_to_world, PackedVector3Array &r_sphere_centers, PackedFloat32Array &r_sphere_radii, PackedVector3Array &r_capsule_a, PackedVector3Array &r_capsule_b, PackedFloat32Array &r_capsule_radii) const {
	for (int i = 0; i < collision_shapes.size(); i++) {
		CollisionShape3D *node = Object::cast_to<CollisionShape3D>(get_node_or_null(collision_shapes[i]));
		if (!node || node->get_shape().is_null()) {
			continue;
		}
		const Transform3D t = node->get_global_transform();
		const Vector3 abs_scale = t.basis.get_scale_abs();
		const float scale = MAX(abs_scale.x, MAX(abs_scale.y, abs_scale.z));
		if (SphereShape3D *sphere = Object::cast_to<SphereShape3D>(node->get_shape().ptr())) {
			r_sphere_centers.push_back(t.origin);
			r_sphere_radii.push_back(sphere->get_radius() * scale);
		} else if (CapsuleShape3D *capsule = Object::cast_to<CapsuleShape3D>(node->get_shape().ptr())) {
			const float radius = capsule->get_radius();
			const float half = MAX(capsule->get_height() * 0.5f - radius, 0.0f);
			const Vector3 axis = t.basis.get_column(1).normalized() * (half * scale);
			r_capsule_a.push_back(t.origin + axis);
			r_capsule_b.push_back(t.origin - axis);
			r_capsule_radii.push_back(radius * scale);
		}
	}
}

void HairGroomSimulation::step(double p_delta) {
	if (!active || hair == nullptr || !hair->is_inside_tree()) {
		return;
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();
	const Transform3D to_world = hair->get_global_transform();
	to_local = to_world.affine_inverse();

	// The roots follow the head.
	PackedVector3Array world_roots;
	world_roots.resize(rest_roots.size());
	for (int g = 0; g < rest_roots.size(); g++) {
		world_roots.write[g] = to_world.xform(rest_roots[g]);
	}
	solver->call("set_positions_at", root_particles, world_roots);

	PackedVector3Array sphere_centers, capsule_a, capsule_b;
	PackedFloat32Array sphere_radii, capsule_radii;
	_collect_colliders(to_world, sphere_centers, sphere_radii, capsule_a, capsule_b, capsule_radii);
	solver->call("set_obstacles", false, 0.0, sphere_centers, sphere_radii);
	solver->call("set_capsules", capsule_a, capsule_b, capsule_radii);

	solver->call("step", MIN(p_delta, 1.0 / 30.0));
	const uint64_t stepped = Time::get_singleton()->get_ticks_usec();
	step_time_usec = (double)(stepped - started);

	// How far every guide particle has moved from its rest place, in the space of the hair.
	const PackedVector3Array positions = solver->call("get_positions");
	ERR_FAIL_COND(positions.size() != offsets.size());
	float largest = 0.0f;
	Vector3 *move = offsets.ptrw();
	for (int i = 0; i < positions.size(); i++) {
		move[i] = to_local.xform(positions[i]) - rest_particles[i];
		largest = MAX(largest, move[i].length_squared());
	}

	// The other strands follow their guides (in worker tasks), and the new vertices go to the graphics card.
	const int chunks = (bindings.size() + CHUNK - 1) / CHUNK;
	const WorkerThreadPool::GroupID group = WorkerThreadPool::get_singleton()->add_template_group_task(this, &HairGroomSimulation::_deform_chunk, (void *)nullptr, chunks, -1, true, SNAME("HairGroomSimulation"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group);
	RS::get_singleton()->mesh_surface_update_vertex_region(mesh->get_rid(), 0, 0, upload);
	mesh->set_custom_aabb(rest_aabb.grow(Math::sqrt(largest) + 0.01f));
	deform_time_usec = (double)(Time::get_singleton()->get_ticks_usec() - stepped);
}

PackedVector3Array HairGroomSimulation::get_moved_vertices() const {
	PackedVector3Array result;
	if (!active) {
		return result;
	}
	result.resize(rest_vertices.size());
	memcpy(result.ptrw(), upload.ptr(), upload.size());
	return result;
}

void HairGroomSimulation::reset() {
	_setup();
}

void HairGroomSimulation::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_physics_process_internal(true);
			_setup();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (hair) {
				hair->disconnect(SNAME("rebuilt"), callable_mp(this, &HairGroomSimulation::_on_hair_rebuilt));
				hair = nullptr;
			}
			setup_queued = false;
			_clear();
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			if (enabled && active) {
				step(get_physics_process_delta_time());
			}
		} break;
	}
}

void HairGroomSimulation::set_hair_path(const NodePath &p_path) {
	hair_path = p_path;
	_queue_setup();
}

void HairGroomSimulation::set_enabled(bool p_enabled) {
	enabled = p_enabled;
}

void HairGroomSimulation::set_guide_count(int p_count) {
	guide_count = CLAMP(p_count, 1, 100000);
	_queue_setup();
}

void HairGroomSimulation::set_gravity(const Vector3 &p_gravity) {
	gravity = p_gravity;
	_apply_parameters();
}

void HairGroomSimulation::set_damping(float p_damping) {
	damping = MAX(p_damping, 0.0f);
	_apply_parameters();
}

void HairGroomSimulation::set_bending(bool p_bending) {
	bending = p_bending;
	_apply_parameters();
}

void HairGroomSimulation::set_bend_compliance(float p_compliance) {
	bend_compliance = MAX(p_compliance, 0.0f);
	_apply_parameters();
}

void HairGroomSimulation::set_wind(const Vector3 &p_wind) {
	wind = p_wind;
	_apply_parameters();
}

void HairGroomSimulation::set_wind_drag(float p_drag) {
	wind_drag = MAX(p_drag, 0.0f);
	_apply_parameters();
}

void HairGroomSimulation::set_substeps(int p_substeps) {
	substeps = CLAMP(p_substeps, 4, 64);
	_apply_parameters();
}

void HairGroomSimulation::set_collision_shapes(const TypedArray<NodePath> &p_shapes) {
	collision_shapes = p_shapes;
}

void HairGroomSimulation::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_hair_path", "path"), &HairGroomSimulation::set_hair_path);
	ClassDB::bind_method(D_METHOD("get_hair_path"), &HairGroomSimulation::get_hair_path);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &HairGroomSimulation::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &HairGroomSimulation::is_enabled);
	ClassDB::bind_method(D_METHOD("set_guide_count", "count"), &HairGroomSimulation::set_guide_count);
	ClassDB::bind_method(D_METHOD("get_guide_count"), &HairGroomSimulation::get_guide_count);
	ClassDB::bind_method(D_METHOD("set_gravity", "gravity"), &HairGroomSimulation::set_gravity);
	ClassDB::bind_method(D_METHOD("get_gravity"), &HairGroomSimulation::get_gravity);
	ClassDB::bind_method(D_METHOD("set_damping", "damping"), &HairGroomSimulation::set_damping);
	ClassDB::bind_method(D_METHOD("get_damping"), &HairGroomSimulation::get_damping);
	ClassDB::bind_method(D_METHOD("set_bending", "bending"), &HairGroomSimulation::set_bending);
	ClassDB::bind_method(D_METHOD("is_bending"), &HairGroomSimulation::is_bending);
	ClassDB::bind_method(D_METHOD("set_bend_compliance", "compliance"), &HairGroomSimulation::set_bend_compliance);
	ClassDB::bind_method(D_METHOD("get_bend_compliance"), &HairGroomSimulation::get_bend_compliance);
	ClassDB::bind_method(D_METHOD("set_wind", "wind"), &HairGroomSimulation::set_wind);
	ClassDB::bind_method(D_METHOD("get_wind"), &HairGroomSimulation::get_wind);
	ClassDB::bind_method(D_METHOD("set_wind_drag", "drag"), &HairGroomSimulation::set_wind_drag);
	ClassDB::bind_method(D_METHOD("get_wind_drag"), &HairGroomSimulation::get_wind_drag);
	ClassDB::bind_method(D_METHOD("set_substeps", "substeps"), &HairGroomSimulation::set_substeps);
	ClassDB::bind_method(D_METHOD("get_substeps"), &HairGroomSimulation::get_substeps);
	ClassDB::bind_method(D_METHOD("set_collision_shapes", "shapes"), &HairGroomSimulation::set_collision_shapes);
	ClassDB::bind_method(D_METHOD("get_collision_shapes"), &HairGroomSimulation::get_collision_shapes);
	ClassDB::bind_method(D_METHOD("is_active"), &HairGroomSimulation::is_active);
	ClassDB::bind_method(D_METHOD("get_simulated_strand_count"), &HairGroomSimulation::get_simulated_strand_count);
	ClassDB::bind_method(D_METHOD("get_step_time_usec"), &HairGroomSimulation::get_step_time_usec);
	ClassDB::bind_method(D_METHOD("get_deform_time_usec"), &HairGroomSimulation::get_deform_time_usec);
	ClassDB::bind_method(D_METHOD("get_moved_vertices"), &HairGroomSimulation::get_moved_vertices);
	ClassDB::bind_method(D_METHOD("step", "delta"), &HairGroomSimulation::step);
	ClassDB::bind_method(D_METHOD("reset"), &HairGroomSimulation::reset);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "hair_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "HairGroom3D"), "set_hair_path", "get_hair_path");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "guide_count", PROPERTY_HINT_RANGE, "1,20000,1,or_greater"), "set_guide_count", "get_guide_count");
	ADD_GROUP("Forces", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "gravity", PROPERTY_HINT_NONE, "suffix:m/s\u00B2"), "set_gravity", "get_gravity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping", PROPERTY_HINT_RANGE, "0,50,0.1,or_greater"), "set_damping", "get_damping");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "wind", PROPERTY_HINT_NONE, "suffix:m/s"), "set_wind", "get_wind");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_drag", PROPERTY_HINT_RANGE, "0,20,0.1,or_greater"), "set_wind_drag", "get_wind_drag");
	ADD_GROUP("Stiffness", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "bending"), "set_bending", "is_bending");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bend_compliance", PROPERTY_HINT_RANGE, "0,0.01,0.0000001,or_greater"), "set_bend_compliance", "get_bend_compliance");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "substeps", PROPERTY_HINT_RANGE, "4,64,1"), "set_substeps", "get_substeps");
	ADD_GROUP("Collision", "");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "collision_shapes", PROPERTY_HINT_TYPE_STRING, itos(Variant::NODE_PATH) + "/" + itos(PROPERTY_HINT_NODE_PATH_VALID_TYPES) + ":CollisionShape3D"), "set_collision_shapes", "get_collision_shapes");
}
