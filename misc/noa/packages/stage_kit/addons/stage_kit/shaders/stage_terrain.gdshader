shader_type spatial;
// Natural ground colour per pixel from height, slope and a low frequency noise (UV.x = height, UV.y = slope, UV2.x = noise),
// so the borders between sand, grass, forest, rock and snow stay smooth however coarse the mesh is.
// The colours are mixed as sRGB values, so a border moves with the noise and is never a straight line.

varying float v_height;
varying float v_slope;
varying float v_noise;

void vertex() {
	v_height = UV.x;
	v_slope = UV.y;
	v_noise = UV2.x;
}

void fragment() {
	// The colours are mixed as sRGB values and converted at the end.
	vec3 sand = vec3(0.8471, 0.7725, 0.5647);
	vec3 wet = vec3(0.5412, 0.4784, 0.3451);
	vec3 grass_low = vec3(0.2196, 0.3922, 0.0941);
	vec3 grass_high = vec3(0.1333, 0.2667, 0.0627);
	vec3 forest = vec3(0.0902, 0.2275, 0.0549);
	vec3 rock = vec3(0.3412, 0.3216, 0.2941);
	vec3 snow = vec3(0.9569, 0.9647, 0.9725);
	float n = v_noise;
	float hn = v_height + n * 2.5;
	vec3 grass = mix(grass_low, grass_high, smoothstep(2.0, 40.0, v_height));
	vec3 c = mix(wet, sand, smoothstep(-1.0, 0.8, hn));
	c = mix(c, grass, smoothstep(1.6, 4.5, hn));
	c = mix(c, forest, smoothstep(12.0, 28.0, hn) * (1.0 - smoothstep(55.0, 68.0, hn)));
	c = mix(c, rock, max(smoothstep(0.55, 0.85, v_slope + n * 0.08), smoothstep(62.0, 78.0, hn)));
	c = mix(c, snow, smoothstep(88.0, 100.0, hn + n * 5.0) * (1.0 - smoothstep(0.6, 0.85, v_slope)));
	c *= 0.9 + n * 0.12;
	// Compatibility reads the albedo of a shader as sRGB and converts it itself, the other renderers read it as linear.
	if (OUTPUT_IS_SRGB) {
		ALBEDO = c;
	} else {
		ALBEDO = mix(pow((c + vec3(0.055)) * (1.0 / 1.055), vec3(2.4)), c * (1.0 / 12.92), lessThan(c, vec3(0.04045)));
	}
	ROUGHNESS = 0.9;
}
