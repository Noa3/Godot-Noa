/**************************************************************************/
/*  smoke_cloud_3d.cpp                                                    */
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

#include "smoke_cloud_3d.h"

#include "core/config/engine.h"
#include "core/io/image.h"
#include "core/object/class_db.h"
#include "core/templates/sort_array.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/3d/sky_material.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/environment.h"
#include "scene/resources/sky.h"
#include "servers/physics_3d/physics_server_3d.h"

Ref<Shader> SmokeCloud3D::shader;
Ref<Mesh> SmokeCloud3D::box_mesh;

// The shader draws the back faces of a unit box around the grid; every pixel ray-marches the part of its view ray that lies
// inside the box and in front of the scene, reads the density from the 3D texture, and lights every step.
static const char *SMOKE_SHADER = R"(
shader_type spatial;
render_mode unshaded, blend_mix, cull_front, depth_test_disabled, depth_draw_never, fog_disabled;

uniform sampler2D depth_tex : hint_depth_texture, repeat_disable, filter_nearest;
uniform sampler3D grid : filter_linear, repeat_disable;
uniform sampler2D blue_noise : filter_nearest, repeat_enable; // 64 x 64, evenly spread values without a visible pattern.
uniform vec3 grid_center = vec3(0.0);
uniform vec3 grid_size = vec3(10.0);
uniform vec3 smoke_color = vec3(0.72, 0.74, 0.78);
uniform float density = 2.5; // Per meter in a full cell.
uniform float opacity = 1.0; // Goes down to 0 while the cloud fades out.
uniform float erosion = 0.6;
uniform float billows = 0.45; // How much the billows thin out the inside of the cloud.
uniform float edge_roughness = 0.6; // Lumps of different size and loose wisps at the edge.
uniform float base_spread = 0.5; // A thin layer that creeps out along the floor.
uniform float surface_shadow = 0.8; // How much the smoke dims the light on surfaces in and behind it.
uniform vec3 noise_origin = vec3(0.0); // Godot-Noa: how far a FloatingOrigin has moved the world, so the noise stays put.
uniform float base_y = -1e6; // Height of the floor under the cloud; very low if the cloud floats.
uniform vec3 shade_color = vec3(0.79, 0.9, 1.0);
uniform float noise_scale = 0.8;
uniform float noise_speed = 0.15;
uniform vec3 wind = vec3(0.0, 0.3, 0.0);
uniform vec3 ambient_light = vec3(0.5); // Colour of the ambient light, already times its strength.
uniform vec3 sun_light = vec3(0.0); // Colour times energy times glow; black if there is no sun.
uniform vec3 sun_direction = vec3(0.0, 1.0, 0.0); // Towards the sun, world space.
uniform float anisotropy = 0.6;
uniform int steps = 48;
uniform int self_shadow_steps = 3; // 0 = the smoke does not shade itself.
uniform float self_shadow_strength = 0.85;
uniform float self_shadow_length = 6.0;
uniform bool shadow_maps = true; // The shadow maps of the lights cut shadows into the smoke (Forward+ and Mobile).
uniform int lamp_count = 0;
uniform vec4 lamp_pos[4]; // xyz world position, w 1 / range.
uniform vec4 lamp_color[4]; // rgb colour * energy * glow.
uniform vec4 lamp_dir[4]; // xyz direction a spot shines along, w cosine of its outer angle (-2 for an omni light).
uniform vec4 lamp_extra[4]; // x spot attenuation, y distance decay.

varying vec3 v_o;
varying vec3 v_r0;
varying vec3 v_r1;
varying vec3 v_r2;

void vertex() {
	mat4 inv_mv = inverse(MODELVIEW_MATRIX);
	v_o = inv_mv[3].xyz;
	v_r0 = vec3(inv_mv[0][0], inv_mv[1][0], inv_mv[2][0]);
	v_r1 = vec3(inv_mv[0][1], inv_mv[1][1], inv_mv[2][1]);
	v_r2 = vec3(inv_mv[0][2], inv_mv[1][2], inv_mv[2][2]);
}

float hash13(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

float value_noise(vec3 x) {
	vec3 i = floor(x);
	vec3 f = fract(x);
	f = f * f * (3.0 - 2.0 * f);
	float n000 = hash13(i);
	float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
	float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
	float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
	float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
	float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
	float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
	float n111 = hash13(i + vec3(1.0, 1.0, 1.0));
	return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y), mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

// Three scales of billows that roll slowly against each other, bent a little by a slow warp so that no feature looks like a grid.
// Returns 0 to 1, with more contrast than plain noise. The time is a parameter: helper functions cannot read TIME. Detail 0 to 1 is how
// much of the finest octave is used: with long steps it would only show up as grain.
float billow_noise(vec3 pw, float t, float detail) {
	vec3 p = pw * noise_scale;
	vec3 w = vec3(value_noise(p * 0.7 + vec3(0.0, t * 1.3, 0.0)), value_noise(p * 0.7 + vec3(31.7, t * 0.9, 11.3)), value_noise(p * 0.7 + vec3(7.1, 53.9, t * 1.1)));
	p += (w - 0.5) * 0.9;
	float a = value_noise(p * 0.55 + wind * t);
	float b = value_noise(p * 1.35 - wind * (t * 1.7) + 13.7);
	float c = value_noise(p * 2.4 + vec3(t * 0.8, -t * 0.6, t * 0.5) + 5.3);
	float n = 0.52 * a + 0.32 * b + 0.16 * mix(0.5, c, detail); // The finest octave only where the steps are short enough to see it.
	return clamp((n - 0.5) * 2.4 + 0.5, 0.0, 1.0);
}

// The two big octaves only, without the warp: the cheap version used to find out which side of a billow faces a light.
float billow_light(vec3 pw, float t) {
	vec3 p = pw * noise_scale;
	float n = 0.6 * value_noise(p * 0.55 + wind * t) + 0.4 * value_noise(p * 1.35 - wind * (t * 1.7) + 13.7);
	return clamp((n - 0.5) * 2.4 + 0.5, 0.0, 1.0);
}

float phase(float c, float g) {
	float g2 = g * g;
	return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * c, 0.0001), 1.5);
}

// Smoke scatters most of a light forward: looking toward a light that is behind the smoke makes thin spots glow, the sides are
// dimmer, and a little comes back toward the light. Mixed with plain isotropic scattering so that nothing goes black.
float smoke_phase(float c) {
	return mix(1.0, 0.65 * phase(c, anisotropy) + 0.35 * phase(c, -0.25), 0.7);
}

// Bright light is pressed together without changing its colour, so a strong flash stays orange instead of burning out to cream.
vec3 soft_light(vec3 c) {
	float m = max(c.r, max(c.g, c.b)) * 0.8;
	return c * pow(1.0 + pow(m, 4.0), -0.25); // A soft clip at 1: the brightest channel never goes beyond it, the ratio of the colors stays.
}

float scene_distance(vec2 uv, mat4 inv_projection) {
	float d = textureLod(depth_tex, uv, 0.0).x;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	if (d >= 0.99999) {
		return 1e9;
	}
	vec3 ndc = vec3(uv, d) * 2.0 - 1.0;
#else
	if (d <= 0.00001) {
		return 1e9;
	}
	vec3 ndc = vec3(uv * 2.0 - 1.0, d);
#endif
	vec4 v = inv_projection * vec4(ndc, 1.0);
	return length(v.xyz / v.w);
}

// Density of the grid at a world position, 0 outside; fades over the last half meter at the sides of the box.
float grid_at(vec3 pw) {
	vec3 uvw = (pw - grid_center) / grid_size + 0.5;
	vec3 edge = (0.5 - abs(uvw - 0.5)) * grid_size;
	float m = min(min(edge.x, edge.y), edge.z);
	if (m <= 0.0) {
		return 0.0;
	}
	return textureLod(grid, uvw, 0.0).r * smoothstep(0.0, 0.5, m);
}

// How much of a light gets through the smoke on its way to a point: the grid is sampled along the way, at positions shifted by the
// jitter so that the samples of neighboring pixels do not line up. Dense smoke still lets a little through (multiple scattering).
float smoke_shadow(vec3 pw, vec3 toward_light_world, float len, float jit) {
	int n = clamp(self_shadow_steps, 0, 8);
	if (n == 0) {
		return 1.0;
	}
	// The samples are packed more densely near the point (squared spacing) and only nudged a little by the jitter: a large jitter
	// would make the shade of neighboring pixels differ, which shows as a hatch pattern.
	float tau = 0.0;
	for (int i = 0; i < n; i++) {
		float u = (float(i) + 0.5 + (fract(jit + float(i) * 0.7548777) - 0.5) * 0.3) / float(n);
		tau += grid_at(pw + toward_light_world * (len * u * u)) * (2.0 * u / float(n)) * len;
	}
	tau *= density;

	float through = max(exp(-tau), 0.15 * exp(-tau * 0.3));
	return mix(1.0, through, self_shadow_strength);
}

