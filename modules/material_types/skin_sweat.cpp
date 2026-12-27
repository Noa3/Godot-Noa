/**************************************************************************/
/*  skin_sweat.cpp                                                        */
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

#include "skin_sweat.h"

#include "material_types.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/resources/mesh.h"

// ---- layout and lookups ----------------------------------------------------------------------------------------------------

int SkinSweat::_find_tri(const Vector2 &p_uv) const {
	if (p_uv.x < 0.0f || p_uv.y < 0.0f || p_uv.x >= 1.0f || p_uv.y >= 1.0f) {
		return -1;
	}
	const LocalVector<int> &cell = grid[int(p_uv.y * G) * G + int(p_uv.x * G)];
	for (uint32_t i = 0; i < cell.size(); i++) {
		int t = cell[i];
		const Vector2 &a = UV[IDX[t * 3]];
		const Vector2 &b = UV[IDX[t * 3 + 1]];
		const Vector2 &c = UV[IDX[t * 3 + 2]];
		Vector2 v0 = b - a, v1 = c - a, v2 = p_uv - a;
		float d = v0.x * v1.y - v1.x * v0.y;
		if (Math::abs(d) < 1e-14f) {
			continue;
		}
		float w1 = (v2.x * v1.y - v1.x * v2.y) / d;
		float w2 = (v0.x * v2.y - v2.x * v0.y) / d;
		if (w1 >= -1e-5f && w2 >= -1e-5f && w1 + w2 <= 1.00001f) {
			return t;
		}
	}
	return -1;
}

// UV-space direction of "downhill" per millimeter of travel in x, y and the tangential gravity (0..1) in z.
Vector3 SkinSweat::_downhill(int p_tri, const Vector3 &p_down) const {
	const Vector3 &n = tn[p_tri];
	Vector3 gt = p_down - n * n.dot(p_down);
	float gl = gt.length();
	if (gl < 1e-4f) {
		return Vector3();
	}
	float a00 = tu[p_tri].dot(tu[p_tri]);
	float a01 = tu[p_tri].dot(tv[p_tri]);
	float a11 = tv[p_tri].dot(tv[p_tri]);
	float b0 = tu[p_tri].dot(gt);
	float b1 = tv[p_tri].dot(gt);
	float det = a00 * a11 - a01 * a01;
	if (Math::abs(det) < 1e-12f) {
		return Vector3();
	}
	float gu = (b0 * a11 - b1 * a01) / det;
	float gv = (a00 * b1 - a01 * b0) / det;
	return Vector3(gu / gl, gv / gl, gl);
}

// UV displacement per mm of travel for a 3D direction lying in (or projected onto) the triangle.
Vector2 SkinSweat::_uv_per_mm(int p_tri, const Vector3 &p_v) const {
	const Vector3 &n = tn[p_tri];
	Vector3 v = p_v - n * n.dot(p_v);
	float a00 = tu[p_tri].dot(tu[p_tri]);
	float a01 = tu[p_tri].dot(tv[p_tri]);
	float a11 = tv[p_tri].dot(tv[p_tri]);
	float b0 = tu[p_tri].dot(v);
	float b1 = tv[p_tri].dot(v);
	float det = a00 * a11 - a01 * a01;
	if (Math::abs(det) < 1e-12f) {
		return Vector2();
	}
	return Vector2((b0 * a11 - b1 * a01) / det, (a00 * b1 - a01 * b0) / det);
}

// A drop that runs off the edge of an island carries on on the island that continues the skin there: same place on the edge,
// same direction in 3D, same remaining distance. All positions in texels, p_duv in UV per mm, p_mm = length of the step.
bool SkinSweat::_cross_seam(int p_tri, const Vector2 &p_from, const Vector2 &p_to, const Vector2 &p_duv, float p_mm, Vector2 &r_exit, Vector2 &r_pos, Vector2 &r_target, Vector2 &r_dir) {
	Vector2 f = p_from / float(size), t = p_to / float(size);
	Vector2 d = t - f;
	float best = 2.0f;
	int be = -1;
	float ba = 0.0f;
	for (int e = 0; e < 3; e++) {
		if (seam_tri[p_tri * 3 + e] < 0) {
			continue;
		}
		const Vector2 &A = UV[IDX[p_tri * 3 + e]];
		const Vector2 &B = UV[IDX[p_tri * 3 + (e + 1) % 3]];
		Vector2 eB = B - A;
		float den = d.x * eB.y - d.y * eB.x;
		if (Math::abs(den) < 1e-14f) {
			continue;
		}
		Vector2 w = A - f;
		float s = (w.x * eB.y - w.y * eB.x) / den;
		float a = (w.x * d.y - w.y * d.x) / den;
		if (s >= -1e-4f && s <= 1.0001f && a >= -1e-4f && a <= 1.0001f && s < best) {
			best = s;
			be = e;
			ba = CLAMP(a, 0.0f, 1.0f);
		}
	}
	if (be < 0) {
		return false;
	}
	int t2 = seam_tri[p_tri * 3 + be];
	int e2 = seam_edge[p_tri * 3 + be];
	if (bad[t2]) {
		return false;
	}
	int va = IDX[p_tri * 3 + be];
	int a2 = IDX[t2 * 3 + e2], b2 = IDX[t2 * 3 + (e2 + 1) % 3];
	if (weld[a2] != weld[va]) {
		SWAP(a2, b2); // the other triangle runs along the shared edge the other way round
	}
	Vector2 q = UV[a2] + (UV[b2] - UV[a2]) * ba;
	Vector3 dir3 = tu[p_tri] * p_duv.x + tv[p_tri] * p_duv.y;
	Vector2 duv2 = _uv_per_mm(t2, dir3);
	if (duv2.length_squared() < 1e-14f) {
		return false;
	}
	Vector2 c2 = (UV[IDX[t2 * 3]] + UV[IDX[t2 * 3 + 1]] + UV[IDX[t2 * 3 + 2]]) / 3.0f;
	Vector2 inward = (c2 - q).normalized();
	float rem = (1.0f - best) * p_mm;
	r_exit = (f + d * best) * float(size);
	r_pos = q * float(size) + inward * 0.8f;
	Vector2 tg = r_pos + duv2 * rem * float(size);
	r_target = _find_tri(tg / float(size)) >= 0 ? tg : r_pos;
	r_dir = duv2.normalized();
	seam_crossings++;
	return true;
}

