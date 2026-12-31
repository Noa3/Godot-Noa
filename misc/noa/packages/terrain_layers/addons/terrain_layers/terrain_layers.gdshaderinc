// Helpers of the Terrain Layers shader: noise, colour space, planar and triplanar taps of the layer arrays.
// Everything is in world space and needs no UVs, so the shader works on any mesh.

// Compatibility works in sRGB: colour textures and ALBEDO are sRGB values there, Forward+ and Mobile work in linear light.
// See docs/godot-noa/SHADERS_ALL_RENDERERS.md. These are the building blocks from that page.
vec3 noa_decode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(pow((c + vec3(0.055)) / 1.055, vec3(2.4)), c / 12.92, lessThan(c, vec3(0.04045)));
#else
	return c;
#endif
}

// factor (brightness, variation) that is multiplied onto ALBEDO
float noa_factor(float f) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return pow(max(f, 0.0), 1.0 / 2.2);
#else
	return f;
#endif
}

// Colour given as sRGB (a uniform without source_color, or a number measured on the textures) in the space ALBEDO wants.
vec3 srgb_to_albedo(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return c;
#else
	return mix(pow((c + vec3(0.055)) / 1.055, vec3(2.4)), c / 12.92, lessThan(c, vec3(0.04045)));
#endif
}

float hash12(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p) {
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x), mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y);
}

float fbm(vec2 p) {
	float a = 0.5, s = 0.0;
	for (int i = 0; i < 4; i++) {
		s += a * vnoise(p);
		p = p * 2.03 + 17.1;
		a *= 0.5;
	}
	return s;
}

// Planar projection from above with anti-tiling: a second tap, turned and at 2.7 times the size, is mixed in by a
// low-frequency noise, so that no repeat of the texture can be seen. [param is_normal]: the first two channels are a
// tangent-space normal, which turns back with the tap.
vec4 planar_tap(sampler2DArray arr, vec2 xz, vec2 dx, vec2 dy, float tile, float layer, float noise, float anti_tiling, bool is_normal) {
	vec4 a = textureGrad(arr, vec3(xz / tile, layer), dx / tile, dy / tile);
	if (anti_tiling <= 0.0) {
		return a;
	}
	mat2 turned = mat2(vec2(0.8, 0.6), vec2(-0.6, 0.8));
	float s = tile * 2.7;
	vec4 b = textureGrad(arr, vec3(turned * xz / s + 0.37, layer), turned * dx / s, turned * dy / s);
	if (is_normal) {
		b.rg = (transpose(turned) * (b.rg * 2.0 - 1.0)) * 0.5 + 0.5;
	}
	// mostly the average of both scales, so that neither repeat can be picked out; the noise leans it to one side
	return mix(a, b, clamp(0.5 + (noise - 0.5) * 1.6, 0.15, 0.85) * anti_tiling);
}
