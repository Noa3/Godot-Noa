#[compute]

#version 450

#VERSION_DEFINES

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D source;
layout(r32f, set = 0, binding = 1) uniform restrict writeonly image2D dest;

layout(push_constant, std430) uniform Params {
	ivec2 dest_size;
	ivec2 source_size;
}
params;

// Reduces 2x2 texels (plus the extra row/column when the source size is odd) of the source to one
// texel. Godot uses reversed Z (near = 1, far = 0): the "farthest" chain keeps the smallest value,
// the "nearest" chain (MODE_NEAREST) the largest.
float reduce(float a, float b) {
#ifdef MODE_NEAREST
	return max(a, b);
#else
	return min(a, b);
#endif
}

void main() {
	ivec2 pixel_pos = ivec2(gl_GlobalInvocationID.xy);

	if (any(greaterThanEqual(pixel_pos, params.dest_size))) {
		return;
	}

	ivec2 base = pixel_pos * 2;
	ivec2 last = params.source_size - 1;

	float depth = texelFetch(source, min(base, last), 0).x;
	depth = reduce(depth, texelFetch(source, min(base + ivec2(1, 0), last), 0).x);
	depth = reduce(depth, texelFetch(source, min(base + ivec2(0, 1), last), 0).x);
	depth = reduce(depth, texelFetch(source, min(base + ivec2(1, 1), last), 0).x);

#ifdef MODE_ODD_WIDTH
	if (pixel_pos.x == params.dest_size.x - 1) {
		depth = reduce(depth, texelFetch(source, min(base + ivec2(2, 0), last), 0).x);
		depth = reduce(depth, texelFetch(source, min(base + ivec2(2, 1), last), 0).x);
	}
#endif

#ifdef MODE_ODD_HEIGHT
	if (pixel_pos.y == params.dest_size.y - 1) {
		depth = reduce(depth, texelFetch(source, min(base + ivec2(0, 2), last), 0).x);
		depth = reduce(depth, texelFetch(source, min(base + ivec2(1, 2), last), 0).x);
	}
#endif

#if defined(MODE_ODD_WIDTH) && defined(MODE_ODD_HEIGHT)
	if (pixel_pos == params.dest_size - 1) {
		depth = reduce(depth, texelFetch(source, min(base + ivec2(2, 2), last), 0).x);
	}
#endif

	imageStore(dest, pixel_pos, vec4(depth, 0.0, 0.0, 0.0));
}
