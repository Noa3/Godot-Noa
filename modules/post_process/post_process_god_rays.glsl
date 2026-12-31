#[compute]

#version 450

#VERSION_DEFINES

#extension GL_EXT_samplerless_texture_functions : enable

// Light shafts from the sun, in two passes.
//  MODE_SHAFTS: for every pixel of a half-size image, march toward the sun on the screen and add up how much sky
//               near the sun is visible along the way. Whatever stands in front of the sky stops the light.
//  MODE_APPLY:  add the shaft image (upsampled) to the colour image, tinted and faded by the distance to the pixel.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(push_constant, std430) uniform Params {
	ivec2 size; // Size of the image written by this pass.
	ivec2 full_size; // Size of the colour image and depth buffer.
	vec4 ray; // Projection: 1/P00, P02/P00, 1/P11, P12/P11, to turn a screen position into a view direction.
	vec4 sun_view; // Direction to the sun in view space (xyz), and how much the sun faces the camera (w).
	vec4 sun_uv; // Position of the sun on the screen (xy), cos of the spread (z), reach (w).
	vec4 shape; // Samples, strength, fade distance (0 = none), unused.
	vec4 tint; // Colour of the shafts (rgb).
	vec4 depth; // Entries of the inverse projection that give the view depth: [2][2], [3][2], [2][3], [3][3].
	vec4 scale; // Colour buffer to real colour, real colour to colour buffer (Mobile stores colors scaled down).
}
params;

#if defined(MODE_SHAFTS)

layout(set = 0, binding = 0) uniform texture2D depth_texture;
layout(r16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_shafts;

// A direction in the view, as seen from a screen position.
vec3 view_ray(vec2 uv) {
	vec2 ndc = uv * 2.0 - 1.0;
	return normalize(vec3((ndc.x + params.ray.y) * params.ray.x, (ndc.y + params.ray.w) * params.ray.z, -1.0));
}

// How much light comes from the direction of this screen position: 1 at the sun, 0 at the spread angle.
float sky_light(vec2 uv) {
	float c = dot(view_ray(uv), params.sun_view.xyz);
	float x = clamp((c - params.sun_uv.z) / (1.0 - params.sun_uv.z), 0.0, 1.0);
	return x * x;
}

float interleaved_gradient_noise(vec2 p) {
	return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) / vec2(params.size);
	vec2 to_sun = params.sun_uv.xy - uv;
	// The sun is far outside the screen when it is almost sideways to the camera: do not march farther than this.
	to_sun *= params.sun_uv.w;

	int count = int(params.shape.x);
	vec2 step_uv = to_sun / float(count);
	// A different start for every pixel hides the steps; the pattern does not move, so it does not flicker.
	float jitter = interleaved_gradient_noise(vec2(pos));
	vec2 p = uv + step_uv * jitter;

	float sum = 0.0;
	float total = 0.0;
	for (int i = 0; i < count; i++) {
		p += step_uv;
		float t = (float(i) + 0.5) / float(count);
		float weight = 1.0 - t;
		float light = 0.0;
		if (any(lessThan(p, vec2(0.0))) || any(greaterThanEqual(p, vec2(1.0)))) {
			// Beyond the edge of the screen: nothing is known, so the sky is assumed.
			light = sky_light(p);
		} else {
			float d = texelFetch(depth_texture, ivec2(p * vec2(params.full_size)), 0).r;
			if (d <= 0.000001) { // Reversed depth: 0 is the far plane, nothing was drawn there.
				light = sky_light(p);
			}
		}
		sum += light * weight;
		total += weight;
	}

	imageStore(dest_shafts, pos, vec4(sum / max(total, 0.0001) * params.sun_view.w));
}

#elif defined(MODE_APPLY)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform sampler2D source_shafts;
layout(set = 0, binding = 2) uniform texture2D depth_texture;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) / vec2(params.size);
	vec4 color = textureLod(source_color, uv, 0.0);
	float shaft = textureLod(source_shafts, uv, 0.0).r;

	float d = texelFetch(depth_texture, pos, 0).r;
	float fade = 1.0;
	if (params.shape.z > 0.0 && d > 0.000001) {
		// Air in front of a close surface scatters less than the air in front of the horizon.
		float z = params.depth.x * d + params.depth.y;
		float w = params.depth.z * d + params.depth.w;
		float distance_to_pixel = abs(z / w);
		fade = 1.0 - exp(-distance_to_pixel / params.shape.z);
	}

	color.rgb += params.tint.rgb * (shaft * params.shape.y * fade * params.scale.y);
	imageStore(dest_color, pos, color);
}

#endif
