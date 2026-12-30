/**************************************************************************/
/*  surface_state_shaders.h                                               */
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

// Godot-Noa: compute shaders and the material include of the surface state map. All of it is written for this module.

static const char *SURFACE_STATE_COMMON_GLSL = R"(
#version 450

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

ivec2 wrap_cell(ivec2 c, int size) {
	return ivec2(((c.x % size) + size) % size, ((c.y % size) + size) % size);
}
)";

// Events that change the state of cells in place: stamp, wet, clear.
static const char *SURFACE_STATE_EVENT_GLSL = R"(
layout(rgba16f, set = 0, binding = 0) uniform coherent image2D img_a;
layout(rgba16f, set = 0, binding = 1) uniform coherent image2D img_b;

layout(push_constant, std430) uniform Params {
	ivec2 rect_min;
	ivec2 rect_size;
	int size;
	int mode; // 0 stamp, 1 wet, 2 clear
	float cell;
	float pad; // roughness of the stamp
	vec4 p0; // stamp: centre x, centre z, yaw, pattern | wet: centre x, centre z, radius, amount
	vec4 p1; // stamp: half length, half width, depth, compaction
	vec4 p2; // stamp: mud, flatten, moisture, lip
	vec4 p3; // stamp: tread period, tread depth share, tread phase, softness
}
pc;

// Value noise on integer hashes, so the CPU backend computes the same numbers.
uint hash_cell(ivec2 c) {
	uint h = uint(c.x) * 374761393u + uint(c.y) * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = p - i;
	f = f * f * (3.0 - 2.0 * f);
	ivec2 c = ivec2(i);
	float a = float(hash_cell(c) & 0xffffu) / 65535.0;
	float b = float(hash_cell(c + ivec2(1, 0)) & 0xffffu) / 65535.0;
	float d = float(hash_cell(c + ivec2(0, 1)) & 0xffffu) / 65535.0;
	float e = float(hash_cell(c + ivec2(1, 1)) & 0xffffu) / 65535.0;
	return mix(mix(a, b, f.x), mix(d, e, f.x), f.y);
}

// Outline of a boot sole along x (-1 heel, +1 toe): half width relative to the print's half width.
const float BOOT_X[8] = float[8](-1.0, -0.78, -0.52, -0.34, -0.12, 0.25, 0.65, 1.0);
const float BOOT_W[8] = float[8](0.52, 0.72, 0.68, 0.52, 0.66, 0.97, 0.90, 0.35);

float boot_half_width(float x) {
	float xc = clamp(x, -1.0, 1.0);
	float w = BOOT_W[7];
	for (int i = 0; i < 7; i++) {
		if (xc <= BOOT_X[i + 1]) {
			float t = (xc - BOOT_X[i]) / (BOOT_X[i + 1] - BOOT_X[i]);
			t = t * t * (3.0 - 2.0 * t);
			w = mix(BOOT_W[i], BOOT_W[i + 1], t);
			break;
		}
	}
	// Rounded toe and heel end.
	float cap = clamp((abs(xc) - 0.86) / 0.14, 0.0, 1.0);
	return w * sqrt(max(1.0 - cap * cap, 0.0));
}

// Distance measure rr (1 at the edge of the shape) for a point `e` in units of the half sizes. `depth_f` scales the depth
// along the shape (a boot is pressed in deeper at the heel than under the arch).
float shape_rr(vec2 e, int pattern, out float depth_f) {
	depth_f = 1.0;
	if (pattern == 1) {
		return max(abs(e.x), abs(e.y));
	} else if (pattern == 2) {
		float hw = max(boot_half_width(e.x), 1e-3);
		float arch = smoothstep(-0.50, -0.44, e.x) * (1.0 - smoothstep(-0.08, -0.02, e.x));
		depth_f = mix(1.0, 0.3, arch) * (1.0 + 0.25 * (1.0 - smoothstep(-0.58, -0.50, e.x)));
		return max(abs(e.y) / hw, abs(e.x));
	}
	return length(e);
}

