shader_type spatial;
// Tree crowns as clusters of leaf cards that always face the camera. The mesh holds the card centre in
// VERTEX (all four corners the same), the corner in UV, the card size and roll in UV2, the direction out of the
// crown mass in NORMAL (the light comes from it, so a crown shades like a ball), COLOR = paint (rgb) and
// how deep inside the crown the card sits (a: 1 = outside).
render_mode unshaded, cull_disabled, skip_vertex_transform;

#include "meadow_common.gdshaderinc"

uniform float u_sway = 0.06;
uniform float u_cutoff = 0.5;

varying vec3 v_world;
varying float v_light;
varying float v_depth;
varying vec3 v_paint;
varying vec2 v_uv;
varying float v_seed;

void vertex() {
	vec3 centre = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec3 n = normalize(mat3(MODEL_MATRIX) * NORMAL);
	float size = UV2.x;
	float roll = UV2.y;
	vec2 q = (UV - 0.5) * 2.0;
	float c = cos(roll), s = sin(roll);
	q = vec2(q.x * c - q.y * s, q.x * s + q.y * c);
	// sway with the wind; bigger far from the trunk
	float wl = length(u_wind);
	centre.xz += u_wind * sin(u_time * 1.3 + centre.x * 0.4 + centre.z * 0.3 + roll) * u_sway * (0.5 + 0.5 * wl) * (1.0 - COLOR.a * 0.5);
	vec3 right = INV_VIEW_MATRIX[0].xyz;
	vec3 up = INV_VIEW_MATRIX[1].xyz;
	vec3 world = centre + (right * q.x + up * q.y) * size;
	v_world = world;
	v_uv = q;
	v_seed = roll;
	v_paint = meadow_srgb(COLOR.rgb);
	v_depth = COLOR.a;
	float sunlight = smoothstep(-0.05, 0.8, dot(n, u_sun_dir));
	sunlight *= mix(0.5, 1.0, smoothstep(-0.7, 0.4, n.y)); // the underside of a crown is in its own shade
	// each card leans a little towards the sky: tops are lighter
	sunlight += (UV2.y - 3.14159) * 0.02 + clamp(n.y, 0.0, 1.0) * 0.12;
	v_light = clamp(sunlight, 0.0, 1.0) * mix(1.0, meadow_mask_lit(centre.xz), 0.0);
	VERTEX = (VIEW_MATRIX * vec4(world, 1.0)).xyz;
}

void fragment() {
	// a leaf-spray shape: a rounded star
	float r = length(v_uv);
	float a = atan(v_uv.y, v_uv.x);
	float edge = 0.72 + 0.2 * sin(a * 5.0 + v_seed * 3.0) + 0.08 * sin(a * 11.0 + v_seed);
	if (r > edge) {
		discard;
	}
	float rim = smoothstep(0.35, edge, r);
	float lit = pow(v_light, 1.25) * (0.35 + 0.65 * v_depth) * (1.0 - 0.3 * rim * (1.0 - v_light)) * meadow_cloud_lit(v_world.xz);
	vec3 paint = v_paint * (0.85 + 0.3 * (1.0 - rim));
	vec3 col = meadow_sunlit(paint, lit);
	col *= mix(0.22, 1.0, pow(v_depth, 1.7)); // inside the crown is dark, the outside catches the light
	col += paint * meadow_dec(u_sun_tint) * pow(v_light, 2.5) * (1.0 - rim) * 0.35; // warm highlight on the sun side
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	col = meadow_grade(col, SCREEN_UV, mix(0.5, 1.0, v_light));
	ALBEDO = meadow_out(col);
}
