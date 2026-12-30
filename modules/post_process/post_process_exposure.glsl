#[compute]

#version 450

#VERSION_DEFINES

// Local exposure. The image is reduced to a small map of the log2 luminance (one texel for 8x8 pixels), the map is
// blurred without crossing strong edges, and every pixel is then brightened or darkened by how far its surroundings
// are from the average of the whole image.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(push_constant, std430) uniform Params {
	ivec2 size; // Size of the image written by this pass.
	ivec2 src_size; // Size of the image read by this pass.
	vec4 a; // Blur: direction (xy), spread in texels, edge strength. Apply: shadows, highlights, max stops, intensity.
	vec4 scale; // Colour buffer to real colour, real colour to colour buffer (Mobile stores colors scaled down), dither amplitude, frame.
	vec4 extra; // Apply: how strongly the map follows the edges of the full resolution image.
}
params;

#define MIN_LUMA 0.0078125 // 2^-7: anything darker is black on screen anyway and must not drag the average down.
#define MAX_LUMA 1000.0

float luma_log2(vec3 c) {
	float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
	return log2(clamp(l, MIN_LUMA, MAX_LUMA));
}

#if defined(MODE_DOWNSAMPLE)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(r16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_map;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	// The texel covers 8x8 pixels of the image, 16 bilinear taps read 2x2 pixels each.
	vec2 origin = vec2(pos) * vec2(params.src_size) / vec2(params.size);
	vec2 cell = vec2(params.src_size) / vec2(params.size);
	float sum = 0.0;
	for (int y = 0; y < 4; y++) {
		for (int x = 0; x < 4; x++) {
			vec2 p = origin + (vec2(x, y) + 0.5) * 0.25 * cell;
			sum += luma_log2(textureLod(source_color, p / vec2(params.src_size), 0.0).rgb * params.scale.x);
		}
	}
	imageStore(dest_map, pos, vec4(sum / 16.0));
}

#elif defined(MODE_BLUR)

layout(set = 0, binding = 0) uniform sampler2D source_map;
layout(r16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_map;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	vec2 texel = 1.0 / vec2(params.size);
	vec2 uv = (vec2(pos) + 0.5) * texel;
	float center = textureLod(source_map, uv, 0.0).r;

	// Nine taps, weighted by distance and by how much the tap differs from the center (in stops). The second
	// weight keeps a bright window from washing out the dark wall next to it.
	float sum = center;
	float total = 1.0;
	for (int i = 1; i <= 4; i++) {
		float spatial = exp(-float(i * i) / 8.0);
		for (int s = -1; s <= 1; s += 2) {
			vec2 offset = params.a.xy * (float(i * s) * params.a.z) * texel;
			float v = textureLod(source_map, uv + offset, 0.0).r;
			float d = v - center;
			float w = spatial * exp(-d * d * params.a.w);
			sum += v * w;
			total += w;
		}
	}
	imageStore(dest_map, pos, vec4(sum / total));
}

#elif defined(MODE_REFERENCE)

layout(set = 0, binding = 0) uniform sampler2D source_map;
layout(r16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_map;

shared float partial[64];

void main() {
	// Every texel of the map counts (no sampling grid that a small bright spot could slip through). The 64 threads
	// of the group take every 64th texel each.
	uint id = gl_LocalInvocationID.y * 8u + gl_LocalInvocationID.x;
	uint width = uint(params.src_size.x);
	uint count = width * uint(params.src_size.y);
	float sum = 0.0;
	for (uint i = id; i < count; i += 64u) {
		sum += texelFetch(source_map, ivec2(int(i % width), int(i / width)), 0).r;
	}
	partial[id] = sum;
	barrier();
	if (id == 0u) {
		float total = 0.0;
		for (uint i = 0u; i < 64u; i++) {
			total += partial[i];
		}
		imageStore(dest_map, ivec2(0), vec4(total / float(count)));
	}
}

#elif defined(MODE_APPLY)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform sampler2D source_map; // Blurred map.
layout(set = 0, binding = 2) uniform sampler2D source_reference;
layout(set = 0, binding = 3) uniform sampler2D source_raw; // The map before it was blurred.
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

// Small integer hash (PCG variant), returns a value in [0, 1).
float hash21(uvec2 p, uint seed) {
	uint h = p.x * 1664525u + p.y * 1013904223u + seed * 747796405u + 2891336453u;
	h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
	h = (h >> 22u) ^ h;
	return float(h & 0xFFFFFFu) / 16777216.0;
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) / vec2(params.size);
	vec4 color = textureLod(source_color, uv, 0.0);

	// The brightness map has one texel for 8x8 pixels, so reading it with a plain bilinear filter smears an edge over
	// the width of a texel. Instead the four nearest texels are weighted by how much their unblurred brightness matches
	// the brightness of this very pixel (a joint bilateral upsample): next to an edge the map then comes from the side
	// the pixel belongs to.
	ivec2 map_size = textureSize(source_map, 0);
	vec2 map_pos = uv * vec2(map_size) - 0.5;
	ivec2 base = ivec2(floor(map_pos));
	vec2 f = map_pos - vec2(base);
	float own = luma_log2(color.rgb * params.scale.x);
	float sum = 0.0;
	float total = 0.0;
	for (int i = 0; i < 4; i++) {
		ivec2 offset = ivec2(i & 1, i >> 1);
		ivec2 t = clamp(base + offset, ivec2(0), map_size - 1);
		float w = (offset.x == 1 ? f.x : 1.0 - f.x) * (offset.y == 1 ? f.y : 1.0 - f.y);
		float d = own - texelFetch(source_raw, t, 0).r;
		w *= exp(-d * d * params.extra.x) + 0.002;
		sum += w * texelFetch(source_map, t, 0).r;
		total += w;
	}
	float local_level = sum / total;
	float reference = texelFetch(source_reference, ivec2(0), 0).r;

	// Surroundings brighter than the average are pulled down, darker ones are lifted.
	float d = local_level - reference;
	float stops = -d * (d > 0.0 ? params.a.y : params.a.x);
	stops = clamp(stops, -params.a.z, params.a.z) * params.a.w;
	float gain = exp2(stops);

	// A colour buffer with few bits (Mobile) has visible steps in the dark, and lifting the dark makes them wider.
	// Noise of the size of one step, added before the gain and only as far as the image is lifted, dissolves the
	// steps into a fine grain. Where nothing is lifted the image is left untouched.
	if (params.scale.z > 0.0 && gain > 1.0) {
		uvec2 p = uvec2(pos);
		uint seed = uint(params.scale.w);
		vec3 n1 = vec3(hash21(p, seed), hash21(p, seed + 977u), hash21(p, seed + 1951u));
		vec3 n2 = vec3(hash21(p, seed + 3203u), hash21(p, seed + 4231u), hash21(p, seed + 5167u));
		float amount = params.scale.z * clamp(gain - 1.0, 0.0, 1.0);
		color.rgb = max(color.rgb + (n1 + n2 - 1.0) * amount, vec3(0.0));
	}

	color.rgb *= gain; // A gain, so the colour buffer scale cancels out.
	imageStore(dest_color, pos, color);
}

#endif
