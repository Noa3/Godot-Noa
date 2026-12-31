shader_type spatial;
// Trunks, branches and rocks: vertex colour is the paint (sRGB numbers), light is the painted sun/shade ramp.
// Rocks get a brush-stroke look from layered noise along the surface.
render_mode unshaded;

#include "meadow_common.gdshaderinc"

uniform float u_stroke = 0.35;     // strength of the brush-stroke variation
uniform float u_moss = 0.0;        // moss on top faces (rocks)
uniform vec3 u_moss_color : source_color = vec3(0.16, 0.36, 0.12);

varying vec3 v_world;
varying vec3 v_normal;
varying vec3 v_paint;
varying vec3 v_local;

void vertex() {
	v_world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	v_normal = normalize(mat3(MODEL_MATRIX) * NORMAL);
	v_paint = meadow_srgb(COLOR.rgb);
	v_local = VERTEX;
}

void fragment() {
	vec3 n = normalize(v_normal);
	float stroke = meadow_noise(v_local.xz * 7.0 + v_local.y * 3.0) * 0.6 + meadow_noise(v_local.xy * 13.0 + 3.0) * 0.4;
	vec3 paint = v_paint * (1.0 - u_stroke * 0.5 + u_stroke * stroke);
	float up = smoothstep(0.35, 0.8, n.y);
	paint = mix(paint, meadow_dec(u_moss_color), up * u_moss);
	float light = clamp(dot(n, u_sun_dir) * 0.75 + 0.3, 0.0, 1.0) * mix(1.0, meadow_mask_lit(v_world.xz), 0.5) * meadow_cloud_lit(v_world.xz);
	vec3 col = meadow_sunlit(paint, light);
	col = meadow_haze(col, v_world, INV_VIEW_MATRIX[3].xyz);
	col = meadow_grade(col, SCREEN_UV, 0.6);
	ALBEDO = meadow_out(col);
}
