#[versions]

linearize = "#define MODE_LINEARIZE";
temporal = "#define MODE_TEMPORAL";
atrous = "#define MODE_ATROUS";
temporal_stable = "#define MODE_TEMPORAL\n#define STABLE_HISTORY";

#[compute]

#version 450

#VERSION_DEFINES

// Vendor-neutral denoiser for the path tracer (used when DLSS Ray Reconstruction is not active).
// Works on irradiance (color divided by the albedo guides) in two stages, like SVGF:
//   temporal: reproject the accumulated history, reject it where depth or normal disagree, blend, track variance;
//   atrous:   edge-stopping a-trous wavelet filter guided by depth, normal and the luminance variance.
// The last a-trous pass multiplies the albedo back and writes the final image.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0, std140) uniform Matrices {
	mat4 inv_projection;
	mat4 cur_to_prev; // Current view space to previous view space.
}
mats;

layout(push_constant, std430) uniform Params {
	ivec2 size;
	int step_size; // A-trous step: 1, 2, 4, 8.
	int final_pass; // Non-zero: modulate with the albedo and write the output.
	float max_history; // Frames of history at most.
	float luminance_sigma;
	float spatial_strength; // 0 disables the a-trous filter.
	int kernel_radius; // A-trous footprint: 1 (3x3) or 2 (5x5).
}
params;

layout(set = 0, binding = 1) uniform sampler2D depth_tex; // R32F ndc depth, 0 = sky.

#ifdef MODE_LINEARIZE

layout(r32f, set = 0, binding = 6) uniform restrict writeonly image2D out_linear_depth;

void main() {
	ivec2 p = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(p, params.size))) {
		return;
	}
	float d = texelFetch(depth_tex, p, 0).r;
	float z = 0.0;
	if (d > 0.0) {
		vec2 uv = (vec2(p) + 0.5) / vec2(params.size);
		vec4 v = mats.inv_projection * vec4(uv * 2.0 - 1.0, d, 1.0);
		z = length(v.xyz / v.w);
	}
	imageStore(out_linear_depth, p, vec4(z));
}

#else

layout(set = 0, binding = 2) uniform sampler2D normal_rough_tex; // World normal + roughness.
layout(set = 0, binding = 3) uniform sampler2D diffuse_albedo_tex;
layout(set = 0, binding = 4) uniform sampler2D specular_albedo_tex;
layout(set = 0, binding = 5) uniform sampler2D linear_depth_tex; // R32F view-space distance of the current frame, 0 = sky.

#ifdef MODE_TEMPORAL

layout(set = 0, binding = 6) uniform sampler2D color_tex; // Noisy radiance.
layout(set = 0, binding = 7) uniform sampler2D velocity_tex;
layout(set = 0, binding = 8) uniform sampler2D spec_velocity_tex;
layout(set = 0, binding = 9) uniform sampler2D hist_irr_tex; // rgb irradiance, a history length.
layout(set = 0, binding = 10) uniform sampler2D hist_mom_tex; // r mean luminance, g mean luminance squared.
layout(set = 0, binding = 11) uniform sampler2D hist_nrm_tex; // Previous world normal.
layout(set = 0, binding = 12) uniform sampler2D hist_depth_tex; // Previous view-space distance.

layout(rgba16f, set = 0, binding = 13) uniform restrict writeonly image2D out_irr_var; // rgb irradiance, a variance.
layout(rgba16f, set = 0, binding = 14) uniform restrict writeonly image2D out_hist_irr;
layout(rg16f, set = 0, binding = 15) uniform restrict writeonly image2D out_hist_mom;
layout(rgba16f, set = 0, binding = 16) uniform restrict writeonly image2D out_hist_nrm;
layout(r32f, set = 0, binding = 17) uniform restrict writeonly image2D out_hist_depth;

#ifdef STABLE_HISTORY
// A second, short history (about 6 frames) of the irradiance. Where light arrives rarely, one sample per pixel is black
// in most pixels, so a colour box built from the current frame alone is black as well and clamps the long history to
// nothing. The box of the short history around the pixel holds many more samples and is the reference for the long one.
layout(set = 0, binding = 18) uniform sampler2D hist_short_tex;
layout(rgba16f, set = 0, binding = 19) uniform restrict writeonly image2D out_hist_short;
const float SHORT_HISTORY = 6.0;
#endif

#else // MODE_ATROUS

