// Strand solver core: XPBD for particle strands (ropes, cables, hair, cloth yarn). No engine dependencies, so
// the same code is used by the module, the standalone benchmark and the tests.
//
// A strand is a chain of particles. Constraints along it: one distance constraint per segment (stretch) and,
// optionally, a bending constraint per interior particle: the second difference x[i-1] - 2 x[i] + x[i+1] has to
// vanish (a straight rod). It is linear in the positions, so it resists bending from the first moment on, which a
// distance constraint between particles i and i + 2 does not do for a straight strand.
//
// Two ways to solve the constraints of one substep:
//  * ITERATIVE: Gauss-Seidel sweeps over the constraints (the usual XPBD/PBD). A correction travels one
//    constraint per sweep, so a long strand with a heavy end stretches like rubber unless many sweeps are used.
//  * DIRECT: all constraints of the strand at once. The constraint matrix A = J W J^T + compliance is banded
//    (half bandwidth 1 for the stretch, 2 for the bending, which has one matrix for all three axes), so one banded
//    LDL^T solve per substep and constraint group gives the
//    corrections for the whole strand and tension reaches the far end in one step (Deul et al. 2018, "Direct
//    Position-Based Solver for Stiff Rods", for the idea; this is an independent implementation).

#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace strand_core {

struct Params {
	float gravity[3] = { 0.0f, -9.81f, 0.0f };
	float damping = 0.0f; // Velocity damping per second (v *= 1 - damping * h).
	float wind[3] = { 0.0f, 0.0f, 0.0f }; // Air velocity.
	float drag = 0.0f; // 1/s: the velocity relaxes toward the wind at this rate.
	float stretch_compliance = 0.0f; // XPBD compliance alpha in m/N.
	float bend_compliance = 1e-4f;
	bool bending = false;
	bool direct = true;
	int iterations = 1; // Gauss-Seidel sweeps per substep (iterative only).
	int newton = 1; // Re-linearisations per substep (direct only).
	int polish = 0; // Direct: Gauss-Seidel sweeps after the direct solve (cleans up what the linearisation missed).
	float max_step = 0.0f; // Direct: largest correction of a particle per pass as a fraction of its segment length, 0 = unlimited (damped Newton).
};

// Data of all strands in structure-of-arrays form. A strand is an ordered list of particles (idx[starts[s] .. starts[s + 1])).
// Particles can belong to several strands (the warp and weft yarns of a cloth share their crossings); strands of the
// same family never share a particle, so one family can be solved in parallel. Positions are stored relative to the
// origin of the particle's object, which keeps float precision high far from the world origin.
struct Data {
	std::vector<int32_t> starts; // Per strand, plus the end: range in idx.
	std::vector<int32_t> idx; // Particle index of every strand slot.
	std::vector<float> rest; // Per slot: rest length to the next slot of the strand.
	std::vector<float> rest2; // Per slot: rest length to the slot after the next.
	std::vector<int32_t> family; // Per strand.
	std::vector<double> origin; // 3 per origin id.
	std::vector<int32_t> particle_origin; // Per particle: origin id.
	std::vector<float> pos; // 3 floats per particle.
	std::vector<float> prev; // Position at the start of the substep.
	std::vector<float> vel;
	std::vector<float> inv_mass;
	int family_count = 0;

	int particle_count() const { return (int)inv_mass.size(); }
	int strand_count() const { return (int)family.size(); }
};

// Adds particles of one object. p_xyz are world positions (3 per particle); the first one becomes the origin. Returns the first new particle index.
inline int add_particles(Data &d, const std::vector<float> &p_xyz, const std::vector<float> &p_inv_mass) {
	const int n = (int)p_inv_mass.size();
	const int base = d.particle_count();
	const int origin_id = (int)d.origin.size() / 3;
	const double o[3] = { p_xyz[0], p_xyz[1], p_xyz[2] };
	d.origin.push_back(o[0]);
	d.origin.push_back(o[1]);
	d.origin.push_back(o[2]);
	for (int i = 0; i < n; i++) {
		for (int k = 0; k < 3; k++) {
			const float v = (float)(p_xyz[i * 3 + k] - o[k]);
			d.pos.push_back(v);
			d.prev.push_back(v);
			d.vel.push_back(0.0f);
		}
		d.inv_mass.push_back(p_inv_mass[i]);
		d.particle_origin.push_back(origin_id);
	}
	return base;
}

