// A plain lit material for soft regions: albedo (colour and texture), roughness, metallic, a normal map,
// a gentle rim light for skin-like surfaces. Use it when the character has no material of its own that
// can be converted, or as a starting point for your own shader.
shader_type spatial;
render_mode cull_back, diffuse_burley, specular_schlick_ggx;

#include "res://addons/soft_body_kit/shaders/soft_displace.gdshaderinc"

uniform vec4 albedo : source_color = vec4(0.85, 0.65, 0.55, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable;
uniform float roughness : hint_range(0.0, 1.0) = 0.6;
uniform float metallic : hint_range(0.0, 1.0) = 0.0;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform float normal_scale : hint_range(0.0, 2.0) = 1.0;
uniform float rim : hint_range(0.0, 1.0) = 0.15;
uniform vec2 uv_scale = vec2(1.0);

void vertex() {
	soft_displace(VERTEX, NORMAL, CUSTOM0, CUSTOM1);
}

void fragment() {
	vec2 uv = UV * uv_scale;
	ALBEDO = albedo.rgb * texture(albedo_texture, uv).rgb;
	ROUGHNESS = roughness;
	METALLIC = metallic;
	NORMAL_MAP = texture(normal_texture, uv).rgb;
	NORMAL_MAP_DEPTH = normal_scale;
	RIM = rim;
	RIM_TINT = 0.5;
}
