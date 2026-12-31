#[compute]

#version 450

#VERSION_DEFINES

// Motion blur after McGuire et al., "A Fast and Stable Feature-Preserving Motion Blur" (2012). Passes:
//   PREPARE         velocity buffer and depth -> one texture with the blur vector (in colour pixels) and the distance
//                   in front of the camera; where the buffer has no motion (sky, upscaler "invalid" marker) the camera
//                   motion is derived from the depth buffer and the camera matrices of two frames.
//   TILE_HORIZONTAL / TILE_VERTICAL
//                   the longest blur vector of every tile (tile edge = the longest possible blur vector).
//   NEIGHBOR        the longest vector of the 3x3 tiles around a tile: no pixel is blurred by anything further away.
//   GATHER          samples along that vector; every sample is weighted by whether it is in front of or behind the pixel
//                   and by how far its own blur reaches, so sharp objects keep their edges against a blurred background
//                   and a blurred object spreads over a sharp background.
//   COPY            writes the result back into the colour buffer.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#define FLAG_CAMERA_MOTION (1 << 0)
#define FLAG_OBJECT_MOTION (1 << 1)

// Same layout as PostProcessMotionBlurEffect::FrameData.
layout(set = 2, binding = 0, std140) uniform FrameData {
	mat4 reprojection; // Current clip space to the previous frame's, as the upscalers get it.
	mat4 inv_projection; // For the distance in front of the camera.
	vec4 sizes; // Colour image size, prepared image size.
	vec4 blur; // Blur scale (shutter fraction times intensity), longest blur and shortest blur in colour pixels, unused.
	ivec4 config; // Samples, tile edge, flags, frame number.
}
frame;

// Position of the pixel in the frame before, minus its position now, both as 0..1 texture coordinates.
vec2 derive_camera_velocity(vec2 uv, float depth) {
	vec4 previous_pos_ndc = frame.reprojection * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
	return 0.5 + (previous_pos_ndc.xy / previous_pos_ndc.w) * 0.5 - uv;
}

#if defined(MODE_PREPARE) || defined(MODE_PREPARE_CAMERA)

layout(set = 0, binding = 0) uniform sampler2D depth_texture;
#ifdef MODE_PREPARE
layout(set = 0, binding = 1) uniform sampler2D velocity_texture;
#endif
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_prepared;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 size = ivec2(frame.sizes.zw);
	if (any(greaterThanEqual(pos, size))) {
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) / vec2(size);
	float depth = texelFetch(depth_texture, pos, 0).r;

	vec4 view_pos = frame.inv_projection * vec4(uv * 2.0 - 1.0, depth, 1.0);
	float distance_to_camera = -view_pos.z / view_pos.w;
	if (isnan(distance_to_camera) || isinf(distance_to_camera)) {
		distance_to_camera = 60000.0;
	}
	distance_to_camera = clamp(distance_to_camera, 0.0, 60000.0);

	// What the camera alone does to this pixel.
	vec2 camera_velocity = derive_camera_velocity(uv, depth);
	vec2 velocity = vec2(0.0);
#ifdef MODE_PREPARE
	vec2 buffered = texelFetch(velocity_texture, pos, 0).rg;
	// Pixels nothing was drawn into (the sky) hold zero, and the upscalers' "derive me" marker is -1: both mean "static world".
	bool has_motion = !all(lessThanEqual(buffered, vec2(-1.0))) && !(depth <= 0.0 && all(equal(buffered, vec2(0.0))));
	if (has_motion && (frame.config.z & FLAG_OBJECT_MOTION) != 0) {
		// The buffer holds camera and object motion together; the object's own part is what is left without the camera's.
		velocity = ((frame.config.z & FLAG_CAMERA_MOTION) != 0) ? buffered : buffered - camera_velocity;
	} else if ((frame.config.z & FLAG_CAMERA_MOTION) != 0) {
		velocity = camera_velocity;
	}
#else
	if ((frame.config.z & FLAG_CAMERA_MOTION) != 0) {
		velocity = camera_velocity;
	}
#endif

	// The way the image moves is from the previous position to this one, in colour pixels.
	vec2 blur_vector = -velocity * frame.sizes.xy * frame.blur.x;
	float length_px = length(blur_vector);
	if (isnan(length_px) || isinf(length_px) || length_px < frame.blur.z) {
		blur_vector = vec2(0.0);
	} else if (length_px > frame.blur.y) {
		blur_vector *= frame.blur.y / length_px;
	}
	imageStore(dest_prepared, pos, vec4(blur_vector, distance_to_camera, 0.0));
}

#elif defined(MODE_TILE_HORIZONTAL) || defined(MODE_TILE_VERTICAL) || defined(MODE_NEIGHBOR)

layout(set = 0, binding = 0) uniform sampler2D source_vectors;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_vectors;

