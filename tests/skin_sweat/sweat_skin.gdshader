// Prototype of the sweat layer of SkinMaterial: one texture (sweat_map, in the UV of the mesh) holds everything the shader needs.
//   R, G = normal x, y of the liquid surface (0.5 = flat): beads and drops are domes
//   B    = time of the last wetting, in units of time_window seconds
//   A    = wetness (1 = fully wet), dries with exp(-(sweat_time - B * time_window) / dry_time)
// One texture lookup, so Mobile, Compatibility and path tracing can read the same map.
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx, sss_mode_skin;

uniform vec4 albedo : source_color = vec4(0.80, 0.55, 0.46, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, hint_default_white;
uniform float roughness : hint_range(0.0, 1.0, 0.01) = 0.55;
uniform sampler2D sweat_map : filter_linear, repeat_disable;
uniform float sweat_time = 0.0;
uniform float time_window = 600.0;
uniform float dry_time = 25.0;
uniform float sweat_relief : hint_range(0.0, 2.0, 0.01) = 1.0;
uniform float sweat_darkening : hint_range(0.0, 0.6, 0.01) = 0.18;
uniform float sweat_roughness : hint_range(0.0, 0.3, 0.005) = 0.04;
uniform float sweat_sheen : hint_range(0.0, 1.0, 0.01) = 0.9;
uniform float sss_strength : hint_range(0.0, 1.0, 0.01) = 0.4;

void fragment() {
	vec4 s = texture(sweat_map, UV);
	float wet = s.a * exp(-max(sweat_time - s.b * time_window, 0.0) / dry_time);
	vec2 nxy = (s.rg * 2.0 - 1.0) * sweat_relief;
	vec3 n = normalize(vec3(nxy, sqrt(max(1.0 - dot(nxy, nxy), 0.05))));
	NORMAL_MAP = n * 0.5 + 0.5;
	ALBEDO = albedo.rgb * texture(albedo_texture, UV).rgb * (1.0 - sweat_darkening * wet);
	ROUGHNESS = mix(roughness, sweat_roughness, wet);
	SPECULAR = mix(0.4, 0.6, wet);
	CLEARCOAT = sweat_sheen * smoothstep(0.35, 0.9, wet);
	CLEARCOAT_ROUGHNESS = 0.03;
	SSS_STRENGTH = sss_strength;
}
