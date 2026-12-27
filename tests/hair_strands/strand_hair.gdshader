// Godot-Noa: shader of StrandHairMaterial (hair and fur as thin ribbons or cards, strand based lighting).
shader_type spatial;
render_mode cull_disabled, diffuse_lambert, specular_disabled, blend_mix, depth_draw_never, rt_strand_hair;

group_uniforms colour;
uniform vec4 hair_color : source_color = vec4(0.45, 0.30, 0.18, 1.0);
uniform bool use_vertex_color = true;
uniform vec4 root_color : source_color = vec4(1.0, 1.0, 1.0, 1.0);
uniform float root_length : hint_range(0.0, 1.0, 0.01) = 0.35;
uniform float root_darkening : hint_range(0.0, 1.0, 0.01) = 0.35;

group_uniforms strand_lighting;
uniform float primary_roughness : hint_range(0.05, 1.0, 0.01) = 0.3;
uniform float cuticle_tilt_degrees : hint_range(0.0, 10.0, 0.1) = 3.0;
uniform float primary_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float transmission_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float secondary_strength : hint_range(0.0, 4.0, 0.01) = 1.0;
uniform float diffuse_strength : hint_range(0.0, 2.0, 0.01) = 1.0;
uniform float scatter : hint_range(0.0, 1.0, 0.01) = 0.5;
// How much the soft body follows the ribbon's normal. 0: a strand gets the same diffuse light from every side, like a free cylinder (the old
// look). 1: like a flat surface, light that comes from behind the ribbon (the side that faces away from the light) does not reach it. In a
// hair mass the strands on the far side of the light are buried in the hair and in the head, which the direction-free occlusion cannot know.
uniform float diffuse_facing : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float shadow_leak : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms strand_variation;
// Every strand gets its own brightness and highlight position (from UV.x, which the mesh keeps constant per strand), so that
// neighboring strands do not all shine alike.
uniform float strand_variation : hint_range(0.0, 1.0, 0.01) = 0.0;
// Occlusion baked into COLOR.a (1 = open, 0 = buried in the hair), for example from the strand density around each vertex.
// It darkens all strand lighting and the ambient light; real strand shadows are far too fine for a shadow map.
uniform float occlusion_strength : hint_range(0.0, 1.0, 0.01) = 0.0;
uniform float occlusion_power : hint_range(0.5, 4.0, 0.05) = 1.5;
// Light hair is a see-through medium: the light that the strands in front take away from the direct light is scattered on to the strands
// behind them (forward scattering and bounces between neighbors, the "multiple scattering" of dual scattering hair models). 0 darkens
// the buried strands by the same factor for every hair colour (the old look); 1 lets the occlusion fade with the hair's scattering
// albedo: white hair hardly darkens, dark hair darkens as before, and no strand ever gets more light than an unoccluded one.
uniform float multiple_scattering : hint_range(0.0, 1.0, 0.01) = 0.0;

group_uniforms strand_shape;
uniform float strand_width = 0.00028;
uniform float tip_width_scale : hint_range(0.0, 1.0, 0.01) = 0.1;
uniform float min_width_pixels : hint_range(0.0, 4.0, 0.05) = 0.0;
uniform bool tip_at_v_one = true;

varying vec3 strand_tangent_view;
varying float strand_t;
varying float strand_coverage;
varying float strand_id;
varying float strand_occlusion;
varying vec3 strand_transmit;

void vertex() {
	float t = tip_at_v_one ? UV.y : 1.0 - UV.y;
	strand_t = t;
	strand_coverage = 1.0;
	strand_id = UV.x;
	strand_occlusion = 1.0;
	if (occlusion_strength > 0.0) {
		strand_occlusion = pow(clamp(mix(1.0, COLOR.a, occlusion_strength), 0.0, 1.0), occlusion_power);
	}
	if (min_width_pixels > 0.0) {
		// Ribbons thinner than min_width_pixels are widened to it and made see-through by the same ratio, so that the strand keeps
		// its coverage (its mean brightness) but no longer breaks up into single pixels. Needs TANGENT = strand direction (model space) and UV2.x = +1 on the ribbon side that lies in the direction of cross(TANGENT, NORMAL), -1 on the other.
		float depth = PROJECTION_MATRIX[2][3] != 0.0 ? max(-(MODELVIEW_MATRIX * vec4(VERTEX, 1.0)).z, 0.0001) : 1.0;
		float world_per_pixel = 2.0 * depth / (abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y);
		if (PROJECTION_MATRIX[2][3] == 0.0) {
			world_per_pixel = 2.0 / (abs(PROJECTION_MATRIX[1][1]) * VIEWPORT_SIZE.y);
		}
		float model_scale = length(MODEL_MATRIX[0].xyz);
		float want_half = 0.5 * min_width_pixels * world_per_pixel / model_scale;
		float have_half = 0.5 * strand_width * mix(1.0, tip_width_scale, t);
		if (have_half < want_half) {
			vec3 w = normalize(cross(normalize(TANGENT), NORMAL));
			VERTEX += w * UV2.x * (want_half - have_half);
			strand_coverage = have_half / want_half;
		}
	}
}

