/* clang-format off */
#[vertex]

#version 450

#VERSION_DEFINES

layout(location = 0) out vec2 uv_interp;
/* clang-format on */

void main() {
	// One triangle that covers the screen. Written with branches: indexing a constant array trips a driver bug on some
	// Mali GPUs (see blur_raster.glsl).
	vec2 vertex_base;
	if (gl_VertexIndex == 0) {
		vertex_base = vec2(-1.0, -1.0);
	} else if (gl_VertexIndex == 1) {
		vertex_base = vec2(-1.0, 3.0);
	} else {
		vertex_base = vec2(3.0, -1.0);
	}
	gl_Position = vec4(vertex_base, 0.0, 1.0);
	uv_interp = vertex_base * 0.5 + 0.5;
}

/* clang-format off */
#[fragment]

#version 450

#VERSION_DEFINES

#extension GL_EXT_samplerless_texture_functions : enable

layout(location = 0) in vec2 uv_interp;
/* clang-format on */

// Adds the light shafts to the colour image by additive blending: the image is not read and not copied, and pixels without
// light are not touched.
//  MODE_SCREEN: the shafts of the screen-space version (one value per pixel of a half-size image), upsampled bilinearly.
//  MODE_SHADOW: the shafts of the shadow-map version (light and depth per pixel of a reduced image), upsampled with weights
//               that follow the depth, multiplied by the phase function of the direction.

layout(location = 0) out vec4 frag_color;

#if defined(MODE_SCREEN)

layout(push_constant, std430) uniform Params {
	ivec2 size;
	ivec2 full_size; // Size of the colour image and depth buffer.
	vec4 ray;
	vec4 sun_view;
	vec4 sun_uv;
	vec4 shape; // Samples, strength, fade distance (0 = none), unused.
	vec4 tint; // Colour of the shafts (rgb).
	vec4 depth; // Entries of the inverse projection that give the view depth: [2][2], [3][2], [2][3], [3][3].
	vec4 scale; // Colour buffer to real colour, real colour to colour buffer (Mobile stores colors scaled down).
}
params;

layout(set = 0, binding = 0) uniform sampler2D source_shafts;
layout(set = 0, binding = 1) uniform texture2D depth_texture;

void main() {
	vec2 uv = uv_interp;
	float shaft = textureLod(source_shafts, uv, 0.0).r;

	float d = texelFetch(depth_texture, ivec2(gl_FragCoord.xy), 0).r;
	float fade = 1.0;
	if (params.shape.z > 0.0 && d > 0.000001) {
		// Air in front of a close surface scatters less than the air in front of the horizon.
		float z = params.depth.x * d + params.depth.y;
		float w = params.depth.z * d + params.depth.w;
		float distance_to_pixel = abs(z / w);
		fade = 1.0 - exp(-distance_to_pixel / params.shape.z);
	}

	vec3 light = params.tint.rgb * (shaft * params.shape.y * fade * params.scale.y);
	if (max(light.r, max(light.g, light.b)) <= 0.0) {
		discard;
	}
	frag_color = vec4(light, 0.0);
}

#elif defined(MODE_SHADOW)

layout(push_constant, std430) uniform Params {
	ivec2 size;
	ivec2 full_size;
	vec4 ray; // Projection: 1/P00, P02/P00, 1/P11, P12/P11, to turn a screen position into a view direction.
	vec4 sun_view; // Direction to the sun in view space (xyz), number of directional lights (w).
	vec4 shape; // Samples, strength, extinction per meter, largest distance.
	vec4 phase; // Anisotropy, size of a shaft pixel in colour pixels, share of light scattered evenly, shift of the noise.
	vec4 tint; // Colour of the shafts (rgb).
	vec4 depth; // Entries of the inverse projection that give the view depth: [2][2], [3][2], [2][3], [3][3].
	vec4 scale; // Colour buffer to real colour, real colour to colour buffer (Mobile stores colors scaled down).
}
params;

layout(set = 0, binding = 0) uniform texture2D source_shafts;
layout(set = 0, binding = 1) uniform texture2D depth_texture;

#include "post_process_god_rays_shadow_inc.glsl"

void main() {
	ivec2 pos = ivec2(gl_FragCoord.xy);
	vec2 uv = uv_interp;

	vec3 ray = normalize(view_ray(uv));
	float phase = phase_ratio(dot(ray, params.sun_view.xyz));

	float depth_here = shaft_depth(texelFetch(depth_texture, pos, 0).r);

	// The four nearest shaft pixels, weighted by distance and by how close their depth is to the depth here. The shaft image
	// is already smoothed, this only has to keep the edges.
	int block = int(params.phase.y + 0.5);
	vec2 low = (vec2(pos) - float(block / 2)) / float(block);
	ivec2 base = ivec2(floor(low));
	vec2 f = low - vec2(base);
	ivec2 low_max = textureSize(source_shafts, 0) - 1;

	float sum = 0.0;
	float weights = 0.0;
	for (int i = 0; i < 4; i++) {
		ivec2 offset = ivec2(i & 1, i >> 1);
		vec2 s = texelFetch(source_shafts, clamp(base + offset, ivec2(0), low_max), 0).rg;
		float bilinear = (offset.x == 1 ? f.x : 1.0 - f.x) * (offset.y == 1 ? f.y : 1.0 - f.y);
		float relative = abs(s.g - depth_here) / max(depth_here, 0.5);
		float w = bilinear * max(exp(-relative * 16.0), 0.0001);
		sum += s.r * w;
		weights += w;
	}
	float shaft = sum / max(weights, 0.000001);

	vec3 light = params.tint.rgb * (shaft * phase * params.shape.y * params.scale.y);
	if (max(light.r, max(light.g, light.b)) <= 0.00005) {
		discard;
	}
	frag_color = vec4(light, 0.0);
}

#endif