// Adds a strand through the given particles (global indices). Rest lengths come from the current positions.
inline int add_strand_slots(Data &d, const std::vector<int32_t> &p_particles, int p_family) {
	if (d.starts.empty()) {
		d.starts.push_back(0);
	}
	const int n = (int)p_particles.size();
	auto dist = [&](int a, int b) {
		const float dx = d.pos[b * 3] - d.pos[a * 3], dy = d.pos[b * 3 + 1] - d.pos[a * 3 + 1], dz = d.pos[b * 3 + 2] - d.pos[a * 3 + 2];
		return std::sqrt(dx * dx + dy * dy + dz * dz);
	};
	for (int i = 0; i < n; i++) {
		d.idx.push_back(p_particles[i]);
		d.rest.push_back(i + 1 < n ? dist(p_particles[i], p_particles[i + 1]) : 0.0f);
		d.rest2.push_back(i + 2 < n ? dist(p_particles[i], p_particles[i + 2]) : 0.0f);
	}
	d.starts.push_back((int)d.idx.size());
	d.family.push_back(p_family);
	if (p_family + 1 > d.family_count) {
		d.family_count = p_family + 1;
	}
	return (int)d.family.size() - 1;
}

// Convenience for tests: one object, one strand.
inline void add_strand(Data &d, const std::vector<float> &p_xyz, const std::vector<float> &p_inv_mass) {
	const int base = add_particles(d, p_xyz, p_inv_mass);
	std::vector<int32_t> ids(p_inv_mass.size());
	for (size_t i = 0; i < ids.size(); i++) {
		ids[i] = base + (int)i;
	}
	add_strand_slots(d, ids, 0);
}

// Obstacles, in world space.
struct World {
	bool has_ground = false;
	double ground_y = 0.0;
	float friction = 0.5f; // Coulomb coefficient for contacts.
	float thickness = 0.0f; // Radius of a particle.
	std::vector<float> spheres; // x, y, z, radius per sphere.
	std::vector<float> capsules; // ax, ay, az, bx, by, bz, radius per capsule.
};

// One constraint of the current linearisation.
struct Con {
	int a, b; // Particle indices (global).
	float wa, wb;
	float dir[3]; // Unit vector from a to b.
	float c; // Constraint value |pb - pa| - rest.
	float alpha; // Compliance / h^2.
	float rest;
};

inline void eval(const float *p_pos, Con &k) {
	float dx = p_pos[k.b * 3] - p_pos[k.a * 3];
	float dy = p_pos[k.b * 3 + 1] - p_pos[k.a * 3 + 1];
	float dz = p_pos[k.b * 3 + 2] - p_pos[k.a * 3 + 2];
	float len = std::sqrt(dx * dx + dy * dy + dz * dz);
	if (len < 1e-9f) {
		k.dir[0] = 0.0f;
		k.dir[1] = 1.0f;
		k.dir[2] = 0.0f;
		k.c = -k.rest;
		return;
	}
	const float inv = 1.0f / len;
	k.dir[0] = dx * inv;
	k.dir[1] = dy * inv;
	k.dir[2] = dz * inv;
	k.c = len - k.rest;
}

// Scratch memory of one worker (reused between strands).
struct Scratch {
	std::vector<Con> cons;
	std::vector<float> band; // Lower band of A, (bw + 1) floats per constraint: [diag, A(i, i-1), ... A(i, i-bw)].
	std::vector<float> rhs;
	std::vector<float> lambda;
};