float SkinSweat::_lookup(const LocalVector<uint8_t> &p_map, const Vector2 &p) const {
	int x = CLAMP(int(p.x), 0, size - 1);
	int y = CLAMP(int(p.y), 0, size - 1);
	return p_map[y * size + x] / 255.0f;
}

// mm per texel along u and v at a texel position, relative to the nominal mm_per_texel (UV layouts are not isotropic).
Vector2 SkinSweat::_local_scale(const Vector2 &p) const {
	int t = _find_tri(p / float(size));
	if (t < 0) {
		return Vector2(1, 1);
	}
	return Vector2(tu[t].length(), tv[t].length()) / (float(size) * mm_per_texel);
}

// Where the layout is stretched (the skin turns away from the projection), beads would show as dashes: keep them off.
bool SkinSweat::_spot_ok(const Vector2 &p) const {
	int t = _find_tri(p / float(size));
	if (t < 0) {
		return false;
	}
	float lu = tu[t].length(), lv = tv[t].length();
	return MAX(lu, lv) < 2.6f * MIN(lu, lv);
}

float SkinSweat::_hash(int x, int y) const {
	uint32_t h = (uint32_t(x) * 374761393u + uint32_t(y) * 668265263u) & 0x7fffffffu;
	h = ((h ^ (h >> 13)) * 1274126177u) & 0x7fffffffu;
	return float(h & 0xffff) / 65535.0f;
}

float SkinSweat::_vnoise(float x, float y) const {
	int ix = int(Math::floor(x));
	int iy = int(Math::floor(y));
	float fx = x - ix, fy = y - iy;
	fx = fx * fx * (3.0f - 2.0f * fx);
	fy = fy * fy * (3.0f - 2.0f * fy);
	return Math::lerp(Math::lerp(_hash(ix, iy), _hash(ix + 1, iy), fx), Math::lerp(_hash(ix, iy + 1), _hash(ix + 1, iy + 1), fx), fy);
}

// ---- placement ---------------------------------------------------------------------------------------------------------------

void SkinSweat::_add_beads(int p_count) {
	// Residual beads: many very small ones, a few bigger; denser where the rate map is high.
	float min_mm = 2.0f * mm_per_texel;
	int tries = 0, added = 0;
	while (added < p_count && tries < p_count * 6) {
		tries++;
		Vector2 p(Math::lerp(8.0f, size - 8.0f, _rand()), Math::lerp(8.0f, size - 8.0f, _rand()));
		if (_rand() > _lookup(rate_map, p) || !_spot_ok(p)) {
			continue;
		}
		Bead b;
		b.pos = p;
		float r = MAX(0.05f + 0.45f * Math::pow(_rand(), 4.5f), min_mm);
		b.mass = r * r * r;
		beads.push_back(b);
		added++;
	}
}

void SkinSweat::_add_glands() {
	int n = 0;
	float area = 0.0f;
	for (uint32_t t = 0; t < IDX.size() / 3; t++) {
		area += 0.5f * (P[IDX[t * 3 + 1]] - P[IDX[t * 3]]).cross(P[IDX[t * 3 + 2]] - P[IDX[t * 3]]).length();
	}
	area_mm2 = area;
	float scale = area / 2300.0f * 0.35f * density;
	n = int(140.0f * scale * amount);
	_add_beads(int(3200.0f * amount * scale));
	int tries = 0, added = 0;
	while (added < n && tries < n * 20) {
		tries++;
		Vector2 p(Math::lerp(8.0f, size - 8.0f, _rand()), Math::lerp(8.0f, size - 8.0f, _rand()));
		float rate = _lookup(rate_map, p);
		if (_rand() > rate * rate || !_spot_ok(p)) {
			continue;
		}
		Bead b;
		b.pos = p;
		float r = Math::lerp(0.15f, 0.9f, _rand());
		b.mass = r * r * r;
		b.gland = true;
		beads.push_back(b);
		added++;
	}
}

// ---- simulation --------------------------------------------------------------------------------------------------------------

void SkinSweat::_stamp_trail(const Vector2 &p, float r_px) {
	int tb = CLAMP(int((sim_time - time_origin) / time_window * 255.0), 0, 255);
	int x0 = MAX(int(p.x - r_px), 0), x1 = MIN(int(p.x + r_px), size - 1);
	int y0 = MAX(int(p.y - r_px), 0), y1 = MIN(int(p.y + r_px), size - 1);
	float r2 = r_px * r_px;
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			float d2 = (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y);
			if (d2 <= r2) {
				// A wide, soft film that is never even: it shows in the highlight only.
				float fall = 1.0f - d2 / r2;
				int a = int(255.0f * 0.35f * (0.4f + 0.6f * _vnoise(x * 0.17f, y * 0.17f)) * fall * fall);
				int o = (y * size + x) * 4;
				if (trail[o + 3] < a) {
					trail[o + 3] = a;
					trail[o + 2] = tb;
					trail_dirty.push_back(y * size + x);
				}
			}
		}
	}
}

// Grid of the beads (cells of CELL texels, linked lists): used for merging and for drops that swallow beads.
void SkinSweat::_build_bead_grid() {
	cell_cols = size / CELL + 2;
	cell_head.resize(size_t(cell_cols) * cell_cols);
	for (uint32_t i = 0; i < cell_head.size(); i++) {
		cell_head[i] = -1;
	}
	bead_next.resize(beads.size());
	bead_dead.resize(beads.size());
	for (uint32_t i = 0; i < beads.size(); i++) {
		int c = int(beads[i].pos.y / CELL) * cell_cols + int(beads[i].pos.x / CELL);
		bead_next[i] = cell_head[c];
		cell_head[c] = i;
		bead_dead[i] = 0;
	}
}

void SkinSweat::_remove_dead_beads() {
	uint32_t w = 0;
	for (uint32_t i = 0; i < beads.size(); i++) {
		if (i >= bead_dead.size() || !bead_dead[i]) {
			beads[w++] = beads[i];
		}
	}
	beads.resize(w);
}

