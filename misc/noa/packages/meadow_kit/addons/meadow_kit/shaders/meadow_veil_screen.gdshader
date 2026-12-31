shader_type spatial;
// The Compatibility renderer has no post processing, so the warm part of the veil (see meadow_veil.gdshader: the glow
// towards the sun that grows with distance, and the sun shafts between the objects) is drawn as one screen filling quad
// that blends a warm colour over the picture. It reads only the depth texture, not the colours, so it does not erase
// the transparent parts drawn before it. Blending in Compatibility happens in sRGB space, so `gain` was fitted until
// the foliage matches Forward+ (tests/play_look.gd compares them).
render_mode unshaded, blend_mix, depth_test_disabled, depth_draw_never, cull_disabled, skip_vertex_transform;

#include "meadow_common.gdshaderinc"

uniform sampler2D u_depth : hint_depth_texture, filter_nearest, repeat_disable;
uniform vec2 sun_uv = vec2(0.5, 0.3);       // sun position on screen (0..1)
uniform float sun_front = 1.0;               // 1 when the sun is in front of the camera
uniform vec3 warm : source_color = vec3(1.0, 0.78, 0.45);
uniform float shafts = 0.35;
uniform float glow = 0.25;
uniform float gain = 3.5;

void vertex() {
	POSITION = vec4(VERTEX.xy, 1.0, 1.0);
}

float veil_sky(float d) { // 1 where nothing was drawn (the sky): the depth texture is reversed here too, far = 0
	return d < 0.00001 ? 1.0 : 0.0;
}

void fragment() {
	vec2 uv = SCREEN_UV;
	float d = textureLod(u_depth, uv, 0.0).r;
	float here = 1.0 - veil_sky(d);
	vec4 far_pos = INV_PROJECTION_MATRIX * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
	vec3 view_dir = normalize((INV_VIEW_MATRIX * vec4(normalize(far_pos.xyz / far_pos.w), 0.0)).xyz);
	vec4 pos = INV_PROJECTION_MATRIX * vec4(uv * 2.0 - 1.0, d, 1.0);
	float linear_depth = here > 0.5 ? -pos.z / pos.w : 1000.0;
	float toward = pow(max(dot(view_dir, normalize(u_sun_dir)), 0.0), 3.0);
	float far_amount = smoothstep(15.0, 220.0, linear_depth);
	float haze_glow = toward * far_amount * glow * 0.5;
	vec2 to_sun = sun_uv - uv;
	float open = 0.0;
	for (int i = 1; i <= 16; i++) {
		float t = float(i) / 16.0;
		open += veil_sky(textureLod(u_depth, uv + to_sun * t * 0.9, 0.0).r);
	}
	open /= 16.0;
	float falloff = 1.0 - smoothstep(0.0, 1.1, length(to_sun));
	float shaft = open * falloff * shafts * sun_front * (0.35 + 0.65 * here) * 0.5;
	ALBEDO = meadow_out(meadow_dec(warm));
	ALPHA = clamp((haze_glow + shaft) * gain, 0.0, 0.8);
}
