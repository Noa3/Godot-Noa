/* clang-format off */
#[modes]

// Based on Dual filtering glow as explained in Marius Bjørge presentation at Siggraph 2015 "Bandwidth-Efficient Rendering"

mode_filter = #define MODE_FILTER
mode_downsample = #define MODE_DOWNSAMPLE
mode_upsample = #define MODE_UPSAMPLE
mode_scale = #define MODE_SCALE
mode_blur = #define MODE_BLUR
mode_combine = #define MODE_COMBINE

#[specializations]

USE_MULTIVIEW = false

#[vertex]
layout(location = 0) in vec2 vertex_attrib;

/* clang-format on */

out vec2 uv_interp;

void main() {
	uv_interp = vertex_attrib * 0.5 + 0.5;
	gl_Position = vec4(vertex_attrib, 1.0, 1.0);
}

/* clang-format off */
#[fragment]
/* clang-format on */

#ifdef MODE_FILTER
#ifdef USE_MULTIVIEW
uniform sampler2DArray source_color; // texunit:0
#else
uniform sampler2D source_color; // texunit:0
#endif // USE_MULTIVIEW
uniform float view;
uniform vec2 pixel_size;
uniform float luminance_multiplier;
// What the output is scaled by: luminance_multiplier for the 10 bit glow textures, 1.0 for floating point ones (wide glow).
uniform float output_multiplier;
uniform float glow_bloom;
uniform float glow_hdr_threshold;
uniform float glow_hdr_scale;
uniform float glow_luminance_cap;
// True if the glow is built from linear brightness, like Forward+. The scene is sRGB encoded here; averaging
// encoded values over a wide area and decoding the result makes a small bright spot lose most of its energy, so
// the wide levels of a glow would be almost empty. The composite pass then adds the glow in linear space.
uniform bool linear_glow;
#endif // MODE_FILTER

#ifdef MODE_DOWNSAMPLE
uniform sampler2D source_color; // texunit:0
uniform vec2 pixel_size;
#endif // MODE_DOWNSAMPLE

#ifdef MODE_UPSAMPLE
uniform sampler2D source_color; // texunit:0
uniform vec2 pixel_size;
uniform float upsample_scale;
#endif // MODE_UPSAMPLE

#ifdef MODE_SCALE
uniform sampler2D source_color; // texunit:0
uniform float level_weight;
#endif // MODE_SCALE

#ifdef MODE_COMBINE
uniform sampler2D source_color; // texunit:0
uniform sampler2D next_color; // texunit:1
uniform vec2 pixel_size;
uniform float level_weight;
uniform float upsample_scale;
#endif // MODE_COMBINE

#ifdef MODE_BLUR
uniform sampler2D source_color; // texunit:0
// One texel in the direction of the blur.
uniform vec2 blur_step;
#endif // MODE_BLUR

#ifdef MODE_FILTER
// The polynomial of the scene shaders (within 1 % of the exact curve, and the same one the scene was lit with): a pow() per
// channel and tap would make this pass many times more expensive.
vec3 srgb_to_linear_fast(vec3 c) {
	c = max(c, vec3(0.0));
	return c * (c * (c * vec3(0.305306011) + vec3(0.682171111)) + vec3(0.012522878));
}

