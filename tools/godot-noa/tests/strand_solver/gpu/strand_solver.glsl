#[compute]
#version 450

// Direct strand solver on the GPU: one invocation simulates one strand (up to MAX_N particles), all substeps in a row.
// The stretch constraints of the strand are solved at once with a tridiagonal (Thomas) solve; bending is optional
// Gauss-Seidel sweeps over the second-difference constraints. Mirrors modules/strand_solver/strand_core.h.

#define MAX_N 32

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0, std430) restrict buffer Positions {
	vec4 data[]; // xyz position, w inverse mass.
} pos_buf;

layout(set = 0, binding = 1, std430) restrict buffer Velocities {
	vec4 data[];
} vel_buf;

layout(set = 0, binding = 2, std430) restrict readonly buffer Strands {
	uint data[]; // start index of every strand, plus the end.
} strands;

layout(set = 0, binding = 3, std430) restrict readonly buffer Rest {
	vec2 data[]; // x: rest length to the next particle, y: to the one after.
} rest_buf;

layout(set = 0, binding = 4, std430) restrict readonly buffer Obstacles {
	vec4 data[]; // Spheres: (center, radius). Capsules: a (xyz, radius), b (xyz, 0).
} obstacles;

layout(push_constant, std430) uniform Params {
	vec3 gravity;
	float h; // Substep length.
	vec3 wind;
	float drag;
	float damping;
	float stretch_alpha; // compliance / h^2.
	float bend_alpha;
	float friction;
	float thickness;
	float ground_y;
	uint strand_count;
	uint substeps;
	uint newton;
	uint bend_sweeps; // 0: no bending.
	uint polish_sweeps;
	uint sphere_count;
	uint capsule_count;
	uint has_ground;
	uint pad0;
	uint pad1;
} p;

