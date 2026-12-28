// Loose fibres of a fabric (ZoomStrands): tapered tubes, built in the vertex shader from a unit strand.
// Own work (Noa additions). Per instance custom data: x = lift (the fibre curves up by this much over its length),
// y = bend to the side, z = radius divided by length, w = 0 warp / 1 weft + a tint number below 1.
shader_type spatial;
render_mode cull_disabled;

uniform vec3 warp_color : source_color = vec3(0.50, 0.11, 0.10);
uniform vec3 weft_color : source_color = vec3(0.42, 0.09, 0.10);
uniform float fade : hint_range(0.0, 1.0) = 1.0; // 0: thinner than anything visible
uniform float pixel_m = 1.0e-6;   // meters per screen pixel: a fibre is never drawn thinner than half a pixel
uniform float roughness : hint_range(0.0, 1.0) = 0.5;
varying vec3 tint;

void vertex() {
	float t = VERTEX.x;
	vec2 cs = VERTEX.yz;
	float lift = INSTANCE_CUSTOM.x;
	float side = INSTANCE_CUSTOM.y;
	float len_m = length(MODEL_MATRIX[0].xyz);
	float rad = max(INSTANCE_CUSTOM.z, 0.5 * pixel_m / len_m) * fade * (1.0 - 0.95 * t);
	float bend = t * t * (1.0 + 1.5 * t); // curls more towards the free end
	float dbend = 2.0 * t + 4.5 * t * t;
	vec3 c = vec3(t, lift * bend, side * bend);
	vec3 tan_ = normalize(vec3(1.0, lift * dbend, side * dbend));
	vec3 b1 = normalize(cross(tan_, vec3(0.0, 1.0, 0.0)));
	vec3 b2 = cross(b1, tan_);
	vec3 n = cs.x * b1 + cs.y * b2;
	VERTEX = c + rad * n;
	NORMAL = n;
	float shade = INSTANCE_CUSTOM.w;
	float weft = floor(shade);
	tint = mix(warp_color, weft_color, weft) * (0.9 + 0.5 * fract(shade));
}

void fragment() {
	ALBEDO = tint;
	ROUGHNESS = roughness;
	SPECULAR = 0.5;
	RIM = 0.3;
	RIM_TINT = 0.5;
}
