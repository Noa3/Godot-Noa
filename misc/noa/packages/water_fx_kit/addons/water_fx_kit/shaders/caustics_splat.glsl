#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/water_fx_kit/shaders/caustics_common.glslinc"

layout(set = 0, binding = 1, std430) restrict buffer WavyBuffer {
	uint wavy[];
};
layout(set = 0, binding = 2, std430) restrict buffer FlatBuffer {
	uint flat_sum[];
};
// Floor height under the water window, a coarse grid over the same window.
layout(set = 0, binding = 3, r32f) uniform restrict readonly image2D floor_map;

// Four beams per cell on a rotated grid, in cells.
const vec2 BEAM_OFFSET[4] = vec2[4](vec2(-0.375, -0.125), vec2(0.125, -0.375), vec2(0.375, 0.125), vec2(-0.125, 0.375));
// Four points across the sun's disc, in sun radii.
const vec2 SUN_POINT[4] = vec2[4](vec2(0.56, 0.32), vec2(-0.32, 0.56), vec2(-0.56, -0.32), vec2(0.32, -0.56));

float floor_height(vec2 p) {
	int m = int(P[9].z + 0.5);
	vec2 uv = (p - P[8].xy) / (P[8].z * P[8].w) * float(m) - 0.5;
	vec2 f = floor(uv);
	vec2 t = uv - f;
	ivec2 c = ivec2(f);
	ivec2 hi = ivec2(m - 1);
	float h00 = imageLoad(floor_map, clamp(c, ivec2(0), hi)).r;
	float h10 = imageLoad(floor_map, clamp(c + ivec2(1, 0), ivec2(0), hi)).r;
	float h01 = imageLoad(floor_map, clamp(c + ivec2(0, 1), ivec2(0), hi)).r;
	float h11 = imageLoad(floor_map, clamp(c + ivec2(1, 1), ivec2(0), hi)).r;
	return mix(mix(h00, h10, t.x), mix(h01, h11, t.x), t.y);
}

// Where a beam that leaves the surface at (x, y) with horizontal run per meter of descent meets the floor.
// Returns false for a beam that starts under the floor.
bool land(vec2 x, float y, vec2 run, out vec2 where) {
	float drop = y - floor_height(x);
	if (drop < 0.0) {
		return false;
	}
	where = x + run * drop;
	for (int i = 0; i < 4; i++) {
		drop = y - floor_height(where);
		if (drop < 0.0) {
			return false;
		}
		where = x + run * drop;
	}
	return true;
}

void deposit(bool into_flat, vec2 where, float value) {
	float cell = P[8].z;
	int n = cells_per_side();
	vec2 q = (where - P[8].xy) / cell - 0.5;
	ivec2 base = ivec2(floor(q + 0.5));
	vec2 f = q - vec2(base);
	// Quadratic B-spline weights of the three nearest cells along one axis.
	vec3 wx = vec3(0.5 * (0.5 - f.x) * (0.5 - f.x), 0.75 - f.x * f.x, 0.5 * (0.5 + f.x) * (0.5 + f.x));
	vec3 wz = vec3(0.5 * (0.5 - f.y) * (0.5 - f.y), 0.75 - f.y * f.y, 0.5 * (0.5 + f.y) * (0.5 + f.y));
	for (int j = 0; j < 3; j++) {
		for (int i = 0; i < 3; i++) {
			ivec2 c = base + ivec2(i - 1, j - 1);
			if (c.x < 0 || c.y < 0 || c.x >= n || c.y >= n) {
				continue;
			}
			uint amount = uint(value * wx[i] * wz[j] * FIXED + 0.5);
			if (amount == 0u) {
				continue;
			}
			uint idx = uint(c.y * n + c.x);
			if (into_flat) {
				atomicAdd(flat_sum[idx], amount);
			} else {
				atomicAdd(wavy[idx], amount);
			}
		}
	}
}

void main() {
	uint id = gl_GlobalInvocationID.x;
	int n = cells_per_side();
	if (id >= uint(n * n * 4)) {
		return;
	}
	uint beam = id & 3u;
	uint cell_id = id >> 2;
	ivec2 cell = ivec2(int(cell_id % uint(n)), int(cell_id / uint(n)));

	vec3 sun = normalize(P[10].xyz);
	vec3 side = normalize(abs(sun.y) < 0.99 ? cross(sun, vec3(0.0, 1.0, 0.0)) : vec3(1.0, 0.0, 0.0));
	vec3 up_side = cross(side, sun);
	vec3 toward = normalize(sun + (side * SUN_POINT[beam].x + up_side * SUN_POINT[beam].y) * P[11].y);
	if (toward.y <= 0.02) {
		return;
	}

	vec2 x0 = P[9].xy + (vec2(cell) + 0.5 + BEAM_OFFSET[beam]) * P[8].z;
	float level = P[10].w;
	float eta = P[11].z;

	// Flat water: the same beam without waves.
	{
		vec3 dir = refract(-toward, vec3(0.0, 1.0, 0.0), eta);
		vec2 where;
		if (dir.y < 0.0 && land(x0, level, dir.xz / -dir.y, where)) {
			float flux = toward.y * (1.0 - schlick(toward.y));
			deposit(true, where, flux);
		}
	}

	// Wavy water.
	vec2 slope;
	float area;
	vec3 disp = surface_at(x0, slope, area);
	vec3 normal_area = vec3(-slope.x, 1.0, -slope.y);
	vec3 unit_normal = normalize(normal_area);
	float facing = dot(toward, unit_normal);
	if (facing <= 0.0) {
		return;
	}
	vec3 dir = refract(-toward, unit_normal, eta);
	if (dir.y >= 0.0) {
		return;
	}
	vec2 where;
	if (land(x0 + disp.xz, level + disp.y, dir.xz / -dir.y, where)) {
		float flux = dot(toward, normal_area) * area * (1.0 - schlick(facing));
		deposit(false, where, flux);
	}
}