inline void build_constraints(const Data &d, const Params &p, int p_strand, float p_h, Scratch &s) {
	const int first = d.starts[p_strand], n = d.starts[p_strand + 1] - first;
	s.cons.clear();
	const float inv_h2 = 1.0f / (p_h * p_h);
	for (int i = 0; i + 1 < n; i++) {
		const int slot = first + i;
		const int a = d.idx[slot];
		Con k;
		k.a = a;
		k.b = d.idx[slot + 1];
		k.wa = d.inv_mass[a];
		k.wb = d.inv_mass[k.b];
		k.rest = d.rest[slot];
		k.alpha = p.stretch_compliance * inv_h2;
		k.dir[0] = k.dir[1] = k.dir[2] = 0.0f;
		k.c = 0.0f;
		s.cons.push_back(k);
	}
}

// Gauss-Seidel over all constraints of the strand.
inline void solve_iterative(Data &d, const Params &p, int p_strand, float p_h, Scratch &s) {
	build_constraints(d, p, p_strand, p_h, s);
	const int m = (int)s.cons.size();
	s.lambda.assign(m, 0.0f);
	float *pos = d.pos.data();
	for (int it = 0; it < p.iterations; it++) {
		for (int ci = 0; ci < m; ci++) {
			Con &k = s.cons[ci];
			const float w = k.wa + k.wb;
			if (w == 0.0f) {
				continue;
			}
			eval(pos, k);
			const float dl = (-k.c - k.alpha * s.lambda[ci]) / (w + k.alpha);
			s.lambda[ci] += dl;
			for (int j = 0; j < 3; j++) {
				pos[k.a * 3 + j] -= k.wa * k.dir[j] * dl;
				pos[k.b * 3 + j] += k.wb * k.dir[j] * dl;
			}
		}
	}
}

