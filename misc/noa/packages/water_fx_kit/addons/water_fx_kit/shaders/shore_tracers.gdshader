shader_type spatial;
// Spray, foam and bubbles as small soft discs. Spray and bubbles face the camera, foam lies flat on the water.
render_mode unshaded, cull_disabled, depth_draw_never, shadows_disabled;

uniform sampler2D pos_tex : filter_nearest, repeat_disable;
uniform vec3 tint = vec3(1.0);
uniform float spray_size = 0.09;
uniform float foam_size = 0.3;
uniform float bubble_size = 0.06;
uniform float opacity = 1.0;

varying float v_kind;
varying float v_fade;

void vertex() {
	ivec2 tc = ivec2(INSTANCE_ID & 255, INSTANCE_ID >> 8);
	vec4 pd = texelFetch(pos_tex, tc, 0);
	float kind = floor(pd.w);
	v_kind = kind;
	v_fade = pd.w - kind;
	UV = VERTEX.xy * 2.0;
	if (pd.w < 0.5) {
		POSITION = vec4(2.0, 2.0, 2.0, 1.0);
	} else if (kind > 1.5 && kind < 2.5) {
		vec3 w = pd.xyz + vec3(VERTEX.x, 0.0, VERTEX.y) * 2.0 * foam_size;
		POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(w, 1.0);
	} else {
		float size = kind < 1.5 ? spray_size : bubble_size;
		vec3 center = (VIEW_MATRIX * vec4(pd.xyz, 1.0)).xyz;
		POSITION = PROJECTION_MATRIX * vec4(center + vec3(VERTEX.xy * 2.0 * size, 0.0), 1.0);
	}
}

void fragment() {
	float r = length(UV);
	if (r > 1.0) {
		discard;
	}
	float a;
	if (v_kind < 1.5) {
		a = smoothstep(1.0, 0.45, r) * 0.85;
	} else if (v_kind < 2.5) {
		// Foam: a soft round patch.
		a = pow(1.0 - r * r, 1.5) * 0.75;
	} else {
		a = smoothstep(1.0, 0.7, r) * (0.35 + 0.5 * smoothstep(0.4, 0.9, r));
	}
	ALBEDO = tint;
	ALPHA = a * v_fade * opacity;
}
