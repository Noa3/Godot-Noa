/**************************************************************************/
/*  strand_solver.cpp                                                     */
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

#include "strand_solver.h"

#include "core/object/class_db.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"

namespace {

// One task: a range of strands that own their particles; all substeps in a row.
struct RopeContext {
	strand_core::Data *data;
	const strand_core::Params *params;
	const strand_core::World *world;
	int substeps;
	float h;
	int strands;
	int per_task;
};

void _rope_task(void *p_userdata, uint32_t p_index) {
	const RopeContext *c = static_cast<const RopeContext *>(p_userdata);
	thread_local strand_core::Scratch scratch;
	const int begin = (int)p_index * c->per_task;
	const int end = MIN(c->strands, begin + c->per_task);
	for (int s = begin; s < end; s++) {
		for (int k = 0; k < c->substeps; k++) {
			strand_core::substep_strand(*c->data, *c->params, c->world, s, c->h, scratch);
		}
	}
}

// Phased path (cloth and nets): one parallel region per phase.
struct PhaseContext {
	strand_core::Data *data;
	const strand_core::Params *params;
	const strand_core::World *world;
	float h;
	int phase; // 0 predict, 1 solve, 2 collide and finish.
	int family;
	int count; // Particles (phase 0, 2) or strands of the family (phase 1).
	int per_task;
	const std::vector<int> *family_strands;
};

void _phase_task(void *p_userdata, uint32_t p_index) {
	const PhaseContext *c = static_cast<const PhaseContext *>(p_userdata);
	thread_local strand_core::Scratch scratch;
	const int begin = (int)p_index * c->per_task;
	const int end = MIN(c->count, begin + c->per_task);
	if (c->phase == 0) {
		strand_core::predict_particles(*c->data, *c->params, begin, end, c->h);
	} else if (c->phase == 1) {
		for (int i = begin; i < end; i++) {
			strand_core::solve_strand(*c->data, *c->params, (*c->family_strands)[i], c->h, scratch);
		}
	} else {
		if (c->world) {
			strand_core::collide_particles(*c->data, *c->world, begin, end);
		}
		strand_core::finish_particles(*c->data, begin, end, c->h);
	}
}

} // namespace

int StrandSolver::add_strand(const PackedVector3Array &p_positions, const PackedFloat32Array &p_inverse_masses) {
	const int n = p_positions.size();
	ERR_FAIL_COND_V_MSG(n < 2, -1, "A strand needs at least two particles.");
	ERR_FAIL_COND_V_MSG(p_inverse_masses.size() != n, -1, "positions and inverse_masses must have the same size.");
	std::vector<float> xyz(n * 3);
	std::vector<float> w(n);
	for (int i = 0; i < n; i++) {
		const Vector3 p = p_positions[i];
		xyz[i * 3] = p.x;
		xyz[i * 3 + 1] = p.y;
		xyz[i * 3 + 2] = p.z;
		w[i] = MAX(0.0f, p_inverse_masses[i]);
	}
	const int base = strand_core::add_particles(data, xyz, w);
	std::vector<int32_t> ids(n);
	for (int i = 0; i < n; i++) {
		ids[i] = base + i;
	}
	return strand_core::add_strand_slots(data, ids, 0);
}