// Banded LDL^T of the whole strand. BW is the half bandwidth (1: stretch only, 4: stretch and bend).
template <int BW>
inline void solve_direct(Data &d, const Params &p, int p_strand, float p_h, Scratch &s) {
	build_constraints(d, p, p_strand, p_h, s);
	const int m = (int)s.cons.size();
	if (m == 0) {
		return;
	}
	constexpr int W = BW + 1;
	s.band.resize((size_t)m * W);
	s.rhs.resize(m);
	float *pos = d.pos.data();
	for (int newton = 0; newton < p.newton; newton++) {
		for (int ci = 0; ci < m; ci++) {
			eval(pos, s.cons[ci]);
		}
		// Assemble the lower band: A(i, i - k) for k = 0..BW.
		for (int i = 0; i < m; i++) {
			const Con &ci = s.cons[i];
			float *row = &s.band[(size_t)i * W];
			row[0] = ci.wa + ci.wb + ci.alpha;
			bool dead = row[0] < 1e-12f; // Both ends pinned and no compliance: nothing to solve, keep the matrix regular.
			if (dead) {
				row[0] = 1.0f;
			}
			for (int k = 1; k <= BW; k++) {
				float v = 0.0f;
				const int j = i - k;
				if (j >= 0) {
					const Con &cj = s.cons[j];
					// Shared particles: gradient of c w.r.t. particle q is (-dir if q == a, +dir if q == b).
					float dot = ci.dir[0] * cj.dir[0] + ci.dir[1] * cj.dir[1] + ci.dir[2] * cj.dir[2];
					if (ci.a == cj.a) {
						v += ci.wa * dot; // (-)(-)
					}
					if (ci.a == cj.b) {
						v -= ci.wa * dot; // (-)(+)
					}
					if (ci.b == cj.a) {
						v -= ci.wb * dot; // (+)(-)
					}
					if (ci.b == cj.b) {
						v += ci.wb * dot;
					}
				}
				row[k] = v;
			}
			s.rhs[i] = dead ? 0.0f : -ci.c;
		}
		// In-place LDL^T on the band: row[k] becomes L(i, i - k), row[0] becomes D(i).
		for (int i = 0; i < m; i++) {
			float *row = &s.band[(size_t)i * W];
			for (int k = BW; k >= 1; k--) {
				const int j = i - k;
				if (j < 0) {
					continue;
				}
				const float *rowj = &s.band[(size_t)j * W];
				float a = row[k];
				// Subtract sum over t of L(i, t) D(t) L(j, t), t from max(i - BW, j - BW, 0) to j - 1.
				const int t0 = i - BW > j - BW ? i - BW : j - BW;
				for (int t = t0 < 0 ? 0 : t0; t < j; t++) {
					const float *rowt = &s.band[(size_t)t * W];
					a -= row[i - t] * rowt[0] * rowj[j - t];
				}
				row[k] = a / rowj[0];
			}
			float dd = row[0];
			for (int k = 1; k <= BW; k++) {
				if (i - k < 0) {
					break;
				}
				const float *rowt = &s.band[(size_t)(i - k) * W];
				dd -= row[k] * row[k] * rowt[0];
			}
			row[0] = dd;
		}
		// Forward: L y = r.
		for (int i = 0; i < m; i++) {
			const float *row = &s.band[(size_t)i * W];
			float y = s.rhs[i];
			for (int k = 1; k <= BW && i - k >= 0; k++) {
				y -= row[k] * s.rhs[i - k];
			}
			s.rhs[i] = y;
		}
		// Diagonal.
		for (int i = 0; i < m; i++) {
			s.rhs[i] /= s.band[(size_t)i * W];
		}
		// Backward: L^T x = z.
		for (int i = m - 1; i >= 0; i--) {
			float x = s.rhs[i];
			for (int k = 1; k <= BW && i + k < m; k++) {
				x -= s.band[(size_t)(i + k) * W + k] * s.rhs[i + k];
			}
			s.rhs[i] = x;
		}
		// Damped Newton: the linearisation is only good for small corrections.
		float scale = 1.0f;
		if (p.max_step > 0.0f) {
			for (int ci = 0; ci < m; ci++) {
				const Con &k = s.cons[ci];
				const float w = k.wa > k.wb ? k.wa : k.wb;
				const float lim = p.max_step * k.rest;
				const float mag = w * std::fabs(s.rhs[ci]);
				if (mag > lim * scale) {
					scale = lim / mag;
				}
			}
			for (int ci = 0; ci < m; ci++) {
				s.rhs[ci] *= scale;
			}
		}
		// Apply: dp = W J^T dl.
		for (int ci = 0; ci < m; ci++) {
			const Con &k = s.cons[ci];
			const float dl = s.rhs[ci];
			for (int j = 0; j < 3; j++) {
				pos[k.a * 3 + j] -= k.wa * k.dir[j] * dl;
				pos[k.b * 3 + j] += k.wb * k.dir[j] * dl;
			}
		}
	}
}

