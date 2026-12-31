#[compute]

#version 450

#VERSION_DEFINES

// Depth of field with a separate near and far field, after the ideas of Jimenez (Call of Duty: Advanced Warfare, 2014) and the
// layered methods of cinematic engines. It works on the finished, upscaled colour image, before tone mapping, so highlights are
// still HDR. Passes:
//   PREPARE          colour and depth -> a half resolution image with the signed circle of confusion (in half resolution
//                    pixels, positive behind the focus, negative in front of it) in its alpha channel.
//   TILE_HORIZONTAL / TILE_VERTICAL / NEIGHBOR
//                    the largest far and near blur radius of every tile and its neighbours (post_process_tiles_inc.glsl):
//                    tiles without blur are skipped, and the others know how far they have to look.
//   GATHER           for every half resolution pixel two gathers on a spiral disc, one for the far field (what is behind the
//                    focus) and one for the near field (what is in front). A sample only counts if its own blur reaches the pixel,
//                    weighted by the area it is spread over, so a sharp object keeps its edge in front of a blurred background
//                    and a blurred foreground spreads over everything behind it. The near field also has a coverage (alpha).
//   EXTRACT          (highlights) small bright spots are taken out of the image (they would be sampled by chance, and a disc
//                    needs every one of its pixels lit) and listed as sprites; the rest of the image goes on to the gather.
//   SPLAT            (highlights) one work group per sprite adds the sprite as a disc of the shape of the lens opening to
//                    accumulation buffers (integer atomics, fixed point).
//   RESOLVE          (highlights) turns the accumulation buffers into two half resolution images (behind and in front of the
//                    focus) and clears them and the sprite list for the next frame.
//   COMPOSITE        full resolution: a small blur for the slightly out of focus, the far field laid over the sharp image, the near
//                    field laid over that, the discs of the highlights added.
//   COPY             writes the result back into the colour buffer.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#define FLAG_RANGE_MODE (1 << 0)
#define FLAG_HIGHLIGHTS (1 << 1)

#define GOLDEN_ANGLE 2.39996323
#define PI 3.14159265

// Fixed point scale of the accumulation buffers (a sum of many discs must fit into 32 bits: about a million at most).
#define FIXED_POINT 4096.0

// Same layout as PostProcessDepthOfFieldEffect::FrameData.
layout(set = 2, binding = 0, std140) uniform FrameData {
	mat4 inv_projection; // For the distance in front of the camera.
	vec4 sizes; // Colour image size, half resolution size.
	vec4 lens; // Physical: blur radius in colour pixels where |distance - focus| / distance is 1, focus distance in meters. Range: largest radius.
	vec4 ranges; // Range mode: far blur starts, far blur is full, near blur starts (nearer than this), near blur is full.
	vec4 limits; // Largest blur radius in colour pixels, intensity, smallest radius that is worth blurring, unused.
	ivec4 config; // Samples per field, tile edge (half resolution pixels), flags, unused.
	vec4 shape; // The opening of the lens: blades (less than 4 is a circle), curvature, rotation, scale (reach of the corners).
	vec4 highlights; // Brightness from which a spot is a highlight, factor on its light, the most sprites per frame, luminance multiplier.
}
frame;

// The tiles keep the largest far and near radius.
#define TILE_EDGE frame.config.y
#define TILE_ZERO vec2(0.0)

vec2 tile_fetch(sampler2D p_source, ivec2 p_pos) {
#ifdef MODE_TILE_HORIZONTAL
	// The prepared image holds the signed radius in its alpha channel.
	float radius = texelFetch(p_source, p_pos, 0).a;
	return vec2(max(radius, 0.0), max(-radius, 0.0));
#else
	return texelFetch(p_source, p_pos, 0).xy;
#endif
}

vec2 tile_reduce(vec2 a, vec2 b) {
	return max(a, b);
}

#include "post_process_tiles_inc.glsl"

// The opening of the lens as a distance from its center in a direction, for a disc of radius 1 that has the same area as the
// opening (the corners reach further out: shape.w). A circle if there are fewer than 4 blades.
float shape_radius(float p_angle) {
	float blades = frame.shape.x;
	if (blades < 3.5) {
		return 1.0;
	}
	float sector = 2.0 * PI / blades;
	float a = mod(p_angle - frame.shape.z, sector) - 0.5 * sector;
	float polygon = cos(PI / blades) / cos(a); // A polygon with its corners at distance 1.
	return mix(polygon, 1.0, frame.shape.y) * frame.shape.w;
}