void main() {
	uint s = gl_GlobalInvocationID.x;
	if (s >= p.strand_count) {
		return;
	}
	uint first = strands.data[s];
	int n = int(strands.data[s + 1] - first);
	if (n < 2 || n > MAX_N) {
		return;
	}

	vec3 x[MAX_N];
	vec3 x0[MAX_N];
	vec3 v[MAX_N];
	float w[MAX_N];
	float L[MAX_N];
	float L2[MAX_N];
	for (int i = 0; i < n; i++) {
		vec4 pw = pos_buf.data[first + i];
		x[i] = pw.xyz;
		w[i] = pw.w;
		v[i] = vel_buf.data[first + i].xyz;
		vec2 r = rest_buf.data[first + i];
		L[i] = r.x;
		L2[i] = r.y;
	}

	int m = n - 1;
	float D[MAX_N];
	float E[MAX_N];
	float R[MAX_N];
	vec3 dir[MAX_N];
	vec3 lam[MAX_N];

	for (uint sub = 0; sub < p.substeps; sub++) {
		float damp = 1.0 - p.damping * p.h;
		float drag_h = min(p.drag * p.h, 1.0);
		for (int i = 0; i < n; i++) {
			x0[i] = x[i];
			if (w[i] > 0.0) {
				v[i] += (p.wind - v[i]) * drag_h;
				v[i] = (v[i] + p.gravity * p.h) * damp;
				x[i] += v[i] * p.h;
			}
		}

		for (uint it = 0; it < p.newton; it++) {
			for (int i = 0; i < m; i++) {
				vec3 d = x[i + 1] - x[i];
				float len = length(d);
				dir[i] = len > 1e-9 ? d / len : vec3(0.0, 1.0, 0.0);
				R[i] = -(len - L[i]);
				D[i] = w[i] + w[i + 1] + p.stretch_alpha;
				if (D[i] < 1e-12) {
					D[i] = 1.0; // Both ends pinned: nothing to solve.
					R[i] = 0.0;
				}
			}
			for (int i = 0; i + 1 < m; i++) {
				// Shared particle i + 1: constraint i has it as b (+), constraint i + 1 as a (-).
				E[i] = -w[i + 1] * dot(dir[i], dir[i + 1]);
			}
			// LDL^T of the tridiagonal matrix, forward elimination.
			for (int i = 1; i < m; i++) {
				float f = E[i - 1] / D[i - 1];
				D[i] -= f * E[i - 1];
				R[i] -= f * R[i - 1];
			}
			R[m - 1] /= D[m - 1];
			for (int i = m - 2; i >= 0; i--) {
				R[i] = (R[i] - E[i] * R[i + 1]) / D[i];
			}
			for (int i = 0; i < m; i++) {
				x[i] -= w[i] * dir[i] * R[i];
				x[i + 1] += w[i + 1] * dir[i] * R[i];
			}
		}

		// Gauss-Seidel sweeps: bending (second difference x[i] - 2 x[i+1] + x[i+2] has to vanish).
		for (int i = 0; i < n; i++) {
			lam[i] = vec3(0.0);
		}
		for (uint k = 0; k < p.bend_sweeps; k++) {
			for (int i = 0; i + 2 < n; i++) {
				float den = w[i] + 4.0 * w[i + 1] + w[i + 2] + p.bend_alpha;
				if (den < 1e-12) {
					continue;
				}
				vec3 c = x[i] - 2.0 * x[i + 1] + x[i + 2];
				vec3 dl = (-c - p.bend_alpha * lam[i]) / den;
				lam[i] += dl;
				x[i] += w[i] * dl;
				x[i + 1] -= 2.0 * w[i + 1] * dl;
				x[i + 2] += w[i + 2] * dl;
			}
		}
		for (uint k = 0; k < p.polish_sweeps; k++) {
			for (int i = 0; i < m; i++) {
				float wsum = w[i] + w[i + 1];
				if (wsum == 0.0) {
					continue;
				}
				vec3 d = x[i + 1] - x[i];
				float len = length(d);
				if (len < 1e-9) {
					continue;
				}
				vec3 dn = d / len;
				float dl = (-(len - L[i])) / (wsum + p.stretch_alpha);
				x[i] -= w[i] * dn * dl;
				x[i + 1] += w[i + 1] * dn * dl;
			}
		}

		// Collisions with Coulomb friction on the tangential motion of the substep.
		for (int i = 0; i < n; i++) {
			if (w[i] <= 0.0) {
				continue;
			}
			vec3 q = x[i];
			vec3 nrm = vec3(0.0);
			float pen = 0.0;
			for (int pass = 0; pass < 1 + int(p.sphere_count) + int(p.capsule_count); pass++) {
				nrm = vec3(0.0);
				pen = 0.0;
				if (pass == 0) {
					if (p.has_ground != 0u && q.y < p.ground_y + p.thickness) {
						nrm = vec3(0.0, 1.0, 0.0);
						pen = p.ground_y + p.thickness - q.y;
					}
				} else if (pass <= int(p.sphere_count)) {
					vec4 sp = obstacles.data[pass - 1];
					vec3 d = q - sp.xyz;
					float len = length(d);
					float r = sp.w + p.thickness;
					if (len < r && len > 1e-9) {
						nrm = d / len;
						pen = r - len;
					}
				} else {
					int ci = pass - 1 - int(p.sphere_count);
					vec4 ca = obstacles.data[int(p.sphere_count) + ci * 2];
					vec4 cb = obstacles.data[int(p.sphere_count) + ci * 2 + 1];
					vec3 ab = cb.xyz - ca.xyz;
					float ab2 = dot(ab, ab);
					float t = ab2 > 1e-12 ? clamp(dot(q - ca.xyz, ab) / ab2, 0.0, 1.0) : 0.0;
					vec3 d = q - (ca.xyz + ab * t);
					float len = length(d);
					float r = ca.w + p.thickness;
					if (len < r && len > 1e-9) {
						nrm = d / len;
						pen = r - len;
					}
				}
				if (pen > 0.0) {
					q += nrm * pen;
					vec3 disp = q - x0[i];
					vec3 tang = disp - dot(disp, nrm) * nrm;
					float tl = length(tang);
					if (tl > 1e-12) {
						float f = p.friction * pen < tl ? p.friction * pen / tl : 1.0;
						q -= tang * f;
					}
				}
			}
			x[i] = q;
		}

		float inv_h = 1.0 / p.h;
		for (int i = 0; i < n; i++) {
			v[i] = (x[i] - x0[i]) * inv_h;
		}
	}

	for (int i = 0; i < n; i++) {
		pos_buf.data[first + i] = vec4(x[i], w[i]);
		vel_buf.data[first + i] = vec4(v[i], 0.0);
	}
}