layout(set = 0, binding = 6) uniform sampler2D src_tex; // rgb irradiance, a variance.
layout(set = 0, binding = 7) uniform sampler2D color_tex; // Original noisy radiance, for pixels that are not filtered.
layout(rgba16f, set = 0, binding = 8) uniform restrict writeonly image2D dst_image; // Ping-pong target, or the output on the final pass.

#endif

float luma(vec3 c) {
	return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

bool is_sky(ivec2 p) {
	return texelFetch(linear_depth_tex, p, 0).r <= 0.0;
}

// Divisor that turns radiance into irradiance. Never zero, so metals with no diffuse part still work.
vec3 albedo_at(ivec2 p) {
	return max(texelFetch(diffuse_albedo_tex, p, 0).rgb + texelFetch(specular_albedo_tex, p, 0).rgb, vec3(0.001));
}

vec3 safe(vec3 c) {
	// NaN and Inf from the path tracer must never enter the history.
	if (any(isnan(c)) || any(isinf(c))) {
		return vec3(0.0);
	}
	return c;
}

#ifdef MODE_TEMPORAL

void main() {
	ivec2 p = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(p, params.size))) {
		return;
	}

	vec4 noisy = texelFetch(color_tex, p, 0);
	float z = texelFetch(linear_depth_tex, p, 0).r;
	vec4 nr = texelFetch(normal_rough_tex, p, 0);

	if (z <= 0.0 || dot(nr.xyz, nr.xyz) < 0.25) {
		// Sky and unshaded pixels: nothing to filter, drop their history.
		imageStore(out_irr_var, p, vec4(safe(noisy.rgb), 0.0));
		imageStore(out_hist_irr, p, vec4(0.0));
		imageStore(out_hist_mom, p, vec4(0.0));
		imageStore(out_hist_nrm, p, vec4(0.0));
		imageStore(out_hist_depth, p, vec4(0.0));
#ifdef STABLE_HISTORY
		imageStore(out_hist_short, p, vec4(0.0));
#endif
		return;
	}

	vec3 albedo = albedo_at(p);
	vec3 cur = safe(noisy.rgb) / albedo;
	float cur_l = luma(cur);

	// 3x3 neighbourhood of the current frame: mean and variance of luminance, and a colour box for clamping.
	vec3 sum = vec3(0.0);
	vec3 sum2 = vec3(0.0);
	float lsum = 0.0;
	float lsum2 = 0.0;
	float count = 0.0;
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			ivec2 q = clamp(p + ivec2(x, y), ivec2(0), params.size - 1);
			if (is_sky(q)) {
				continue;
			}
			vec3 c = safe(texelFetch(color_tex, q, 0).rgb) / albedo_at(q);
			sum += c;
			sum2 += c * c;
			float l = luma(c);
			lsum += l;
			lsum2 += l * l;
			count += 1.0;
		}
	}
	count = max(count, 1.0);
	vec3 mean = sum / count;
	vec3 sigma = sqrt(max(sum2 / count - mean * mean, vec3(0.0)));
	float spatial_var = max(lsum2 / count - (lsum / count) * (lsum / count), 0.0);

	// Reproject. Smooth surfaces follow the reflection's motion, rough ones the surface.
	vec2 uv = (vec2(p) + 0.5) / vec2(params.size);
	vec2 mv = texelFetch(velocity_tex, p, 0).rg;
	vec2 smv = texelFetch(spec_velocity_tex, p, 0).rg;
	mv = mix(smv, mv, smoothstep(0.1, 0.3, nr.w));
	vec2 prev_uv = uv + mv;

	// Expected view-space distance of this surface in the previous frame.
	float ndc_depth = texelFetch(depth_tex, p, 0).r;
	vec4 vpos = mats.inv_projection * vec4(uv * 2.0 - 1.0, ndc_depth, 1.0);
	vpos.xyz /= vpos.w;
	float expected_prev_z = length((mats.cur_to_prev * vec4(vpos.xyz, 1.0)).xyz);

	vec2 prev_px = prev_uv * vec2(params.size) - 0.5;
	ivec2 base = ivec2(floor(prev_px));
	vec2 f = prev_px - vec2(base);

	vec3 hist_irr = vec3(0.0);
#ifdef STABLE_HISTORY
	vec3 hist_short = vec3(0.0);
