// Godot-Noa: helpers for shaders that must look the same in Forward+, Mobile and Compatibility.
// See docs/godot-noa/SHADERS_ALL_RENDERERS.md. Use: #include "res://noa_srgb.gdshaderinc" (copy the file into the project).
// A linear colour as the value to write to ALBEDO / EMISSION / COLOR (unchanged in Forward+ and Mobile).
vec3 noa_encode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(vec3(1.055) * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - vec3(0.055), c * 12.92, lessThan(c, vec3(0.0031308)));
#else
	return c;
#endif
}
// A source_color uniform as a linear number for BACKLIGHT, SSS_* and math in light() (in Compatibility the uniform is sRGB).
vec3 noa_decode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(pow((c + vec3(0.055)) / 1.055, vec3(2.4)), c / 12.92, lessThan(c, vec3(0.04045)));
#else
	return c;
#endif
}
// Factor (Helligkeit, Abdunklung), der auf ALBEDO/EMISSION multipliziert wird
float noa_factor(float f) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return pow(max(f, 0.0), 1.0 / 2.2);
#else
	return f;
#endif
}
// Opacity of a black layer (wetness, tracks) so that the ground keeps (1 - a) of its light.
float noa_dark_alpha(float a) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return 1.0 - pow(max(1.0 - a, 0.0), 1.0 / 2.2);
#else
	return a;
#endif
}
