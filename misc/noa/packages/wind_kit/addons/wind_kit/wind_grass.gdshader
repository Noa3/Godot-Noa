shader_type spatial;
// Grass, flowers and small plants in the shared wind: every blade ROTATES about its plant root, so a
// storm flattens the grass and never stretches it. Works on single meshes and on MultiMesh
// instances (the root is taken from the instance transform).
//
// The mesh must stand on y = 0 with its tip at y = blade_height (local, before the instance scale).
render_mode cull_disabled;

#include "wind_global.gdshaderinc"

uniform vec4 base_color : source_color = vec4(0.13, 0.24, 0.05, 1.0);
uniform vec4 tip_color : source_color = vec4(0.50, 0.60, 0.20, 1.0);
uniform float blade_height = 0.6;
// Lean per unit wind: 0.05 gives about 15 degrees in a breeze and about 50 in a storm.
uniform float amplitude = 0.05;
uniform float roughness : hint_range(0.0, 1.0) = 0.85;

varying float tip;

void vertex() {
	vec3 root = MODEL_MATRIX[3].xyz;
	tip = clamp(VERTEX.y / max(blade_height, 1e-3), 0.0, 1.0);
	vec3 world_offset = wind_blade_offset(root, VERTEX.y, blade_height, amplitude);
	VERTEX += inverse(mat3(MODEL_MATRIX)) * world_offset;
}

void fragment() {
	ALBEDO = mix(base_color.rgb, tip_color.rgb, tip);
	ROUGHNESS = roughness;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// ALBEDO is an sRGB value in Compatibility, BACKLIGHT is linear in all renderers.
	BACKLIGHT = pow(ALBEDO, vec3(2.2)) * 0.35;
#else
	BACKLIGHT = ALBEDO * 0.35;
#endif
}
