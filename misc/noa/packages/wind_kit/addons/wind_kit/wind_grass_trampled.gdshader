shader_type spatial;
// Like wind_grass.gdshader, plus: grass that was walked or driven over lies down. It reads the plant stand
// of a SurfaceStateMap (engine module surface_state): 1 = upright, 0 = flat. The map lets plants stand up again
// slowly, so a path through a meadow closes by itself.
//
// Needs the shader include of the map next to your project: call
//   SurfaceStateMap.save_shader_include("res://surface_state.gdshaderinc")
// once (for example from a tool script). Without a SurfaceStateMap node in the scene the grass stays upright.
// Use wind_grass.gdshader in builds without the module.
render_mode cull_disabled;

#include "wind_global.gdshaderinc"
#include "res://surface_state.gdshaderinc"

uniform vec4 base_color : source_color = vec4(0.13, 0.24, 0.05, 1.0);
uniform vec4 tip_color : source_color = vec4(0.50, 0.60, 0.20, 1.0);
uniform float blade_height = 0.6;
uniform float amplitude = 0.05;
uniform float roughness : hint_range(0.0, 1.0) = 0.85;
// How flat a fully trampled plant lies, in radians at the tip (1.5 = almost flat).
uniform float lie_angle = 1.45;
// Pressed-down grass looks paler and drier; how much of that colour a fully trampled plant gets.
uniform vec4 trampled_color : source_color = vec4(0.42, 0.40, 0.18, 1.0);
uniform float trampled_tint : hint_range(0.0, 1.0) = 0.6;

varying float tip;
varying float trampled;

void vertex() {
	vec3 root = MODEL_MATRIX[3].xyz;
	tip = clamp(VERTEX.y / max(blade_height, 1e-3), 0.0, 1.0);
	vec3 world_offset = wind_blade_offset(root, VERTEX.y, blade_height, amplitude);
	// Trampled plants rotate about their root, each towards its own direction.
	SurfaceState s = sample_surface_state(root);
	float lie = s.weight * (1.0 - s.stand);
	trampled = lie;
	if (lie > 0.001) {
		float a = wind_hash(root * 7.13) * 6.2832;
		vec3 dir = vec3(cos(a), 0.0, sin(a));
		float ang = lie_angle * lie * tip;
		world_offset += dir * (VERTEX.y * sin(ang)) + vec3(0.0, VERTEX.y * (cos(ang) - 1.0), 0.0);
	}
	VERTEX += inverse(mat3(MODEL_MATRIX)) * world_offset;
}

void fragment() {
	ALBEDO = mix(mix(base_color.rgb, tip_color.rgb, tip), trampled_color.rgb, trampled * trampled_tint);
	ROUGHNESS = roughness;
	BACKLIGHT = ALBEDO * 0.35;
}