int StrandSolver::add_grid(const PackedVector3Array &p_positions, const PackedFloat32Array &p_inverse_masses, int p_width, int p_height) {
	ERR_FAIL_COND_V_MSG(p_width < 2 || p_height < 2, -1, "A grid needs at least 2 x 2 particles.");
	const int n = p_width * p_height;
	ERR_FAIL_COND_V_MSG(p_positions.size() != n || p_inverse_masses.size() != n, -1, "positions and inverse_masses need width * height elements.");
	std::vector<float> xyz(n * 3);
	std::vector<float> w(n);
	for (int i = 0; i < n; i++) {
		const Vector3 p = p_positions[i];
		xyz[i * 3] = p.x;
		xyz[i * 3 + 1] = p.y;
		xyz[i * 3 + 2] = p.z;
		w[i] = MAX(0.0f, p_inverse_masses[i]);
	}
	const int base = strand_core::add_particles(data, xyz, w);
	int first = -1;
	// Warp yarns: the columns (family 0). Weft yarns: the rows (family 1).
	for (int x = 0; x < p_width; x++) {
		std::vector<int32_t> ids(p_height);
		for (int y = 0; y < p_height; y++) {
			ids[y] = base + y * p_width + x;
		}
		const int s = strand_core::add_strand_slots(data, ids, 0);
		first = first < 0 ? s : first;
	}
	for (int y = 0; y < p_height; y++) {
		std::vector<int32_t> ids(p_width);
		for (int x = 0; x < p_width; x++) {
			ids[x] = base + y * p_width + x;
		}
		strand_core::add_strand_slots(data, ids, 1);
	}
	shared_particles = true;
	return first;
}

void StrandSolver::clear() {
	data = strand_core::Data();
	shared_particles = false;
}

PackedInt32Array StrandSolver::get_strand_particles(int p_strand) const {
	PackedInt32Array out;
	ERR_FAIL_INDEX_V(p_strand, data.strand_count(), out);
	for (int k = data.starts[p_strand]; k < data.starts[p_strand + 1]; k++) {
		out.push_back(data.idx[k]);
	}
	return out;
}

int StrandSolver::get_strand_size(int p_strand) const {
	ERR_FAIL_INDEX_V(p_strand, data.strand_count(), 0);
	return data.starts[p_strand + 1] - data.starts[p_strand];
}

void StrandSolver::set_positions_at(const PackedInt32Array &p_particles, const PackedVector3Array &p_positions) {
	ERR_FAIL_COND(p_particles.size() != p_positions.size());
	const int count = data.particle_count();
	for (int k = 0; k < p_particles.size(); k++) {
		const int i = p_particles[k];
		ERR_CONTINUE(i < 0 || i >= count);
		const double *o = &data.origin[data.particle_origin[i] * 3];
		const Vector3 p = p_positions[k];
		data.pos[i * 3] = (float)(p.x - o[0]);
		data.pos[i * 3 + 1] = (float)(p.y - o[1]);
		data.pos[i * 3 + 2] = (float)(p.z - o[2]);
	}
}

void StrandSolver::set_gravity(const Vector3 &p_gravity) {
	params.gravity[0] = p_gravity.x;
	params.gravity[1] = p_gravity.y;
	params.gravity[2] = p_gravity.z;
}

void StrandSolver::set_wind(const Vector3 &p_wind, float p_drag) {
	params.wind[0] = p_wind.x;
	params.wind[1] = p_wind.y;
	params.wind[2] = p_wind.z;
	params.drag = MAX(0.0f, p_drag);
}

void StrandSolver::_sync_params() {
	params.direct = solver == SOLVER_DIRECT;
}

void StrandSolver::step(double p_delta) {
	const int strands = data.strand_count();
	if (strands == 0 || p_delta <= 0.0) {
		return;
	}
	_sync_params();
	const uint64_t t0 = OS::get_singleton()->get_ticks_usec();
	const float h = (float)(p_delta / substeps);
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const int threads = pool ? pool->get_thread_count() : 1;
	const int particles = data.particle_count();
	const bool parallel = threaded && threads > 1 && particles * substeps >= 4096;

	if (!shared_particles) {
		RopeContext ctx = { &data, &params, &world, substeps, h, strands, strands };
		if (parallel && strands >= 2) {
			const int tasks = MIN(strands, threads * 4);
			ctx.per_task = (strands + tasks - 1) / tasks;
			const int groups = (strands + ctx.per_task - 1) / ctx.per_task;
			WorkerThreadPool::GroupID group = pool->add_native_group_task(&_rope_task, &ctx, groups, -1, true, "StrandSolver");
			pool->wait_for_group_task_completion(group);
		} else {
			_rope_task(&ctx, 0);
		}
	} else {
		std::vector<std::vector<int>> by_family(data.family_count);
		for (int s = 0; s < strands; s++) {
			by_family[data.family[s]].push_back(s);
		}
		auto run = [&](PhaseContext &c, int p_count) {
			c.count = p_count;
			if (parallel && p_count >= 64) {
				const int tasks = MIN(p_count, threads * 4);
				c.per_task = (p_count + tasks - 1) / tasks;
				const int groups = (p_count + c.per_task - 1) / c.per_task;
				WorkerThreadPool::GroupID group = pool->add_native_group_task(&_phase_task, &c, groups, -1, true, "StrandSolver");
				pool->wait_for_group_task_completion(group);
			} else {
				c.per_task = MAX(p_count, 1);
				_phase_task(&c, 0);
			}
		};
		PhaseContext c = { &data, &params, &world, h, 0, 0, 0, 1, nullptr };
		for (int sub = 0; sub < substeps; sub++) {
			c.phase = 0;
			run(c, particles);
			c.phase = 1;
			for (int f = 0; f < data.family_count; f++) {
				c.family_strands = &by_family[f];
				run(c, (int)by_family[f].size());
			}
			c.phase = 2;
			run(c, particles);
		}
	}
	last_step_us = (double)(OS::get_singleton()->get_ticks_usec() - t0);
}