void main() {
	ivec2 g = ivec2(gl_GlobalInvocationID.xy);
	if (g.x >= pc.rect_size.x || g.y >= pc.rect_size.y) {
		return;
	}
	ivec2 c = pc.rect_min + g;
	ivec2 t = wrap_cell(c, pc.size);
	vec4 a = imageLoad(img_a, t);
	vec4 b = imageLoad(img_b, t);
	vec2 wp = (vec2(c) + 0.5) * pc.cell;

	if (pc.mode == 2) {
		a = vec4(0.0);
		b = vec4(0.0, 0.0, 1.0, 0.0);
	} else if (pc.mode == 1) {
		float r = length(wp - pc.p0.xy) / max(pc.p0.z, 1e-4);
		float w = 1.0 - smoothstep(0.6, 1.0, r);
		a.g = max(a.g, clamp(pc.p0.w, 0.0, 1.0) * w);
	} else {
		float yaw = pc.p0.z;
		vec2 d = wp - pc.p0.xy;
		float cs = cos(yaw);
		float sn = sin(yaw);
		// Local axes: x along the print's length, y across.
		vec2 l = vec2(d.x * cs + d.y * sn, -d.x * sn + d.y * cs);
		vec2 e = l / max(pc.p1.xy, vec2(1e-4));
		float soft = clamp(pc.p3.w, 0.02, 1.0);
		int pattern = int(pc.p0.w + 0.5);
		float rough = pc.pad; // 0 = exact shape, 1 = ragged edges, uneven rim and depth
		float depth_f;
		float rr = shape_rr(e, pattern, depth_f);
		// Crumbling edge, uneven rim and depth that wanders along the track: noise of the world position only.
		float crumble_len = max(0.35 * min(pc.p1.x, pc.p1.y), 1.5 * pc.cell);
		rr += (value_noise(wp / crumble_len) - 0.5) * 0.16 * rough;
		float w = 1.0 - smoothstep(1.0 - soft, 1.0, rr);
		float depth = pc.p1.z * depth_f * (1.0 + (value_noise(wp / 0.35 + vec2(17.0, 3.0)) - 0.5) * 0.5 * rough);
		// Tread: bars across the print (boot) or herringbone (tyre). Too fine for this level's cells: faded out.
		float period = max(pc.p3.x, 1e-4);
		float bar = 0.0;
		if (pc.p3.y > 0.0) {
			float along = l.x + pc.p3.z;
			if (pattern == 1) {
				along += abs(l.y) * 0.6;
			}
			bar = step(0.5, fract(along / period));
		}
		float resolvable = smoothstep(1.0, 2.0, period / pc.cell);
		// A solid border keeps the outline of a sole; the bars are inside it.
		float inner = pattern == 1 ? abs(e.y) : rr;
		float tread = pc.p3.y * bar * resolvable * smoothstep(0.0, 0.5, w) * (1.0 - smoothstep(0.7, 0.84, inner));
		float target = -depth * w * (1.0 - tread);
		float lip_var = 0.35 + 1.3 * value_noise(wp / (3.0 * crumble_len) + vec2(5.0, 41.0));
		float lip = smoothstep(1.0, 1.12, rr) * (1.0 - smoothstep(1.12, 1.4, rr)) * pc.p2.w * depth * mix(1.0, lip_var, rough);
		if (w > 0.001) {
			a.r = min(a.r, target);
			float moist_old = a.g;
			a.g = max(a.g, clamp(pc.p2.z, 0.0, 1.0) * w);
			b.r = max(b.r, pc.p1.w * w);
			// Mud forms where the ground was wet before this print.
			b.g = max(b.g, pc.p2.x * w * clamp(moist_old * 1.5, 0.0, 1.0));
		} else if (lip > 1e-6 && a.r > -0.25 * depth) {
			a.r = max(a.r, lip);
		}
		// Plants lie down over a wider area than the print (the outer part half bent), all in the direction of the
		// movement (the yaw of the stamp), which is kept in b.a.
		float wl = 1.0 - smoothstep(0.55, 1.5, rr);
		float lie = clamp(pc.p2.y, 0.0, 1.0) * wl;
		if (lie > 0.01) {
			if (1.0 - lie <= b.b) {
				b.a = yaw;
			}
			b.b = min(b.b, 1.0 - lie);
		}
	}
	imageStore(img_a, t, a);
	imageStore(img_b, t, b);
}
)";

