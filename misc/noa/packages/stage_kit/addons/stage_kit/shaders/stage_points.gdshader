shader_type spatial;
render_mode unshaded, blend_add, depth_draw_never, cull_disabled;
// Additive round points with per-point colour (COLOR) and size (UV.x). Sizes are in pixels at 720p.

uniform float brightness = 0.75;
uniform float alpha = 0.5;
uniform bool exact_srgb = false; // Compatibility with hdr_look: the framebuffer holds sRGB values, so the light of a point is encoded before it is added
uniform float spin = 0.0; // radians per second at radius 1, falls off with distance from the centre
varying vec3 point_color;

varying float overlap;

void vertex() {
	point_color = COLOR.rgb;
	overlap = max(UV.y, 1.0); // how many points are about to land on the same pixel (estimated by Stage.points)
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
	float al = a * a * alpha;
	vec3 light = point_color * brightness;
	if (exact_srgb && OUTPUT_IS_SRGB) {
		// The blend adds ALBEDO * ALPHA to sRGB values, and N overlapping points add up before they are decoded:
		// give each of them 1/N of the sRGB value of the light that N of them add together.
		vec3 added = light * al * overlap;
		light = max(vec3(1.055) * pow(max(added, vec3(1e-6)), vec3(0.416666667)) - vec3(0.055), vec3(0.0)) / (max(al, 1e-4) * overlap);
	}
	ALBEDO = light;
	ALPHA = al;
}