// Beads that touch run into one.
void SkinSweat::_merge_beads() {
	if (beads.size() < 2) {
		return;
	}
	_build_bead_grid();
	bool any = false;
	for (uint32_t i = 0; i < beads.size(); i++) {
		if (bead_dead[i]) {
			continue;
		}
		float ri = Math::pow(beads[i].mass, 1.0f / 3.0f) / mm_per_texel;
		int cx = int(beads[i].pos.x / CELL), cy = int(beads[i].pos.y / CELL);
		for (int gy = MAX(cy - 1, 0); gy <= cy + 1; gy++) {
			for (int gx = MAX(cx - 1, 0); gx <= cx + 1; gx++) {
				for (int j = cell_head[gy * cell_cols + gx]; j >= 0; j = bead_next[j]) {
					if (uint32_t(j) <= i || bead_dead[j]) {
						continue;
					}
					float rj = Math::pow(beads[j].mass, 1.0f / 3.0f) / mm_per_texel;
					if (beads[i].pos.distance_to(beads[j].pos) < (ri + rj) * 0.95f) {
						float mi = beads[i].mass, mj = beads[j].mass;
						Vector2 pos = (beads[i].pos * mi + beads[j].pos * mj) / (mi + mj);
						if (beads[i].gland) {
							pos = beads[i].pos;
						} else if (beads[j].gland) {
							pos = beads[j].pos;
						}
						beads[i].pos = pos;
						beads[i].mass = mi + mj;
						beads[i].gland = beads[i].gland || beads[j].gland;
						bead_dead[j] = 1;
						any = true;
						ri = Math::pow(beads[i].mass, 1.0f / 3.0f) / mm_per_texel;
					}
				}
			}
		}
	}
	if (any) {
		_remove_dead_beads();
	}
}

void SkinSweat::_step(double dt, const Vector3 &p_down) {
	uint64_t step_t0 = OS::get_singleton()->get_ticks_usec();
	sim_time += dt;
	// Glands feed their beads; a bead that is big enough lets go as a drop, but not all at once and not too many at a time.
	float feed = float(dt) * (0.02f + 0.5f * amount * amount);
	int max_drops = MAX(6, int(8.0f + 60.0f * amount * density * area_mm2 / 40000.0f));
	for (uint32_t i = 0; i < beads.size(); i++) {
		Bead &b = beads[i];
		if (!b.gland) {
			continue;
		}
		b.mass += feed * _lookup(rate_map, b.pos) * (0.4f + float(i % 5) / 5.0f);
		float c = _lookup(friction_map, b.pos);
		float r = Math::pow(b.mass, 1.0f / 3.0f);
		float limit = drop_radius_mm * (1.0f + 0.5f * c);
		if (r > limit && int(drops.size()) < max_drops && _rand() < dt * 0.35) {
			Drop d;
			d.pos = b.pos;
			d.mass = b.mass;
			d.phase = _rand() * Math::TAU;
			d.seed = _rand();
			drops.push_back(d);
			float r0 = Math::lerp(0.04f, 0.1f, _rand());
			b.mass = r0 * r0 * r0;
		} else if (r > limit * 1.3f) {
			b.mass = limit * 1.3f * limit * 1.3f * limit * 1.3f;
		}
	}
	_merge_beads();
	_build_bead_grid();

	for (uint32_t d = 0; d < drops.size(); d++) {
		Drop &dr = drops[d];
		if (dr.mass <= 0.0f) {
			continue;
		}
		Vector2 p = dr.pos;
		float m = dr.mass;
		float r = Math::pow(m, 1.0f / 3.0f);
		int t = _find_tri(p / float(size));
		float vel = 0.0f;
		if (t >= 0) {
			Vector3 dh = _downhill(t, p_down);
			float gl = dh.z;
			float pull = m * gl;
			// Stick and slip: the grip changes along the way, so drops stop and start again.
			float grip = 0.55f + 0.9f * _vnoise(p.x * 0.06f + dr.seed * 50.0f, p.y * 0.06f);
			float resist = (0.12f + 1.3f * _lookup(friction_map, p)) * grip;
			if (r > 1.9f) {
				resist = 0.0f; // too heavy for the skin
			}
			if (pull > resist && gl > 0.02f) {
				vel = 12.0f * MIN(r, 1.5f) * (1.0f - resist / pull);
				float s = vel * float(dt);
				dr.phase += s * 0.7f;
				float wander = 0.2f * Math::sin(dr.phase) + 0.5f * (_vnoise(p.x * 0.05f + 91.0f, p.y * 0.05f + dr.seed * 30.0f) - 0.5f);
				Vector2 duv = Vector2(dh.x, dh.y).rotated(wander);
				dr.dir = duv.normalized();
				Vector2 np = p + duv * s * float(size);
				// Running off an island: carry on on the island that continues the skin there (if there is none, the drop is gone).
				bool crossed = false;
				Vector2 x_exit, x_pos, x_target, x_dir;
				if (_find_tri(np / float(size)) < 0) {
					if (!_cross_seam(t, p, np, duv, s, x_exit, x_pos, x_target, x_dir)) {
						dr.mass = 0.0f; // left the skin that is simulated
						continue;
					}
					crossed = true;
				}
				float trail_r = CLAMP(0.8f * r, 0.25f, 1.1f) / mm_per_texel;
				auto run_trail = [&](const Vector2 &p_a, const Vector2 &p_b) {
					int steps = MAX(int(p_a.distance_to(p_b) / MAX(trail_r * 0.4f, 0.5f)), 1);
					for (int q = 0; q < steps; q++) {
						Vector2 sp = p_a.lerp(p_b, (q + 1.0f) / steps);
						_stamp_trail(sp, trail_r);
						if (_rand() < 0.05f * trail_r * mm_per_texel * 3.0f && _spot_ok(sp)) {
							Vector2 side = Vector2(-dr.dir.y, dr.dir.x) * Math::lerp(-1.6f, 1.6f, _rand()) * trail_r;
							Bead b;
							b.pos = sp + side;
							float rb = MAX(Math::lerp(0.05f, 0.14f, _rand()), 2.0f * mm_per_texel);
							b.mass = rb * rb * rb;
							beads.push_back(b);
						}
					}
				};
				if (crossed) {
					run_trail(p, x_exit);
					dr.dir = x_dir;
					run_trail(x_pos, x_target);
					np = x_target;
				} else {
					run_trail(p, np);
				}
				dr.pos = np;
				m -= 0.03f * s;
			}
		}
		dr.vel = Math::lerp(dr.vel, vel, 0.5f);
		// Swallow beads under the drop (also when it is stuck), but not once it is full.
		Vector2 q = dr.pos;
		if (r < 1.9f * 0.95f) {
			float reach = (r * 1.05f + 0.1f) / mm_per_texel;
			int cx0 = MAX(int((q.x - reach) / CELL), 0), cx1 = MIN(int((q.x + reach) / CELL), cell_cols - 1);
			int cy0 = MAX(int((q.y - reach) / CELL), 0), cy1 = MIN(int((q.y + reach) / CELL), cell_cols - 1);
			for (int gy = cy0; gy <= cy1; gy++) {
				for (int gx = cx0; gx <= cx1; gx++) {
					for (int j = cell_head[gy * cell_cols + gx]; j >= 0; j = bead_next[j]) {
						if (!bead_dead[j] && !beads[j].gland && beads[j].pos.distance_squared_to(q) < reach * reach) {
							m += beads[j].mass;
							bead_dead[j] = 1;
						}
					}
				}
			}
		}
		for (uint32_t e = d + 1; e < drops.size(); e++) {
			if (drops[e].mass > 0.0f) {
				float re = Math::pow(drops[e].mass, 1.0f / 3.0f);
				if (drops[e].pos.distance_to(q) < (r + re) * 0.8f / mm_per_texel) {
					m += drops[e].mass;
					drops[e].mass = 0.0f;
				}
			}
		}
		m -= 0.002f * float(dt);
		dr.mass = m;
	}
	_remove_dead_beads();
	uint32_t w = 0;
	for (uint32_t d = 0; d < drops.size(); d++) {
		if (drops[d].mass >= 0.03f) {
			drops[w++] = drops[d];
		}
	}
	drops.resize(w);
	if (sim_time - time_origin > time_window * 0.9) {
		_rebase();
	}
	t_step_us += OS::get_singleton()->get_ticks_usec() - step_t0;
	n_step++;
}

