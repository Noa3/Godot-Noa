#[compute]

#version 450

#VERSION_DEFINES

#extension GL_EXT_samplerless_texture_functions : enable

// Light shafts from the sun that follow the real shadow of the sun's shadow map, in two passes.
//  MODE_SHAFTS: at reduced size, march from the camera to the surface (or to the maximum distance in front of the sky),
//               ask the shadow map of the sun at every step, and add up the scattered light with the transmittance of
//               the air. Writes the light (R) and the view depth the ray ended at (G).
//  MODE_APPLY:  upsample the shaft image with weights that follow the depth (so the shafts do not bleed over edges),
//               multiply by the phase function of the direction, and add the result to the colour image.
//
// The shadow data is the one the renderer uploaded for this render: the list of directional lights and the atlas with
// their shadow maps. Both renderers that use compositor effects (Forward+ and Mobile) keep it in the same place.

#define MAX_DIRECTIONAL_LIGHT_DATA_STRUCTS 8

#include "../../servers/rendering/renderer_rd/shaders/light_data_inc.glsl"

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(push_constant, std430) uniform Params {
	ivec2 size; // Size of the image written by this pass.
	ivec2 full_size; // Size of the colour image and depth buffer.
	vec4 ray; // Projection: 1/P00, P02/P00, 1/P11, P12/P11, to turn a screen position into a view direction.
	vec4 sun_view; // Direction to the sun in view space (xyz), number of directional lights (w).
	vec4 shape; // Samples, strength, extinction per meter, largest distance.
	vec4 phase; // Anisotropy, size of a shaft pixel in colour pixels, unused, unused.
	vec4 tint; // Colour of the shafts (rgb).
	vec4 depth; // Entries of the inverse projection that give the view depth: [2][2], [3][2], [2][3], [3][3].
	vec4 scale; // Colour buffer to real colour, real colour to colour buffer (Mobile stores colors scaled down).
}
params;

// The depth a shaft pixel is compared by: the view depth of the surface, or far beyond the largest distance for the sky.
float shaft_depth(float p_depth_buffer) {
	if (p_depth_buffer <= 0.000001) { // Reversed depth: 0 is the far plane, nothing was drawn there.
		return params.shape.w * 4.0;
	}
	float z = params.depth.x * p_depth_buffer + params.depth.y;
	float w = params.depth.z * p_depth_buffer + params.depth.w;
	return abs(z / w);
}

// Henyey-Greenstein, divided by its value toward the sun: 1 looking at the sun, smaller the farther away.
float phase_ratio(float p_cos) {
	float g = params.phase.x;
	float one_minus = 1.0 - g;
	float denominator = max(1.0 + g * g - 2.0 * g * p_cos, 0.0001);
	return pow((one_minus * one_minus) / denominator, 1.5);
}

// Not normalized, the z is -1: a point of the ray at view depth t is at ray * t.
vec3 view_ray(vec2 p_uv) {
	vec2 ndc = p_uv * 2.0 - 1.0;
	return vec3((ndc.x + params.ray.y) * params.ray.x, (ndc.y + params.ray.w) * params.ray.z, -1.0);
}

#if defined(MODE_SHAFTS)

layout(set = 0, binding = 0) uniform texture2D depth_texture;
layout(set = 0, binding = 1) uniform sampler2DShadow directional_shadow_atlas;

layout(set = 0, binding = 2, std140) uniform DirectionalLights {
	DirectionalLightData data[MAX_DIRECTIONAL_LIGHT_DATA_STRUCTS];
}
directional_lights;

