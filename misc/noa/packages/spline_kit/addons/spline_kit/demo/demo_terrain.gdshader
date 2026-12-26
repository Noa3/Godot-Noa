shader_type spatial;
// Terrain look for the demo: grass, dirt on the river banks and in patches, rock on slopes. World-space
// tiling at two scales, so no texture repeat shows.

uniform sampler2D grass_tex : source_color, repeat_enable, filter_linear_mipmap;
uniform sampler2D dirt_tex : source_color, repeat_enable, filter_linear_mipmap;
uniform sampler2D rock_tex : source_color, repeat_enable, filter_linear_mipmap;
uniform sampler2D patch_tex : repeat_enable, filter_linear_mipmap;

varying vec3 world_pos;
varying vec3 world_normal;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

void fragment() {
	vec2 p = world_pos.xz;
	vec3 grass = mix(texture(grass_tex, p * 0.31).rgb, texture(grass_tex, p * 0.047).rgb, 0.55);
	vec3 dirt = mix(texture(dirt_tex, p * 0.27).rgb, texture(dirt_tex, p * 0.05).rgb, 0.5);
	vec3 rock = mix(texture(rock_tex, p * 0.16).rgb, texture(rock_tex, world_pos.zy * 0.16).rgb, 0.5);
	float large = texture(patch_tex, p * 0.011).r;
	float slope = 1.0 - normalize(world_normal).y;
	float bank = 1.0 - smoothstep(-1.4, 0.35, world_pos.y);
	float w_rock = smoothstep(0.2, 0.36, slope + (large - 0.5) * 0.08);
	float w_dirt = clamp(bank * 1.3 + smoothstep(0.62, 0.8, large) * 0.55, 0.0, 1.0);
	vec3 color = mix(grass * mix(0.85, 1.15, large), dirt, w_dirt);
	color = mix(color, rock, w_rock);
	ALBEDO = color;
	ROUGHNESS = 0.96;
}
