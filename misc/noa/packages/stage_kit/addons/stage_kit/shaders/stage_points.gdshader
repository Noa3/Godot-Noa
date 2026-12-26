shader_type spatial;
render_mode unshaded, blend_add, depth_draw_never, cull_disabled;
// Additive round points with per-point colour (COLOR) and size (UV.x). Sizes are in pixels at 720p.

uniform float brightness = 0.75;
uniform float alpha = 0.5;
uniform float spin = 0.0; // radians per second at radius 1, falls off with distance from the centre
varying vec3 point_color;

void vertex() {
	point_color = COLOR.rgb;
	vec3 p = VERTEX;
	if (spin != 0.0) {
		float a = TIME * spin / (0.6 + length(p.xz) * 0.3);
		p.xz = mat2(vec2(cos(a), sin(a)), vec2(-sin(a), cos(a))) * p.xz;
	}
	vec4 mv = MODELVIEW_MATRIX * vec4(p, 1.0);
	POSITION = PROJECTION_MATRIX * mv;
	POINT_SIZE = UV.x * (VIEWPORT_SIZE.y / 720.0) * 25.9 / -mv.z;
}

void fragment() {
	float d = length(POINT_COORD - 0.5);
	float a = smoothstep(0.5, 0.0, d);
	ALBEDO = point_color * brightness;
	ALPHA = a * a * alpha;
}