// Predict, solve and update velocities of one strand for one substep.
// Bending of one strand, direct: the interior particles' second differences are the constraints (3 per particle,
// one matrix for the three axes). Pentadiagonal LDL^T.
inline void solve_bend_direct(Data &d, const Params &p, int p_strand, float p_h, Scratch &s) {
	const int first = d.starts[p_strand], n = d.starts[p_strand + 1] - first;
	const int m = n - 2;
	if (m < 1) {
		return;
	}
	const float alpha = p.bend_compliance / (p_h * p_h);
	s.band.resize((size_t)m * 3);
	s.rhs.resize((size_t)m * 3);
	float *pos = d.pos.data();
	// Constraint j (0..m-1) acts on the slots j, j + 1, j + 2 with coefficients 1, -2, 1.
	auto w = [&](int slot) { return d.inv_mass[d.idx[first + slot]]; };
	for (int j = 0; j < m; j++) {
		float *row = &s.band[(size_t)j * 3]; // [A(j, j), A(j, j-1), A(j, j-2)]
		row[0] = w(j) + 4.0f * w(j + 1) + w(j + 2) + alpha;
		row[1] = j >= 1 ? -2.0f * (w(j) + w(j + 1)) : 0.0f;
		row[2] = j >= 2 ? w(j) : 0.0f;
		if (row[0] < 1e-12f) {
			row[0] = 1.0f;
		}
		for (int k = 0; k < 3; k++) {
			const int a = d.idx[first + j] * 3 + k, b = d.idx[first + j + 1] * 3 + k, c = d.idx[first + j + 2] * 3 + k;
			s.rhs[(size_t)j * 3 + k] = -(pos[a] - 2.0f * pos[b] + pos[c]);
		}
	}
	// LDL^T with half bandwidth 2.
	for (int i = 0; i < m; i++) {
		float *row = &s.band[(size_t)i * 3];
		for (int k = 2; k >= 1; k--) {
			const int j = i - k;
			if (j < 0) {
				continue;
			}
			const float *rowj = &s.band[(size_t)j * 3];
			float a = row[k];
			if (k == 2) {
				// t from max(i - 2, j - 2) = j... the only earlier column is none (t < j and t >= i - 2 = j): nothing to subtract.
			} else {
				// k == 1, j = i - 1: t = i - 2 (if >= 0) with L(i, t) = row[2], L(j, t) = rowj[1], D(t).
				if (i - 2 >= 0) {
					a -= row[2] * s.band[(size_t)(i - 2) * 3] * rowj[1];
				}
			}
			row[k] = a / rowj[0];
		}
		float dd = row[0];
		for (int k = 1; k <= 2 && i - k >= 0; k++) {
			dd -= row[k] * row[k] * s.band[(size_t)(i - k) * 3];
		}
		row[0] = dd;
	}
	for (int k = 0; k < 3; k++) {
		for (int i = 0; i < m; i++) {
			const float *row = &s.band[(size_t)i * 3];
			float y = s.rhs[(size_t)i * 3 + k];
			for (int t = 1; t <= 2 && i - t >= 0; t++) {
				y -= row[t] * s.rhs[(size_t)(i - t) * 3 + k];
			}
			s.rhs[(size_t)i * 3 + k] = y / row[0];
		}
		for (int i = m - 1; i >= 0; i--) {
			float x = s.rhs[(size_t)i * 3 + k];
			for (int t = 1; t <= 2 && i + t < m; t++) {
				x -= s.band[(size_t)(i + t) * 3 + t] * s.rhs[(size_t)(i + t) * 3 + k];
			}
			s.rhs[(size_t)i * 3 + k] = x;
		}
	}
	for (int j = 0; j < m; j++) {
		const int a = d.idx[first + j], b = d.idx[first + j + 1], c = d.idx[first + j + 2];
		const float wa = d.inv_mass[a], wb = d.inv_mass[b], wc = d.inv_mass[c];
		for (int k = 0; k < 3; k++) {
			const float l = s.rhs[(size_t)j * 3 + k];
			pos[a * 3 + k] += wa * l;
			pos[b * 3 + k] -= 2.0f * wb * l;
			pos[c * 3 + k] += wc * l;
		}
	}
}