// The wetting time is a byte in units of time_window; move the origin before it runs out, and dry what is older than the window.
void SkinSweat::_rebase() {
	double shift = time_window * 0.5;
	int sb = int(shift / time_window * 255.0);
	for (uint32_t o = 0; o < trail.size(); o += 4) {
		if (trail[o + 3] == 0) {
			continue;
		}
		if (trail[o + 2] < sb) {
			trail[o + 3] = 0;
			trail[o + 2] = 0;
		} else {
			trail[o + 2] -= sb;
		}
	}
	time_origin += sb / 255.0 * time_window;
	out_ready = false;
}

// ---- water surface -----------------------------------------------------------------------------------------------------------

// Water is one height field: every bead and drop adds a shallow cap (contact angle about 25 to 30 degrees, irregular outline, a
// running drop is longer and heavy at the front). Caps that touch are joined with a p-norm union, so they share one outline. The
// normal comes from the gradient of the filtered height; beads of only a few texels fade to a flat surface that only shines.
void SkinSweat::_cap(const Vector2 &p, float r_px, const Vector2 &dir0, float tail, float seed, float k) {
	Vector2 sc = _local_scale(p);
	Vector2 dir = Vector2(dir0.x * sc.x, dir0.y * sc.y).normalized();
	float asp = 0.78f + 0.22f * Math::fposmod(seed * 7.3f, 1.0f);
	float a_front = r_px * (1.0f + 0.1f * tail);
	float a_back = r_px * (1.0f + 2.4f * tail);
	float b = r_px * (1.0f - 0.22f * tail) * asp;
	float ph1 = seed * 6.2831f, ph2 = seed * 17.0f, ph3 = seed * 41.0f;
	float ext = a_back * 1.4f + 3.0f;
	int x0 = MAX(int(p.x - ext / sc.x), 1), x1 = MIN(int(p.x + ext / sc.x), size - 2);
	int y0 = MAX(int(p.y - ext / sc.y), 1), y1 = MIN(int(p.y + ext / sc.y), size - 2);
	float irregular = CLAMP(0.3f - 0.025f * r_px, 0.07f, 0.3f);
	float fade = CLAMP((r_px - 1.8f) / 2.0f, 0.0f, 1.0f);
	float k0 = Math::sqrt(1.0f - k * k);
	// The outline wobble only depends on the angle: tabulate it once per cap instead of three sines per texel.
	const int WN = 64;
	float wtab[WN + 1];
	for (int i = 0; i <= WN; i++) {
		float phi = (i / float(WN)) * Math::TAU - Math::PI;
		wtab[i] = 1.0f + irregular * (Math::sin(2.0f * phi + ph1) + 0.8f * Math::sin(3.0f * phi + ph2) + 0.5f * Math::sin(5.0f * phi + ph3)) * 0.6f;
	}
	float wmin = 1e9f;
	for (int i = 0; i <= WN; i++) {
		wmin = MIN(wmin, wtab[i]);
	}
	float inner = a_front < a_back ? a_front : a_back;
	float outer_u = (a_back > a_front ? a_back : a_front);
	float reject2 = (outer_u * 1.4f) * (outer_u * 1.4f);
	(void)inner;
	(void)wmin;
	for (int y = y0; y <= y1; y++) {
		float dy = ((y + 0.5f) - p.y) * sc.y;
		for (int x = x0; x <= x1; x++) {
			float dx = ((x + 0.5f) - p.x) * sc.x;
			float sa = dx * dir.x + dy * dir.y;
			float ta = -dx * dir.y + dy * dir.x;
			float a = sa >= 0.0f ? a_front : a_back;
			if (sa * sa + ta * ta > reject2) {
				continue;
			}
			float phi = Math::atan2(ta, sa);
			float ft = (phi + Math::PI) * (WN / Math::TAU);
			int fi = MIN(int(ft), WN - 1);
			float wob = wtab[fi] + (wtab[fi + 1] - wtab[fi]) * (ft - fi);
			float u = sa / (a * wob), v = ta / (b * wob);
			float rho2 = u * u + v * v;
			if (rho2 < 1.0f) {
				float h = b * (Math::sqrt(1.0f - rho2 * k * k) - k0) / k;
				int o = y * size + x;
				float h2 = h * h;
				hsum[o] += h2 * h2;
				hfade[o] = MAX(hfade[o], fade);
				hsx[o] = sc.x;
				hsy[o] = sc.y;
				int nb[5] = { o, o - 1, o + 1, o - size, o + size };
				for (int i = 0; i < 5; i++) {
					if (!hmark[nb[i]]) {
						hmark[nb[i]] = 1;
						touched.push_back(nb[i]);
					}
				}
			}
		}
	}
}