PackedVector3Array StrandSolver::get_positions() const {
	PackedVector3Array out;
	out.resize(data.particle_count());
	Vector3 *w = out.ptrw();
	for (int i = 0; i < data.particle_count(); i++) {
		const double *o = &data.origin[data.particle_origin[i] * 3];
		w[i] = Vector3(o[0] + data.pos[i * 3], o[1] + data.pos[i * 3 + 1], o[2] + data.pos[i * 3 + 2]);
	}
	return out;
}

PackedVector3Array StrandSolver::get_velocities() const {
	PackedVector3Array out;
	out.resize(data.particle_count());
	Vector3 *w = out.ptrw();
	for (int i = 0; i < data.particle_count(); i++) {
		w[i] = Vector3(data.vel[i * 3], data.vel[i * 3 + 1], data.vel[i * 3 + 2]);
	}
	return out;
}

Vector3 StrandSolver::get_position(int p_particle) const {
	ERR_FAIL_INDEX_V(p_particle, data.particle_count(), Vector3());
	const double *o = &data.origin[data.particle_origin[p_particle] * 3];
	return Vector3(o[0] + data.pos[p_particle * 3], o[1] + data.pos[p_particle * 3 + 1], o[2] + data.pos[p_particle * 3 + 2]);
}

void StrandSolver::set_position(int p_particle, const Vector3 &p_position) {
	ERR_FAIL_INDEX(p_particle, data.particle_count());
	const double *o = &data.origin[data.particle_origin[p_particle] * 3];
	data.pos[p_particle * 3] = (float)(p_position.x - o[0]);
	data.pos[p_particle * 3 + 1] = (float)(p_position.y - o[1]);
	data.pos[p_particle * 3 + 2] = (float)(p_position.z - o[2]);
}

void StrandSolver::set_velocity(int p_particle, const Vector3 &p_velocity) {
	ERR_FAIL_INDEX(p_particle, data.particle_count());
	data.vel[p_particle * 3] = p_velocity.x;
	data.vel[p_particle * 3 + 1] = p_velocity.y;
	data.vel[p_particle * 3 + 2] = p_velocity.z;
}

void StrandSolver::set_inverse_mass(int p_particle, float p_inverse_mass) {
	ERR_FAIL_INDEX(p_particle, data.particle_count());
	data.inv_mass[p_particle] = MAX(0.0f, p_inverse_mass);
}

float StrandSolver::get_inverse_mass(int p_particle) const {
	ERR_FAIL_INDEX_V(p_particle, data.particle_count(), 0.0f);
	return data.inv_mass[p_particle];
}