// Bending, Gauss-Seidel version of the same constraints.
inline void solve_bend_iterative(Data &d, const Params &p, int p_strand, float p_h, int p_sweeps, Scratch &s) {
	const int first = d.starts[p_strand], n = d.starts[p_strand + 1] - first;
	const int m = n - 2;
	if (m < 1) {
		return;
	}
	const float alpha = p.bend_compliance / (p_h * p_h);
	s.lambda.assign((size_t)m * 3, 0.0f);
	float *pos = d.pos.data();
	for (int it = 0; it < p_sweeps; it++) {
		for (int j = 0; j < m; j++) {
			const int a = d.idx[first + j], b = d.idx[first + j + 1], c = d.idx[first + j + 2];
			const float wa = d.inv_mass[a], wb = d.inv_mass[b], wc = d.inv_mass[c];
			const float den = wa + 4.0f * wb + wc + alpha;
			if (den < 1e-12f) {
				continue;
			}
			for (int k = 0; k < 3; k++) {
				const float c_val = pos[a * 3 + k] - 2.0f * pos[b * 3 + k] + pos[c * 3 + k];
				const float dl = (-c_val - alpha * s.lambda[(size_t)j * 3 + k]) / den;
				s.lambda[(size_t)j * 3 + k] += dl;
				pos[a * 3 + k] += wa * dl;
				pos[b * 3 + k] -= 2.0f * wb * dl;
				pos[c * 3 + k] += wc * dl;
			}
		}
	}
}

// Collisions of one particle range with the world.
inline void collide_particles(Data &d, const World &w, int p_first, int p_last) {
	float *pos = d.pos.data();
	const float *prev = d.prev.data();
	for (int i = p_first; i < p_last; i++) {
		if (d.inv_mass[i] <= 0.0f) {
			continue;
		}
		const double *o = &d.origin[d.particle_origin[i] * 3];
		float *x = &pos[i * 3];
		const float *x0 = &prev[i * 3];
		auto contact = [&](const float n[3], float pen) {
			// Push out along the normal, then position-level Coulomb friction on the tangential motion of the substep.
			x[0] += n[0] * pen;
			x[1] += n[1] * pen;
			x[2] += n[2] * pen;
			float dx = x[0] - x0[0], dy = x[1] - x0[1], dz = x[2] - x0[2];
			const float dn = dx * n[0] + dy * n[1] + dz * n[2];
			float tx = dx - dn * n[0], ty = dy - dn * n[1], tz = dz - dn * n[2];
			const float tl = std::sqrt(tx * tx + ty * ty + tz * tz);
			if (tl > 1e-12f) {
				const float f = w.friction * pen < tl ? w.friction * pen / tl : 1.0f;
				x[0] -= tx * f;
				x[1] -= ty * f;
				x[2] -= tz * f;
			}
		};
		if (w.has_ground) {
			const float limit = (float)(w.ground_y - o[1]) + w.thickness;
			if (x[1] < limit) {
				const float n[3] = { 0.0f, 1.0f, 0.0f };
				contact(n, limit - x[1]);
			}
		}
		for (size_t k = 0; k + 6 < w.capsules.size(); k += 7) {
			const float *c = &w.capsules[k];
			const float ax = (float)(c[0] - o[0]), ay = (float)(c[1] - o[1]), az = (float)(c[2] - o[2]);
			const float bx = (float)(c[3] - o[0]), by = (float)(c[4] - o[1]), bz = (float)(c[5] - o[2]);
			const float abx = bx - ax, aby = by - ay, abz = bz - az;
			const float ab2 = abx * abx + aby * aby + abz * abz;
			float t = ab2 > 1e-12f ? ((x[0] - ax) * abx + (x[1] - ay) * aby + (x[2] - az) * abz) / ab2 : 0.0f;
			t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
			const float dx = x[0] - (ax + abx * t), dy = x[1] - (ay + aby * t), dz = x[2] - (az + abz * t);
			const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
			const float r = c[6] + w.thickness;
			if (len < r && len > 1e-9f) {
				const float n[3] = { dx / len, dy / len, dz / len };
				contact(n, r - len);
			}
		}
		for (size_t k = 0; k + 3 < w.spheres.size(); k += 4) {
			const float cx = (float)(w.spheres[k] - o[0]), cy = (float)(w.spheres[k + 1] - o[1]), cz = (float)(w.spheres[k + 2] - o[2]);
			const float r = w.spheres[k + 3] + w.thickness;
			float dx = x[0] - cx, dy = x[1] - cy, dz = x[2] - cz;
			const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (len < r && len > 1e-9f) {
				const float n[3] = { dx / len, dy / len, dz / len };
				contact(n, r - len);
			}
		}
	}
}

