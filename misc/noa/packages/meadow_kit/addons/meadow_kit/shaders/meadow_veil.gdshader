shader_type post_process;
// The picture-wide part of the look, done after everything is drawn (needs the post_process module, Forward+ or Mobile):
//  - sun shafts: light that streams past tree crowns, from the sky mask towards the sun on screen
//  - warm glow towards the sun that grows with distance, a cool shade in the dark
//  - richer colour in the darker parts (the "veil" of the original demo)
// Written for GodotN; the idea (depth-based veil and shafts in a post pass) follows the anime-meadow demo.

uniform vec2 sun_uv = vec2(0.5, 0.3);       // sun position on screen (0..1)
uniform float sun_front = 1.0;               // 1 when the sun is in front of the camera
uniform vec3 sun_dir = vec3(-0.6, 0.7, 0.38);
uniform vec3 warm : source_color = vec3(1.0, 0.78, 0.45);
uniform float shafts = 0.35;
uniform float glow = 0.25;
uniform float richness = 0.2;

void process() {
	vec3 c = COLOR.rgb;
	// colour richness: dark and mid tones get more saturated, bright ones stay
	float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
	float dark = 1.0 - smoothstep(0.15, 0.9, l);
	c = mix(vec3(l), c, 1.0 + richness * dark);
	// warm glow towards the sun, stronger far away (haze scattering)
	vec3 view_dir = normalize((INV_VIEW_MATRIX * vec4(normalize(VIEW_POSITION), 0.0)).xyz);
	float toward = pow(max(dot(view_dir, normalize(sun_dir)), 0.0), 3.0);
	float far_amount = smoothstep(15.0, 220.0, LINEAR_DEPTH);
	c += warm * toward * far_amount * glow * 0.5;
	// shafts: march from this pixel to the sun and count how much of the way is open sky
	vec2 to_sun = sun_uv - UV;
	float dist = length(to_sun);
	float open = 0.0;
	const int STEPS = 16;
	for (int i = 1; i <= STEPS; i++) {
		float t = float(i) / float(STEPS);
		vec2 p = UV + to_sun * t * 0.9;
		float d = textureLod(DEPTH_TEXTURE, p, 0.0).r;
		open += d < 0.00001 ? 1.0 : 0.0; // far plane: sky
	}
	open /= float(STEPS);
	float falloff = 1.0 - smoothstep(0.0, 1.1, dist);
	// only where this pixel is not sky itself: the shaft is the light between the objects
	float here = textureLod(DEPTH_TEXTURE, UV, 0.0).r < 0.00001 ? 0.0 : 1.0;
	c += warm * open * falloff * shafts * sun_front * (0.35 + 0.65 * here) * 0.5;
	COLOR.rgb = c;
}
