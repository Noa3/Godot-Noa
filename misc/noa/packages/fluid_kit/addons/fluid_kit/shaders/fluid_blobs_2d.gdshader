shader_type canvas_item;
// Pass 1 of the 2D drawing: every particle adds a soft round blob to the density picture
// (red = density, green = how fast the liquid moves there).
render_mode blend_add;

uniform sampler2D pos_tex : filter_nearest, repeat_disable;
uniform vec2 domain_min;
uniform float view_scale = 0.5;
uniform float radius = 12.0;
uniform float strength = 0.2;

varying float speed;

void vertex() {
	ivec2 tc = ivec2(INSTANCE_ID & 255, INSTANCE_ID >> 8);
	vec4 pd = texelFetch(pos_tex, tc, 0);
	UV = VERTEX * 2.0;
	speed = clamp((pd.w - 0.5) * 2.0, 0.0, 1.0);
	if (pd.w < 0.4) {
		VERTEX = vec2(-100000.0);
	} else {
		VERTEX = (pd.xy - domain_min) * view_scale + VERTEX * 2.0 * radius * view_scale;
	}
}

void fragment() {
	float w = max(1.0 - dot(UV, UV), 0.0);
	w = w * w * strength;
	// Additive blending multiplies by alpha, so alpha stays 1.
	COLOR = vec4(w, w * speed, 0.0, 1.0);
}
