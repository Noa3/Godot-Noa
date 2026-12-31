shader_type spatial;
// The ground: a flat ring mesh that follows the camera, bent by meadow_height() in the vertex shader.
// Colour: grass base with big patches, dirt path, moss, soft light from the sun, tree and cloud shadows, haze.
render_mode unshaded;

#include "meadow_common.gdshaderinc"

uniform vec3 u_focus = vec3(0.0);

varying vec3 v_world;

void vertex() {
	vec2 xz = VERTEX.xz + vec2(floor(u_focus.x / 4.0), floor(u_focus.z / 4.0)) * 4.0;
	// rings are centred on the camera, snapped to 4 m so the shape does not swim
	float h = meadow_height(xz);
	v_world = vec3(xz.x, h, xz.y);
	VERTEX = vec3(xz.x, h, xz.y);
}

void fragment() {
	vec2 xz = v_world.xz;
	float h = v_world.y;
	// normal from the height function (for the light ramp)
	vec2 e = vec2(0.6, 0.0);
	vec3 n = normalize(vec3(meadow_height(xz - e.xy) - meadow_height(xz + e.xy), 1.2, meadow_height(xz - e.yx) - meadow_height(xz + e.yx)));
	vec3 col = meadow_ground_paint(xz);
	// near the camera: fine blade-like flecks, so the ground itself reads as grass
	float near = 1.0 - smoothstep(6.0, 45.0, length(v_world - INV_VIEW_MATRIX[3].xyz));
	float flecks = meadow_noise(xz * vec2(34.0, 21.0)) * 0.55 + meadow_noise(xz * vec2(9.0, 15.0) + 4.0) * 0.45;
	col *= 1.0 + near * (flecks - 0.5) * 0.7 * (1.0 - meadow_path(xz) * 0.7);
	float light = clamp(dot(n, u_sun_dir) * 0.8 + 0.25, 0.0, 1.0) * meadow_mask_lit(xz) * meadow_cloud_lit(xz);
	col = meadow_sunlit(col, light);
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	col = meadow_grade(col, SCREEN_UV, 0.6);
	ALBEDO = meadow_out(col);
}