// The real shadow maps of the lights, where the renderer can give them to the shader (Forward+ and Mobile).
#if CURRENT_RENDERER != RENDERER_COMPATIBILITY
const bool MAPS_AVAILABLE = true;
int map_find_sun(vec3 to_light) {
	return shadow_find_directional(to_light);
}
int map_find_lamp(vec3 position, bool is_spot) {
	return is_spot ? shadow_find_spot(position) : shadow_find_omni(position);
}
float map_shadow_sun(int light, vec3 position) {
	return shadow_directional(light, position);
}
float map_shadow_lamp(int light, vec3 position, bool is_spot) {
	return is_spot ? shadow_spot(light, position) : shadow_omni(light, position);
}
#else
const bool MAPS_AVAILABLE = false;
int map_find_sun(vec3 to_light) {
	return -1;
}
int map_find_lamp(vec3 position, bool is_spot) {
	return -1;
}
float map_shadow_sun(int light, vec3 position) {
	return 1.0;
}
float map_shadow_lamp(int light, vec3 position, bool is_spot) {
	return 1.0;
}
#endif

// How much of the light of lamp j reaches a point (range and spot cone), without any shadow.
float lamp_attenuation(int j, vec3 lamp_view_position, vec3 lamp_view_direction, vec3 pv) {
	vec3 to_lamp = lamp_view_position - pv;
	float dist = length(to_lamp);
	vec3 ld = to_lamp / max(dist, 0.0001);
	float nd = dist * lamp_pos[j].w;
	nd *= nd;
	nd *= nd;
	nd = max(1.0 - nd, 0.0);
	float att = nd * nd * pow(max(dist, 0.5), -lamp_extra[j].y);
	if (lamp_dir[j].w > -1.5) {
		float scos = max(dot(-ld, lamp_view_direction), lamp_dir[j].w);
		float rim = max(0.0001, (1.0 - scos) / (1.0 - lamp_dir[j].w));
		att *= 1.0 - pow(rim, lamp_extra[j].x);
	}
	return att;
}

// How much light is left after the smoke between a point and a light (the smoke of the whole cloud, not only a short stretch).
float smoke_through(vec3 pw, vec3 toward_light_world, float len, float jit) {
	float tau = 0.0;
	for (int i = 0; i < 6; i++) {
		float u = (float(i) + 0.5 + (fract(jit + float(i) * 0.7548777) - 0.5) * 0.5) / 6.0;
		tau += grid_at(pw + toward_light_world * (len * u * u)) * (2.0 * u / 6.0) * len;
	}
	return max(exp(-tau * density), 0.1);
}

// Unit box from -0.5 to 0.5 on every axis.
bool shape_interval(vec3 o, vec3 d, out vec2 range_t) {
	range_t = vec2(0.0); // Set first: an out parameter that is only set after an early return makes invalid SPIR-V in some compilers.
	vec3 dd = vec3(abs(d.x) < 1e-9 ? 1e-9 : d.x, abs(d.y) < 1e-9 ? 1e-9 : d.y, abs(d.z) < 1e-9 ? 1e-9 : d.z);
	vec3 inv = 1.0 / dd;
	vec3 t_a = (vec3(-0.5) - o) * inv;
	vec3 t_b = (vec3(0.5) - o) * inv;
	vec3 t_min = min(t_a, t_b);
	vec3 t_max = max(t_a, t_b);
	range_t = vec2(max(max(t_min.x, t_min.y), t_min.z), min(min(t_max.x, t_max.y), t_max.z));
	return range_t.y > range_t.x;
}

