shader_type spatial;
render_mode cull_disabled, specular_schlick_ggx;

uniform highp vec3 cloth : source_color = vec3(0.7, 0.2, 0.2);
uniform highp float wind = 0.5;
uniform highp float seed = 0.0;

varying highp float v_v;
varying highp float v_u;

void vertex() {
	highp float v = COLOR.r;
	highp float u = COLOR.g;
	v_v = v;
	v_u = u;
	highp float t = TIME * 9.0 + seed;
	highp float flap = sin(t - v * 7.0 + u * 2.0) + 0.5 * sin(t * 1.7 - v * 11.0);
	// the stronger the wind, the further the cloak streams back and the more it flaps
	VERTEX.z += v * v * wind * 0.9;
	VERTEX.y += flap * 0.06 * v * wind - v * v * wind * 0.25;
	VERTEX.x += flap * 0.1 * v * (0.3 + wind) * (0.4 + abs(u));
	NORMAL = normalize(NORMAL + vec3(flap * 0.3 * v, 0.0, 0.0));
}

void fragment() {
	highp float fold = 0.5 + 0.5 * sin(v_u * 9.0 + sin(v_v * 5.0) * 1.5);
	highp vec3 c = cloth * 0.55 * (0.7 + 0.4 * fold);
	// a bright hem
	c = mix(c, cloth * 1.5 + vec3(0.05), smoothstep(0.93, 1.0, v_v));
	ALBEDO = c;
	ROUGHNESS = 0.95;
	SPECULAR = 0.1;
}