#ifdef USE_MULTIVIEW
vec3 filter_tap(vec3 uv) {
#else
vec3 filter_tap(vec2 uv) {
#endif
	vec3 c = textureLod(source_color, uv, 0.0).rgb / luminance_multiplier;
	return linear_glow ? srgb_to_linear_fast(c) : c;
}
#endif // MODE_FILTER

in vec2 uv_interp;

layout(location = 0) out vec4 frag_color;

void main() {
#ifdef MODE_FILTER
	// Note, we read from an image with double resolution, so we average those out
	vec2 half_pixel = pixel_size * 0.5;
#ifdef USE_MULTIVIEW
	vec3 uv = vec3(uv_interp, view);
	vec3 offset_a = vec3(half_pixel, 0.0);
	vec3 offset_b = vec3(half_pixel.x, -half_pixel.y, 0.0);
#else
	vec2 uv = uv_interp;
	vec2 offset_a = half_pixel;
	vec2 offset_b = vec2(half_pixel.x, -half_pixel.y);
#endif // USE_MULTIVIEW
	vec3 color = filter_tap(uv) * 4.0;
	color += filter_tap(uv - offset_a);
	color += filter_tap(uv + offset_a);
	color += filter_tap(uv - offset_b);
	color += filter_tap(uv + offset_b);
	color /= 8.0;

	float max_value = max(color.r, max(color.g, color.b));
	float feedback = max(smoothstep(glow_hdr_threshold, glow_hdr_threshold + glow_hdr_scale, max_value), glow_bloom);

	// With the 10 bit buffer (luminance_multiplier below 1) the glow has to fit into 1.0 / luminance_multiplier, a floating point buffer needs no such limit.
	float cap = glow_luminance_cap;
	if (linear_glow && output_multiplier < 1.0) {
		cap = min(cap, 1.0 / output_multiplier);
	}
	color = min(color * feedback, vec3(cap));

	frag_color = vec4((linear_glow ? output_multiplier : luminance_multiplier) * color, 1.0);
#endif // MODE_FILTER

#ifdef MODE_DOWNSAMPLE
	vec2 half_pixel = pixel_size * 0.5;
	vec4 color = textureLod(source_color, uv_interp, 0.0) * 4.0;
	color += textureLod(source_color, uv_interp - half_pixel, 0.0);
	color += textureLod(source_color, uv_interp + half_pixel, 0.0);
	color += textureLod(source_color, uv_interp - vec2(half_pixel.x, -half_pixel.y), 0.0);
	color += textureLod(source_color, uv_interp + vec2(half_pixel.x, -half_pixel.y), 0.0);
	frag_color = color / 8.0;
#endif // MODE_DOWNSAMPLE

#ifdef MODE_UPSAMPLE
	vec2 half_pixel = pixel_size * 0.5;

	vec4 color = textureLod(source_color, uv_interp + vec2(-half_pixel.x * 2.0, 0.0), 0.0);
	color += textureLod(source_color, uv_interp + vec2(-half_pixel.x, half_pixel.y), 0.0) * 2.0;
	color += textureLod(source_color, uv_interp + vec2(0.0, half_pixel.y * 2.0), 0.0);
	color += textureLod(source_color, uv_interp + vec2(half_pixel.x, half_pixel.y), 0.0) * 2.0;
	color += textureLod(source_color, uv_interp + vec2(half_pixel.x * 2.0, 0.0), 0.0);
	color += textureLod(source_color, uv_interp + vec2(half_pixel.x, -half_pixel.y), 0.0) * 2.0;
	color += textureLod(source_color, uv_interp + vec2(0.0, -half_pixel.y * 2.0), 0.0);
	color += textureLod(source_color, uv_interp + vec2(-half_pixel.x, -half_pixel.y), 0.0) * 2.0;

	frag_color = color / 12.0 * upsample_scale;
#endif // MODE_UPSAMPLE

#ifdef MODE_SCALE
	frag_color = vec4(textureLod(source_color, uv_interp, 0.0).rgb * level_weight, 1.0);
#endif // MODE_SCALE

#ifdef MODE_COMBINE
	// Weighted picture of this level plus the upsampled result of the next smaller one, in a single pass (MODE_SCALE and
	// MODE_UPSAMPLE with blending did the same in two).
	vec2 half_pixel = pixel_size * 0.5;

	vec3 up = textureLod(next_color, uv_interp + vec2(-half_pixel.x * 2.0, 0.0), 0.0).rgb;
	up += textureLod(next_color, uv_interp + vec2(-half_pixel.x, half_pixel.y), 0.0).rgb * 2.0;
	up += textureLod(next_color, uv_interp + vec2(0.0, half_pixel.y * 2.0), 0.0).rgb;
	up += textureLod(next_color, uv_interp + vec2(half_pixel.x, half_pixel.y), 0.0).rgb * 2.0;
	up += textureLod(next_color, uv_interp + vec2(half_pixel.x * 2.0, 0.0), 0.0).rgb;
	up += textureLod(next_color, uv_interp + vec2(half_pixel.x, -half_pixel.y), 0.0).rgb * 2.0;
	up += textureLod(next_color, uv_interp + vec2(0.0, -half_pixel.y * 2.0), 0.0).rgb;
	up += textureLod(next_color, uv_interp + vec2(-half_pixel.x, -half_pixel.y), 0.0).rgb * 2.0;

	vec3 own = level_weight > 0.0 ? textureLod(source_color, uv_interp, 0.0).rgb * level_weight : vec3(0.0);
	frag_color = vec4(own + up / 12.0 * upsample_scale, 1.0);
#endif // MODE_COMBINE

#ifdef MODE_BLUR
	// The 9 tap gaussian of the Forward+ glow (0.2024, 0.1790, 0.1240, 0.0672, 0.0285) with linear filtering: five reads.
	vec3 blurred = textureLod(source_color, uv_interp, 0.0).rgb * 0.2024;
	blurred += (textureLod(source_color, uv_interp + blur_step * 1.409, 0.0).rgb + textureLod(source_color, uv_interp - blur_step * 1.409, 0.0).rgb) * 0.3030;
	blurred += (textureLod(source_color, uv_interp + blur_step * 3.298, 0.0).rgb + textureLod(source_color, uv_interp - blur_step * 3.298, 0.0).rgb) * 0.0957;
	frag_color = vec4(blurred, 1.0);
#endif // MODE_BLUR
}