void fragment() {
	vec3 dv = normalize(VERTEX);
	vec3 d = vec3(dot(v_r0, dv), dot(v_r1, dv), dot(v_r2, dv));
	vec2 range_t;
	if (!shape_interval(v_o, d, range_t)) {
		discard;
	}
	float scene_d = scene_distance(SCREEN_UV, INV_PROJECTION_MATRIX);
	float t0 = max(range_t.x, 0.0);
	float t1 = min(range_t.y, scene_d);
	if (t1 <= t0) {
		discard;
	}

	int count = clamp(steps, 4, 96);
	float dt = (t1 - t0) / float(count);
	float jitter = texelFetch(blue_noise, ivec2(FRAGCOORD.xy) & ivec2(63), 0).r;
	vec3 sun_world = normalize(sun_direction);
	vec3 sun_view = normalize((VIEW_MATRIX * vec4(sun_world, 0.0)).xyz);
	bool sun_on = dot(sun_light, vec3(1.0)) > 0.0;
	float sun_phase = 1.1 * smoke_phase(dot(sun_view, dv));
	float roll_time = TIME * noise_speed;
	float detail = 1.0 - smoothstep(0.2, 0.6, dt * noise_scale * 2.4);

	int lamps = clamp(lamp_count, 0, 4);
	vec3 lamp_view_pos[4];
	vec3 lamp_view_dir[4];
	int lamp_map[4];
	bool use_maps = MAPS_AVAILABLE && shadow_maps;
	int sun_map = use_maps && sun_on ? map_find_sun(sun_view) : -1;
	for (int j = 0; j < 4; j++) {
		lamp_view_pos[j] = (VIEW_MATRIX * vec4(lamp_pos[j].xyz, 1.0)).xyz;
		lamp_view_dir[j] = normalize((VIEW_MATRIX * vec4(lamp_dir[j].xyz, 0.0)).xyz);
		lamp_map[j] = (use_maps && j < lamps) ? map_find_lamp(lamp_view_pos[j], lamp_dir[j].w > -1.5) : -1;
	}

	float trans = 1.0;
	vec3 scatter = vec3(0.0);
	for (int i = 0; i < count; i++) {
		float t = t0 + (float(i) + jitter) * dt;
		vec3 pv = dv * t;
		vec3 pw = (INV_VIEW_MATRIX * vec4(pv, 1.0)).xyz;
		// Where the cloud ends, the edge is made of lumps of different size, loose wisps and a thin layer along the floor. The
		// probe finds out cheaply whether any of that can be here, before the noise is worked out.
		vec3 outward = normalize(pw - grid_center + vec3(0.0001));
		float low = 1.0 - smoothstep(0.05, 0.6, pw.y - base_y);
		vec3 hdir = normalize(vec3(outward.x, 0.0, outward.z) + vec3(0.0001, 0.0, 0.0001));
		float probe = max(grid_at(pw), grid_at(pw - outward * (0.5 + edge_roughness)));
		if (base_spread > 0.0 && low > 0.0) {
			probe = max(probe, grid_at(vec3(pw.x, base_y + 0.35, pw.z) - hdir * 1.5));
		}
		if (probe < 0.004) {
			continue;
		}
		float lump = 0.0;
		if (edge_roughness > 0.0) {
			vec3 pl = (pw + noise_origin) * noise_scale + wind * (roll_time * 0.5);
			lump = edge_roughness * ((value_noise(pl * 0.45) - 0.5) * 2.0 + (value_noise(pl * 1.2 + 7.7) - 0.5));
		}
		vec3 pg = pw - outward * lump;
		float raw = grid_at(pg);
		if (edge_roughness > 0.0 && raw < 0.7) {
			float gin = grid_at(pg - outward * 0.9);
			// Only at the outer edge of the cloud: smoke on the far side as well means a hole, which stays open.
			if (gin > 0.05 && grid_at(pg + outward * 0.9) < 0.05) {
				// Wisps: noise stretched along the height, so that the filaments reach up and out.
				float wn = value_noise(vec3(pw.x + noise_origin.x, pw.y + noise_origin.y, pw.z + noise_origin.z) * vec3(1.0, 0.45, 1.0) * (noise_scale * 2.0) + vec3(0.0, -roll_time * 2.5, 0.0) + 21.0);
				raw = max(raw, gin * 0.65 * min(1.0, edge_roughness * 1.6) * smoothstep(0.45, 0.8, wn));
			}
		}
		if (base_spread > 0.0 && low > 0.0) {
			float gs = grid_at(vec3(pw.x, base_y + 0.35, pw.z) - hdir * 1.5);
			raw = max(raw, base_spread * 0.55 * gs * low);
		}
		if (raw < 0.004) {
			continue;
		}
		// The structure: billows eat into the thin edges and thin out the inside here and there.
		float shape = billow_noise(pw + noise_origin, roll_time, detail);
		float core = clamp((raw - erosion * (1.0 - shape)) / max(1.0 - erosion, 0.05), 0.0, 1.0);
		core *= mix(1.0 - billows, 1.0, shape);
		float dens = core * density * opacity;
		if (scene_d < range_t.y) {
			dens *= smoothstep(0.0, 0.35, scene_d - t); // No hard line where the smoke meets a floor or a wall.
		}
		if (dens <= 0.0) {
			continue;
		}
		float jit = jitter;

		// Ambient light is blocked by the smoke around a point (up, and outward from the middle of the cloud): the inside is darker.
		vec3 amb = ambient_light;
		if (self_shadow_steps > 0) {
			float tau_ao = grid_at(pw + outward * 0.9) + grid_at(pw + outward * 1.9) + grid_at(pw + vec3(0.0, 1.0, 0.0)) + grid_at(pw + vec3(0.0, 2.2, 0.0));
			amb *= mix(1.0, exp(-tau_ao * density * 0.3), 0.85 * self_shadow_strength);
			// The sky lights the top of the cloud, the ground the bottom (darker).
			amb *= mix(1.0, mix(0.55, 1.0, outward.y * 0.5 + 0.5), self_shadow_strength);
		}
		vec3 direct = vec3(0.0);
		if (sun_on) {
			float vis = smoke_shadow(pw, sun_world, self_shadow_length, jit);
			if (use_maps) {
				vis *= map_shadow_sun(sun_map, pv);
			}
			// The side of a billow that faces the light is brighter than the side that faces away.
			float relief = clamp(1.0 + 2.2 * (billow_light(pw + noise_origin, roll_time) - billow_light(pw + noise_origin + sun_world * 0.6, roll_time)), 0.3, 1.6);
			direct += sun_light * (sun_phase * vis * mix(1.0, relief, self_shadow_strength));
		}
		for (int j = 0; j < lamps; j++) {
			vec3 to_lamp = lamp_view_pos[j] - pv;
			float dist = length(to_lamp);
			vec3 ld = to_lamp / max(dist, 0.0001);
			float att = lamp_attenuation(j, lamp_view_pos[j], lamp_view_dir[j], pv);
			if (att > 0.002) {
				vec3 ld_world = normalize(lamp_pos[j].xyz - pw);
				float vis = smoke_shadow(pw, ld_world, min(dist * 0.97, self_shadow_length), fract(jit + 0.37 * float(j + 1)));
				if (use_maps) {
					vis *= map_shadow_lamp(lamp_map[j], pv, lamp_dir[j].w > -1.5);
				}
				float relief = clamp(1.0 + 2.2 * (billow_light(pw + noise_origin, roll_time) - billow_light(pw + noise_origin + ld_world * 0.6, roll_time)), 0.3, 1.6);
				direct += lamp_color[j].rgb * (att * smoke_phase(dot(ld, dv)) * vis * mix(1.0, relief, self_shadow_strength));
			}
		}
		// Dense, shaded smoke is a little bluish.
		float dark = 1.0 - clamp(max(direct.r, max(direct.g, direct.b)) * 1.5, 0.0, 1.0);
		vec3 albedo = smoke_color * mix(vec3(1.0), shade_color, dark * smoothstep(0.3, 1.0, core));
		vec3 lit = amb + soft_light(direct);
		float step_trans = exp(-dens * dt);
		scatter += trans * (1.0 - step_trans) * albedo * lit;
		trans *= step_trans;
		if (trans < 0.01) {
			break;
		}
	}

	float raw_alpha = 1.0 - trans;

	// The smoke also dims the light that reaches the surfaces in it and behind it: a floor under the cloud is in its shadow. The
	// darkening is a black layer under the smoke; the weights are the brightness of every light at that point.
	float dark_a = 0.0;
	if (surface_shadow > 0.0 && scene_d < range_t.y - 0.001 && scene_d > t0) {
		vec3 pvh = dv * scene_d;
		vec3 pwh = (INV_VIEW_MATRIX * vec4(pvh, 1.0)).xyz;
		float w_sum = dot(ambient_light, vec3(0.3333));
		float w_lit = w_sum;
		if (sun_on) {
			float ws = dot(sun_light, vec3(0.3333));
			w_sum += ws;
			w_lit += ws * smoke_through(pwh, sun_world, 10.0, jitter);
		}
		for (int j = 0; j < lamps; j++) {
			float wl = dot(lamp_color[j].rgb, vec3(0.3333)) * lamp_attenuation(j, lamp_view_pos[j], lamp_view_dir[j], pvh);
			if (wl > 0.0005) {
				vec3 to_lamp_world = lamp_pos[j].xyz - pwh;
				float dl = length(to_lamp_world);
				w_sum += wl;
				w_lit += wl * smoke_through(pwh, to_lamp_world / max(dl, 0.0001), min(dl * 0.97, 10.0), fract(jitter + 0.37 * float(j + 1)));
			}
		}
		vec3 pb = v_o + d * scene_d;
		float inside = smoothstep(0.0, 0.12, 0.5 - max(abs(pb.x), abs(pb.z)));
		dark_a = clamp(1.0 - w_lit / max(w_sum, 0.0001), 0.0, 1.0) * surface_shadow * inside;
	}
	float out_alpha = raw_alpha + (1.0 - raw_alpha) * dark_a;
	vec3 smoke_out = scatter / max(out_alpha, 0.0001);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// The Compatibility renderer reads the colour of an unshaded surface as sRGB; the light was worked out in linear space.
	smoke_out = mix(smoke_out * 12.92, 1.055 * pow(smoke_out, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), smoke_out));
#endif
	ALBEDO = smoke_out;
	ALPHA = out_alpha;
}
)";

struct SmokeLampLess {
	template <typename T>
	bool operator()(const T &p_a, const T &p_b) const {
		return p_a.score > p_b.score;
	}
};

// A 64 x 64 noise that has no low frequencies (blue noise, made by high-pass filtering white noise and spreading the result evenly),
// so that the jitter of neighboring pixels never lines up into a checker or a hatch pattern.
static Ref<ImageTexture> make_blue_noise() {
	const int n = 64;
	Vector<float> value;
	value.resize(n * n);
	uint32_t seed = 2463534242u;
	for (int i = 0; i < n * n; i++) {
		seed ^= seed << 13;
		seed ^= seed >> 17;
		seed ^= seed << 5;
		value.write[i] = float(seed & 0xffffff) / float(0x1000000);
	}
	Vector<float> filtered;
	filtered.resize(n * n);
	Vector<int> order;
	order.resize(n * n);
	for (int pass = 0; pass < 3; pass++) {
		for (int y = 0; y < n; y++) {
			for (int x = 0; x < n; x++) {
				float sum = 0.0f;
				float weight = 0.0f;
				for (int dy = -3; dy <= 3; dy++) {
					for (int dx = -3; dx <= 3; dx++) {
						const float w = Math::exp(-float(dx * dx + dy * dy) / (2.0f * 1.5f * 1.5f));
						sum += w * value[((y + dy + n) % n) * n + (x + dx + n) % n];
						weight += w;
					}
				}
				filtered.write[y * n + x] = value[y * n + x] - sum / weight;
			}
		}
		for (int i = 0; i < n * n; i++) {
			order.write[i] = i;
		}
		struct ByValue {
			const float *v;
			bool operator()(int p_a, int p_b) const { return v[p_a] < v[p_b]; }
		};
		SortArray<int, ByValue> sorter;
		sorter.compare.v = filtered.ptr();
		sorter.sort(order.ptrw(), n * n);
		for (int i = 0; i < n * n; i++) {
			value.write[order[i]] = (float(i) + 0.5f) / float(n * n);
		}
	}
	Vector<uint8_t> bytes;
	bytes.resize(n * n);
	for (int i = 0; i < n * n; i++) {
		bytes.write[i] = uint8_t(CLAMP(value[i] * 255.0f + 0.5f, 0.0f, 255.0f));
	}
	Ref<Image> image = Image::create_from_data(n, n, false, Image::FORMAT_R8, bytes);
	return ImageTexture::create_from_image(image);
}

void SmokeCloud3D::cleanup() {
	shader.unref();
	box_mesh.unref();
}