// Keeps the longer of two blur vectors.
void keep_longest(vec2 candidate, inout vec2 longest, inout float longest_squared) {
	float candidate_squared = dot(candidate, candidate);
	if (candidate_squared > longest_squared) {
		longest = candidate;
		longest_squared = candidate_squared;
	}
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 dest_size = imageSize(dest_vectors);
	if (any(greaterThanEqual(pos, dest_size))) {
		return;
	}
	ivec2 source_size = textureSize(source_vectors, 0);
	int tile = frame.config.y;

	vec2 longest = vec2(0.0);
	float longest_squared = 0.0;

#if defined(MODE_TILE_HORIZONTAL)
	for (int i = 0; i < tile; i++) {
		int x = pos.x * tile + i;
		if (x < source_size.x) {
			keep_longest(texelFetch(source_vectors, ivec2(x, pos.y), 0).xy, longest, longest_squared);
		}
	}
#elif defined(MODE_TILE_VERTICAL)
	for (int i = 0; i < tile; i++) {
		int y = pos.y * tile + i;
		if (y < source_size.y) {
			keep_longest(texelFetch(source_vectors, ivec2(pos.x, y), 0).xy, longest, longest_squared);
		}
	}
#else
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			ivec2 neighbor = pos + ivec2(x, y);
			if (all(greaterThanEqual(neighbor, ivec2(0))) && all(lessThan(neighbor, source_size))) {
				keep_longest(texelFetch(source_vectors, neighbor, 0).xy, longest, longest_squared);
			}
		}
	}
#endif
	imageStore(dest_vectors, pos, vec4(longest, 0.0, 0.0));
}

#elif defined(MODE_GATHER)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform sampler2D prepared;
layout(set = 0, binding = 2) uniform sampler2D neighbor_max;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

// Blur reach of a sample at the given distance: 1 at the centre, falling to 0 at the end of its blur vector.
float cone(float distance_px, float blur_px) {
	return clamp(1.0 - distance_px / max(blur_px, 0.0001), 0.0, 1.0);
}

// 1 while the sample is inside its blur vector, with a short transition at the end.
float cylinder(float distance_px, float blur_px) {
	return 1.0 - smoothstep(0.95 * blur_px, 1.05 * blur_px, distance_px);
}

// 1 when a is in front of b or level with it, falling to 0 once a is a little behind b.
float in_front(float distance_a, float distance_b) {
	float transition = max(0.05, 0.03 * min(distance_a, distance_b));
	return clamp(1.0 - (distance_a - distance_b) / transition, 0.0, 1.0);
}

// Interleaved gradient noise (Jimenez), a different pattern every frame.
float noise(vec2 pos, int frame_number) {
	return fract(52.9829189 * fract(dot(pos + 5.588238 * float(frame_number % 64), vec2(0.06711056, 0.00583715))));
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	ivec2 color_size = ivec2(frame.sizes.xy);
	if (any(greaterThanEqual(pos, color_size))) {
		return;
	}

	vec4 center = texelFetch(source_color, pos, 0);
	vec2 uv = (vec2(pos) + 0.5) / frame.sizes.xy;
	ivec2 prepared_size = ivec2(frame.sizes.zw);
	ivec2 prepared_pos = clamp(ivec2(uv * frame.sizes.zw), ivec2(0), prepared_size - 1);

	// The longest blur anywhere around this pixel decides how far to look.
	vec2 longest = texelFetch(neighbor_max, prepared_pos / frame.config.y, 0).xy;
	float longest_px = length(longest);
	if (longest_px < frame.blur.z) {
		imageStore(dest_color, pos, center);
		return;
	}

	vec4 own = texelFetch(prepared, prepared_pos, 0);
	float own_px = length(own.xy);
	float samples = float(frame.config.x);
	float jitter = noise(vec2(pos), frame.config.w) - 0.5;

	// The pixel itself counts as much as the samples it would take to cover its own blur.
	float center_weight = samples / (longest_px * max(own_px, 1.0));
	vec3 sum = center.rgb * center_weight;
	float total = center_weight;

	for (int i = 0; i < frame.config.x; i++) {
		float t = (float(i) + 0.5 + jitter) / samples - 0.5;
		vec2 offset = longest * t;
		float distance_px = length(offset);
		vec2 sample_uv = clamp((vec2(pos) + 0.5 + offset) / frame.sizes.xy, vec2(0.0), vec2(1.0));
		ivec2 sample_prepared_pos = clamp(ivec2(sample_uv * frame.sizes.zw), ivec2(0), prepared_size - 1);
		vec4 other = texelFetch(prepared, sample_prepared_pos, 0);
		float other_px = length(other.xy);

		float other_in_front = in_front(other.z, own.z);
		float own_in_front = in_front(own.z, other.z);
		float weight = other_in_front * cone(distance_px, other_px) + own_in_front * cone(distance_px, own_px) + cylinder(distance_px, other_px) * cylinder(distance_px, own_px) * 2.0;
		sum += textureLod(source_color, sample_uv, 0.0).rgb * weight;
		total += weight;
	}

	imageStore(dest_color, pos, vec4(sum / max(total, 0.0001), center.a));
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