#endif
	vec2 hist_mom = vec2(0.0);
	float hist_len = 0.0;
	float wsum = 0.0;
	for (int i = 0; i < 4; i++) {
		ivec2 o = ivec2(i & 1, i >> 1);
		ivec2 q = base + o;
		if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, params.size))) {
			continue;
		}
		float w = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y);
		vec4 h = texelFetch(hist_irr_tex, q, 0);
		if (h.a < 0.5) {
			continue;
		}
		float pz = texelFetch(hist_depth_tex, q, 0).r;
		vec3 pn = texelFetch(hist_nrm_tex, q, 0).xyz;
		if (abs(pz - expected_prev_z) > 0.03 * expected_prev_z + 0.02) {
			continue;
		}
		if (dot(pn, nr.xyz) < 0.85) {
			continue;
		}
		hist_irr += w * h.rgb;
#ifdef STABLE_HISTORY
		hist_short += w * texelFetch(hist_short_tex, q, 0).rgb;
#endif
		hist_mom += w * texelFetch(hist_mom_tex, q, 0).rg;
		hist_len += w * h.a;
		wsum += w;
	}

	float len = 1.0;
	vec3 irr = cur;
#ifdef STABLE_HISTORY
	vec3 short_irr = cur;
#endif
	vec2 mom = vec2(cur_l, cur_l * cur_l);
	if (wsum > 0.05) {
		hist_irr /= wsum;
#ifdef STABLE_HISTORY
		hist_short /= wsum;
#endif
		hist_mom /= wsum;
		hist_len /= wsum;
		// Stop old history from dragging colour the neighbourhood no longer has (lighting changes).
		if (hist_len >= 4.0) {
#ifdef STABLE_HISTORY
			// Mean and spread of the short history of the 5x5 pixels around this one (the same surface only).
			vec3 ssum = vec3(0.0);
			vec3 ssum2 = vec3(0.0);
			float scount = 0.0;
			ivec2 pbase = ivec2(floor(prev_px + 0.5));
			for (int y = -2; y <= 2; y++) {
				for (int x = -2; x <= 2; x++) {
					ivec2 q = pbase + ivec2(x, y);
					if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, params.size))) {
						continue;
					}
					if (texelFetch(hist_irr_tex, q, 0).a < 0.5) {
						continue;
					}
					float qz = texelFetch(hist_depth_tex, q, 0).r;
					if (abs(qz - expected_prev_z) > 0.03 * expected_prev_z + 0.02 || dot(texelFetch(hist_nrm_tex, q, 0).xyz, nr.xyz) < 0.85) {
						continue;
					}
					vec3 sc = texelFetch(hist_short_tex, q, 0).rgb;
					ssum += sc;
					ssum2 += sc * sc;
					scount += 1.0;
				}
			}
			if (scount >= 6.0) {
				vec3 smean = ssum / scount;
				vec3 ssigma = sqrt(max(ssum2 / scount - smean * smean, vec3(0.0)));
				hist_irr = clamp(hist_irr, smean - 3.0 * ssigma - 0.05 * smean, smean + 3.0 * ssigma + 0.05 * smean + 1e-4);
			}
#else
			hist_irr = clamp(hist_irr, mean - 3.0 * sigma - 0.01, mean + 3.0 * sigma + 0.01);
#endif
		}
		// A change the geometry does not explain (a moving shadow, a light that turned on): when this frame's
		// luminance is far outside what the history and the neighbourhood predict, trust the history less.
		float hist_l = hist_mom.x;
		float hist_var = max(hist_mom.y - hist_mom.x * hist_mom.x, 0.0);
		float deviation = abs(cur_l - hist_l) / (sqrt(max(hist_var, spatial_var)) + 0.05 * hist_l + 1e-3);
		hist_len = mix(hist_len, 1.0, clamp((deviation - 3.0) / 3.0, 0.0, 1.0));
		len = min(hist_len, params.max_history - 1.0) + 1.0;
		float alpha = 1.0 / len;
		irr = mix(hist_irr, cur, alpha);
		mom = mix(hist_mom, mom, alpha);
#ifdef STABLE_HISTORY
		short_irr = mix(hist_short, cur, 1.0 / (min(hist_len, SHORT_HISTORY - 1.0) + 1.0));
#endif
	}

	float var_temporal = max(mom.y - mom.x * mom.x, 0.0);
	// Short history has no usable temporal variance yet.
	float variance = len < 4.0 ? max(spatial_var, var_temporal) : var_temporal;

	imageStore(out_irr_var, p, vec4(irr, variance));
	imageStore(out_hist_irr, p, vec4(irr, len));
	imageStore(out_hist_mom, p, vec4(mom, 0.0, 0.0));
	imageStore(out_hist_nrm, p, vec4(nr.xyz, nr.w));
	imageStore(out_hist_depth, p, vec4(z));