// 1. Gravity and prediction for a particle range.
inline void predict_particles(Data &d, const Params &p, int p_first, int p_last, float p_h) {
	float *pos = d.pos.data();
	float *prev = d.prev.data();
	float *vel = d.vel.data();
	const float damp = 1.0f - p.damping * p_h;
	const float drag_h = p.drag * p_h < 1.0f ? p.drag * p_h : 1.0f;
	for (int i = p_first; i < p_last; i++) {
		for (int k = 0; k < 3; k++) {
			prev[i * 3 + k] = pos[i * 3 + k];
		}
		if (d.inv_mass[i] > 0.0f) {
			for (int k = 0; k < 3; k++) {
				vel[i * 3 + k] += (p.wind[k] - vel[i * 3 + k]) * drag_h;
				vel[i * 3 + k] = (vel[i * 3 + k] + p.gravity[k] * p_h) * damp;
				pos[i * 3 + k] += vel[i * 3 + k] * p_h;
			}
		}
	}
}

// 2. Constraints of one strand.
inline void solve_strand(Data &d, const Params &p, int p_strand, float p_h, Scratch &s) {
	if (p.direct) {
		solve_direct<1>(d, p, p_strand, p_h, s);
		if (p.bending) {
			solve_bend_direct(d, p, p_strand, p_h, s);
		}
		if (p.polish > 0) {
			Params q = p;
			q.iterations = p.polish;
			solve_iterative(d, q, p_strand, p_h, s);
		}
	} else {
		solve_iterative(d, p, p_strand, p_h, s);
		if (p.bending) {
			solve_bend_iterative(d, p, p_strand, p_h, p.iterations, s);
		}
	}
}

// 3. Velocities from the position change of a particle range.
inline void finish_particles(Data &d, int p_first, int p_last, float p_h) {
	const float inv_h = 1.0f / p_h;
	for (int i = p_first; i < p_last; i++) {
		for (int k = 0; k < 3; k++) {
			d.vel[i * 3 + k] = (d.pos[i * 3 + k] - d.prev[i * 3 + k]) * inv_h;
		}
	}
}

// One substep of a single strand that owns its particles (ropes): all three phases in a row.
inline void substep_strand(Data &d, const Params &p, const World *p_world, int p_strand, float p_h, Scratch &s) {
	// Only valid when the strand's particles are a contiguous range that no other strand uses.
	const int first = d.idx[d.starts[p_strand]], last = d.idx[d.starts[p_strand + 1] - 1] + 1;
	predict_particles(d, p, first, last, p_h);
	solve_strand(d, p, p_strand, p_h, s);
	if (p_world) {
		collide_particles(d, *p_world, first, last);
	}
	finish_particles(d, first, last, p_h);
}

// Largest and mean strain (|length / rest - 1|) over all stretch segments.
inline void strain(const Data &d, float &r_max, float &r_mean) {
	r_max = 0.0f;
	double sum = 0.0;
	int count = 0;
	for (int s = 0; s < d.strand_count(); s++) {
		for (int slot = d.starts[s]; slot + 1 < d.starts[s + 1]; slot++) {
			const int a = d.idx[slot], b = d.idx[slot + 1];
			float dx = d.pos[b * 3] - d.pos[a * 3], dy = d.pos[b * 3 + 1] - d.pos[a * 3 + 1], dz = d.pos[b * 3 + 2] - d.pos[a * 3 + 2];
			float e = std::fabs(std::sqrt(dx * dx + dy * dy + dz * dz) / d.rest[slot] - 1.0f);
			if (!(e == e)) {
				e = 1e9f;
			}
			if (e > r_max) {
				r_max = e;
			}
			sum += e;
			count++;
		}
	}
	r_mean = count ? (float)(sum / count) : 0.0f;
}

} // namespace strand_core