void SkinSweat::_compose_prepare() {
	uint64_t t0 = OS::get_singleton()->get_ticks_usec();
	if (!out_ready || out_buf.size() != int(trail.size())) {
		out_buf.resize(trail.size());
		memcpy(out_buf.ptrw(), trail.ptr(), trail.size());
		water_prev.clear();
		trail_dirty.clear();
		out_ready = true;
	}
	uint8_t *buf = out_buf.ptrw();
	// Only what changed: texels that held water last time and texels the trail layer wrote since go back to the trail.
	for (uint32_t i = 0; i < water_prev.size(); i++) {
		memcpy(buf + water_prev[i] * 4, trail.ptr() + water_prev[i] * 4, 4);
	}
	for (uint32_t i = 0; i < trail_dirty.size(); i++) {
		memcpy(buf + trail_dirty[i] * 4, trail.ptr() + trail_dirty[i] * 4, 4);
	}
	trail_dirty.clear();
	water_prev.clear();
	touched.clear();
	snap_tb = CLAMP(int((sim_time - time_origin) / time_window * 255.0), 0, 255);
	snap_time = sim_time - time_origin;
	snap_beads = beads;
	snap_drops = drops;
	t_compose_us += OS::get_singleton()->get_ticks_usec() - t0;
}

// Draws the water of the snapshot into the output buffer; touches nothing the simulation writes, so it can run on a worker thread.
void SkinSweat::_compose_work() {
	uint64_t t0 = OS::get_singleton()->get_ticks_usec();
	uint8_t *buf = out_buf.ptrw();
	int tb = snap_tb;
	for (uint32_t k = 0; k < snap_beads.size(); k++) {
		float rpx = MAX(Math::pow(snap_beads[k].mass, 1.0f / 3.0f) / mm_per_texel, 1.2f);
		float sd = Math::fposmod(snap_beads[k].pos.x * 0.137f + snap_beads[k].pos.y * 0.071f, 1.0f);
		_cap(snap_beads[k].pos, rpx, Vector2::from_angle(sd * 6.2831f * 3.0f), 0.0f, sd, 0.45f);
	}
	for (uint32_t k = 0; k < snap_drops.size(); k++) {
		float rpx = MAX(Math::pow(snap_drops[k].mass, 1.0f / 3.0f) / mm_per_texel, 2.0f);
		float tail = CLAMP(snap_drops[k].vel / 7.0f, 0.0f, 1.0f);
		_cap(snap_drops[k].pos, rpx, snap_drops[k].dir, tail, snap_drops[k].seed, 0.5f);
	}
	// p-norm union (p = 4): height = (sum of heights^4)^(1/4); computed once per texel, then the gradient reads it
	for (uint32_t i = 0; i < touched.size(); i++) {
		int o = touched[i];
		float v = hsum[o];
		hh[o] = v > 0.0f ? Math::sqrt(Math::sqrt(v)) : 0.0f;
	}
	auto height = [&](int o) { return hh[o]; };
	for (uint32_t i = 0; i < touched.size(); i++) {
		int o = touched[i];
		int x = o % size, y = o / size;
		if (x < 1 || y < 1 || x > size - 2 || y > size - 2) {
			continue;
		}
		float h0 = height(o);
		if (h0 > 0.0f) {
			float gx = (height(o + 1 - size) + 2.0f * height(o + 1) + height(o + 1 + size) - height(o - 1 - size) - 2.0f * height(o - 1) - height(o - 1 + size)) * 0.125f;
			float gy = (height(o + size - 1) + 2.0f * height(o + size) + height(o + size + 1) - height(o - size - 1) - 2.0f * height(o - size) - height(o - size + 1)) * 0.125f;
			float f = hfade[o];
			int q = o * 4;
			buf[q] = CLAMP(128 - int(gx / hsx[o] * 127.0f * f * 1.6f), 0, 255);
			buf[q + 1] = CLAMP(128 + int(gy / hsy[o] * 127.0f * f * 1.6f), 0, 255);
			buf[q + 2] = tb;
			buf[q + 3] = 255;
			water_prev.push_back(o);
		}
	}
	for (uint32_t i = 0; i < touched.size(); i++) {
		int o = touched[i];
		hsum[o] = 0.0f;
		hh[o] = 0.0f;
		hfade[o] = 0.0f;
		hmark[o] = 0;
	}
	t_compose_us += OS::get_singleton()->get_ticks_usec() - t0;
	n_compose++;
}

void SkinSweat::_compose() {
	_compose_prepare();
	_compose_work();
}

void SkinSweat::_wait_compose() {
	if (compose_pending) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(compose_task);
		compose_pending = false;
	}
}

void SkinSweat::_compose_task_static(void *p_self) {
	static_cast<SkinSweat *>(p_self)->_compose_work();
}

// ---- node --------------------------------------------------------------------------------------------------------------------

