/**************************************************************************/
/*  hair_groom_simulation.h                                               */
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

#include "core/object/ref_counted.h"
#include "core/templates/local_vector.h"
#include "core/variant/typed_array.h"
#include "scene/main/node.h"

class ArrayMesh;
class HairGroom3D;

// Moves the hair of a HairGroom3D with a physics simulation of guide strands. A few hundred to a few thousand strands of the groom
// (the guides, spread evenly over the head) are simulated by a StrandSolver (a strand solver module that has to be in the build)
// with their roots pinned to the head; every other strand follows its three nearest guides. The moved strands go straight into the
// vertex buffer of the first (full) level of the HairGroom3D, so no shader is involved. Colliders are spheres and capsules.
class HairGroomSimulation : public Node {
	GDCLASS(HairGroomSimulation, Node);

	struct Binding {
		int32_t guide[3] = { 0, 0, 0 };
		float weight[3] = { 1, 0, 0 };
	};

	struct Guide {
		int particle = 0; // First particle in the solver.
		int count = 0;
	};

	NodePath hair_path;
	bool enabled = true;
	int guide_count = 1500;
	Vector3 gravity = Vector3(0, -9.81, 0);
	float damping = 4.0;
	bool bending = true;
	float bend_compliance = 0.0001;
	Vector3 wind;
	float wind_drag = 1.0;
	int substeps = 4;
	TypedArray<NodePath> collision_shapes;

	HairGroom3D *hair = nullptr;
	Ref<RefCounted> solver;
	bool active = false;
	bool setup_queued = false;
	double step_time_usec = 0.0;
	double deform_time_usec = 0.0;

	// Per guide and per particle.
	LocalVector<Guide> guides;
	PackedInt32Array root_particles;
	PackedVector3Array rest_roots;
	PackedVector3Array rest_particles; // Local positions at rest, in solver order.
	PackedVector3Array offsets; // Local move of every guide particle since rest.
	// Per strand of the first level, in mesh order.
	LocalVector<Binding> bindings;
	LocalVector<int> strand_first_vertex;
	LocalVector<int> strand_point_count;
	PackedVector3Array rest_vertices;
	Vector<uint8_t> upload;
	Transform3D to_local; // Of the current step, for the worker tasks.
	Ref<ArrayMesh> mesh;
	AABB rest_aabb;

	void _clear();
	void _queue_setup();
	void _setup();
	void _on_hair_rebuilt();
	void _collect_colliders(const Transform3D &p_to_world, PackedVector3Array &r_sphere_centers, PackedFloat32Array &r_sphere_radii, PackedVector3Array &r_capsule_a, PackedVector3Array &r_capsule_b, PackedFloat32Array &r_capsule_radii) const;
	void _deform_chunk(uint32_t p_chunk, void *p_unused);
	void _apply_parameters();
	void _on_physics_frame(double p_delta);

	static constexpr int CHUNK = 256;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_hair_path(const NodePath &p_path);
	NodePath get_hair_path() const { return hair_path; }
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_guide_count(int p_count);
	int get_guide_count() const { return guide_count; }
	void set_gravity(const Vector3 &p_gravity);
	Vector3 get_gravity() const { return gravity; }
	void set_damping(float p_damping);
	float get_damping() const { return damping; }
	void set_bending(bool p_bending);
	bool is_bending() const { return bending; }
	void set_bend_compliance(float p_compliance);
	float get_bend_compliance() const { return bend_compliance; }
	void set_wind(const Vector3 &p_wind);
	Vector3 get_wind() const { return wind; }
	void set_wind_drag(float p_drag);
	float get_wind_drag() const { return wind_drag; }
	void set_substeps(int p_substeps);
	int get_substeps() const { return substeps; }
	void set_collision_shapes(const TypedArray<NodePath> &p_shapes);
	TypedArray<NodePath> get_collision_shapes() const { return collision_shapes; }

	// True when the simulation runs: the solver is there, the hair has a groom and its meshes are bound.
	bool is_active() const { return active; }
	int get_simulated_strand_count() const { return guides.size(); }
	double get_step_time_usec() const { return step_time_usec; }
	double get_deform_time_usec() const { return deform_time_usec; }
	// The vertices of the first level as they were last sent to the graphics card (empty when not active). For tests and tools.
	PackedVector3Array get_moved_vertices() const;
	// One simulation step by hand, for tests and for fixed-step games that turn `enabled` off.
	void step(double p_delta);
	// Puts the hair back to its rest pose and forgets all motion.
	void reset();

	HairGroomSimulation() {}
};