// How far p_offset from the center of a disc is, in disc radii: inside the disc if less than 1.
float shape_distance(vec2 p_offset) {
	float length_of_offset = length(p_offset);
	if (frame.shape.x < 3.5 || length_of_offset < 0.0001) {
		return length_of_offset;
	}
	return length_of_offset / shape_radius(atan(p_offset.y, p_offset.x));
}

#if defined(MODE_PREPARE) || defined(MODE_COMPOSITE)

// Distance in front of the camera of the pixel at uv.
float distance_at(sampler2D p_depth, vec2 uv) {
	ivec2 size = textureSize(p_depth, 0);
	float depth = texelFetch(p_depth, clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1), 0).r;
	vec4 view_pos = frame.inv_projection * vec4(uv * 2.0 - 1.0, depth, 1.0);
	float distance_to_camera = -view_pos.z / view_pos.w;
	if (isnan(distance_to_camera) || isinf(distance_to_camera)) {
		return 60000.0;
	}
	return clamp(distance_to_camera, 0.01, 60000.0);
}

// Blur radius in colour pixels for something at the distance: positive behind the focus, negative in front of it.
float signed_radius(float p_distance) {
	float radius;
	if ((frame.config.z & FLAG_RANGE_MODE) != 0) {
		float far_amount = smoothstep(frame.ranges.x, frame.ranges.y, p_distance);
		float near_amount = 1.0 - smoothstep(frame.ranges.w, frame.ranges.z, p_distance);
		radius = (far_amount - near_amount) * frame.lens.x;
	} else {
		radius = frame.lens.x * (p_distance - frame.lens.y) / p_distance;
	}
	radius *= frame.limits.y;
	radius = clamp(radius, -frame.limits.x, frame.limits.x);
	return abs(radius) < frame.limits.z ? 0.0 : radius;
}

#endif

#if defined(MODE_PREPARE)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform sampler2D depth_texture;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_half;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 half_size = ivec2(frame.sizes.zw);
	if (any(greaterThanEqual(pos, half_size))) {
		return;
	}
	ivec2 color_size = ivec2(frame.sizes.xy);

	// Four colour pixels become one. Bright pixels count less (Karis), so a single highlight does not flicker through the blur.
	vec3 sum = vec3(0.0);
	float radius_sum = 0.0;
	float weight_sum = 0.0;
	for (int i = 0; i < 4; i++) {
		ivec2 p = min(pos * 2 + ivec2(i & 1, i >> 1), color_size - 1);
		vec3 color = texelFetch(source_color, p, 0).rgb;
		// With highlights the bright spots are taken out later, so the average keeps their light.
		float weight = (frame.config.z & FLAG_HIGHLIGHTS) != 0 ? 1.0 : 1.0 / (1.0 + max(max(color.r, color.g), color.b));
		vec2 uv = (vec2(p) + 0.5) / frame.sizes.xy;
		sum += color * weight;
		radius_sum += signed_radius(distance_at(depth_texture, uv)) * weight;
		weight_sum += weight;
	}
	imageStore(dest_half, pos, vec4(sum / weight_sum, 0.5 * radius_sum / weight_sum));
}

#elif defined(MODE_GATHER)

layout(set = 0, binding = 0) uniform sampler2D half_color;
layout(set = 0, binding = 1) uniform sampler2D neighbor_max;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_far;
layout(rgba16f, set = 1, binding = 1) uniform restrict writeonly image2D dest_near;