void SmokeCloud3D::_ensure_instance() {
	if (mesh_instance) {
		return;
	}
	mesh_instance = memnew(MeshInstance3D);
	mesh_instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	mesh_instance->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
	mesh_instance->set_as_top_level(true);
	mesh_instance->set_visible(false);
	add_child(mesh_instance, false, INTERNAL_MODE_FRONT);
	material.instantiate();
	if (shader.is_null()) {
		shader.instantiate();
		shader->set_code(SMOKE_SHADER);
	}
	if (box_mesh.is_null()) {
		Ref<BoxMesh> box;
		box.instantiate();
		box->set_size(Vector3(1, 1, 1));
		box_mesh = box;
	}
	material->set_shader(shader);
	mesh_instance->set_mesh(box_mesh);
	mesh_instance->set_material_override(material);
	_push_parameters();
}

void SmokeCloud3D::_push_parameters() {
	if (material.is_null()) {
		return;
	}
	const Color linear_color = color.srgb_to_linear();
	material->set_shader_parameter("smoke_color", Vector3(linear_color.r, linear_color.g, linear_color.b));
	material->set_shader_parameter("density", density);
	material->set_shader_parameter("erosion", erosion);
	material->set_shader_parameter("billows", billows);
	material->set_shader_parameter("edge_roughness", edge_roughness);
	material->set_shader_parameter("base_spread", base_spread);
	material->set_shader_parameter("surface_shadow", surface_shadow);
	const Color linear_shade = shade_color.srgb_to_linear();
	material->set_shader_parameter("shade_color", Vector3(linear_shade.r, linear_shade.g, linear_shade.b));
	material->set_shader_parameter("noise_scale", noise_scale);
	material->set_shader_parameter("noise_speed", noise_speed);
	material->set_shader_parameter("wind", wind);
	material->set_shader_parameter("anisotropy", anisotropy);
	material->set_shader_parameter("steps", steps);
	material->set_shader_parameter("self_shadow_steps", self_shadow_steps);
	material->set_shader_parameter("self_shadow_strength", self_shadow_strength);
	material->set_shader_parameter("self_shadow_length", self_shadow_length);
	material->set_shader_parameter("shadow_maps", use_shadow_maps && receive_shadows);
}

// The strongest visible directional light in the world of this node: the sun the smoke glows in.
DirectionalLight3D *SmokeCloud3D::_find_sun() {
	Ref<World3D> world = get_world_3d();
	auto usable = [&](DirectionalLight3D *p_light) {
		return p_light && p_light->is_inside_tree() && p_light->is_visible_in_tree() && !p_light->is_negative() && p_light->get_world_3d() == world;
	};
	DirectionalLight3D *cached = ObjectDB::get_instance<DirectionalLight3D>(sun_id);
	if (usable(cached)) {
		return cached;
	}
	sun_id = ObjectID();
	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	if (sun_scan_frame != 0 && frame - sun_scan_frame < 60) {
		return nullptr;
	}
	sun_scan_frame = frame;
	SceneTree *tree = get_tree();
	if (!tree || !tree->get_root()) {
		return nullptr;
	}
	DirectionalLight3D *best = nullptr;
	float best_energy = -1.0f;
	TypedArray<Node> found = tree->get_root()->find_children("*", "DirectionalLight3D", true, false);
	for (int i = 0; i < found.size(); i++) {
		DirectionalLight3D *light = Object::cast_to<DirectionalLight3D>(found[i]);
		if (usable(light) && light->get_param(Light3D::PARAM_ENERGY) > best_energy) {
			best = light;
			best_energy = light->get_param(Light3D::PARAM_ENERGY);
		}
	}
	if (best) {
		sun_id = best->get_instance_id();
	}
	return best;
}

void SmokeCloud3D::_node_added(Node *p_node) {
	if (Object::cast_to<Light3D>(p_node)) {
		// A new light (a muzzle flash) is found at once, on the next frame, when its position is set.
		lamp_rescan = true;
	}
}

// All the omni and spot lights that can reach the box, visible or not: a flash that is switched on later is already known.
void SmokeCloud3D::_scan_lamps() {
	lamp_scan_frame = Engine::get_singleton()->get_frames_drawn();
	lamp_rescan = false;
	lamp_candidates.clear();
	SceneTree *tree = get_tree();
	if (!tree || !tree->get_root()) {
		return;
	}
	Ref<World3D> world = get_world_3d();
	const AABB box(grid_origin, grid_extent);
	TypedArray<Node> found = tree->get_root()->find_children("*", "Light3D", true, false);
	for (int i = 0; i < found.size() && lamp_candidates.size() < 64; i++) {
		Light3D *light = Object::cast_to<Light3D>(found[i]);
		if (!light || Object::cast_to<DirectionalLight3D>(light) || light->is_negative() || light->get_world_3d() != world) {
			continue;
		}
		const Vector3 pos = light->get_global_position();
		const Vector3 closest = pos.clamp(box.position, box.position + box.size);
		if (pos.distance_to(closest) > light->get_param(Light3D::PARAM_RANGE)) {
			continue;
		}
		lamp_candidates.push_back(light->get_instance_id());
	}
}

// Sets everything that can change from frame to frame: the sun, the lamps (a flash lights the smoke on the frame it appears).
void SmokeCloud3D::_push_frame_state() {
	if (material.is_null()) {
		return;
	}
	if (lamp_rescan || Engine::get_singleton()->get_frames_drawn() - lamp_scan_frame >= 30) {
		_scan_lamps();
	}
	struct Candidate {
		float score;
		ObjectID id;
	};
	Vector<Candidate> usable;
	const AABB box(grid_origin, grid_extent);
	for (int i = 0; i < lamp_candidates.size() && max_lamps > 0; i++) {
		Light3D *light = ObjectDB::get_instance<Light3D>(lamp_candidates[i]);
		if (!light || !light->is_inside_tree() || !light->is_visible_in_tree()) {
			continue;
		}
		const float energy = light->get_param(Light3D::PARAM_ENERGY) * light_glow;
		const Color c = light->get_color();
		const float lum = MAX(energy * (c.r + c.g + c.b) / 3.0f, 0.0f);
		if (lum <= 0.0f) {
			continue;
		}
		const Vector3 pos = light->get_global_position();
		const float dist = pos.distance_to(pos.clamp(box.position, box.position + box.size));
		if (dist > light->get_param(Light3D::PARAM_RANGE)) {
			continue;
		}
		usable.push_back({ lum / (1.0f + dist * dist), light->get_instance_id() });
	}
	usable.sort_custom<SmokeLampLess>();

	PackedVector4Array lamp_pos, lamp_color, lamp_dir, lamp_extra;
	int count = 0;
	for (int i = 0; i < usable.size() && count < MIN(max_lamps, 4); i++) {
		Light3D *light = ObjectDB::get_instance<Light3D>(usable[i].id);
		if (!light) {
			continue;
		}
		const float range = MAX(light->get_param(Light3D::PARAM_RANGE), 0.01f);
		const Color c = light->get_color().srgb_to_linear();
		const float energy = light->get_param(Light3D::PARAM_ENERGY) * light_glow;
		const Transform3D t = light->get_global_transform();
		SpotLight3D *spot = Object::cast_to<SpotLight3D>(light);
		lamp_pos.push_back(Vector4(t.origin.x, t.origin.y, t.origin.z, 1.0f / range));
		lamp_color.push_back(Vector4(c.r * energy, c.g * energy, c.b * energy, 0.0f));
		const float decay = light->get_param(Light3D::PARAM_ATTENUATION);
		if (spot) {
			const Vector3 dir = -t.basis.get_column(2).normalized();
			lamp_dir.push_back(Vector4(dir.x, dir.y, dir.z, Math::cos(Math::deg_to_rad(spot->get_param(Light3D::PARAM_SPOT_ANGLE)))));
			lamp_extra.push_back(Vector4(spot->get_param(Light3D::PARAM_SPOT_ATTENUATION), decay, 0, 0));
		} else {
			lamp_dir.push_back(Vector4(0, 0, -1, -2.0f));
			lamp_extra.push_back(Vector4(1.0f, decay, 0, 0));
		}
		count++;
	}
	while (lamp_pos.size() < 4) {
		lamp_pos.push_back(Vector4());
		lamp_color.push_back(Vector4());
		lamp_dir.push_back(Vector4(0, 0, -1, -2.0f));
		lamp_extra.push_back(Vector4(1, 1, 0, 0));
	}
	material->set_shader_parameter("lamp_count", count);
	material->set_shader_parameter("lamp_pos", lamp_pos);
	material->set_shader_parameter("lamp_color", lamp_color);
	material->set_shader_parameter("lamp_dir", lamp_dir);
	material->set_shader_parameter("lamp_extra", lamp_extra);

	Vector3 sun_direction(0, 1, 0);
	Color sun_color(0, 0, 0);
	if (sun_glow > 0.0f) {
		DirectionalLight3D *sun = _find_sun();
		if (sun) {
			// A light shines along its -Z axis; the sun is in the opposite direction.
			sun_direction = sun->get_global_transform().basis.get_column(2).normalized();
			const float energy = sun->get_param(Light3D::PARAM_ENERGY);
			const Color c = sun->get_color().srgb_to_linear();
			sun_color = Color(c.r * energy * sun_glow, c.g * energy * sun_glow, c.b * energy * sun_glow);
		}
	}
	// The ambient light of the scene tints the smoke: the colour of the environment where it has one, plain white light otherwise.
	Color ambient_color(0.5f, 0.5f, 0.5f);
	Ref<Environment> env;
	if (get_viewport() && get_viewport()->get_camera_3d()) {
		env = get_viewport()->get_camera_3d()->get_environment();
	}
	Ref<World3D> world = get_world_3d();
	if (env.is_null() && world.is_valid()) {
		env = world->get_environment();
	}
	if (env.is_valid()) {
		switch (env->get_ambient_source()) {
			case Environment::AMBIENT_SOURCE_COLOR: {
				ambient_color = env->get_ambient_light_color().srgb_to_linear() * env->get_ambient_light_energy();
			} break;
			case Environment::AMBIENT_SOURCE_DISABLED: {
				ambient_color = Color(0, 0, 0);
			} break;
			default: {
				// Light from the sky: the average of a procedural sky's colors, otherwise a neutral gray.
				Color sky_color(0.5f, 0.5f, 0.5f);
				Ref<Sky> sky = env->get_sky();
				if (sky.is_valid()) {
					Ref<ProceduralSkyMaterial> sky_material = sky->get_material();
					if (sky_material.is_valid()) {
						sky_color = (sky_material->get_sky_top_color().srgb_to_linear() + sky_material->get_sky_horizon_color().srgb_to_linear()) * 0.5f * sky_material->get_sky_energy_multiplier();
					}
				}
				// A sky is bluer than the light it gives: half of its colour is taken out.
				const float gray = sky_color.r * 0.3f + sky_color.g * 0.59f + sky_color.b * 0.11f;
				sky_color = sky_color.lerp(Color(gray, gray, gray), 0.5f);
				ambient_color = sky_color * env->get_ambient_light_energy();
			} break;
		}
	}
	material->set_shader_parameter("ambient_light", Vector3(ambient_color.r, ambient_color.g, ambient_color.b) * ambient);
	material->set_shader_parameter("sun_direction", sun_direction);
	material->set_shader_parameter("sun_light", Vector3(sun_color.r, sun_color.g, sun_color.b));
	material->set_shader_parameter("opacity", opacity);
}

