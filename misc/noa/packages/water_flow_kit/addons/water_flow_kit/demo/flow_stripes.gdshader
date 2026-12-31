shader_type spatial;
// Demo water: stripes that run along the river at the speed of the water, white where the water breaks. Not a water shader to
// ship: it shows that the numbers of the Water Flow Kit match what the eye sees. Use flow_speed with your own water.
render_mode unshaded, cull_disabled, shadows_disabled;

uniform vec4 water_color : source_color = vec4(0.1, 0.3, 0.4, 1.0);
uniform vec4 stripe_color : source_color = vec4(0.55, 0.8, 0.85, 1.0);
uniform vec4 foam_color : source_color = vec4(0.95, 0.97, 0.98, 1.0);
uniform float flow_speed = 0.25;   // texture repeats per second along the river
uniform float foam : hint_range(0.0, 1.0) = 0.0;

float hash(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void fragment() {
	float along = UV.y - TIME * flow_speed;
	vec2 cell = vec2(floor(UV.x * 6.0), floor(along * 3.0));
	float h = hash(cell);
	float stripe = smoothstep(0.55, 0.9, h) * smoothstep(0.0, 0.2, fract(along * 3.0)) * (1.0 - smoothstep(0.55, 1.0, fract(along * 3.0)));
	vec3 col = mix(water_color.rgb, stripe_color.rgb, stripe * 0.7);
	float breaking = foam * smoothstep(0.35, 0.8, hash(cell + 3.7) + 0.3 * sin(along * 20.0));
	col = mix(col, foam_color.rgb, breaking);
	ALBEDO = col;
}