#ifdef STABLE_HISTORY
	imageStore(out_hist_short, p, vec4(short_irr, 1.0));
#endif
}

#else // MODE_ATROUS

void main() {
	ivec2 p = ivec2(gl_GlobalInvocationID.xy);
	if (any(greaterThanEqual(p, params.size))) {
		return;
	}

	vec4 center = texelFetch(src_tex, p, 0);
	float z = texelFetch(linear_depth_tex, p, 0).r;
	vec4 nr = texelFetch(normal_rough_tex, p, 0);

	if (z <= 0.0) {
		// Sky: the temporal pass stored the radiance as is.
		if (params.final_pass != 0) {
			imageStore(dst_image, p, vec4(center.rgb, 1.0));
		} else {
			imageStore(dst_image, p, center);
		}
		return;
	}

	vec3 result = center.rgb;
	float result_var = center.a;

	// Mirrors keep the temporal result: filtering them would blur the reflection.
	if (params.spatial_strength > 0.0 && nr.w > 0.08) {
		float l_c = luma(center.rgb);
		// Variance of the centre pixel, smoothed over 3x3 so that single pixels do not stop the filter.
		float var_c = 0.0;
		float vw = 0.0;
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				ivec2 q = clamp(p + ivec2(x, y), ivec2(0), params.size - 1);
				float k = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
				var_c += k * texelFetch(src_tex, q, 0).a;
				vw += k;
			}
		}
		var_c /= vw;
		float l_denom = params.luminance_sigma * sqrt(max(var_c, 0.0)) + 1e-4;

		// Screen-space depth gradient for the edge stopping.
		float zx = texelFetch(linear_depth_tex, clamp(p + ivec2(1, 0), ivec2(0), params.size - 1), 0).r - texelFetch(linear_depth_tex, clamp(p - ivec2(1, 0), ivec2(0), params.size - 1), 0).r;
		float zy = texelFetch(linear_depth_tex, clamp(p + ivec2(0, 1), ivec2(0), params.size - 1), 0).r - texelFetch(linear_depth_tex, clamp(p - ivec2(0, 1), ivec2(0), params.size - 1), 0).r;
		vec2 zgrad = 0.5 * vec2(zx, zy);

		// B3 spline: 5 taps for radius 2, the 3 tap binomial for radius 1.
		const float kernel5[3] = float[](3.0 / 8.0, 1.0 / 4.0, 1.0 / 16.0);
		const float kernel3[3] = float[](1.0 / 2.0, 1.0 / 4.0, 0.0);
		const int radius = params.kernel_radius;
		const float k0 = radius == 1 ? kernel3[0] : kernel5[0];
		vec3 sum = center.rgb * k0 * k0;
		float var_sum = center.a * k0 * k0;
		float wsum = k0 * k0;
		for (int y = -radius; y <= radius; y++) {
			for (int x = -radius; x <= radius; x++) {
				if (x == 0 && y == 0) {
					continue;
				}
				ivec2 off = ivec2(x, y) * params.step_size;
				ivec2 q = p + off;
				if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, params.size))) {
					continue;
				}
				float zq = texelFetch(linear_depth_tex, q, 0).r;
				if (zq <= 0.0) {
					continue;
				}
				vec4 s = texelFetch(src_tex, q, 0);
				vec3 nq = texelFetch(normal_rough_tex, q, 0).xyz;

				float w_n = pow(max(dot(nr.xyz, nq), 0.0), 64.0);
				float w_z = exp(-abs(z - zq) / (abs(dot(zgrad, vec2(off))) * 3.0 + 0.003 * z + 1e-4));
				float w_l = exp(-abs(l_c - luma(s.rgb)) / l_denom);
				float kx = radius == 1 ? kernel3[abs(x)] : kernel5[abs(x)];
				float ky = radius == 1 ? kernel3[abs(y)] : kernel5[abs(y)];
				float w = kx * ky * w_n * w_z * w_l;
				sum += w * s.rgb;
				var_sum += w * w * s.a;
				wsum += w;
			}
		}
		result = mix(center.rgb, sum / wsum, params.spatial_strength);
		result_var = var_sum / (wsum * wsum);
	}

	if (params.final_pass != 0) {
		vec4 noisy = texelFetch(color_tex, p, 0);
		imageStore(dst_image, p, vec4(result * albedo_at(p), noisy.a));
	} else {
		imageStore(dst_image, p, vec4(result, result_var));
	}
}

#endif

#endif // MODE_LINEARIZE