MeshInstance3D *SkinSweat::_get_target() const {
	if (!is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<MeshInstance3D>(get_node_or_null(target_path));
}

void SkinSweat::_load_mask(const Ref<Texture2D> &p_tex, LocalVector<uint8_t> &r_map, uint8_t p_default) {
	r_map.resize(size_t(size) * size);
	Ref<Image> img;
	if (p_tex.is_valid()) {
		img = p_tex->get_image();
	}
	if (img.is_null() || img->is_empty()) {
		for (uint32_t i = 0; i < r_map.size(); i++) {
			r_map[i] = p_default;
		}
		return;
	}
	img = img->duplicate();
	if (img->is_compressed()) {
		img->decompress();
	}
	img->convert(Image::FORMAT_L8);
	img->resize(size, size, Image::INTERPOLATE_BILINEAR);
	// Masks painted or splatted from vertices show dots: blur by going down and up again.
	img->resize(MAX(size / 6, 4), MAX(size / 6, 4), Image::INTERPOLATE_BILINEAR);
	img->resize(size, size, Image::INTERPOLATE_BILINEAR);
	Vector<uint8_t> d = img->get_data();
	memcpy(r_map.ptr(), d.ptr(), r_map.size());
}

bool SkinSweat::_setup() {
	_wait_compose();
	MeshInstance3D *mi = _get_target();
	if (!mi || mi->get_mesh().is_null() || surface < 0 || surface >= mi->get_mesh()->get_surface_count()) {
		return false;
	}
	Array arrays = mi->get_mesh()->surface_get_arrays(surface);
	if (arrays.is_empty()) {
		return false;
	}
	Vector<Vector3> verts = arrays[Mesh::ARRAY_VERTEX];
	Vector<Vector2> uv2 = arrays[Mesh::ARRAY_TEX_UV2];
	Vector<int> idx = arrays[Mesh::ARRAY_INDEX];
	if (verts.is_empty() || uv2.size() != verts.size()) {
		ERR_PRINT("SkinSweat: the target surface needs UV2 (a layout of the skin without overlaps).");
		return false;
	}
	size = map_size;
	Vector3 gs = mi->get_global_transform().basis.get_scale();
	mm_scale = 1000.0f * (gs.x + gs.y + gs.z) / 3.0f;
	P.resize(verts.size());
	UV.resize(verts.size());
	for (int i = 0; i < verts.size(); i++) {
		P[i] = verts[i] * (1000.0f);
		UV[i] = uv2[i];
	}
	if (idx.is_empty()) {
		idx.resize(verts.size());
		for (int i = 0; i < idx.size(); i++) {
			idx.write[i] = i;
		}
	}
	IDX.resize(idx.size());
	for (int i = 0; i < idx.size(); i++) {
		IDX[i] = idx[i];
	}
	uint32_t nt = IDX.size() / 3;
	tu.resize(nt);
	tv.resize(nt);
	tn.resize(nt);
	bad.resize(nt);
	G = CLAMP(int(Math::sqrt(double(nt)) / 2.0), 64, 1024);
	grid.clear();
	grid.resize(size_t(G) * G);
	double sum_l = 0.0;
	int n_l = 0;
	for (uint32_t t = 0; t < nt; t++) {
		int a = IDX[t * 3], b = IDX[t * 3 + 1], c = IDX[t * 3 + 2];
		Vector3 e1 = P[b] - P[a], e2 = P[c] - P[a];
		Vector2 d1 = UV[b] - UV[a], d2 = UV[c] - UV[a];
		float det = d1.x * d2.y - d1.y * d2.x;
		bad[t] = 0;
		if (Math::abs(det) < 1e-12f) {
			tu[t] = tv[t] = Vector3();
			tn[t] = Vector3(0, 1, 0);
			bad[t] = 1;
			continue;
		}
		tu[t] = (e1 * d2.y - e2 * d1.y) / det;
		tv[t] = (e2 * d1.x - e1 * d2.x) / det;
		tn[t] = e1.cross(e2).normalized();
		float lu = tu[t].length() / size, lv = tv[t].length() / size;
		// Stretched or coarse parts of the layout are treated as no skin: a bead would be smeared there.
		if (MAX(lu, lv) > 4.0f * MIN(lu, lv) || MAX(lu, lv) > 0.4f * 4096.0f / size) {
			bad[t] = 1;
			continue;
		}
		sum_l += 0.5 * (lu + lv);
		n_l++;
		Vector2 lo = UV[a].min(UV[b]).min(UV[c]);
		Vector2 hi = UV[a].max(UV[b]).max(UV[c]);
		for (int gy = CLAMP(int(lo.y * G), 0, G - 1); gy <= CLAMP(int(hi.y * G), 0, G - 1); gy++) {
			for (int gx = CLAMP(int(lo.x * G), 0, G - 1); gx <= CLAMP(int(hi.x * G), 0, G - 1); gx++) {
				grid[gy * G + gx].push_back(t);
			}
		}
	}
	// Welded vertex ids (position), then the edges that two triangles share in 3D but not in UV.
	weld.resize(P.size());
	HashMap<Vector3i, int> wmap;
	for (uint32_t i = 0; i < P.size(); i++) {
		Vector3i k(int(Math::round(P[i].x * 100.0f)), int(Math::round(P[i].y * 100.0f)), int(Math::round(P[i].z * 100.0f)));
		HashMap<Vector3i, int>::Iterator it = wmap.find(k);
		if (it) {
			weld[i] = it->value;
		} else {
			int id = wmap.size();
			wmap.insert(k, id);
			weld[i] = id;
		}
	}
	seam_tri.resize(size_t(nt) * 3);
	seam_edge.resize(size_t(nt) * 3);
	for (uint32_t i = 0; i < seam_tri.size(); i++) {
		seam_tri[i] = -1;
		seam_edge[i] = -1;
	}
	HashMap<uint64_t, int> emap;
	for (uint32_t t = 0; t < nt; t++) {
		for (int e = 0; e < 3; e++) {
			uint32_t w0 = weld[IDX[t * 3 + e]], w1 = weld[IDX[t * 3 + (e + 1) % 3]];
			if (w0 == w1) {
				continue;
			}
			uint64_t key = (uint64_t(MIN(w0, w1)) << 32) | uint64_t(MAX(w0, w1));
			HashMap<uint64_t, int>::Iterator it = emap.find(key);
			if (!it) {
				emap.insert(key, int(t * 3 + e));
				continue;
			}
			int o = it->value;
			int t2 = o / 3, e2 = o % 3;
			// the same edge in UV on both sides = no seam
			Vector2 a1 = UV[IDX[t * 3 + e]], b1 = UV[IDX[t * 3 + (e + 1) % 3]];
			Vector2 a2 = UV[IDX[t2 * 3 + e2]], b2 = UV[IDX[t2 * 3 + (e2 + 1) % 3]];
			bool same = (a1.distance_squared_to(a2) < 1e-12f && b1.distance_squared_to(b2) < 1e-12f) || (a1.distance_squared_to(b2) < 1e-12f && b1.distance_squared_to(a2) < 1e-12f);
			if (!same) {
				seam_tri[t * 3 + e] = t2;
				seam_edge[t * 3 + e] = e2;
				seam_tri[t2 * 3 + e2] = int(t);
				seam_edge[t2 * 3 + e2] = e;
			}
		}
	}
	seam_crossings = 0;
	if (n_l == 0) {
		ERR_PRINT("SkinSweat: no usable triangles in UV2 (all overlap or are degenerate).");
		return false;
	}
	mm_per_texel = float(sum_l / n_l);
	_load_mask(rate_texture, rate_map, 255);
	_load_mask(friction_texture, friction_map, 0);
	trail.resize(size_t(size) * size * 4);
	for (uint32_t i = 0; i < trail.size(); i += 4) {
		trail[i] = 128;
		trail[i + 1] = 128;
		trail[i + 2] = 0;
		trail[i + 3] = 0;
	}
	hsum.resize(size_t(size) * size);
	hfade.resize(hsum.size());
	hh.resize(hsum.size());
	hsx.resize(hsum.size());
	hsy.resize(hsum.size());
	hmark.resize(hsum.size());
	for (uint32_t i = 0; i < hsum.size(); i++) {
		hsum[i] = 0.0f;
		hh[i] = 0.0f;
		hfade[i] = 0.0f;
		hsx[i] = hsy[i] = 1.0f;
		hmark[i] = 0;
	}
	touched.clear();
	beads.clear();
	drops.clear();
	sim_time = 0.0;
	time_origin = 0.0;
	t_step_us = t_compose_us = t_upload_us = 0;
	n_step = n_compose = n_upload = 0;
	trail_dirty.clear();
	water_prev.clear();
	rng.seed(seed_value);
	_add_glands();
	out_ready = false;
	_compose();
	image = Image::create_from_data(size, size, false, Image::FORMAT_RGBA8, out_buf);
	texture = ImageTexture::create_from_image(image);
	image->set_data(1, 1, false, Image::FORMAT_RGBA8, Vector<uint8_t>({ 0, 0, 0, 0 }));
	started = true;
	target_id = mi->get_instance_id();
	_update_texture();
	return true;
}

// Hands a finished buffer to the GPU and points the material at it.
void SkinSweat::_upload() {
	MeshInstance3D *mi = _get_target();
	if (!mi || texture.is_null()) {
		return;
	}
	uint64_t t0 = OS::get_singleton()->get_ticks_usec();
	image->set_data(size, size, false, Image::FORMAT_RGBA8, out_buf);
	texture->update(image);
	// Let go of the image's reference to the buffer, so that the next compose writes in place instead of copying all of it.
	image->set_data(1, 1, false, Image::FORMAT_RGBA8, Vector<uint8_t>({ 0, 0, 0, 0 }));
	t_upload_us += OS::get_singleton()->get_ticks_usec() - t0;
	n_upload++;
	Ref<SkinMaterial> mat = mi->get_active_material(surface);
	if (mat.is_valid()) {
		mat->set_sweat_enabled(true);
		mat->set_shader_parameter("sweat_map", texture);
		mat->set_shader_parameter("sweat_time", snap_time);
		mat->set_shader_parameter("sweat_time_window", time_window);
		mat->set_shader_parameter("sweat_dry_time", dry_time);
	}
}

// Synchronous: compose and upload now (setup, simulate()).
void SkinSweat::_update_texture() {
	_wait_compose();
	if (!_get_target() || texture.is_null()) {
		return;
	}
	_compose();
	_upload();
}

// Running in the scene: the water is drawn on a worker thread while the simulation goes on; the main thread only uploads.
void SkinSweat::_update_texture_async() {
	if (compose_pending) {
		if (!WorkerThreadPool::get_singleton()->is_task_completed(compose_task)) {
			return;
		}
		_wait_compose();
		if (out_ready) {
			_upload();
		}
	}
	if (!_get_target() || texture.is_null()) {
		return;
	}
	_compose_prepare();
	compose_task = WorkerThreadPool::get_singleton()->add_native_task(&SkinSweat::_compose_task_static, this, true, "SkinSweat compose");
	compose_pending = true;
}

void SkinSweat::simulate(float p_seconds) {
	if (!started && !_setup()) {
		return;
	}
	MeshInstance3D *mi = _get_target();
	if (!mi) {
		return;
	}
	Vector3 down = mi->get_global_transform().basis.inverse().xform(Vector3(0, -1, 0)).normalized();
	double left = p_seconds;
	while (left > 1e-6) {
		double dt = MIN(left, 1.0 / 40.0);
		_step(dt, down);
		left -= dt;
	}
	_update_texture();
}

void SkinSweat::reset() {
	_wait_compose();
	started = false;
	if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		_setup();
	}
}

