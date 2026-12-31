shader_type spatial;
// Far hills and mesas: a few rings of silhouette that sit in the haze. The mesh is a ring of columns; the height
// comes from noise on the angle, so no textures are needed. Follows the camera horizontally (set u_focus).
render_mode unshaded, cull_disabled;

#include "meadow_common.gdshaderinc"

uniform vec3 u_focus = vec3(0.0);
uniform vec3 u_color_near : source_color = vec3(0.22, 0.42, 0.32);
uniform vec3 u_color_far : source_color = vec3(0.35, 0.52, 0.55);
uniform float u_ring = 0.0;           // 0 = nearest ring, 1 = farthest
uniform float u_height = 70.0;
uniform float u_seed = 1.0;

varying vec3 v_world;
varying float v_top;

void vertex() {
	// VERTEX.x = angle (radians), VERTEX.y = 0 bottom / 1 top, VERTEX.z = radius
	float ang = VERTEX.x;
	vec2 circle = vec2(cos(ang), sin(ang)); // noise on the circle, so the ring closes without a seam
	float h = meadow_noise(circle * 2.2 + u_seed * 10.0) * 0.7 + meadow_noise(circle * 7.0 + u_seed * 3.0) * 0.3;
	h = pow(h, 1.4) * u_height;
	// mesa ring: flat tops
	h = mix(h, floor(h / 14.0) * 14.0, step(0.5, fract(u_seed * 0.5)) * 0.8);
	v_top = VERTEX.y;
	vec3 p = vec3(u_focus.x + cos(ang) * VERTEX.z, mix(-10.0, h, VERTEX.y), u_focus.z + sin(ang) * VERTEX.z);
	v_world = p;
	VERTEX = p;
}

void fragment() {
	vec3 col = mix(meadow_dec(u_color_near), meadow_dec(u_color_far), u_ring);
	col *= 0.75 + 0.35 * v_top;
	col = meadow_sunlit(col, 0.7);
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	col = meadow_grade(col, SCREEN_UV, 0.8);
	ALBEDO = meadow_out(col);
}
