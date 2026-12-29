shader_type spatial;
// Capture shader of the impostor baker: draws one surface unlit for the atlas.
// capture_mode 0: albedo (sRGB) with coverage in alpha, 1: object-space normal encoded as n * 0.5 + 0.5,
// 2: depth along the view direction (written to the alpha of the normal atlas).
// The viewport writes linear to sRGB, so the normal is pre-linearised to arrive in the image unchanged. The
// Compatibility renderer works in sRGB space and writes the value as it is, so nothing is linearised there.
render_mode unshaded, cull_disabled;

uniform sampler2D albedo_map : source_color, hint_default_white, filter_linear_mipmap, repeat_enable;
uniform vec4 albedo_color : source_color = vec4(1.0);
uniform sampler2D normal_map : hint_normal, filter_linear_mipmap, repeat_enable;
uniform bool use_normal_map = false;
uniform bool vertex_color_as_albedo = false;
uniform float alpha_cut = 0.0;
uniform vec3 uv_scale = vec3(1.0);
uniform int capture_mode = 0;
// Depth capture (mode 2): distance from the bake camera, 0 at depth_origin, 1 at depth_origin + 1 / depth_scale.
uniform float depth_origin = 0.0;
uniform float depth_scale = 1.0;

vec3 to_linear(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return c;
#else
	return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, lessThanEqual(c, vec3(0.04045)));
#endif
}

void vertex() {
	UV = UV * uv_scale.xy;
}

void fragment() {
	vec4 base = texture(albedo_map, UV) * albedo_color;
	if (vertex_color_as_albedo) {
		base *= COLOR;
	}
	if (alpha_cut > 0.0 && base.a < alpha_cut) {
		discard;
	}
	if (capture_mode == 0) {
		ALBEDO = base.rgb;
	} else if (capture_mode == 2) {
		ALBEDO = to_linear(vec3(clamp((-VERTEX.z - depth_origin) * depth_scale, 0.0, 1.0)));
	} else {
		vec3 n0 = FRONT_FACING ? NORMAL : -NORMAL;
		vec3 n = n0;
		if (use_normal_map) {
			vec3 nm = texture(normal_map, UV).rgb * 2.0 - 1.0;
			n = normalize(TANGENT * nm.x + BINORMAL * nm.y + n0 * max(nm.z, 0.2));
		}
		vec3 w = normalize((INV_VIEW_MATRIX * vec4(n, 0.0)).xyz);
		ALBEDO = to_linear(clamp(w * 0.5 + 0.5, 0.0, 1.0));
	}
	ALPHA = 1.0;
}
