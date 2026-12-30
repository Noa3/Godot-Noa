shader_type spatial;
// The ground: a flat ring mesh that follows the camera, bent by meadow_height() in the vertex shader.
// Colour: grass base with big patches, dirt path, moss, soft light from the sun, tree and cloud shadows, haze.
render_mode unshaded;

#include "meadow_common.gdshaderinc"

uniform vec3 u_focus = vec3(0.0);
uniform vec3 u_soil : source_color = vec3(0.10, 0.18, 0.07);
uniform vec3 u_grass : source_color = vec3(0.16, 0.38, 0.10);
uniform vec3 u_dirt : source_color = vec3(0.45, 0.33, 0.20);
uniform vec3 u_moss : source_color = vec3(0.10, 0.30, 0.16);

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
	float patch = meadow_noise(xz * 0.09) * 0.6 + meadow_noise(xz * 0.31) * 0.4;
	vec3 col = mix(meadow_dec(u_soil), meadow_dec(u_grass), 0.55 + 0.45 * patch);
	col = mix(col, meadow_dec(u_moss), smoothstep(0.55, 0.8, meadow_noise(xz * 0.05 + 11.0)) * 0.6);
	float path = meadow_path(xz);
	col = mix(col, meadow_dec(u_dirt) * (0.85 + 0.3 * meadow_noise(xz * 1.7)), path);
	float light = clamp(dot(n, u_sun_dir) * 0.8 + 0.25, 0.0, 1.0) * meadow_mask_lit(xz) * meadow_cloud_lit(xz);
	col = meadow_sunlit(col, light);
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	ALBEDO = meadow_out(col);
}
