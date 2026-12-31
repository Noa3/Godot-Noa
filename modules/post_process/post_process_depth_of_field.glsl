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
//   COMPOSITE        full resolution: a small blur for the slightly out of focus, the far field laid over the sharp image, the near
//                    field laid over that.
//   COPY             writes the result back into the colour buffer.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#define FLAG_RANGE_MODE (1 << 0)

#define GOLDEN_ANGLE 2.39996323

// Same layout as PostProcessDepthOfFieldEffect::FrameData.
layout(set = 2, binding = 0, std140) uniform FrameData {
	mat4 inv_projection; // For the distance in front of the camera.
	vec4 sizes; // Colour image size, half resolution size.
	vec4 lens; // Physical: blur radius in colour pixels where |distance - focus| / distance is 1, focus distance in meters. Range: largest radius.
	vec4 ranges; // Range mode: far blur starts, far blur is full, near blur starts (nearer than this), near blur is full.
	vec4 limits; // Largest blur radius in colour pixels, intensity, smallest radius that is worth blurring, unused.
	ivec4 config; // Samples per field, tile edge (half resolution pixels), flags, unused.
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
		float weight = 1.0 / (1.0 + max(max(color.r, color.g), color.b));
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
				offset = vec2(cos(angle), sin(angle)) * r;
			}
			vec4 s = textureLod(half_color, (half_pixel + offset) / vec2(half_size), 0.0);
			float radius = max(s.a, 0.0);
			if (radius > own_far) {
				radius = min(radius, 2.0 * own_far + 1.0);
			}
			float coverage = clamp(radius - length(offset) + 1.0, 0.0, 1.0) * step(min_radius, s.a);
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
				offset = vec2(cos(angle), sin(angle)) * r;
			}
			vec4 s = textureLod(half_color, (half_pixel + offset) / vec2(half_size), 0.0);
			float radius = max(-s.a, 0.0);
			float coverage = clamp(radius - length(offset) + 1.0, 0.0, 1.0) * step(min_radius, -s.a);
			color_sum += s.rgb * coverage;
			coverage_sum += coverage;
		}
		if (coverage_sum > 0.0) {
			near_result = vec4(color_sum / coverage_sum, clamp(coverage_sum / float(samples + 1), 0.0, 1.0));
		}
	}
	imageStore(dest_near, pos, near_result);
}

#elif defined(MODE_COMPOSITE)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform sampler2D depth_texture;
layout(set = 0, binding = 2) uniform sampler2D far_field;
layout(set = 0, binding = 3) uniform sampler2D near_field;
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
