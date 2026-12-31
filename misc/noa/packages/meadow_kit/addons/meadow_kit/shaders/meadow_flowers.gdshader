shader_type spatial;
// Flowers and small plants around the camera, wrapped like the grass. A flower is a stem and a head made of two
// crossed quads. INSTANCE_CUSTOM: x = yaw, y = size, z = hue pick (0..1), w = random.
render_mode unshaded, cull_disabled, skip_vertex_transform;

#include "meadow_common.gdshaderinc"

uniform vec3 u_focus = vec3(0.0);
uniform float u_span = 40.0;
uniform vec3 u_stem : source_color = vec3(0.15, 0.40, 0.12);
uniform vec3 u_c0 : source_color = vec3(1.0, 0.97, 0.90); // white daisy
uniform vec3 u_c1 : source_color = vec3(1.0, 0.82, 0.25); // yellow
uniform vec3 u_c2 : source_color = vec3(0.55, 0.65, 1.0); // blue
uniform vec3 u_c3 : source_color = vec3(1.0, 0.55, 0.65); // pink
uniform float u_density = 0.5;

varying vec3 v_world;
varying vec3 v_paint;
varying float v_light;
varying vec2 v_uv;
varying float v_head;

void vertex() {
	vec2 rel = MODEL_MATRIX[3].xz - u_focus.xz;
	rel -= u_span * floor(rel / u_span + 0.5);
	vec2 xz = u_focus.xz + rel;
	float edge = 1.0 - smoothstep(0.3 * u_span, 0.5 * u_span, length(rel));
	// flowers grow in clumps and not on the path
	float clump = smoothstep(0.45, 0.7, meadow_noise(xz * 0.09 + 3.0));
	float keep = step(INSTANCE_CUSTOM.w, clump * u_density * 1.6) * (1.0 - meadow_path(xz));
	float size = INSTANCE_CUSTOM.y * edge * keep;
	float yaw = INSTANCE_CUSTOM.x;
	float c = cos(yaw), s = sin(yaw);
	// mesh: y 0..1 is the stem, the head is two crossed quads at y = 1 (COLOR.r = 1)
	vec3 local = vec3(VERTEX.x * c - VERTEX.z * s, VERTEX.y, VERTEX.x * s + VERTEX.z * c) * size;
	vec3 base = vec3(xz.x, meadow_height(xz), xz.y);
	float wl = length(u_wind);
	float gust = meadow_noise(xz * 0.05 - normalize(u_wind + 1e-4) * u_time * 1.6);
	float sway = (0.1 + 0.4 * gust) * wl * VERTEX.y * VERTEX.y + sin(u_time * 2.3 + INSTANCE_CUSTOM.w * 20.0) * 0.03 * VERTEX.y;
	local.xz += u_wind / (wl + 1e-4) * sway * size * 0.6;
	vec3 world = base + local;
	v_world = world;
	v_uv = UV * 2.0 - 1.0;
	v_head = COLOR.r; // 1 on the head quads, 0 on the stem
	float pick = INSTANCE_CUSTOM.z;
	vec3 flower = pick < 0.5 ? meadow_dec(u_c0) : (pick < 0.7 ? meadow_dec(u_c1) : (pick < 0.88 ? meadow_dec(u_c2) : meadow_dec(u_c3)));
	v_paint = mix(meadow_dec(u_stem), flower, COLOR.r);
	v_light = clamp(0.7 * meadow_mask_lit(xz) * meadow_cloud_lit(xz) + 0.3, 0.0, 1.0);
	VERTEX = (VIEW_MATRIX * vec4(world, 1.0)).xyz;
}

void fragment() {
	if (v_head > 0.5) {
		float r = length(v_uv);
		float a = atan(v_uv.y, v_uv.x);
		float petals = 0.7 + 0.3 * abs(sin(a * 2.5));
		if (r > petals) {
			discard;
		}
	}
	vec3 col = meadow_sunlit(v_paint, v_light);
	if (v_head > 0.5) {
		col = mix(col, meadow_sunlit(vec3(1.0, 0.8, 0.2), v_light), 1.0 - smoothstep(0.0, 0.28, length(v_uv))); // centre
	}
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	col = meadow_grade(col, SCREEN_UV, 0.6);
	ALBEDO = meadow_out(col);
}