PhysicsDirectSpaceState3D *SmokeCloud3D::_space() {
	if (collision_mask == 0 || !is_inside_tree()) {
		return nullptr;
	}
	Ref<World3D> world = get_world_3d();
	return world.is_valid() ? world->get_direct_space_state() : nullptr;
}

Vector3 SmokeCloud3D::_cell_center(int p_x, int p_y, int p_z) const {
	return grid_origin + Vector3(p_x + 0.5f, p_y + 0.5f, p_z + 0.5f) * voxel;
}

// Is the middle of a cell inside a body? Asked when the smoke first reaches the cell, and again after a second.
bool SmokeCloud3D::_cell_solid(PhysicsDirectSpaceState3D *p_space, int p_x, int p_y, int p_z) {
	const int i = _index(p_x, p_y, p_z);
	if (voxel_state[i] == 0) {
		bool solid = false;
		if (p_space) {
			PhysicsServer3DTypes::PointParameters params;
			params.position = _cell_center(p_x, p_y, p_z);
			params.collision_mask = collision_mask;
			PhysicsServer3DTypes::ShapeResult result;
			solid = p_space->intersect_point(params, &result, 1) > 0;
		}
		voxel_state.write[i] = solid ? 2 : 1;
		if (solid) {
			cells.write[i] = 0.0f;
		}
	}
	return voxel_state[i] == 2;
}

// Can smoke pass between a cell and its neighbor in +axis direction? A wall, a floor or a closed door between their centers stops it,
// however thin it is.
bool SmokeCloud3D::_face_open(PhysicsDirectSpaceState3D *p_space, int p_axis, int p_x, int p_y, int p_z) {
	const int i = _index(p_x, p_y, p_z);
	if (face_state[p_axis][i] == 0) {
		const int nx = p_x + (p_axis == 0 ? 1 : 0);
		const int ny = p_y + (p_axis == 1 ? 1 : 0);
		const int nz = p_z + (p_axis == 2 ? 1 : 0);
		bool open = !_cell_solid(p_space, p_x, p_y, p_z) && !_cell_solid(p_space, nx, ny, nz);
		if (open && p_space) {
			PhysicsServer3DTypes::RayParameters params;
			params.from = _cell_center(p_x, p_y, p_z);
			params.to = _cell_center(nx, ny, nz);
			params.collision_mask = collision_mask;
			PhysicsServer3DTypes::RayResult result;
			open = !p_space->intersect_ray(params, result);
		}
		face_state[p_axis].write[i] = open ? 1 : 2;
	}
	return face_state[p_axis][i] == 1;
}

// The order in which the smoke fills the space: the cells with the shortest way from the source first. The way is measured
// around walls and through doorways (fast marching, an Euclidean distance on the grid), so the smoke goes through a door, not
// through the wall next to it. It stops once there are enough cells for the volume.
void SmokeCloud3D::_compute_fill_order(PhysicsDirectSpaceState3D *p_space) {
	fill_order.clear();
	if (source_index < 0) {
		return;
	}
	stamp_generation++;
	const int limit = int(total_cells * 1.15f) + 16;
	const float h = voxel;
	const int strides[3] = { 1, dims.x, dims.x * dims.y };
	struct Item {
		float d;
		int cell;
	};
	LocalVector<Item> heap;
	auto push = [&](float p_d, int p_cell) {
		heap.push_back({ p_d, p_cell });
		uint32_t i = heap.size() - 1;
		while (i > 0) {
			const uint32_t parent = (i - 1) / 2;
			if (heap[parent].d <= heap[i].d) {
				break;
			}
			SWAP(heap[parent], heap[i]);
			i = parent;
		}
	};
	auto pop = [&]() -> Item {
		Item top = heap[0];
		heap[0] = heap[heap.size() - 1];
		heap.resize(heap.size() - 1);
		uint32_t i = 0;
		const uint32_t n = heap.size();
		while (true) {
			uint32_t l = i * 2 + 1, r = l + 1, m = i;
			if (l < n && heap[l].d < heap[m].d) {
				m = l;
			}
			if (r < n && heap[r].d < heap[m].d) {
				m = r;
			}
			if (m == i) {
				break;
			}
			SWAP(heap[m], heap[i]);
			i = m;
		}
		return top;
	};
	// Cells that are final get the stamp, and a negative distance marks the ones that are not yet.
	Vector<uint8_t> done;
	done.resize(cells.size());
	done.fill(0);
	dist.write[source_index] = 0.0f;
	stamp.write[source_index] = stamp_generation;
	push(0.0f, source_index);
	while (heap.size() > 0 && fill_order.size() < limit) {
		const Item item = pop();
		const int c = item.cell;
		if (done[c] || item.d > dist[c] + 1e-6f) {
			continue;
		}
		done.write[c] = 1;
		fill_order.push_back(c);
		const int cx = c % dims.x;
		const int cy = (c / dims.x) % dims.y;
		const int cz = c / (dims.x * dims.y);
		const int coords[3] = { cx, cy, cz };
		const int sizes[3] = { dims.x, dims.y, dims.z };
		for (int axis = 0; axis < 3; axis++) {
			for (int dir = -1; dir <= 1; dir += 2) {
				const int nc = coords[axis] + dir;
				if (nc < 0 || nc >= sizes[axis]) {
					continue;
				}
				const int n = c + dir * strides[axis];
				if (done[n]) {
					continue;
				}
				// The face between the two cells has to be open.
				const bool open = dir > 0 ? _face_open(p_space, axis, cx, cy, cz) : _face_open(p_space, axis, cx - (axis == 0 ? 1 : 0), cy - (axis == 1 ? 1 : 0), cz - (axis == 2 ? 1 : 0));
				if (!open) {
					continue;
				}
				// The new distance of n from its finished neighbors, one value for every axis (the smaller of the two sides).
				const int ncx = n % dims.x, ncy = (n / dims.x) % dims.y, ncz = n / (dims.x * dims.y);
				const int ncoords[3] = { ncx, ncy, ncz };
				float a[3];
				int count = 0;
				for (int ax = 0; ax < 3; ax++) {
					float best = 1e30f;
					for (int sd = -1; sd <= 1; sd += 2) {
						const int mc = ncoords[ax] + sd;
						if (mc < 0 || mc >= sizes[ax]) {
							continue;
						}
						const int m = n + sd * strides[ax];
						if (!done[m]) {
							continue;
						}
						const bool o = sd > 0 ? _face_open(p_space, ax, ncx, ncy, ncz) : _face_open(p_space, ax, ncx - (ax == 0 ? 1 : 0), ncy - (ax == 1 ? 1 : 0), ncz - (ax == 2 ? 1 : 0));
						if (o && dist[m] < best) {
							best = dist[m];
						}
					}
					if (best < 1e29f) {
						a[count++] = best;
					}
				}
				if (count == 0) {
					continue;
				}
				if (count > 1 && a[0] > a[1]) {
					SWAP(a[0], a[1]);
				}
				if (count > 2) {
					if (a[2] < a[1]) {
						SWAP(a[1], a[2]);
					}
					if (a[1] < a[0]) {
						SWAP(a[0], a[1]);
					}
				}
				float t = a[0] + h;
				if (count >= 2 && t > a[1]) {
					const float disc = 2.0f * h * h - (a[0] - a[1]) * (a[0] - a[1]);
					if (disc > 0.0f) {
						t = (a[0] + a[1] + Math::sqrt(disc)) * 0.5f;
					}
				}
				if (count >= 3 && t > a[2]) {
					const float sum = a[0] + a[1] + a[2];
					const float disc = sum * sum - 3.0f * (a[0] * a[0] + a[1] * a[1] + a[2] * a[2] - h * h);
					if (disc > 0.0f) {
						t = (sum + Math::sqrt(disc)) / 3.0f;
					}
				}
				if (stamp[n] != stamp_generation || t < dist[n]) {
					stamp.write[n] = stamp_generation;
					dist.write[n] = t;
					push(t, n);
				}
			}
		}
	}
}