void fragment() {
	// Strand direction in view space: the ribbons' V runs along the strand, so the direction is across the iso lines of V inside the ribbon plane.
	vec3 dpdx = dFdx(VERTEX);
	vec3 dpdy = dFdy(VERTEX);
	float dvdx = dFdx(UV.y);
	float dvdy = dFdy(UV.y);
	vec3 across = dpdx * dvdy - dpdy * dvdx;
	vec3 face = cross(dpdx, dpdy);
	vec3 tangent = cross(face, across);
	if (dot(tangent, dpdx * dvdx + dpdy * dvdy) < 0.0) {
		tangent = -tangent;
	}
	if (!tip_at_v_one) {
		tangent = -tangent;
	}
	float tl = length(tangent);
	strand_tangent_view = tl > 1e-20 ? tangent / tl : normalize(cross(NORMAL, vec3(0.0, 1.0, 0.0)) + vec3(1e-4));

	vec3 base = hair_color.rgb;
	if (use_vertex_color) {
		base *= COLOR.rgb;
	}
	float root = 1.0 - smoothstep(0.0, max(root_length, 0.001), strand_t);
	base *= mix(vec3(1.0), root_color.rgb, root * root_darkening);
	if (strand_variation > 0.0) {
		float strand_brightness = mix(1.0, 0.35 + 1.3 * fract(strand_id * 91.7 + 0.31), strand_variation);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		// Compatibility reads ALBEDO as sRGB: a factor on it acts as factor^2.2 in linear light. Take the factor to 1/2.2 so that the
		// strand brightness varies by the same amount as in Forward+ and Mobile.
		strand_brightness = pow(strand_brightness, 1.0 / 2.2);
#endif
		base *= strand_brightness;
	}
	ALBEDO = base;
	// Light that reaches a buried strand: the occlusion lifted by the hair's scattering albedo. occlusion^(1 - ms * w(albedo)) is the occlusion
	// itself for dark hair (w = 0 below an albedo of 0.05), and one for light hair at multiple_scattering = 1 (w = 1 from an albedo of 0.6).
	// It never exceeds one, so a strand never gets more light than an unoccluded one: the term cannot add energy.
	strand_transmit = vec3(strand_occlusion);
	if (multiple_scattering > 0.0 && strand_occlusion < 1.0) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
		// Compatibility works with the sRGB value of the albedo; one exponent from its luminance is enough there.
		float albedo_lin = dot(pow(clamp(base, vec3(0.0), vec3(1.0)), vec3(2.2)), vec3(0.2126, 0.7152, 0.0722));
		strand_transmit = vec3(pow(max(strand_occlusion, 1e-4), 1.0 - multiple_scattering * smoothstep(0.05, 0.6, albedo_lin)));
#else
		vec3 albedo_lin = clamp(base, vec3(0.0), vec3(1.0));
		strand_transmit = pow(vec3(max(strand_occlusion, 1e-4)), vec3(1.0) - multiple_scattering * smoothstep(vec3(0.05), vec3(0.6), albedo_lin));
#endif
	}
	AO = dot(strand_transmit, vec3(1.0 / 3.0));
	AO_LIGHT_AFFECT = 0.0;
	ROUGHNESS = 1.0;
	SPECULAR = 0.0;
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// Compatibility blends in sRGB (its output is sRGB), where a coverage of 0.2 would give about 0.03 in linear light. A power of 1/1.6 on
	// the alpha brings it back close to the linear coverage: 1/2.2 would be exact for one layer, but strands overlap, and 1/1.6 keeps the
	// mean within about 15 % for sparse and dense hair alike.
	ALPHA = pow(strand_coverage, 1.0 / 1.6);
#else
	ALPHA = strand_coverage;
#endif
}

float gaussian(float width, float x) {
	return exp(-0.5 * x * x / (width * width)) / (width * 2.5066283);
}

float schlick(float f0, float c) {
	float m = 1.0 - clamp(c, 0.0, 1.0);
	float m2 = m * m;
	return f0 + (1.0 - f0) * m2 * m2 * m;
}