// Interleaved gradient noise (Jimenez): rotates the sample pattern of every pixel differently.
float noise(vec2 pos) {
	return fract(52.9829189 * fract(dot(pos, vec2(0.06711056, 0.00583715))));
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 half_size = ivec2(frame.sizes.zw);
	if (any(greaterThanEqual(pos, half_size))) {
		return;
	}

	vec4 own = texelFetch(half_color, pos, 0);
	vec2 reach = texelFetch(neighbor_max, pos / frame.config.y, 0).xy; // The largest far and near radius around this pixel.
	float far_reach = reach.x;
	float near_reach = reach.y;
	float min_radius = 0.5 * frame.limits.z;
	int samples = frame.config.x;
	float rotation = noise(vec2(pos)) * 6.2831853;
	vec2 half_pixel = vec2(pos) + 0.5;

	// Far field: samples behind the focus. Something that is further away than this pixel (a bigger radius) is behind it and would
	// be covered by it, so its blur is not let in beyond twice this pixel's own.
	vec4 far_result = vec4(own.rgb, 0.0);
	if (far_reach >= min_radius) {
		float own_far = max(own.a, 0.0);
		vec3 color_sum = vec3(0.0);
		float weight_sum = 0.0;
		for (int i = -1; i < samples; i++) {
			vec2 offset = vec2(0.0);
			if (i >= 0) {
				float r = sqrt((float(i) + 0.5) / float(samples)) * far_reach;
				float angle = float(i) * GOLDEN_ANGLE + rotation;
				// The samples cover the mirrored opening: a sample reaches this pixel if the pixel is inside the opening around it.
				offset = vec2(cos(angle), sin(angle)) * r * shape_radius(angle + PI);
			}
			vec4 s = textureLod(half_color, (half_pixel + offset) / vec2(half_size), 0.0);
			float radius = max(s.a, 0.0);
			if (radius > own_far) {
				radius = min(radius, 2.0 * own_far + 1.0);
			}
			float coverage = clamp(radius - shape_distance(-offset) + 1.0, 0.0, 1.0) * step(min_radius, s.a);
			float weight = coverage / max(radius * radius, 1.0);
			color_sum += s.rgb * weight;
			weight_sum += weight;
		}
		if (weight_sum > 0.0) {
			far_result = vec4(color_sum / weight_sum, 1.0);
		}
	}
	imageStore(dest_far, pos, far_result);

	// Near field: samples in front of the focus spread over whatever is behind them. The share of the samples whose blur reaches
	// this pixel is how much the pixel is covered.
	vec4 near_result = vec4(own.rgb, 0.0);
	if (near_reach >= min_radius) {
		vec3 color_sum = vec3(0.0);
		float coverage_sum = 0.0;
		for (int i = -1; i < samples; i++) {
			vec2 offset = vec2(0.0);
			if (i >= 0) {
				float r = sqrt((float(i) + 0.5) / float(samples)) * near_reach;
				float angle = float(i) * GOLDEN_ANGLE + rotation;
				offset = vec2(cos(angle), sin(angle)) * r * shape_radius(angle + PI);
			}
			vec4 s = textureLod(half_color, (half_pixel + offset) / vec2(half_size), 0.0);
			float radius = max(-s.a, 0.0);
			float coverage = clamp(radius - shape_distance(-offset) + 1.0, 0.0, 1.0) * step(min_radius, -s.a);
			color_sum += s.rgb * coverage;
			coverage_sum += coverage;
		}
		if (coverage_sum > 0.0) {
			near_result = vec4(color_sum / coverage_sum, clamp(coverage_sum / float(samples + 1), 0.0, 1.0));
		}
	}
	imageStore(dest_near, pos, near_result);
}

#elif defined(MODE_EXTRACT)

layout(set = 0, binding = 0) uniform sampler2D half_color;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_clean;
// The sprites: a counter (it may count past the capacity), then two vec4 each: x, y (half resolution pixels), signed radius; light.
layout(set = 3, binding = 0, std430) restrict buffer Sprites {
	uint count;
	uint padding[3];
	vec4 data[];
}
sprites;

// A spot has to be at least this far out of focus (half resolution pixels): a smaller one is the same as a point.
#define MIN_SPOT_RADIUS 2.0

float brightest(vec3 p_color) {
	return max(max(p_color.r, p_color.g), p_color.b);
}

vec4 fetch_half(ivec2 p_pos) {
	return texelFetch(half_color, clamp(p_pos, ivec2(0), ivec2(frame.sizes.zw) - 1), 0);
}