// The density of every cell moves toward what the volume allows: the first cells of the fill order are full, the cell at the
// front is partly full, so the cloud grows smoothly. A hole refills over refill_time.
void SmokeCloud3D::_update_cells(float p_delta) {
	const float grown = CLAMP(float(age) / MAX(emit_time, 0.05f), 0.0f, 1.0f);
	const float eased = 1.0f - (1.0f - grown) * (1.0f - grown);
	const float filled = total_cells * eased;
	const float soft = MAX(filled * 0.45f, 2.0f);
	float *t = target.ptrw();
	for (int k = 0; k < fill_order.size(); k++) {
		t[fill_order[k]] = CLAMP((filled - float(k)) / soft, 0.0f, 1.0f);
	}
	const float alpha = 1.0f - Math::exp(-12.0f * p_delta);
	const float refill = p_delta / MAX(refill_time, 0.05f);
	float *c = cells.ptrw();
	float *hl = hole.ptrw();
	bool still_holes = false;
	bool changed = false;
	const int total = cells.size();
	for (int i = 0; i < total; i++) {
		if (has_holes && hl[i] > 0.0f) {
			hl[i] = MAX(hl[i] - refill, 0.0f);
			still_holes = still_holes || hl[i] > 0.0f;
		}
		const float goal = t[i] * (1.0f - hl[i]);
		const float v = c[i];
		if (goal != v) {
			float nv = v + (goal - v) * alpha;
			if (Math::abs(goal - nv) < 0.002f) {
				nv = goal;
			}
			c[i] = nv;
			changed = true;
		}
	}
	has_holes = still_holes;
	if (changed) {
		texture_dirty = true;
	}
}

void SmokeCloud3D::_upload() {
	if (grid_texture.is_null()) {
		return;
	}
	Vector<Ref<Image>> slices;
	slices.resize(dims.z);
	Vector3i occupied_min(dims.x, dims.y, dims.z);
	Vector3i occupied_max(-1, -1, -1);
	for (int z = 0; z < dims.z; z++) {
		Vector<uint8_t> data;
		data.resize(dims.x * dims.y);
		uint8_t *w = data.ptrw();
		for (int y = 0; y < dims.y; y++) {
			for (int x = 0; x < dims.x; x++) {
				const int i = _index(x, y, z);
				float v = cells[i];
				if (voxel_state[i] == 2) {
					// A cell inside a wall or a floor takes the smoke of its neighbors, so the smoke reaches the surface instead of
					// fading out half a cell before it.
					v = 0.0f;
					if (x > 0 && voxel_state[i - 1] != 2) {
						v = MAX(v, cells[i - 1]);
					}
					if (x + 1 < dims.x && voxel_state[i + 1] != 2) {
						v = MAX(v, cells[i + 1]);
					}
					if (y > 0 && voxel_state[i - dims.x] != 2) {
						v = MAX(v, cells[i - dims.x]);
					}
					if (y + 1 < dims.y && voxel_state[i + dims.x] != 2) {
						v = MAX(v, cells[i + dims.x]);
					}
					if (z > 0 && voxel_state[i - dims.x * dims.y] != 2) {
						v = MAX(v, cells[i - dims.x * dims.y]);
					}
					if (z + 1 < dims.z && voxel_state[i + dims.x * dims.y] != 2) {
						v = MAX(v, cells[i + dims.x * dims.y]);
					}
				}
				w[x + y * dims.x] = uint8_t(CLAMP(v, 0.0f, 1.0f) * 255.0f + 0.5f);
				if (v > 0.004f) {
					occupied_min = occupied_min.min(Vector3i(x, y, z));
					occupied_max = occupied_max.max(Vector3i(x, y, z));
				}
			}
		}
		slices.write[z] = Image::create_from_data(dims.x, dims.y, false, Image::FORMAT_R8, data);
	}
	grid_texture->update(slices);
	texture_dirty = false;
	// A floor under the cloud: most of the lowest occupied cells sit on a wall cell. Then a thin layer may creep out along it.
	float floor_y = -1e6f;
	if (occupied_max.x >= 0 && occupied_min.y > 0) {
		int bottom = 0;
		int on_floor = 0;
		for (int z = occupied_min.z; z <= occupied_max.z; z++) {
			for (int x = occupied_min.x; x <= occupied_max.x; x++) {
				const int i = _index(x, occupied_min.y, z);
				if (cells[i] > 0.1f && voxel_state[i] != 2) {
					bottom++;
					if (voxel_state[i - dims.x] == 2) {
						on_floor++;
					}
				}
			}
		}
		if (bottom > 0 && on_floor * 10 >= bottom * 4) {
			floor_y = grid_origin.y + float(occupied_min.y) * voxel;
		}
	}
	if (material.is_valid()) {
		material->set_shader_parameter("base_y", floor_y);
	}
	// Only the box around the smoke is drawn and marched: the steps are spent on the smoke, not on the empty rest of the grid.
	if (mesh_instance && running) {
		if (occupied_max.x < 0) {
			mesh_instance->set_visible(false);
		} else {
			// The edge of the cloud is drawn rough and with wisps, and a thin layer creeps out along the floor: more room around it.
			const Vector3 lo = grid_origin + (Vector3(occupied_min) - Vector3(3.5f, 1.5f, 3.5f)) * voxel;
			const Vector3 hi = grid_origin + (Vector3(occupied_max) + Vector3(4.5f, 3.5f, 4.5f)) * voxel;
			const Vector3 box_lo = lo.max(grid_origin);
			const Vector3 box_hi = hi.min(grid_origin + grid_extent);
			mesh_instance->set_global_transform(Transform3D(Basis::from_scale(box_hi - box_lo), (box_lo + box_hi) * 0.5f));
			mesh_instance->set_visible(true);
		}
	}
}

void SmokeCloud3D::_finish() {
	const bool was_running = running;
	running = false;
	emitting = false;
	fading = false;
	if (mesh_instance) {
		mesh_instance->set_visible(false);
	}
	if (was_running) {
		emit_signal(SNAME("finished"));
	}
}

