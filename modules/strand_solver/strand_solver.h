/**************************************************************************/
/*  strand_solver.h                                                       */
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

#include "strand_core.h"

#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

// Simulation of many particle strands (ropes, cables, hair, yarn) with position based dynamics. The stretch (and
// optionally bend) constraints of a strand are solved all at once with a banded direct solver, see strand_core.h.
class StrandSolver : public RefCounted {
	GDCLASS(StrandSolver, RefCounted);

public:
	enum Solver {
		SOLVER_DIRECT,
		SOLVER_ITERATIVE,
	};

private:
	strand_core::Data data;
	strand_core::Params params;
	strand_core::World world;
	Solver solver = SOLVER_DIRECT;
	int substeps = 4;
	bool threaded = true;
	double last_step_us = 0.0;
	bool shared_particles = false; // A grid was added: strands share particles, so the phases run one after another.

	void _sync_params();

protected:
	static void _bind_methods();

public:
	int add_strand(const PackedVector3Array &p_positions, const PackedFloat32Array &p_inverse_masses);
	int add_grid(const PackedVector3Array &p_positions, const PackedFloat32Array &p_inverse_masses, int p_width, int p_height);
	PackedInt32Array get_strand_particles(int p_strand) const;
	void set_positions_at(const PackedInt32Array &p_particles, const PackedVector3Array &p_positions);
	void clear();
	int get_strand_count() const { return data.strand_count(); }
	int get_particle_count() const { return data.particle_count(); }
	int get_strand_size(int p_strand) const;

	void step(double p_delta);

	PackedVector3Array get_positions() const;
	PackedVector3Array get_velocities() const;
	Vector3 get_position(int p_particle) const;
	void set_position(int p_particle, const Vector3 &p_position);
	void set_velocity(int p_particle, const Vector3 &p_velocity);
	void set_inverse_mass(int p_particle, float p_inverse_mass);
	float get_inverse_mass(int p_particle) const;

	void set_obstacles(bool p_has_ground, double p_ground_height, const PackedVector3Array &p_sphere_centers, const PackedFloat32Array &p_sphere_radii);
	void set_capsules(const PackedVector3Array &p_a, const PackedVector3Array &p_b, const PackedFloat32Array &p_radii);
	void set_wind(const Vector3 &p_wind, float p_drag);
	Dictionary get_strain() const;
	double get_last_step_time_usec() const { return last_step_us; }

	void set_solver(Solver p_solver) { solver = p_solver; }
	Solver get_solver() const { return solver; }
	void set_substeps(int p_substeps) { substeps = CLAMP(p_substeps, 1, 256); }
	int get_substeps() const { return substeps; }
	void set_iterations(int p_iterations) { params.iterations = CLAMP(p_iterations, 1, 1024); }
	int get_iterations() const { return params.iterations; }
	void set_newton_passes(int p_passes) { params.newton = CLAMP(p_passes, 1, 16); }
	int get_newton_passes() const { return params.newton; }
	void set_polish_sweeps(int p_sweeps) { params.polish = CLAMP(p_sweeps, 0, 64); }
	int get_polish_sweeps() const { return params.polish; }
	void set_gravity(const Vector3 &p_gravity);
	Vector3 get_gravity() const { return Vector3(params.gravity[0], params.gravity[1], params.gravity[2]); }
	void set_damping(float p_damping) { params.damping = MAX(0.0f, p_damping); }
	float get_damping() const { return params.damping; }
	void set_stretch_compliance(float p_compliance) { params.stretch_compliance = MAX(0.0f, p_compliance); }
	float get_stretch_compliance() const { return params.stretch_compliance; }
	void set_bend_compliance(float p_compliance) { params.bend_compliance = MAX(0.0f, p_compliance); }
	float get_bend_compliance() const { return params.bend_compliance; }
	void set_bending(bool p_bending) { params.bending = p_bending; }
	bool is_bending() const { return params.bending; }
	void set_friction(float p_friction) { world.friction = MAX(0.0f, p_friction); }
	float get_friction() const { return world.friction; }
	void set_thickness(float p_thickness) { world.thickness = MAX(0.0f, p_thickness); }
	float get_thickness() const { return world.thickness; }
	void set_threaded(bool p_threaded) { threaded = p_threaded; }
	bool is_threaded() const { return threaded; }
};

VARIANT_ENUM_CAST(StrandSolver::Solver);