// Time step: rain, drying, water running to low places, recovery of loose ground, plants standing up.
static const char *SURFACE_STATE_STEP_GLSL = R"(
layout(rgba16f, set = 0, binding = 0) uniform restrict readonly image2D a_in;
layout(rgba16f, set = 0, binding = 1) uniform restrict writeonly image2D a_out;
layout(rgba16f, set = 0, binding = 2) uniform restrict image2D img_b;

layout(push_constant, std430) uniform Params {
	int size;
	float dt;
	float rain; // 0..1 intensity
	float rain_depth_rate; // metres of water per second at intensity 1
	float dry_rate; // moisture lost per second
	float evaporation; // metres of standing water lost per second
	float flow; // 0..0.5, share of the height difference that moves per step
	float recover; // per second, loose ground fills its prints
	float regrow; // per second, plants stand up
	float infiltration; // metres of water per second the dry ground takes in
	float snowfall; // metres of snow per second that settle (intensity times snow_rate)
	float melt; // metres of snow per second and degree above zero
	float temperature; // degrees Celsius
	float seed; // changes every step, for the dithered rounding of the snow depth
	float pad1;
	float pad2;
}
pc;

// A half float keeps 11 bits: at 3 cm a step of 0.01 mm would round away and the snow would stop growing. So the depth
// is rounded up or down to the two half floats around it with the chance that keeps the average right.
float dither_half(float v, float r) {
	if (v <= 0.0) {
		return 0.0;
	}
	float ulp = exp2(max(floor(log2(v)), -14.0) - 10.0);
	float lo = floor(v / ulp) * ulp;
	return lo + (r < (v - lo) / ulp ? ulp : 0.0);
}

void main() {
	ivec2 t = ivec2(gl_GlobalInvocationID.xy);
	if (t.x >= pc.size || t.y >= pc.size) {
		return;
	}
	vec4 a = imageLoad(a_in, t);
	vec4 b = imageLoad(img_b, t);

	// Standing water: outflow to lower neighbours, inflow from higher ones (mass is conserved).
	float total = a.r + a.b;
	float out_w = 0.0;
	float in_w = 0.0;
	const ivec2 offs[4] = ivec2[4](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
	for (int i = 0; i < 4; i++) {
		vec4 n = imageLoad(a_in, wrap_cell(t + offs[i], pc.size));
		float total_n = n.r + n.b;
		out_w += clamp(pc.flow * (total - total_n), 0.0, a.b * 0.25);
		in_w += clamp(pc.flow * (total_n - total), 0.0, n.b * 0.25);
	}
	float water = max(a.b - out_w + in_w, 0.0);

	// Snow: falls where the air is cold and the ground is not under water, trodden snow takes less new snow, and it
	// melts above zero degrees into water (a quarter of its depth), trodden snow more slowly.
	float snow = a.a;
	float settle = pc.snowfall * pc.dt * (1.0 - smoothstep(0.0, 2.0, pc.temperature)) * (1.0 - smoothstep(0.0, 0.004, water)) * (1.0 - 0.3 * b.r);
	snow = min(snow + settle, 1.0);
	float melted = min(snow, pc.melt * max(pc.temperature, 0.0) * pc.dt * (1.0 - 0.4 * b.r));
	snow -= melted;
	water += melted * 0.25;

	// Moisture runs from 0 to 2: 0..1 is the wet surface, 1..2 is soil that is soaking full. Soaked soil takes in
	// less water, so puddles on it stay; it also dries slowly.
	float surf = min(a.g, 1.0);
	float sat = max(a.g - 1.0, 0.0);
	if (melted > 0.0) {
		surf = 1.0;
	}
	surf += pc.rain * pc.dt * 0.5 * (1.0 - surf);
	if (surf > 0.85) {
		water += pc.rain * pc.dt * pc.rain_depth_rate;
	}
	// Water soaks into the ground; trodden (compacted) ground lets less through.
	float take = min(water, pc.infiltration * pc.dt * (1.0 - sat) * (1.0 - 0.7 * b.r));
	water -= take;
	sat = min(sat + take / 0.02, 1.0);
	water = max(water - pc.evaporation * pc.dt, 0.0);
	if (water > 1e-4) {
		surf = 1.0;
	} else if (sat > 0.0) {
		sat = max(sat - pc.dry_rate * pc.dt * 0.2, 0.0);
		surf = 1.0;
	} else {
		surf = max(surf - pc.dry_rate * pc.dt * (1.0 - 0.5 * b.r), 0.0);
	}
	float m = surf + sat;

	// Loose ground (low compaction) slowly fills its prints; mud dries with the ground.
	float disp = a.r;
	disp += (0.0 - disp) * min(pc.recover * pc.dt * (1.0 - b.r), 1.0);
	// New snow softens prints in it: 30 % of the depth per centimetre of fresh snow.
	disp -= disp * clamp(30.0 * settle, 0.0, 1.0);
	float mud = b.g;
	if (m < 0.3) {
		mud = max(mud - pc.dry_rate * pc.dt * 0.5, 0.0);
	}
	b.g = mud;
	b.b = min(b.b + pc.regrow * pc.dt, 1.0);

	vec3 q = fract(vec3(vec2(t), pc.seed) * vec3(0.1031, 0.1030, 0.0973));
	q += dot(q, q.yzx + 33.33);
	float rnd = fract((q.x + q.y) * q.z);
	imageStore(a_out, t, vec4(disp, m, water, dither_half(snow, rnd)));
	imageStore(img_b, t, b);
}
)";

