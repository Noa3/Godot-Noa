shader_type spatial;
// Petals, seeds and pollen drifting in a box around the camera. All motion is computed from TIME, nothing is updated
// from script. INSTANCE_CUSTOM: x,y,z = random, w = kind (0 petal, 0.5 seed, 1 pollen).
render_mode unshaded, cull_disabled, skip_vertex_transform;

#include "meadow_common.gdshaderinc"

uniform vec3 u_focus = vec3(0.0);
uniform vec3 u_box = vec3(30.0, 8.0, 30.0);
uniform vec3 u_petal : source_color = vec3(1.0, 0.78, 0.86);
uniform vec3 u_seed : source_color = vec3(1.0, 0.98, 0.92);
uniform float u_size = 0.045;

varying vec2 v_uv;
varying vec3 v_paint;
varying vec3 v_world;
varying float v_alpha;

void vertex() {
	vec3 r = INSTANCE_CUSTOM.xyz;
	float t = u_time * (0.25 + 0.2 * r.x);
	vec3 p = MODEL_MATRIX[3].xyz;
	p.xz += u_wind * (u_time * 0.8 + r.y * 40.0) + vec2(sin(t * 3.0 + r.z * 9.0), cos(t * 2.3 + r.x * 9.0)) * 0.8;
	p.y -= u_time * (0.12 + 0.2 * r.z);
	vec3 rel = p - u_focus;
	rel = rel - u_box * floor(rel / u_box + 0.5);
	vec3 world = u_focus + rel;
	float ground = meadow_height(world.xz);
	world.y = ground + 0.4 + mod(world.y - ground - 0.4, u_box.y);
	v_alpha = 1.0 - smoothstep(0.35, 0.5, length(rel.xz) / u_box.x);
	float kind = INSTANCE_CUSTOM.w;
	float roll = u_time * (1.0 + r.x) + r.z * 6.28;
	vec2 q = (UV - 0.5) * 2.0;
	q = vec2(q.x * cos(roll) - q.y * sin(roll), q.x * sin(roll) + q.y * cos(roll));
	q.y *= kind < 0.25 ? 0.6 : 1.0;
	float size = u_size * (kind > 0.75 ? 0.35 : 1.0) * v_alpha * smoothstep(0.8, 3.5, length(world - u_focus));
	world += (INV_VIEW_MATRIX[0].xyz * q.x + INV_VIEW_MATRIX[1].xyz * q.y) * size;
	v_world = world;
	v_uv = UV * 2.0 - 1.0;
	v_paint = kind < 0.25 ? meadow_dec(u_petal) : meadow_dec(u_seed);
	VERTEX = (VIEW_MATRIX * vec4(world, 1.0)).xyz;
}

void fragment() {
	if (length(v_uv) > 1.0 || v_alpha < 0.02) {
		discard;
	}
	vec3 col = meadow_sunlit(v_paint, 1.0) * 1.15;
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	col = meadow_grade(col, SCREEN_UV, 0.6);
	ALBEDO = meadow_out(col);
}
