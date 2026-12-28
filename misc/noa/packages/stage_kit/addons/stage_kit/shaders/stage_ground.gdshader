shader_type spatial;
// A floor that fades into the dark background with distance from the centre, so that a product shot has no hard
// horizon line. Fades to black, which is also what the studio background is.

uniform vec3 albedo : source_color = vec3(0.05);
uniform float roughness = 0.6;
uniform float specular = 0.12;
uniform float metallic = 0.0;
uniform float fade_start = 7.0;
uniform float fade_end = 26.0;

varying vec3 world_pos;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	float keep = 1.0 - smoothstep(fade_start, fade_end, length(world_pos.xz));
	ALBEDO = albedo * keep;
	ROUGHNESS = roughness;
	METALLIC = metallic * keep;
	SPECULAR = specular * keep;
}
