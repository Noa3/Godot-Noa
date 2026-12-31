// Tiles for the effects that blur by a per-pixel amount (motion blur, depth of field), shared by their shaders. Three passes
// reduce a texture of per-pixel values to the largest value of every tile and then of every tile's 3 x 3 neighbourhood, so a
// pass that gathers knows how far it has to look without testing every pixel:
//   MODE_TILE_HORIZONTAL  every tile row segment of TILE_EDGE pixels to one texel
//   MODE_TILE_VERTICAL    the rows of a tile to one texel
//   MODE_NEIGHBOR         the 3 x 3 tiles around a tile
// The shader that includes this defines before the include:
//   TILE_EDGE                the tile edge in pixels (an int expression)
//   vec2 tile_fetch(sampler2D, ivec2)   the value of one pixel of the source texture
//   vec2 tile_reduce(vec2 a, vec2 b)    the "larger" of two values
//   TILE_ZERO                the value that loses against every other (a vec2)

#if defined(MODE_TILE_HORIZONTAL) || defined(MODE_TILE_VERTICAL) || defined(MODE_NEIGHBOR)

layout(set = 0, binding = 0) uniform sampler2D tile_source;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D tile_dest;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 dest_size = imageSize(tile_dest);
	if (any(greaterThanEqual(pos, dest_size))) {
		return;
	}
	ivec2 source_size = textureSize(tile_source, 0);
	int tile = TILE_EDGE;

	vec2 largest = TILE_ZERO;

#if defined(MODE_TILE_HORIZONTAL)
	for (int i = 0; i < tile; i++) {
		int x = pos.x * tile + i;
		if (x < source_size.x) {
			largest = tile_reduce(largest, tile_fetch(tile_source, ivec2(x, pos.y)));
		}
	}
#elif defined(MODE_TILE_VERTICAL)
	for (int i = 0; i < tile; i++) {
		int y = pos.y * tile + i;
		if (y < source_size.y) {
			largest = tile_reduce(largest, tile_fetch(tile_source, ivec2(pos.x, y)));
		}
	}
#else
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			ivec2 neighbor = pos + ivec2(x, y);
			if (all(greaterThanEqual(neighbor, ivec2(0))) && all(lessThan(neighbor, source_size))) {
				largest = tile_reduce(largest, tile_fetch(tile_source, neighbor));
			}
		}
	}
#endif
	imageStore(tile_dest, pos, vec4(largest, 0.0, 0.0));
}

#endif