void light() {
	vec3 T = normalize(strand_tangent_view);
	vec3 L = normalize(LIGHT);
	vec3 V = normalize(VIEW);
	float sin_i = clamp(dot(L, T), -1.0, 1.0);
	float sin_o = clamp(dot(V, T), -1.0, 1.0);
	float theta_i = asin(sin_i);
	float theta_o = asin(sin_o);
	float theta_h = 0.5 * (theta_i + theta_o);
	float cos_d = cos(0.5 * (theta_i - theta_o));
	vec3 lp = L - T * sin_i;
	vec3 vp = V - T * sin_o;
	float cos_phi = dot(lp, vp) / max(length(lp) * length(vp), 1e-6);
	float cos_half_phi = sqrt(max(0.5 + 0.5 * cos_phi, 0.0));

	float atten = shadow_leak > 0.0 ? mix(ATTENUATION, 1.0, shadow_leak) : ATTENUATION;
	// Area lights call light() only because of the LIGHT_AREA_* built-ins used here. The lobes are evaluated towards the light's center, like
	// for a point light, with the light's radiance times its solid angle as the intensity. The longitudinal lobes are widened by the light's
	// angular size (a light spanning delta radians moves theta_h by about delta / 8), which is what averaging the lobes over the light gives.
	float light_scale = LIGHT_IS_AREA ? LIGHT_AREA_SOLID_ANGLE : 1.0;
	float area_sigma = LIGHT_IS_AREA ? 0.25 * sqrt(LIGHT_AREA_SOLID_ANGLE / PI) : 0.0;
	float cos_i = sqrt(max(1.0 - sin_i * sin_i, 0.0)); // light across the strand

	// Longitudinal widths and shifts: R is the shifted primary highlight, TT passes through the strand, TRT is the tinted secondary highlight.
	float beta = mix(0.035, 0.35, primary_roughness);
	float alpha = radians(cuticle_tilt_degrees);
	if (strand_variation > 0.0) {
		// Each strand tilts its cuticle a little differently, which moves its highlight along the strand.
		alpha *= 1.0 + 1.2 * strand_variation * (fract(strand_id * 53.3 + 0.77) - 0.5);
	}
	float sigma2 = area_sigma * area_sigma;
	float m_r = gaussian(sqrt(beta * beta + sigma2), theta_h + 2.0 * alpha);
	float m_tt = gaussian(sqrt(0.25 * beta * beta + sigma2), theta_h - alpha);
	float m_trt = gaussian(sqrt(4.0 * beta * beta + sigma2), theta_h - 4.0 * alpha);

	// Azimuth: closed form fits of the Marschner terms (Karis 2016).
	float n_r = 0.25 * cos_half_phi;
	float n_tt = exp(-3.65 * cos_phi - 3.98);
	float n_trt = exp(17.0 * cos_phi - 16.78);

	float f_r = schlick(0.0465, cos_d * cos_half_phi);
	vec3 trans = pow(max(ALBEDO, vec3(0.002)), vec3(0.8 / max(cos_d, 0.2)));
	float f_in = schlick(0.0465, cos_d * 0.5);
	vec3 a_tt = trans * (1.0 - f_r) * (1.0 - f_r);
	vec3 a_trt = trans * trans * (1.0 - f_r) * (1.0 - f_r) * f_in;

	float inv_cos2 = 1.0 / max(cos_d * cos_d, 0.05);
	vec3 spec = vec3(f_r * m_r * n_r * primary_strength * 4.0);
	spec += a_tt * m_tt * n_tt * transmission_strength;
	spec += a_trt * m_trt * n_trt * secondary_strength;
	spec *= inv_cos2 * cos_i;
	// The light that reaches a buried strand is the open light times strand_transmit (the plain occlusion unless multiple_scattering lifts it);
	// all lobes and the soft body see the same light.
	SPECULAR_LIGHT += spec * LIGHT_COLOR * atten * strand_transmit * light_scale / PI;

	// Soft body of the hair (multiple scattering between strands): Kajiya-Kay term lifted towards 1 by `scatter`, wrapped a little around the strand.
	float kk = mix(cos_i, 1.0, scatter);
	float facing = 1.0;
	if (diffuse_facing > 0.0) {
		// A ribbon has two sides: the normal that counts is the one that faces the viewer, whichever way the mesh's winding turns NORMAL.
		vec3 n = normalize(NORMAL);
		n = dot(n, V) < 0.0 ? -n : n;
		facing = mix(1.0, clamp((dot(n, L) + 0.25) / 1.25, 0.0, 1.0), diffuse_facing);
	}
	DIFFUSE_LIGHT += diffuse_strength * kk * facing * LIGHT_COLOR * atten * strand_transmit * light_scale / PI;
}
