shader_type spatial;
// Grass tufts that stay around the camera. The MultiMesh holds a fixed set of tufts spread over a square of
// `span` metres; the shader wraps every tuft around u_focus (the camera), so the same tufts stand at fixed
// world places and the patch slides along. Wind, walker parting, light, haze: all here, no textures.
// Per instance (INSTANCE_CUSTOM): x = yaw, y = size, z = colour variation, w = random.
render_mode unshaded, cull_disabled, skip_vertex_transform;

#include "meadow_common.gdshaderinc"

uniform vec3 u_focus = vec3(0.0);        // camera position
uniform float u_span = 60.0;             // side of the square the tufts wrap in
uniform float u_blade_height = 0.55;
uniform float u_root_dark = 0.78;        // how much darker the blade foot is than the ground below
uniform float u_near_cut = 0.0;          // metres around the camera where this patch fades out (the far patch)
uniform vec3 u_tip : source_color = vec3(0.34, 0.58, 0.14);
uniform vec3 u_dry : source_color = vec3(0.62, 0.58, 0.22);
uniform vec4 u_walker = vec4(0.0, -1000.0, 0.0, 1.2); // xyz position, w radius: grass parts around it
uniform float u_fade_start = 0.34;       // where the patch edge starts to fade, fraction of span

varying vec3 v_world;
varying float v_t;
varying float v_light;
varying vec3 v_paint;

void vertex() {
	float yaw = INSTANCE_CUSTOM.x;
	float size = INSTANCE_CUSTOM.y;
	vec2 origin = MODEL_MATRIX[3].xz;
	vec2 rel = origin - u_focus.xz;
	rel -= u_span * floor(rel / u_span + 0.5);
	vec2 xz = u_focus.xz + rel;
	float edge = 1.0 - smoothstep(u_fade_start * u_span, 0.5 * u_span, length(rel));
	float cover = (1.0 - meadow_path(xz)) * (0.35 + 0.65 * smoothstep(0.25, 0.5, meadow_noise(xz * 0.07)));
	// each instance has its own random density threshold so the thinning is spread evenly
	float keep = step(INSTANCE_CUSTOM.w, cover + 0.15);
	float scale = size * edge * keep * smoothstep(u_near_cut, u_near_cut * 1.7 + 0.001, length(rel));
	float t = clamp(VERTEX.y / u_blade_height, 0.0, 1.0);

	float c = cos(yaw), s = sin(yaw);
	vec3 local = vec3(VERTEX.x * c - VERTEX.z * s, VERTEX.y, VERTEX.x * s + VERTEX.z * c) * scale;

	vec3 base = vec3(xz.x, meadow_height(xz), xz.y);
	// wind: a slow gust band travelling with the wind plus a fast flutter
	float wl = length(u_wind) + 1e-4;
	vec2 wd = u_wind / wl;
	float gust = meadow_noise(xz * 0.05 - wd * u_time * 1.6);
	float bend = (0.10 + 0.55 * gust) * wl * t * t;
	float flutter = sin(u_time * 3.1 + xz.x * 1.7 + xz.y * 1.3 + INSTANCE_CUSTOM.w * 6.28) * 0.04 * t * t * wl;
	vec2 push = wd * bend + vec2(-wd.y, wd.x) * flutter;
	// walker parting
	vec2 away = xz - u_walker.xz;
	float wd_len = length(away);
	float part = (1.0 - smoothstep(0.0, u_walker.w, wd_len)) * step(abs(base.y - u_walker.y), 2.5);
	push += normalize(away + vec2(1e-4)) * part * t * t * 0.7;
	local.xz += push * scale * 0.9;
	local.y *= 1.0 - 0.35 * length(push) * t;

	vec3 world = base + local;
	v_world = world;
	v_t = t;
	float lit = meadow_mask_lit(xz) * meadow_cloud_lit(xz);
	v_light = lit * (0.5 + 0.5 * t) * (0.82 + 0.36 * gust);
	float var = INSTANCE_CUSTOM.z;
	vec3 root = meadow_ground_paint(xz) * u_root_dark;
	vec3 tip = mix(meadow_dec(u_tip), meadow_dec(u_dry), smoothstep(0.55, 1.0, var) * 0.8);
	// large patches of lighter and darker grass
	float patch = meadow_noise(xz * 0.11);
	tip *= 0.75 + 0.5 * patch;
	v_paint = mix(root, tip, smoothstep(0.0, 0.85, t));
	VERTEX = (VIEW_MATRIX * vec4(world, 1.0)).xyz;
}

void fragment() {
	vec3 col = meadow_sunlit(v_paint, v_light + 0.18 * v_t);
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	ALBEDO = meadow_out(col);
}