void StrandSolver::set_obstacles(bool p_has_ground, double p_ground_height, const PackedVector3Array &p_sphere_centers, const PackedFloat32Array &p_sphere_radii) {
	ERR_FAIL_COND(p_sphere_centers.size() != p_sphere_radii.size());
	world.has_ground = p_has_ground;
	world.ground_y = p_ground_height;
	world.spheres.clear();
	for (int i = 0; i < p_sphere_centers.size(); i++) {
		const Vector3 c = p_sphere_centers[i];
		world.spheres.push_back(c.x);
		world.spheres.push_back(c.y);
		world.spheres.push_back(c.z);
		world.spheres.push_back(p_sphere_radii[i]);
	}
}

void StrandSolver::set_capsules(const PackedVector3Array &p_a, const PackedVector3Array &p_b, const PackedFloat32Array &p_radii) {
	ERR_FAIL_COND(p_a.size() != p_b.size() || p_a.size() != p_radii.size());
	world.capsules.clear();
	for (int i = 0; i < p_a.size(); i++) {
		const Vector3 a = p_a[i], b = p_b[i];
		const float v[7] = { a.x, a.y, a.z, b.x, b.y, b.z, p_radii[i] };
		world.capsules.insert(world.capsules.end(), v, v + 7);
	}
}

Dictionary StrandSolver::get_strain() const {
	float mx, mean;
	strand_core::strain(data, mx, mean);
	Dictionary d;
	d["max"] = mx;
	d["mean"] = mean;
	return d;
}