void SmokeCloud3D::_simulate(double p_delta) {
	age += p_delta;
	cache_age += p_delta;
	PhysicsDirectSpaceState3D *space = _space();
	if (cache_age > 0.5) {
		// Doors open and things move: the walls are asked again, and the way around them is measured again.
		cache_age = 0.0;
		voxel_state.fill(0);
		for (int a = 0; a < 3; a++) {
			face_state[a].fill(0);
		}
		_compute_fill_order(space);
	}
	if (!fading && lifetime > 0.0f && age > lifetime) {
		fading = true;
	}
	if (fading) {
		opacity -= float(p_delta) / MAX(fade_time, 0.05f);
		if (opacity <= 0.0f) {
			opacity = 0.0f;
			_finish();
			return;
		}
	}
	_update_cells(float(p_delta));
	if (texture_dirty) {
		_upload();
	}
}

void SmokeCloud3D::start() {
	ERR_FAIL_COND_MSG(!is_inside_tree(), "SmokeCloud3D.start() needs the node to be in the scene tree.");
	_ensure_instance();
	voxel = MAX(cell_size, 0.05f);
	const Vector3 s = size.max(Vector3(1, 1, 1));
	// The grid has at most about 120000 cells; a larger one gets bigger cells.
	for (int guard = 0; guard < 24; guard++) {
		dims = Vector3i(CLAMP(int(Math::ceil(s.x / voxel)), 4, 96), CLAMP(int(Math::ceil(s.y / voxel)), 4, 96), CLAMP(int(Math::ceil(s.z / voxel)), 4, 96));
		// The width is a multiple of 4: rows of a 3D texture are padded to 4 bytes by some drivers.
		dims.x = (dims.x + 3) & ~3;
		if (int64_t(dims.x) * dims.y * dims.z <= 120000) {
			break;
		}
		voxel *= 1.2f;
	}
	grid_extent = Vector3(dims) * voxel;
	grid_center = get_global_position();
	grid_origin = grid_center - grid_extent * 0.5f;
	const int total = dims.x * dims.y * dims.z;
	cells.resize(total);
	cells.fill(0.0f);
	target.resize(total);
	target.fill(0.0f);
	hole.resize(total);
	hole.fill(0.0f);
	dist.resize(total);
	dist.fill(0.0f);
	stamp.resize(total);
	stamp.fill(0);
	stamp_generation = 0;
	has_holes = false;
	voxel_state.resize(total);
	voxel_state.fill(0);
	for (int a = 0; a < 3; a++) {
		face_state[a].resize(total);
		face_state[a].fill(0);
	}

	// The smoke comes out of the cell at the node, or the nearest free one next to it.
	PhysicsDirectSpaceState3D *space = _space();
	const Vector3i mid(dims.x / 2, dims.y / 2, dims.z / 2);
	source_index = _index(mid.x, mid.y, mid.z);
	float best = 1e9f;
	for (int dz = -1; dz <= 1; dz++) {
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				const int x = mid.x + dx, y = mid.y + dy, z = mid.z + dz;
				if (x < 0 || y < 0 || z < 0 || x >= dims.x || y >= dims.y || z >= dims.z || _cell_solid(space, x, y, z)) {
					continue;
				}
				const float d = Vector3(dx, dy, dz).length();
				if (d < best) {
					best = d;
					source_index = _index(x, y, z);
				}
			}
		}
	}

	total_cells = volume / (voxel * voxel * voxel);
	age = 0.0;
	cache_age = 0.0;
	opacity = 1.0f;
	running = true;
	emitting = true;
	fading = false;
	_compute_fill_order(space);

	Vector<Ref<Image>> slices;
	slices.resize(dims.z);
	for (int z = 0; z < dims.z; z++) {
		Vector<uint8_t> data;
		data.resize(dims.x * dims.y);
		data.fill(0);
		slices.write[z] = Image::create_from_data(dims.x, dims.y, false, Image::FORMAT_R8, data);
	}
	grid_texture.instantiate();
	grid_texture->create(Image::FORMAT_R8, dims.x, dims.y, dims.z, false, slices);
	material->set_shader_parameter("grid", grid_texture);
	material->set_shader_parameter("blue_noise", make_blue_noise());
	material->set_shader_parameter("grid_center", grid_center);
	material->set_shader_parameter("grid_size", grid_extent);
	mesh_instance->set_global_transform(Transform3D(Basis::from_scale(grid_extent), grid_center));
	mesh_instance->set_visible(true);
	lamp_rescan = true;
	_push_parameters();
	_push_frame_state();
}

void SmokeCloud3D::fade_out() {
	if (running) {
		fading = true;
		emitting = false;
	}
}

void SmokeCloud3D::clear() {
	if (running) {
		cells.fill(0.0f);
		target.fill(0.0f);
		emitting = false;
		_upload();
		_finish();
	}
}

void SmokeCloud3D::add_hole(const Vector3 &p_position, float p_radius) {
	if (!running || p_radius <= 0.0f) {
		return;
	}
	const Vector3 local = (p_position - grid_origin) / voxel;
	const float r = p_radius / voxel;
	const Vector3i lo(MAX(int(Math::floor(local.x - r)), 0), MAX(int(Math::floor(local.y - r)), 0), MAX(int(Math::floor(local.z - r)), 0));
	const Vector3i hi(MIN(int(Math::ceil(local.x + r)), dims.x - 1), MIN(int(Math::ceil(local.y + r)), dims.y - 1), MIN(int(Math::ceil(local.z + r)), dims.z - 1));
	for (int z = lo.z; z <= hi.z; z++) {
		for (int y = lo.y; y <= hi.y; y++) {
			for (int x = lo.x; x <= hi.x; x++) {
				const float d = Vector3(x + 0.5f, y + 0.5f, z + 0.5f).distance_to(local) / r;
				if (d < 1.0f) {
					// Full in the middle, a soft edge outward, so the hole looks like a cavity and not like a cut.
					const int i = _index(x, y, z);
					const float h = 1.0f - Math::smoothstep(0.55f, 1.0f, d);
					hole.write[i] = MAX(hole[i], h);
					cells.write[i] *= 1.0f - h;
				}
			}
		}
	}
	has_holes = true;
	texture_dirty = true;
}

float SmokeCloud3D::get_density_at(const Vector3 &p_position) const {
	if (!running) {
		return 0.0f;
	}
	const Vector3 local = (p_position - grid_origin) / voxel;
	const int x = int(Math::floor(local.x));
	const int y = int(Math::floor(local.y));
	const int z = int(Math::floor(local.z));
	if (x < 0 || y < 0 || z < 0 || x >= dims.x || y >= dims.y || z >= dims.z) {
		return 0.0f;
	}
	return CLAMP(cells[_index(x, y, z)], 0.0f, 1.0f) * opacity;
}

bool SmokeCloud3D::is_active() const {
	return running;
}

void SmokeCloud3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (!Engine::get_singleton()->is_editor_hint() && auto_start) {
				start();
			}
		} break;
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			SceneTree *tree = get_tree();
			if (tree && !tree_connected) {
				tree->connect("node_added", callable_mp(this, &SmokeCloud3D::_node_added));
				tree_connected = true;
			}
			add_to_group(SNAME("floating_origin_listener"));
			set_process(true);
			set_physics_process(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (is_in_group(SNAME("floating_origin_listener"))) {
				remove_from_group(SNAME("floating_origin_listener"));
			}
			SceneTree *tree = get_tree();
			if (tree && tree_connected) {
				tree->disconnect("node_added", callable_mp(this, &SmokeCloud3D::_node_added));
			}
			tree_connected = false;
			set_process(false);
			set_physics_process(false);
		} break;
		case NOTIFICATION_PHYSICS_PROCESS: {
			if (running) {
				_simulate(get_physics_process_delta_time());
			}
		} break;
		case NOTIFICATION_PROCESS: {
			if (running) {
				_push_frame_state();
			}
		} break;
	}
}

void SmokeCloud3D::apply_world_shift(const Vector3 &p_offset) {
	// A FloatingOrigin moved the world by p_offset: the grid (kept in world space) moves with it, and the noise, which is
	// sampled by world position, is moved back so that the smoke keeps its shape. Wrapped, so that the numbers in the shader
	// stay small (the pattern changes once per wrap).
	grid_origin += p_offset;
	grid_center += p_offset;
	const double wrap = 262144.0;
	for (int i = 0; i < 3; i++) {
		noise_origin[i] = (real_t)Math::fposmod((double)noise_origin[i] - (double)p_offset[i], wrap);
	}
	if (material.is_valid()) {
		material->set_shader_parameter("grid_center", grid_center);
		material->set_shader_parameter("noise_origin", noise_origin);
	}
	if (mesh_instance && mesh_instance->is_inside_tree()) {
		// The mesh is top level, so the shift does not reach it.
		Transform3D t = mesh_instance->get_global_transform();
		t.origin += p_offset;
		mesh_instance->set_global_transform(t);
	}
}

