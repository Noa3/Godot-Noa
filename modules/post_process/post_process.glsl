#[compute]

#version 450

#VERSION_DEFINES

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D source_color;
layout(rgba16f, set = 1, binding = 0) uniform restrict writeonly image2D dest_color;

#define FLAG_VIGNETTE (1 << 0)
#define FLAG_CHROMATIC_ABERRATION (1 << 1)
#define FLAG_FILM_GRAIN (1 << 2)

layout(push_constant, std430) uniform Params {
	ivec2 size;
	uint frame;
	uint flags;

	vec4 vignette; // intensity, smoothness, roundness, unused
	vec4 vignette_color; // rgb, unused
	vec4 chromatic_aberration; // intensity, unused...
	vec4 film_grain; // intensity, size, response, unused
	vec4 scale; // colour buffer to real colour, real colour to colour buffer, unused...
}
params;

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

#ifdef MODE_COPY
	imageStore(dest_color, pos, texelFetch(source_color, pos, 0));
#else
	vec2 pixel = 1.0 / vec2(params.size);
	vec2 uv = (vec2(pos) + 0.5) * pixel;
	vec4 color = textureLod(source_color, uv, 0.0);
	color.rgb *= params.scale.x;

	if ((params.flags & FLAG_CHROMATIC_ABERRATION) != 0u) {
		// Red and blue are shifted along the line from the center, green stays in place.
		vec2 offset = (uv - 0.5) * (params.chromatic_aberration.x * 0.03);
		color.r = textureLod(source_color, uv + offset, 0.0).r * params.scale.x;
		color.b = textureLod(source_color, uv - offset, 0.0).b * params.scale.x;
	}

	if ((params.flags & FLAG_VIGNETTE) != 0u) {
		float aspect = float(params.size.x) / float(params.size.y);
		vec2 d = (uv - 0.5) * 2.0;
		d.x *= mix(1.0, aspect, params.vignette.z); // roundness: 1 = circle, 0 = follows the screen shape.
		float r = length(d) / mix(1.0, length(vec2(aspect, 1.0)), params.vignette.z);
		float edge = smoothstep(1.0 - params.vignette.y, 1.0, r * 1.0);
		color.rgb = mix(color.rgb, params.vignette_color.rgb, clamp(edge * params.vignette.x, 0.0, 1.0));
	}

	if ((params.flags & FLAG_FILM_GRAIN) != 0u) {
		uvec2 cell = uvec2(vec2(pos) / max(params.film_grain.y, 1.0));
		float noise = hash21(cell, params.frame) * 2.0 - 1.0;
		float luma = dot(color.rgb, vec3(0.2126, 0.7152, 0.0722));
		float mid = 1.0 - abs(2.0 * clamp(luma, 0.0, 1.0) - 1.0); // strongest in the mid-tones.
		float amount = params.film_grain.x * 0.25 * mix(1.0, mid, params.film_grain.z);
		color.rgb = max(color.rgb + noise * amount, vec3(0.0));
	}

	color.rgb *= params.scale.y;
	imageStore(dest_color, pos, color);
#endif
}
