shader_type spatial;
// Open water: two scrolling normal maps, dark body colour, sharp sky reflections (and screen-space
// reflections when the renderer has them). No waves in the geometry.

uniform sampler2D normal_map : hint_normal, repeat_enable, filter_linear_mipmap;
uniform vec3 water_color : source_color = vec3(0.0, 0.2, 0.36);
uniform float wave_size = 50.0; // metres per repeat of the normal map
uniform float strength = 1.0;
uniform float speed = 1.0;
varying vec2 world_xz;

void vertex() {
	world_xz = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xz;
}

void fragment() {
	vec2 uv = world_xz / wave_size;
	vec3 n1 = texture(normal_map, uv + TIME * speed * vec2(0.010, 0.007)).rgb;
	vec3 n2 = texture(normal_map, uv * 2.3 - TIME * speed * vec2(0.013, -0.009)).rgb;
	NORMAL_MAP = mix(n1, n2, 0.5);
	NORMAL_MAP_DEPTH = strength;
	ALBEDO = water_color;
	ROUGHNESS = 0.03;
	SPECULAR = 0.9;
}