Ref<Texture2D> SkinSweat::get_sweat_texture() const {
	return texture;
}

Dictionary SkinSweat::get_statistics() const {
	Dictionary d;
	d["beads"] = int(beads.size());
	d["drops"] = int(drops.size());
	float biggest = 0.0f;
	for (uint32_t i = 0; i < drops.size(); i++) {
		biggest = MAX(biggest, Math::pow(drops[i].mass, 1.0f / 3.0f));
	}
	d["largest_drop_radius_mm"] = biggest;
	d["time"] = sim_time;
	d["mm_per_texel"] = mm_per_texel;
	d["seam_crossings"] = seam_crossings;
	d["avg_step_ms"] = n_step ? t_step_us / 1000.0 / n_step : 0.0;
	d["avg_compose_ms"] = n_compose ? t_compose_us / 1000.0 / n_compose : 0.0;
	d["avg_upload_ms"] = n_upload ? t_upload_us / 1000.0 / n_upload : 0.0;
	return d;
}

void SkinSweat::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_physics_process_internal(true);
		} break;
		case NOTIFICATION_INTERNAL_PHYSICS_PROCESS: {
			if (Engine::get_singleton()->is_editor_hint() || !running) {
				return;
			}
			if (!started && !_setup()) {
				return;
			}
			MeshInstance3D *mi = _get_target();
			if (!mi) {
				return;
			}
			double dt = get_physics_process_delta_time();
			Vector3 down = mi->get_global_transform().basis.inverse().xform(Vector3(0, -1, 0)).normalized();
			_step(dt, down);
			since_update += dt;
			if (since_update >= update_interval || compose_pending) {
				if (!compose_pending) {
					since_update = 0.0;
				}
				_update_texture_async();
			}
		} break;
	}
}