void StrandSolver::_bind_methods() {
	ClassDB::bind_method(D_METHOD("add_strand", "positions", "inverse_masses"), &StrandSolver::add_strand);
	ClassDB::bind_method(D_METHOD("clear"), &StrandSolver::clear);
	ClassDB::bind_method(D_METHOD("get_strand_count"), &StrandSolver::get_strand_count);
	ClassDB::bind_method(D_METHOD("get_particle_count"), &StrandSolver::get_particle_count);
	ClassDB::bind_method(D_METHOD("add_grid", "positions", "inverse_masses", "width", "height"), &StrandSolver::add_grid);
	ClassDB::bind_method(D_METHOD("get_strand_particles", "strand"), &StrandSolver::get_strand_particles);
	ClassDB::bind_method(D_METHOD("set_positions_at", "particles", "positions"), &StrandSolver::set_positions_at);
	ClassDB::bind_method(D_METHOD("set_capsules", "a", "b", "radii"), &StrandSolver::set_capsules);
	ClassDB::bind_method(D_METHOD("set_wind", "wind", "drag"), &StrandSolver::set_wind);
	ClassDB::bind_method(D_METHOD("get_strand_size", "strand"), &StrandSolver::get_strand_size);
	ClassDB::bind_method(D_METHOD("step", "delta"), &StrandSolver::step);
	ClassDB::bind_method(D_METHOD("get_positions"), &StrandSolver::get_positions);
	ClassDB::bind_method(D_METHOD("get_velocities"), &StrandSolver::get_velocities);
	ClassDB::bind_method(D_METHOD("get_position", "particle"), &StrandSolver::get_position);
	ClassDB::bind_method(D_METHOD("set_position", "particle", "position"), &StrandSolver::set_position);
	ClassDB::bind_method(D_METHOD("set_velocity", "particle", "velocity"), &StrandSolver::set_velocity);
	ClassDB::bind_method(D_METHOD("set_inverse_mass", "particle", "inverse_mass"), &StrandSolver::set_inverse_mass);
	ClassDB::bind_method(D_METHOD("get_inverse_mass", "particle"), &StrandSolver::get_inverse_mass);
	ClassDB::bind_method(D_METHOD("set_obstacles", "has_ground", "ground_height", "sphere_centers", "sphere_radii"), &StrandSolver::set_obstacles);
	ClassDB::bind_method(D_METHOD("get_strain"), &StrandSolver::get_strain);
	ClassDB::bind_method(D_METHOD("get_last_step_time_usec"), &StrandSolver::get_last_step_time_usec);

	ClassDB::bind_method(D_METHOD("set_solver", "solver"), &StrandSolver::set_solver);
	ClassDB::bind_method(D_METHOD("get_solver"), &StrandSolver::get_solver);
	ClassDB::bind_method(D_METHOD("set_substeps", "substeps"), &StrandSolver::set_substeps);
	ClassDB::bind_method(D_METHOD("get_substeps"), &StrandSolver::get_substeps);
	ClassDB::bind_method(D_METHOD("set_iterations", "iterations"), &StrandSolver::set_iterations);
	ClassDB::bind_method(D_METHOD("get_iterations"), &StrandSolver::get_iterations);
	ClassDB::bind_method(D_METHOD("set_newton_passes", "passes"), &StrandSolver::set_newton_passes);
	ClassDB::bind_method(D_METHOD("get_newton_passes"), &StrandSolver::get_newton_passes);
	ClassDB::bind_method(D_METHOD("set_polish_sweeps", "sweeps"), &StrandSolver::set_polish_sweeps);
	ClassDB::bind_method(D_METHOD("get_polish_sweeps"), &StrandSolver::get_polish_sweeps);
	ClassDB::bind_method(D_METHOD("set_gravity", "gravity"), &StrandSolver::set_gravity);
	ClassDB::bind_method(D_METHOD("get_gravity"), &StrandSolver::get_gravity);
	ClassDB::bind_method(D_METHOD("set_damping", "damping"), &StrandSolver::set_damping);
	ClassDB::bind_method(D_METHOD("get_damping"), &StrandSolver::get_damping);
	ClassDB::bind_method(D_METHOD("set_stretch_compliance", "compliance"), &StrandSolver::set_stretch_compliance);
	ClassDB::bind_method(D_METHOD("get_stretch_compliance"), &StrandSolver::get_stretch_compliance);
	ClassDB::bind_method(D_METHOD("set_bend_compliance", "compliance"), &StrandSolver::set_bend_compliance);
	ClassDB::bind_method(D_METHOD("get_bend_compliance"), &StrandSolver::get_bend_compliance);
	ClassDB::bind_method(D_METHOD("set_bending", "bending"), &StrandSolver::set_bending);
	ClassDB::bind_method(D_METHOD("is_bending"), &StrandSolver::is_bending);
	ClassDB::bind_method(D_METHOD("set_friction", "friction"), &StrandSolver::set_friction);
	ClassDB::bind_method(D_METHOD("get_friction"), &StrandSolver::get_friction);
	ClassDB::bind_method(D_METHOD("set_thickness", "thickness"), &StrandSolver::set_thickness);
	ClassDB::bind_method(D_METHOD("get_thickness"), &StrandSolver::get_thickness);
	ClassDB::bind_method(D_METHOD("set_threaded", "threaded"), &StrandSolver::set_threaded);
	ClassDB::bind_method(D_METHOD("is_threaded"), &StrandSolver::is_threaded);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "solver", PROPERTY_HINT_ENUM, "Direct,Iterative"), "set_solver", "get_solver");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "substeps", PROPERTY_HINT_RANGE, "1,256,1"), "set_substeps", "get_substeps");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "iterations", PROPERTY_HINT_RANGE, "1,1024,1"), "set_iterations", "get_iterations");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "newton_passes", PROPERTY_HINT_RANGE, "1,16,1"), "set_newton_passes", "get_newton_passes");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "polish_sweeps", PROPERTY_HINT_RANGE, "0,64,1"), "set_polish_sweeps", "get_polish_sweeps");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "gravity"), "set_gravity", "get_gravity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "damping", PROPERTY_HINT_RANGE, "0,100,0.01,or_greater"), "set_damping", "get_damping");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "stretch_compliance", PROPERTY_HINT_RANGE, "0,0.01,0.0000001,or_greater"), "set_stretch_compliance", "get_stretch_compliance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bend_compliance", PROPERTY_HINT_RANGE, "0,0.01,0.0000001,or_greater"), "set_bend_compliance", "get_bend_compliance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "bending"), "set_bending", "is_bending");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "friction", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_friction", "get_friction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "thickness", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater"), "set_thickness", "get_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "threaded"), "set_threaded", "is_threaded");

	BIND_ENUM_CONSTANT(SOLVER_DIRECT);
	BIND_ENUM_CONSTANT(SOLVER_ITERATIVE);
}