// Is the pixel a small bright spot: bright, out of focus, and much brighter than what is around it. Then p_background is the
// average of a ring around it, two pixels out.
bool is_spot(ivec2 p_pos, vec4 p_pixel, out vec3 p_background) {
	p_background = p_pixel.rgb;
	float brightness = brightest(p_pixel.rgb);
	// The colour is stored divided by the luminance multiplier; the threshold is in real brightness.
	if (brightness * frame.highlights.w < frame.highlights.x || abs(p_pixel.a) < MIN_SPOT_RADIUS) {
		return false;
	}
	vec3 sum = vec3(0.0);
	float brightest_sum = 0.0;
	for (int i = 0; i < 8; i++) {
		// 0 = (-1,-1), 1 = (0,-1), ... without the middle: the ring of the 3 x 3 neighbours, doubled.
		ivec2 tap = ivec2((i % 3) - 1, (i / 3) - 1);
		if (i >= 4) {
			tap = ivec2(((i + 1) % 3) - 1, ((i + 1) / 3) - 1);
		}
		vec3 c = fetch_half(p_pos + tap * 2).rgb;
		sum += c;
		brightest_sum += brightest(c);
	}
	p_background = sum / 8.0;
	return brightness >= 3.0 * brightest_sum / 8.0;
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 half_size = ivec2(frame.sizes.zw);
	if (any(greaterThanEqual(pos, half_size))) {
		return;
	}
	vec4 pixel = texelFetch(half_color, pos, 0);
	vec3 background;
	if (!is_spot(pos, pixel, background)) {
		imageStore(dest_clean, pos, pixel);
		return;
	}
	// The spot leaves the image (what is left is the ring around it).
	imageStore(dest_clean, pos, vec4(background, pixel.a));

	// The brightest pixel of a spot is the one that makes the sprite, with the light of the spot's 3 x 3 pixels.
	float brightness = brightest(pixel.rgb);
	for (int i = 0; i < 9; i++) {
		ivec2 tap = ivec2((i % 3) - 1, (i / 3) - 1);
		if (tap == ivec2(0)) {
			continue;
		}
		float other = brightest(fetch_half(pos + tap).rgb);
		// Of two equally bright pixels the one that comes first wins.
		bool first = tap.y < 0 || (tap.y == 0 && tap.x < 0);
		if (other > brightness || (first && other == brightness)) {
			return;
		}
	}
	// The sprite sits at the center of the light of the spot (a finer position than one pixel of half resolution).
	vec3 light = vec3(0.0);
	vec2 weighted_position = vec2(0.0);
	float weight_sum = 0.0;
	for (int i = 0; i < 9; i++) {
		ivec2 tap = ivec2((i % 3) - 1, (i / 3) - 1);
		vec4 other = fetch_half(pos + tap);
		vec3 other_background;
		if (is_spot(pos + tap, other, other_background)) {
			vec3 excess = max(other.rgb - other_background, vec3(0.0));
			light += excess;
			float weight = brightest(excess);
			weighted_position += weight * (vec2(pos + tap) + 0.5);
			weight_sum += weight;
		}
	}
	uint index = atomicAdd(sprites.count, 1u);
	if (index < uint(frame.highlights.z)) {
		sprites.data[2 * index] = vec4(weighted_position / max(weight_sum, 0.0001), pixel.a, 0.0);
		sprites.data[2 * index + 1] = vec4(light * frame.highlights.y, 0.0);
	}
}

#elif defined(MODE_SPLAT)

layout(set = 3, binding = 0, std430) restrict readonly buffer Sprites {
	uint count;
	uint padding[3];
	vec4 data[];
}
sprites;
// Six numbers per half resolution pixel: the light of discs behind the focus (rgb) and in front of it (rgb).
layout(set = 3, binding = 1, std430) restrict buffer Accumulation {
	uint value[];
}
accumulation;

// One work group for each sprite: the 64 threads go over the square around the disc together.
void main() {
	uint index = gl_WorkGroupID.x;
	if (index >= min(sprites.count, uint(frame.highlights.z))) {
		return;
	}
	vec4 sprite = sprites.data[2 * index];
	vec3 light = sprites.data[2 * index + 1].rgb;
	float radius = abs(sprite.z);
	bool near_field = sprite.z < 0.0;
	ivec2 half_size = ivec2(frame.sizes.zw);
	ivec2 center = ivec2(floor(sprite.xy));
	int reach = int(ceil(radius * frame.shape.w)) + 1;
	// The light is spread over the area of the disc: what a pixel has is what the spot had.
	vec3 per_pixel = light / (PI * radius * radius);

	for (int y = int(gl_LocalInvocationID.y) - reach; y <= reach; y += 8) {
		for (int x = int(gl_LocalInvocationID.x) - reach; x <= reach; x += 8) {
			ivec2 pos = center + ivec2(x, y);
			if (any(lessThan(pos, ivec2(0))) || any(greaterThanEqual(pos, half_size))) {
				continue;
			}
			float coverage = clamp(radius - shape_distance(vec2(pos) + 0.5 - sprite.xy) + 1.0, 0.0, 1.0);
			if (coverage <= 0.0) {
				continue;
			}
			uint base = (uint(pos.y) * uint(half_size.x) + uint(pos.x)) * 6u + (near_field ? 3u : 0u);
			vec3 add = min(per_pixel * coverage * FIXED_POINT, vec3(4.0e6));
			for (int channel = 0; channel < 3; channel++) {
				atomicAdd(accumulation.value[base + uint(channel)], uint(add[channel] + 0.5));
			}
		}
	}
}