void SkinSweat::set_target(const NodePath &p_path) {
	target_path = p_path;
	started = false;
}
NodePath SkinSweat::get_target() const {
	return target_path;
}
void SkinSweat::set_surface(int p_surface) {
	surface = p_surface;
	started = false;
}
int SkinSweat::get_surface() const {
	return surface;
}
void SkinSweat::set_rate_texture(const Ref<Texture2D> &p_tex) {
	rate_texture = p_tex;
	started = false;
}
Ref<Texture2D> SkinSweat::get_rate_texture() const {
	return rate_texture;
}
void SkinSweat::set_friction_texture(const Ref<Texture2D> &p_tex) {
	friction_texture = p_tex;
	started = false;
}
Ref<Texture2D> SkinSweat::get_friction_texture() const {
	return friction_texture;
}
void SkinSweat::set_map_size(MapSize p_size) {
	map_size = p_size;
	started = false;
}
SkinSweat::MapSize SkinSweat::get_map_size() const {
	return MapSize(map_size);
}
void SkinSweat::set_amount(float p_amount) {
	amount = CLAMP(p_amount, 0.0f, 1.0f);
}
float SkinSweat::get_amount() const {
	return amount;
}
void SkinSweat::set_random_seed(int p_seed) {
	seed_value = p_seed;
	started = false;
}
int SkinSweat::get_random_seed() const {
	return seed_value;
}
void SkinSweat::set_running(bool p_running) {
	running = p_running;
}
bool SkinSweat::is_running() const {
	return running;
}
void SkinSweat::set_drop_radius_mm(float p_mm) {
	drop_radius_mm = CLAMP(p_mm, 0.3f, 1.8f);
}
float SkinSweat::get_drop_radius_mm() const {
	return drop_radius_mm;
}
void SkinSweat::set_density(float p_density) {
	density = CLAMP(p_density, 0.0f, 4.0f);
	started = false;
}
float SkinSweat::get_density() const {
	return density;
}
void SkinSweat::set_dry_time(float p_seconds) {
	dry_time = MAX(p_seconds, 1.0f);
}
float SkinSweat::get_dry_time() const {
	return dry_time;
}

void SkinSweat::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_target", "path"), &SkinSweat::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &SkinSweat::get_target);
	ClassDB::bind_method(D_METHOD("set_surface", "surface"), &SkinSweat::set_surface);
	ClassDB::bind_method(D_METHOD("get_surface"), &SkinSweat::get_surface);
	ClassDB::bind_method(D_METHOD("set_rate_texture", "texture"), &SkinSweat::set_rate_texture);
	ClassDB::bind_method(D_METHOD("get_rate_texture"), &SkinSweat::get_rate_texture);
	ClassDB::bind_method(D_METHOD("set_friction_texture", "texture"), &SkinSweat::set_friction_texture);
	ClassDB::bind_method(D_METHOD("get_friction_texture"), &SkinSweat::get_friction_texture);
	ClassDB::bind_method(D_METHOD("set_map_size", "size"), &SkinSweat::set_map_size);
	ClassDB::bind_method(D_METHOD("get_map_size"), &SkinSweat::get_map_size);
	ClassDB::bind_method(D_METHOD("set_amount", "amount"), &SkinSweat::set_amount);
	ClassDB::bind_method(D_METHOD("get_amount"), &SkinSweat::get_amount);
	ClassDB::bind_method(D_METHOD("set_random_seed", "seed"), &SkinSweat::set_random_seed);
	ClassDB::bind_method(D_METHOD("get_random_seed"), &SkinSweat::get_random_seed);
	ClassDB::bind_method(D_METHOD("set_running", "running"), &SkinSweat::set_running);
	ClassDB::bind_method(D_METHOD("is_running"), &SkinSweat::is_running);
	ClassDB::bind_method(D_METHOD("set_drop_radius_mm", "millimeters"), &SkinSweat::set_drop_radius_mm);
	ClassDB::bind_method(D_METHOD("get_drop_radius_mm"), &SkinSweat::get_drop_radius_mm);
	ClassDB::bind_method(D_METHOD("set_density", "density"), &SkinSweat::set_density);
	ClassDB::bind_method(D_METHOD("get_density"), &SkinSweat::get_density);
	ClassDB::bind_method(D_METHOD("set_dry_time", "seconds"), &SkinSweat::set_dry_time);
	ClassDB::bind_method(D_METHOD("get_dry_time"), &SkinSweat::get_dry_time);
	ClassDB::bind_method(D_METHOD("reset"), &SkinSweat::reset);
	ClassDB::bind_method(D_METHOD("simulate", "seconds"), &SkinSweat::simulate);
	ClassDB::bind_method(D_METHOD("get_sweat_texture"), &SkinSweat::get_sweat_texture);
	ClassDB::bind_method(D_METHOD("get_statistics"), &SkinSweat::get_statistics);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "MeshInstance3D"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "surface", PROPERTY_HINT_RANGE, "0,16,1,or_greater"), "set_surface", "get_surface");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "map_size", PROPERTY_HINT_ENUM, "1024:1024,2048:2048,4096:4096"), "set_map_size", "get_map_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "running"), "set_running", "is_running");
	ADD_GROUP("Sweat", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "amount", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_amount", "get_amount");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0,4,0.01"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "drop_radius_mm", PROPERTY_HINT_RANGE, "0.3,1.8,0.01,suffix:mm"), "set_drop_radius_mm", "get_drop_radius_mm");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "dry_time", PROPERTY_HINT_RANGE, "1,300,0.5,suffix:s"), "set_dry_time", "get_dry_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "random_seed"), "set_random_seed", "get_random_seed");
	ADD_GROUP("Masks", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "rate_texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_rate_texture", "get_rate_texture");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "friction_texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_friction_texture", "get_friction_texture");

	BIND_ENUM_CONSTANT(MAP_SIZE_1024);
	BIND_ENUM_CONSTANT(MAP_SIZE_2048);
	BIND_ENUM_CONSTANT(MAP_SIZE_4096);
}

SkinSweat::~SkinSweat() {
	_wait_compose();
}

SkinSweat::SkinSweat() {
}