layout(rg16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_shafts;

float interleaved_gradient_noise(vec2 p) {
	return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

// The directional light that points where the sun is: the one the shadow map belongs to, or -1.
int find_sun() {
	int best = -1;
	float best_dot = 0.999;
	int count = int(params.sun_view.w + 0.5);
	for (int i = 0; i < MAX_DIRECTIONAL_LIGHT_DATA_STRUCTS; i++) {
		if (i >= count) {
			break;
		}
		float d = dot(normalize(directional_lights.data[i].direction), params.sun_view.xyz);
		if (d > best_dot && directional_lights.data[i].shadow_opacity > 0.001) {
			best_dot = d;
			best = i;
		}
	}
	return best;
}

// How much of the sun reaches this point of the view space: 1 lit, 0 in shadow. The cascade is chosen by the view depth, the
// point is moved toward the light by the bias of the cascade, as for a surface.
float sun_visibility(uint p_light, vec3 p_position) {
	float depth_z = -p_position.z;
	vec3 light_dir = directional_lights.data[p_light].direction;
	vec4 coord;
	if (depth_z < directional_lights.data[p_light].shadow_split_offsets.x) {
		coord = directional_lights.data[p_light].shadow_matrix1 * vec4(p_position + light_dir * directional_lights.data[p_light].shadow_bias.x, 1.0);
	} else if (depth_z < directional_lights.data[p_light].shadow_split_offsets.y) {
		coord = directional_lights.data[p_light].shadow_matrix2 * vec4(p_position + light_dir * directional_lights.data[p_light].shadow_bias.y, 1.0);
	} else if (depth_z < directional_lights.data[p_light].shadow_split_offsets.z) {
		coord = directional_lights.data[p_light].shadow_matrix3 * vec4(p_position + light_dir * directional_lights.data[p_light].shadow_bias.z, 1.0);
	} else {
		coord = directional_lights.data[p_light].shadow_matrix4 * vec4(p_position + light_dir * directional_lights.data[p_light].shadow_bias.w, 1.0);
	}
	coord /= coord.w;
	float shadow = textureProj(directional_shadow_atlas, vec4(coord.xy, coord.z, 1.0));
	shadow = mix(1.0, shadow, directional_lights.data[p_light].shadow_opacity);
	// Beyond the range of the shadow the light is not blocked, as on surfaces (the fade distances are negative view depths).
	return mix(shadow, 1.0, smoothstep(directional_lights.data[p_light].fade_from, directional_lights.data[p_light].fade_to, p_position.z));
}

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	// The shaft pixel looks at the depth in the middle of the pixels it stands for.
	int block = int(params.phase.y + 0.5);
	ivec2 full_pos = min(pos * block + block / 2, params.full_size - 1);
	vec2 uv = (vec2(full_pos) + 0.5) / vec2(params.full_size);
	float d = texelFetch(depth_texture, full_pos, 0).r;
	float end_depth = shaft_depth(d);

	vec3 ray = view_ray(uv);
	float ray_length = length(ray);

	// Looking away from the sun almost nothing is scattered toward the eye: do not march.
	float scatter = 0.0;
	int light = find_sun();
	float cos_theta = dot(ray / ray_length, params.sun_view.xyz);
	if (phase_ratio(cos_theta) > 0.002) {
		float range = min(end_depth, params.shape.w);
		int count = max(int(params.shape.x), 1);
		float step_depth = range / float(count);
		// Light lost by one step, the same everywhere: the steps are equal in length.
		float step_transmittance = exp(-params.shape.z * step_depth * ray_length);
		float step_scatter = 1.0 - step_transmittance;
		// A different start for every pixel hides the steps; the pattern does not move, so it does not flicker. The four pixels
		// of a 2x2 block take a quarter of the step each (ordered), so that the upsample, which blends them, sees all four.
		const float bayer[4] = float[4](0.0, 3.0, 2.0, 1.0);
		float jitter = (bayer[(pos.x & 1) + 2 * (pos.y & 1)] + interleaved_gradient_noise(vec2(pos >> 1))) * 0.25;

		float transmittance = 1.0;
		for (int i = 0; i < count; i++) {
			vec3 position = ray * ((float(i) + jitter) * step_depth);
			float visible = light >= 0 ? sun_visibility(uint(light), position) : 1.0;
			// The light scattered in this step reaches the eye through the air in front of it.
			scatter += transmittance * step_scatter * visible;
			transmittance *= step_transmittance;
		}
	}

	imageStore(dest_shafts, pos, vec4(scatter, end_depth, 0.0, 0.0));
}

#elif defined(MODE_APPLY)

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(set = 0, binding = 1) uniform texture2D source_shafts;
layout(set = 0, binding = 2) uniform texture2D depth_texture;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

void main() {
	ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(pos, params.size))) {
		return;
	}

	vec2 uv = (vec2(pos) + 0.5) / vec2(params.size);
	vec4 color = textureLod(source_color, uv, 0.0);

	vec3 ray = normalize(view_ray(uv));
	float phase = phase_ratio(dot(ray, params.sun_view.xyz));

	float shaft = 0.0;
	if (phase > 0.002) {
		float depth_here = shaft_depth(texelFetch(depth_texture, pos, 0).r);

		// The four shaft pixels around this pixel, weighted by distance and by how close their depth is to the depth here.
		int block = int(params.phase.y + 0.5);
		vec2 low = (vec2(pos) - float(block / 2)) / float(block);
		ivec2 base = ivec2(floor(low));
		vec2 f = low - vec2(base);
		ivec2 low_max = textureSize(source_shafts, 0) - 1;

		float sum = 0.0;
		float weights = 0.0;
		for (int i = 0; i < 4; i++) {
			ivec2 offset = ivec2(i & 1, i >> 1);
			ivec2 p = clamp(base + offset, ivec2(0), low_max);
			vec2 s = texelFetch(source_shafts, p, 0).rg;
			float bilinear = (offset.x == 1 ? f.x : 1.0 - f.x) * (offset.y == 1 ? f.y : 1.0 - f.y);
			float relative = abs(s.g - depth_here) / max(depth_here, 0.5);
			float w = bilinear * max(exp(-relative * 16.0), 0.0001);
			sum += s.r * w;
			weights += w;
		}
		shaft = sum / max(weights, 0.000001);
	}

	color.rgb += params.tint.rgb * (shaft * phase * params.shape.y * params.scale.y);
	imageStore(dest_color, pos, color);
}

#endif