#define SMOKE_SETTER(m_name, m_type, m_expr) \
	void SmokeCloud3D::set_##m_name(m_type p_value) { \
		m_name = m_expr; \
		_push_parameters(); \
	} \
	m_type SmokeCloud3D::get_##m_name() const { \
		return m_name; \
	}
#define SMOKE_SETTER_REF(m_name, m_type, m_expr) \
	void SmokeCloud3D::set_##m_name(const m_type &p_value) { \
		m_name = m_expr; \
		_push_parameters(); \
	} \
	m_type SmokeCloud3D::get_##m_name() const { \
		return m_name; \
	}

SMOKE_SETTER_REF(size, Vector3, p_value.max(Vector3(1, 1, 1)))
SMOKE_SETTER(cell_size, float, CLAMP(p_value, 0.1f, 4.0f))
SMOKE_SETTER(volume, float, MAX(p_value, 0.0f))
SMOKE_SETTER(emit_time, float, MAX(p_value, 0.05f))
SMOKE_SETTER(refill_time, float, MAX(p_value, 0.05f))
SMOKE_SETTER(collision_mask, uint32_t, p_value)
SMOKE_SETTER(auto_start, bool, p_value)
SMOKE_SETTER(lifetime, float, MAX(p_value, 0.0f))
SMOKE_SETTER(fade_time, float, MAX(p_value, 0.05f))
SMOKE_SETTER_REF(color, Color, p_value)
SMOKE_SETTER(density, float, MAX(p_value, 0.0f))
SMOKE_SETTER(erosion, float, CLAMP(p_value, 0.0f, 0.95f))
SMOKE_SETTER(billows, float, CLAMP(p_value, 0.0f, 0.95f))
SMOKE_SETTER(edge_roughness, float, CLAMP(p_value, 0.0f, 1.0f))
SMOKE_SETTER(base_spread, float, CLAMP(p_value, 0.0f, 1.0f))
SMOKE_SETTER(surface_shadow, float, CLAMP(p_value, 0.0f, 1.0f))
SMOKE_SETTER_REF(shade_color, Color, p_value)
SMOKE_SETTER(noise_scale, float, MAX(p_value, 0.02f))
SMOKE_SETTER(noise_speed, float, CLAMP(p_value, 0.0f, 2.0f))
SMOKE_SETTER_REF(wind, Vector3, p_value)
SMOKE_SETTER(ambient, float, MAX(p_value, 0.0f))
SMOKE_SETTER(sun_glow, float, MAX(p_value, 0.0f))
SMOKE_SETTER(light_glow, float, MAX(p_value, 0.0f))
SMOKE_SETTER(max_lamps, int, CLAMP(p_value, 0, 4))
SMOKE_SETTER(anisotropy, float, CLAMP(p_value, -0.95f, 0.95f))
SMOKE_SETTER(steps, int, CLAMP(p_value, 4, 96))
SMOKE_SETTER(receive_shadows, bool, p_value)
SMOKE_SETTER(use_shadow_maps, bool, p_value)
SMOKE_SETTER(self_shadow_steps, int, CLAMP(p_value, 0, 8))
SMOKE_SETTER(self_shadow_strength, float, CLAMP(p_value, 0.0f, 1.0f))
SMOKE_SETTER(self_shadow_length, float, MAX(p_value, 0.5f))

void SmokeCloud3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start"), &SmokeCloud3D::start);
	ClassDB::bind_method(D_METHOD("apply_world_shift", "offset"), &SmokeCloud3D::apply_world_shift);
	ClassDB::bind_method(D_METHOD("fade_out"), &SmokeCloud3D::fade_out);
	ClassDB::bind_method(D_METHOD("clear"), &SmokeCloud3D::clear);
	ClassDB::bind_method(D_METHOD("add_hole", "position", "radius"), &SmokeCloud3D::add_hole);
	ClassDB::bind_method(D_METHOD("get_density_at", "position"), &SmokeCloud3D::get_density_at);
	ClassDB::bind_method(D_METHOD("is_active"), &SmokeCloud3D::is_active);

#define SMOKE_BIND(m_name) \
	ClassDB::bind_method(D_METHOD("set_" #m_name, #m_name), &SmokeCloud3D::set_##m_name); \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &SmokeCloud3D::get_##m_name);
	SMOKE_BIND(size)
	SMOKE_BIND(cell_size)
	SMOKE_BIND(volume)
	SMOKE_BIND(emit_time)
	SMOKE_BIND(refill_time)
	SMOKE_BIND(collision_mask)
	SMOKE_BIND(auto_start)
	SMOKE_BIND(lifetime)
	SMOKE_BIND(fade_time)
	SMOKE_BIND(color)
	SMOKE_BIND(density)
	SMOKE_BIND(erosion)
	SMOKE_BIND(billows)
	SMOKE_BIND(edge_roughness)
	SMOKE_BIND(base_spread)
	SMOKE_BIND(surface_shadow)
	SMOKE_BIND(shade_color)
	SMOKE_BIND(noise_scale)
	SMOKE_BIND(noise_speed)
	SMOKE_BIND(wind)
	SMOKE_BIND(ambient)
	SMOKE_BIND(sun_glow)
	SMOKE_BIND(light_glow)
	SMOKE_BIND(max_lamps)
	SMOKE_BIND(anisotropy)
	SMOKE_BIND(steps)
	SMOKE_BIND(receive_shadows)
	SMOKE_BIND(use_shadow_maps)
	SMOKE_BIND(self_shadow_steps)
	SMOKE_BIND(self_shadow_strength)
	SMOKE_BIND(self_shadow_length)
#undef SMOKE_BIND

	ADD_GROUP("Cloud", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_start"), "set_auto_start", "get_auto_start");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_RANGE, "1,100,0.5,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "volume", PROPERTY_HINT_RANGE, "0,5000,1,or_greater,suffix:m³"), "set_volume", "get_volume");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emit_time", PROPERTY_HINT_RANGE, "0.05,30,0.05,or_greater,suffix:s"), "set_emit_time", "get_emit_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "refill_time", PROPERTY_HINT_RANGE, "0.05,60,0.05,or_greater,suffix:s"), "set_refill_time", "get_refill_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime", PROPERTY_HINT_RANGE, "0,600,0.5,or_greater,suffix:s"), "set_lifetime", "get_lifetime");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fade_time", PROPERTY_HINT_RANGE, "0.05,60,0.05,or_greater,suffix:s"), "set_fade_time", "get_fade_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_GROUP("Look", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "erosion", PROPERTY_HINT_RANGE, "0,0.95,0.01"), "set_erosion", "get_erosion");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "billows", PROPERTY_HINT_RANGE, "0,0.95,0.01"), "set_billows", "get_billows");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_edge_roughness", "get_edge_roughness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_spread", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_base_spread", "get_base_spread");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "surface_shadow", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_surface_shadow", "get_surface_shadow");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "shade_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_shade_color", "get_shade_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_scale", PROPERTY_HINT_RANGE, "0.02,5,0.01,or_greater"), "set_noise_scale", "get_noise_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_speed", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_noise_speed", "get_noise_speed");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "wind"), "set_wind", "get_wind");
	ADD_GROUP("Light", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ambient", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_ambient", "get_ambient");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_glow", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_sun_glow", "get_sun_glow");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "light_glow", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_light_glow", "get_light_glow");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_lamps", PROPERTY_HINT_RANGE, "0,4,1"), "set_max_lamps", "get_max_lamps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "anisotropy", PROPERTY_HINT_RANGE, "-0.95,0.95,0.01"), "set_anisotropy", "get_anisotropy");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "receive_shadows"), "set_receive_shadows", "get_receive_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "self_shadow_steps", PROPERTY_HINT_RANGE, "0,8,1"), "set_self_shadow_steps", "get_self_shadow_steps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "self_shadow_strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_self_shadow_strength", "get_self_shadow_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "self_shadow_length", PROPERTY_HINT_RANGE, "0.5,50,0.5,or_greater,suffix:m"), "set_self_shadow_length", "get_self_shadow_length");
	ADD_GROUP("Quality", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.1,4,0.05,or_greater,suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "steps", PROPERTY_HINT_RANGE, "4,96,1"), "set_steps", "get_steps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_shadow_maps"), "set_use_shadow_maps", "get_use_shadow_maps");

	ADD_SIGNAL(MethodInfo("finished"));
}

SmokeCloud3D::SmokeCloud3D() {
}