// The include for materials. It is saved by the developer next to the shader (see SurfaceStateMap.save_shader_include).
static const char *SURFACE_STATE_INCLUDE = R"(// Surface state map: reads what the SurfaceStateMap node keeps about the ground (prints, wetness, water, mud).
// Usage in a spatial shader:
//   #include "res://surface_state.gdshaderinc"
//   void fragment() {
//       vec3 wp = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
//       SurfaceState s = sample_surface_state(wp);
//       apply_surface_state(s, ALBEDO, ROUGHNESS);
//       NORMAL = surface_state_normal(NORMAL, wp, s, VIEW_MATRIX);
//   }
// Without a SurfaceStateMap node in the scene `s.weight` is 0 and nothing changes.

global uniform sampler2D surface_state_a0 : filter_linear, repeat_enable;
global uniform sampler2D surface_state_b0 : filter_linear, repeat_enable;
global uniform sampler2D surface_state_a1 : filter_linear, repeat_enable;
global uniform sampler2D surface_state_b1 : filter_linear, repeat_enable;
// x, y: centre of the window in metres (world x and z); z: size of the window in metres; w: 1 when the level is in use.
global uniform vec4 surface_state_coarse;
global uniform vec4 surface_state_fine;

struct SurfaceState {
	float weight; // 0 outside the map (or without one), 1 inside
	float displacement; // metres, negative = pressed in
	float moisture; // 0..1
	float water; // metres of standing water
	float snow; // metres
	float compaction; // 0..1
	float mud; // 0..1
	float stand; // 1 = plants upright, 0 = flat
	float cell; // size of one texel in metres in the level that was read
	float lean; // direction plants lie in, radians in the x-z plane (0 = +x), set by the last print that flattened them
	float saturation; // 0..1, soil that is soaking full (stays wet, takes in no more water)
	float variation; // 0..1 noise of the world position, so wetness is not even
	float halo; // 0..1, close to standing water: the ground there is wetter, fading out over some centimetres
};

float surface_state_hash(vec2 p) {
	vec3 q = fract(vec3(p.xyx) * 0.1031);
	q += dot(q, q.yzx + 33.33);
	return fract((q.x + q.y) * q.z);
}