#elif defined(MODE_RESOLVE)

layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_far;
layout(rgba16f, set = 1, binding = 1) uniform restrict writeonly image2D dest_near;
layout(set = 3, binding = 0, std430) restrict buffer Sprites {
	uint count;
	uint padding[3];
	vec4 data[];
}
sprites;
layout(set = 3, binding = 1, std430) restrict buffer Accumulation {
	uint value[];
}
accumulation;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 half_size = ivec2(frame.sizes.zw);
	if (any(greaterThanEqual(pos, half_size))) {
		return;
	}
	uint base = (uint(pos.y) * uint(half_size.x) + uint(pos.x)) * 6u;
	vec3 far_light = vec3(float(accumulation.value[base]), float(accumulation.value[base + 1u]), float(accumulation.value[base + 2u])) / FIXED_POINT;
	vec3 near_light = vec3(float(accumulation.value[base + 3u]), float(accumulation.value[base + 4u]), float(accumulation.value[base + 5u])) / FIXED_POINT;
	imageStore(dest_far, pos, vec4(far_light, 1.0));
	imageStore(dest_near, pos, vec4(near_light, 1.0));
	// Empty again for the next frame.
	for (uint i = 0u; i < 6u; i++) {
		accumulation.value[base + i] = 0u;
	}
	if (pos == ivec2(0)) {
		sprites.count = 0u;
	}
}

#elif defined(MODE_COMPOSITE)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform sampler2D depth_texture;
layout(set = 0, binding = 2) uniform sampler2D far_field;
layout(set = 0, binding = 3) uniform sampler2D near_field;
layout(set = 0, binding = 4) uniform sampler2D far_highlights;
layout(set = 0, binding = 5) uniform sampler2D near_highlights;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 color_size = ivec2(frame.sizes.xy);
	if (any(greaterThanEqual(pos, color_size))) {
		return;
	}

	vec4 center = texelFetch(source_color, pos, 0);
	vec2 uv = (vec2(pos) + 0.5) / frame.sizes.xy;
	float radius = signed_radius(distance_at(depth_texture, uv));

	// A small blur for what is only a little out of focus, where the half resolution fields are too coarse.
	vec3 base = center.rgb;
	float small = min(abs(radius), 2.0);
	if (small > 0.0) {
		vec3 sum = center.rgb;
		for (int i = 0; i < 8; i++) {
			float angle = float(i) * GOLDEN_ANGLE;
			float r = sqrt((float(i) + 0.5) / 8.0) * small;
			sum += textureLod(source_color, (vec2(pos) + 0.5 + vec2(cos(angle), sin(angle)) * r) / frame.sizes.xy, 0.0).rgb;
		}
		base = sum / 9.0;
	}

	vec4 far_color = textureLod(far_field, uv, 0.0);
	float far_amount = smoothstep(1.0, 2.5, radius) * far_color.a;
	base = mix(base, far_color.rgb, far_amount);

	vec4 near_color = textureLod(near_field, uv, 0.0);
	base = mix(base, near_color.rgb, near_color.a);

	// The discs of the highlights: those behind the focus are hidden by what is sharp in front of them, those in front are not.
	if ((frame.config.z & FLAG_HIGHLIGHTS) != 0) {
		base += textureLod(far_highlights, uv, 0.0).rgb * smoothstep(1.0, 2.5, radius);
		base += textureLod(near_highlights, uv, 0.0).rgb;
	}

	imageStore(dest_color, pos, vec4(base, center.a));
}

#elif defined(MODE_COPY)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, ivec2(frame.sizes.xy)))) {
		return;
	}
	imageStore(dest_color, pos, texelFetch(source_color, pos, 0));
}

#endif
