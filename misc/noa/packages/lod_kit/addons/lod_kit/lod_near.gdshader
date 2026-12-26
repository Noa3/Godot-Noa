shader_type spatial;
// The detailed layer of a LOD chain: draws a model with its textures and fades it out with the screen-door
// dither exactly where the impostor (impostor.gdshader) fades in. LodForest.convert_material() makes one
// of these from a StandardMaterial3D; set it up by hand for anything else.
//
// For your own shader: include lod_fade.gdshaderinc, compute the band as in vertex() below, and
// `if (!lod_keep(band_scaled, cam_dist, lod_dither(FRAGCOORD.xy))) discard;` at the top of fragment().
render_mode cull_disabled;

#include "lod_fade.gdshaderinc"

uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable;
uniform vec4 albedo_color : source_color = vec4(1.0);
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap, repeat_enable;
uniform bool use_normal_texture = false;
// Alpha test threshold for leaves (0 = opaque).
uniform float alpha_cut = 0.0;
uniform bool vertex_color_as_albedo = false;
uniform float roughness : hint_range(0.0, 1.0) = 0.85;
uniform float metallic : hint_range(0.0, 1.0) = 0.0;
uniform vec3 uv_scale = vec3(1.0, 1.0, 1.0);
// Light that comes through the leaves (0 = needles and wood).
uniform float through : hint_range(0.0, 1.0) = 0.0;
// Height of the model in metres (before the instance scale), for the distance scaling of the band.
uniform float model_height = 25.0;
// This layer: vec4(in_start, in_end, out_start, out_end) for a 25 m object. The detailed layer is
// "in" from the start and fades out where the impostor fades in.
uniform vec4 band = vec4(0.0, 0.0, 130.0, 150.0);

varying float cam_dist;
varying vec4 band_scaled;

void vertex() {
	UV = UV * uv_scale.xy;
	cam_dist = lod_distance(MODEL_MATRIX[3].xyz);
	band_scaled = lod_band_for_height(band, model_height * length(MODEL_MATRIX[1].xyz));
}

void fragment() {
	if (!lod_keep(band_scaled, cam_dist, lod_dither(FRAGCOORD.xy))) {
		discard;
	}
	vec4 base = texture(albedo_texture, UV) * albedo_color;
	if (vertex_color_as_albedo) {
		base *= COLOR;
	}
	if (alpha_cut > 0.0 && base.a < alpha_cut) {
		discard;
	}
	ALBEDO = base.rgb;
	ROUGHNESS = roughness;
	METALLIC = metallic;
	if (use_normal_texture) {
		NORMAL_MAP = texture(normal_texture, UV).rgb;
	}
	BACKLIGHT = vec3(1.10, 1.0, 0.50) * through * ALBEDO;
}