float surface_state_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(surface_state_hash(i), surface_state_hash(i + vec2(1.0, 0.0)), f.x), mix(surface_state_hash(i + vec2(0.0, 1.0)), surface_state_hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

float surface_state_level_weight(vec4 level, vec2 xz) {
	float half_size = level.z * 0.5;
	vec2 d = abs(xz - level.xy) / max(half_size, 1e-4);
	float edge = max(d.x, d.y);
	return level.w * (1.0 - smoothstep(0.85, 1.0, edge));
}

SurfaceState sample_surface_state(vec3 wp) {
	SurfaceState s;
	s.weight = 0.0;
	s.displacement = 0.0;
	s.moisture = 0.0;
	s.water = 0.0;
	s.snow = 0.0;
	s.compaction = 0.0;
	s.mud = 0.0;
	s.stand = 1.0;
	s.cell = 1.0;
	s.lean = 0.0;
	s.saturation = 0.0;
	s.variation = 0.5;
	s.halo = 0.0;
	float wf = surface_state_level_weight(surface_state_fine, wp.xz);
	float wc = surface_state_level_weight(surface_state_coarse, wp.xz);
	if (wf <= 0.0 && wc <= 0.0) {
		return s;
	}
	vec4 a = vec4(0.0);
	vec4 b = vec4(0.0, 0.0, 1.0, 0.0);
	s.cell = surface_state_coarse.z / float(textureSize(surface_state_a0, 0).x);
	if (wc > 0.0) {
		vec2 uv = wp.xz / surface_state_coarse.z;
		a = textureLod(surface_state_a0, uv, 0.0);
		b = textureLod(surface_state_b0, uv, 0.0);
	}
	if (wf > 0.0) {
		// Inside the fine window the fine cells win; at its edge they blend into the coarse ones.
		vec2 uv = wp.xz / surface_state_fine.z;
		float k = wc > 0.0 ? wf : 1.0;
		a = mix(a, textureLod(surface_state_a1, uv, 0.0), k);
		b = mix(b, textureLod(surface_state_b1, uv, 0.0), k);
		s.cell = surface_state_fine.z / float(textureSize(surface_state_a1, 0).x);
	}
	s.weight = wf + (1.0 - wf) * wc;
	s.displacement = a.r;
	s.moisture = min(a.g, 1.0);
	s.saturation = max(a.g - 1.0, 0.0);
	s.variation = surface_state_noise(wp.xz * 2.5) * 0.6 + surface_state_noise(wp.xz * 0.35) * 0.4;
	// Ground close to standing water is wetter: a few taps around the point.
	float tz = wf > 0.0 ? surface_state_fine.z : surface_state_coarse.z;
	for (int i = 0; i < 8; i++) {
		float ang = float(i) * 0.785398;
		float r = (i % 2 == 0) ? 0.03 : 0.06;
		vec2 q = (wp.xz + vec2(cos(ang), sin(ang)) * r) / tz;
		float wtr = wf > 0.0 ? textureLod(surface_state_a1, q, 0.0).b : textureLod(surface_state_a0, q, 0.0).b;
		s.halo = max(s.halo, smoothstep(0.0005, 0.003, wtr) * (1.0 - r / 0.08));
	}
	s.water = a.b;
	s.snow = a.a;
	s.compaction = b.r;
	s.mud = b.g;
	s.stand = b.b;
	s.lean = b.a;
	return s;
}

// 0..1: where standing water mirrors the sky. Set SPECULAR to 1 there (and keep the roughness `apply_surface_state` gives).
float surface_state_water(SurfaceState s) {
	return s.weight * smoothstep(0.006, 0.012, s.water);
}

// How wet the surface looks, 0..1. Wet ground is patchy (noise of the position, low spots wetter when `height01` is
// given: 0 = low, 1 = high); soaked ground is wet everywhere.
float surface_state_wetness(SurfaceState s, float height01) {
	float uneven = mix(0.65, 1.0, s.variation) * mix(1.1, 0.8, height01);
	float mv = s.moisture * mix(uneven, 1.0, s.saturation);
	mv = max(mv, s.halo);
	return s.weight * smoothstep(0.1, 0.7, mv);
}

float surface_state_wetness(SurfaceState s) {
	return surface_state_wetness(s, 0.5);
}

// Darkens wet ground, turns muddy ground brown, makes standing water mirror-like. The variant with `height01`
// (height of the material at this point, 0 low, 1 high) makes the hollows wetter than the tops.
void apply_surface_state(SurfaceState s, inout vec3 albedo, inout float roughness, float height01) {
	float wet = surface_state_wetness(s, height01);
	albedo *= mix(1.0, 0.56, wet);
	roughness = mix(roughness, roughness * 0.5, wet);
	float mud = s.weight * s.mud;
	albedo = mix(albedo, albedo * vec3(0.55, 0.45, 0.35), mud);
	roughness = mix(roughness, 0.35, mud * 0.6);
	float compacted = s.weight * s.compaction;
	albedo *= mix(1.0, 0.85, compacted);
	// Standing water: the wet ground below it, darker the deeper it is, slightly cloudy. Water thinner than about 6 mm
	// reads as a wet film, not as a surface, so the walls and rim of a print stay above the water line; the shore is soft.
	float water = s.weight * smoothstep(0.006, 0.012, s.water);
	float depth_k = smoothstep(0.0, 0.02, s.water);
	albedo = mix(albedo, albedo * mix(0.7, 0.32, depth_k), water);
	roughness = mix(roughness, 0.03, water);
}

void apply_surface_state(SurfaceState s, inout vec3 albedo, inout float roughness) {
	apply_surface_state(s, albedo, roughness, 0.5);
}

// Normal of the pressed-in ground, in view space. `base` is the surface's own normal in view space (with its normal map);
// the slope of the prints is added to it, so the detail of the material stays. Exact for ground that faces up (the
// usual case for prints) and a good approximation for gentle slopes.
vec3 surface_state_normal(vec3 base, vec3 wp, SurfaceState s, mat4 view_matrix) {
	if (s.weight <= 0.0) {
		return base;
	}
	float e = s.cell;
	bool fine = surface_state_level_weight(surface_state_fine, wp.xz) > 0.0;
	float hx0;
	float hx1;
	float hz0;
	float hz1;
	if (fine) {
		hx0 = textureLod(surface_state_a1, (wp.xz - vec2(e, 0.0)) / surface_state_fine.z, 0.0).r;
		hx1 = textureLod(surface_state_a1, (wp.xz + vec2(e, 0.0)) / surface_state_fine.z, 0.0).r;
		hz0 = textureLod(surface_state_a1, (wp.xz - vec2(0.0, e)) / surface_state_fine.z, 0.0).r;
		hz1 = textureLod(surface_state_a1, (wp.xz + vec2(0.0, e)) / surface_state_fine.z, 0.0).r;
	} else {
		hx0 = textureLod(surface_state_a0, (wp.xz - vec2(e, 0.0)) / surface_state_coarse.z, 0.0).r;
		hx1 = textureLod(surface_state_a0, (wp.xz + vec2(e, 0.0)) / surface_state_coarse.z, 0.0).r;
		hz0 = textureLod(surface_state_a0, (wp.xz - vec2(0.0, e)) / surface_state_coarse.z, 0.0).r;
		hz1 = textureLod(surface_state_a0, (wp.xz + vec2(0.0, e)) / surface_state_coarse.z, 0.0).r;
	}
	vec3 slope_world = vec3(-(hx1 - hx0) / (2.0 * e), 0.0, -(hz1 - hz0) / (2.0 * e));
	// Pressed ground is smoother than loose ground: the small bumps of the material are flattened inside a print.
	vec3 up_view = normalize((view_matrix * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
	vec3 flat_base = normalize(mix(base, up_view, 0.75 * s.compaction * s.weight));
	vec3 n = normalize(flat_base + (view_matrix * vec4(slope_world, 0.0)).xyz * s.weight);
	// Standing water is flat and mirror-like, whatever lies under it.
	// The walls and rim above the water line keep their relief; the shore is soft over a few millimetres of depth.
	float water = s.weight * smoothstep(0.007, 0.013, s.water);
	return normalize(mix(n, up_view, water));
}
)";
