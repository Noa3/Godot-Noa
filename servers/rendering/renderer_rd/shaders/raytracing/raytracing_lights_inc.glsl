// Light sampling and Next Event Estimation (NEE) for raytracing.
// Requires: raytracing_inc.glsl, brdf_inc.glsl, tlas at binding 1, payload at location 0, bindless_textures[].
// Note: raytracing_shadow_query_inc.glsl requires GL_EXT_ray_query.

// ============================================================================
// Light Types and Constants
// ============================================================================

#define RT_LIGHT_TYPE_OMNI 0 // Point light with radius (soft shadows)
#define RT_LIGHT_TYPE_DIRECTIONAL 1 // Sun/moon with angular size
#define RT_LIGHT_TYPE_AREA 2 // Rectangular area light, one-sided, emits towards local -Z
#define RT_LIGHT_TYPE_SPOT 3 // Spot light with cone falloff

// Reservoir sampling batch size for stochastic light selection.
#ifndef RT_LIGHT_RESERVOIR_SIZE
#define RT_LIGHT_RESERVOIR_SIZE 16
#endif

// ============================================================================
// Light Data (matches C++ RT_LightData, 64 bytes, std430)
// ============================================================================

#define RT_LIGHT_NO_PROJECTOR 0u // Bindless default white texture.

// Bitfield words of C++ RT_LightData; see it for the layout. Positional-only fields are zero for directional lights.
struct RTLightPacked {
	vec3 position; // World pos (omni/spot) or normalized direction (directional).
	float range; // Omni/spot range, 0 = infinite.
	uint emission_rg; // fp16 r, g.
	uint emission_b_radius; // fp16 b, radius.
	uint energy; // fp16 specular, indirect.
	uint masks; // cull_mask : 20, type : 2, unused : 2, shadow_ray_mask : 8.
	uint attenuation_shadow; // fp16 attenuation, shadow opacity.
	uint spot; // fp16 1 - cos(spot angle), 1 / spot attenuation; for area lights the width and height in metres.
	uint orientation_xy; // snorm16 quaternion x, y.
	uint orientation_zw; // snorm16 quaternion z, w.
	uint projector_texture; // index : 24, unused : 8.
	uint id; // Stable 18-bit light identifier (C++ rt_light_id()).
	uint reserved1;
	uint reserved2;
};

struct RTLightData {
	vec3 position; // World pos (omni/spot) or direction (directional).
	uint type; // RT_LIGHT_TYPE_*.
	vec3 emission; // HDR emission color (color * energy).
	float radius; // Light size (omni/spot) or angular radius (directional).
	float attenuation; // Attenuation exponent (2=inverse-square, 1=linear).
	float inv_max_range; // 1/range (-1 = infinite).
	float max_range_squared; // range^2 (0 = infinite).
	float specular_amount; // Godot specular multiplier [0..1].
	float indirect_energy; // Godot indirect energy multiplier.
	float shadow_opacity; // 0 skips the shadow ray; otherwise blends traced transmittance towards 1.
	float one_minus_cos_spot; // 1 - cosine of the spot cone half-angle.
	float inv_spot_attenuation; // Spot cone softness.
	vec2 area_size; // Area lights: width (local X) and height (local Y) in metres.
	uint light_masks; // Bits 0-19: light_cull_mask (lighting test). Bits 24-31: TLAS shadow-ray mask.
	uint projector_texture; // Bindless sRGB index, RT_LIGHT_NO_PROJECTOR when unset.
	vec4 orientation; // Unit rotation quaternion (omni/spot); the spot cone points along local -Z.
};

// Light buffer SSBO (binding provided by the including shader via RT_LIGHT_BUFFER_BINDING).
#ifndef RT_LIGHT_BUFFER_BINDING
#define RT_LIGHT_BUFFER_BINDING 13
#endif

layout(set = 0, binding = RT_LIGHT_BUFFER_BINDING, std430) readonly buffer LightBuffer {
	RTLightPacked rt_light_buffer[];
};

layout(set = 0, binding = 40) uniform sampler rt_light_projector_sampler;

uint lights_get_type(uint idx) {
	return bitfieldExtract(rt_light_buffer[idx].masks, 20, 2);
}

RTLightData lights_get(uint idx) {
	RTLightPacked p = rt_light_buffer[idx];
	RTLightData light;
	light.position = p.position;
	light.type = bitfieldExtract(p.masks, 20, 2);
	vec2 emission_b_radius = unpackHalf2x16(p.emission_b_radius);
	light.emission = vec3(unpackHalf2x16(p.emission_rg), emission_b_radius.x);
	light.radius = emission_b_radius.y;
	vec2 energy = unpackHalf2x16(p.energy);
	light.specular_amount = energy.x;
	light.indirect_energy = energy.y;
	vec2 attenuation_shadow = unpackHalf2x16(p.attenuation_shadow);
	light.attenuation = attenuation_shadow.x;
	light.shadow_opacity = attenuation_shadow.y;
	light.inv_max_range = p.range > 0.0 ? 1.0 / p.range : -1.0;
	light.max_range_squared = p.range * p.range;
	vec2 spot = unpackHalf2x16(p.spot);
	light.one_minus_cos_spot = spot.x;
	light.inv_spot_attenuation = spot.y;
	light.area_size = spot;
	light.light_masks = p.masks;
	light.projector_texture = bitfieldExtract(p.projector_texture, 0, 24);
	vec4 q = vec4(unpackSnorm2x16(p.orientation_xy), unpackSnorm2x16(p.orientation_zw));
	light.orientation = q * inversesqrt(max(dot(q, q), 1e-8));
	return light;
}

// Rotates p_v by the unit quaternion p_q.
vec3 lights_rotate(vec4 p_q, vec3 p_v) {
	return p_v + 2.0 * cross(p_q.xyz, cross(p_q.xyz, p_v) + p_q.w * p_v);
}

// ============================================================================
// Unified Cone Sampling (for sphere, directional, spot lights)
// ============================================================================

struct LightSample {
	vec3 cone_axis; // Direction to sample around (normalized).
	float cos_theta_max; // Cone half-angle cosine (1.0 = point, 0.0 = hemisphere).
	vec3 emission; // Light radiance.
	float distance_sq; // Squared distance to light (0 = directional).
	float max_distance; // Max shadow ray distance.
};

// Build orthonormal basis from a single direction.
void lights_build_basis(vec3 dir, out vec3 tangent, out vec3 bitangent) {
	vec3 up = abs(dir.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
	tangent = normalize(cross(up, dir));
	bitangent = cross(dir, tangent);
}

// Transform local direction to world space around axis.
vec3 lights_local_to_world(vec3 local_dir, vec3 axis) {
	vec3 tangent, bitangent;
	lights_build_basis(axis, tangent, bitangent);
	return local_dir.x * tangent + local_dir.y * bitangent + local_dir.z * axis;
}

// Prepare unified cone sample from any light type.
LightSample lights_prepare_sample(vec3 hit_pos, RTLightData light) {
	LightSample s;

	vec3 to_light = light.position - hit_pos;
	float dist_sq = dot(to_light, to_light);
	float inv_dist = inversesqrt(dist_sq + 1e-10);
	float dist = dist_sq * inv_dist;

	float is_directional = (light.type == RT_LIGHT_TYPE_DIRECTIONAL) ? 1.0 : 0.0;

	// Cone axis.
	vec3 sphere_axis = to_light * inv_dist;
	vec3 dir_axis = -normalize(light.position);
	s.cone_axis = mix(sphere_axis, dir_axis, is_directional);

	// Distance (0 for directional = no falloff).
	s.distance_sq = mix(dist_sq, 0.0, is_directional);

	// Cone angle from subtended solid angle.
	float sin_theta_sphere = clamp(light.radius * inv_dist, 0.0, 1.0);
	float cos_theta_sphere = sqrt(max(0.0, 1.0 - sin_theta_sphere * sin_theta_sphere));
	float cos_theta_dir = cos(light.radius);
	s.cos_theta_max = mix(cos_theta_sphere, cos_theta_dir, is_directional);
	s.cos_theta_max = min(s.cos_theta_max, 0.999999);

	s.emission = light.emission;

	// Max shadow ray distance.
	float sphere_max = dist + light.radius;
	float dir_max = 10000.0;
	s.max_distance = mix(sphere_max, dir_max, is_directional);

	return s;
}

// Sample a direction within the light's cone.
vec3 lights_sample_cone(LightSample ls, vec2 u, out float pdf) {
	float cos_theta = 1.0 - u.x * (1.0 - ls.cos_theta_max);
	float sin_theta = sqrt(max(0.0, 1.0 - cos_theta * cos_theta));
	float phi = 2.0 * PI * u.y;

	vec3 local_dir = vec3(sin_theta * cos(phi), sin_theta * sin(phi), cos_theta);
	vec3 L = lights_local_to_world(local_dir, ls.cone_axis);

	float solid_angle = 2.0 * PI * (1.0 - ls.cos_theta_max);
	pdf = 1.0 / max(solid_angle, 1e-10);

	return L;
}

// ============================================================================
// Attenuation
// ============================================================================

// Godot-style windowed distance attenuation, identical to the rasterizer's get_omni_attenuation().
// window = (1 - (d/range)^4)^2, combined with pow(d, -decay). Not clamped: lights closer than
// 1 unit must brighten past 1.0, which small-range fixture lights rely on.
float lights_get_attenuation(LightSample ls, float inv_max_range, float decay) {
	if (ls.distance_sq <= 0.0) {
		return 1.0; // Directional: no distance attenuation.
	}

	float distance = sqrt(ls.distance_sq);
	float atten = pow(max(distance, 0.0001), -decay);

	// Windowed falloff if range is finite (inv_max_range >= 0).
	if (inv_max_range >= 0.0) {
		float nd = distance * inv_max_range;
		nd *= nd;
		nd *= nd; // nd^4
		nd = max(1.0 - nd, 0.0);
		nd *= nd; // nd^2 window
		return atten * nd;
	}

	return atten;
}

// Per-light specular multiplier.
float lights_get_specular_multiplier(float specular_amount, float roughness) {
	if (specular_amount >= 0.0) {
		return specular_amount;
	} else {
		float r3 = roughness * roughness * roughness;
		return mix(0.0, r3, -specular_amount);
	}
}

// Projector tint for light-to-surface direction p_dir, using the rasterizer's mapping. 1.0 without a projector.
vec3 lights_projector_color(RTLightData light, vec3 p_dir) {
	if (light.projector_texture == RT_LIGHT_NO_PROJECTOR) {
		return vec3(1.0);
	}
	vec3 local = lights_rotate(vec4(-light.orientation.xyz, light.orientation.w), p_dir);
	vec2 uv;
	if (light.type == RT_LIGHT_TYPE_SPOT) {
		// Perspective onto [-1, 1] along -Z with the rasterizer's fov = 2 * spot angle, clamped below 90 degrees.
		// The texture's V axis points down.
		float omc = light.one_minus_cos_spot;
		float cot_spot = max(1.0 - omc, 0.0017453) * inversesqrt(max(omc * (2.0 - omc), 1e-8));
		vec2 ndc = local.xy * cot_spot / max(-local.z, 1e-4);
		uv = vec2(ndc.x, -ndc.y) * 0.5 + 0.5;
	} else {
		// Equirectangular panorama, as the rasterizer's decal atlas converts it to dual paraboloid: -Z at u = 0, down at v = 0.
		uv = vec2(fract(atan(-local.x, -local.z) * (0.5 / PI)), acos(clamp(-local.y, -1.0, 1.0)) * (1.0 / PI));
	}
	vec4 projector = textureLod(sampler2D(bindless_textures[nonuniformEXT(light.projector_texture)], rt_light_projector_sampler), uv, 0.0);
	return projector.rgb * projector.a;
}

#include "raytracing_shadow_query_inc.glsl"

// ============================================================================
// Shadow Ray (traceRayEXT pipeline)
// ============================================================================

// Returns colored light transmittance.
// Uses SkipClosestHitShader so only any_hit (alpha test) and miss are invoked.
// TerminateOnFirstHit exits on the first opaque or stochastic alpha blocker.
// p_shadow_mask is the light's 8-bit shadow-caster group mask.
vec3 lights_trace_shadow_ray(vec3 origin, vec3 direction, float max_dist, uint p_shadow_mask, inout uint rng_state) {
#ifdef USE_RAY_QUERY_SHADOWS
	// Ray queries are faster but approximate custom or animated material outputs
	// with a direct albedo texture sample.
	return ray_query_shadow_transmittance(origin, direction, 0.001, max_dist - 0.001, p_shadow_mask, 0.0, rng_state);
#elif defined(USE_SER)
	PathPayload saved_payload = payload;
	PathState shadow_ps;
	shadow_ps.radiance = vec3(0.0);
	shadow_ps.throughput = vec3(1.0);
	shadow_ps.packed_bounces_flags = set_shadow_ray(0u);
	shadow_ps.rng_state = rng_state;
	shadow_ps.hit_t = 0.0;
	shadow_ps.offset_normal = vec3(0.0, 0.0, 1.0);
	shadow_ps.next_ray_dir = vec3(0.0, 0.0, 1.0);
	path_pack(payload, shadow_ps);

	hitObjectEXT hitObject;
	hitObjectTraceRayEXT(hitObject, tlas,
			gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsSkipClosestHitShaderEXT | gl_RayFlagsNoOpaqueEXT,
			p_shadow_mask, 0, 0, 0,
			origin, 0.001, direction, max_dist - 0.001, 0);

	shadow_ps = path_unpack(payload);
	rng_state = shadow_ps.rng_state;
	payload = saved_payload;
	return hitObjectIsHitEXT(hitObject) ? vec3(0.0) : shadow_ps.throughput;
#else
	// The miss shader copies accumulated transmittance to radiance.
	// If an opaque hit occurs, miss is never called and radiance stays vec3(0.0).
	// Save full payload, set up shadow ray, then restore after trace.
	PathPayload saved_payload = payload;

	PathState shadow_ps;
	shadow_ps.radiance = vec3(0.0);
	shadow_ps.throughput = vec3(1.0);
	shadow_ps.packed_bounces_flags = set_shadow_ray(0u);
	shadow_ps.rng_state = rng_state;
	shadow_ps.hit_t = 0.0;
	shadow_ps.offset_normal = vec3(0.0, 0.0, 1.0);
	shadow_ps.next_ray_dir = vec3(0.0, 0.0, 1.0);
	path_pack(payload, shadow_ps);

	traceRayEXT(tlas,
			gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsSkipClosestHitShaderEXT | gl_RayFlagsNoOpaqueEXT,
			p_shadow_mask, 0, 0, 0,
			origin, 0.001, direction, max_dist - 0.001, 0);

	// Unpack the colored visibility written by the miss shader.
	shadow_ps = path_unpack(payload);
	vec3 transmittance = shadow_ps.radiance;
	rng_state = shadow_ps.rng_state;

	payload = saved_payload;

	return transmittance;
#endif
}

// Shadow transmittance from origin towards the light, blended towards 1 by the light's shadow opacity.
// Skips the trace when the path tracer draws no shadow for this light. p_receiver_shadow_mask filters the light's caster groups.
vec3 lights_shadow_transmittance(RTLightData light, vec3 origin, vec3 direction, float max_dist, uint p_receiver_shadow_mask, inout uint rng_state) {
	if (light.shadow_opacity <= 0.001) {
		return vec3(1.0);
	}
	vec3 traced = lights_trace_shadow_ray(origin, direction, max_dist, (light.light_masks >> 24u) & p_receiver_shadow_mask, rng_state);
	return mix(vec3(1.0), traced, light.shadow_opacity);
}

// ============================================================================
// Next Event Estimation (NEE) - Direct Light Sampling
// ============================================================================

// gather_lights() packs every directional light before the positional ones.
uint lights_directional_count(uint light_count) {
	uint count = 0u;
	while (count < light_count && lights_get_type(count) == RT_LIGHT_TYPE_DIRECTIONAL) {
		count++;
	}
	return count;
}

// Index of the light with the stable identifier p_id. p_hint is the old index modulo 64: the buffer is sorted by
// score, so a light moves little between frames and only the indices hint, hint + 64, ... are tried. False if not found.
bool lights_find_by_id(uint p_id, uint p_hint, uint p_count, out uint r_idx) {
	r_idx = p_hint;
	for (uint i = p_hint; i < p_count; i += 64u) {
		if (rt_light_buffer[i].id == p_id) {
			r_idx = i;
			return true;
		}
	}
	return false;
}

// Cheap estimate of how much light p_light delivers to p_hit_pos (irradiance, no shadow, no BRDF), used as the
// target of the light selection below. 0 for lights that cannot reach the point (range, spot cone, cull mask).
float lights_selection_weight(vec3 p_hit_pos, RTLightData p_light, uint p_instance_layers) {
	if ((p_light.light_masks & p_instance_layers & 0xFFFFFu) == 0u) {
		return 0.0;
	}
	float luminance = dot(p_light.emission, vec3(0.2126, 0.7152, 0.0722));
	if (p_light.type == RT_LIGHT_TYPE_DIRECTIONAL) {
		return luminance;
	}
	vec3 to_l = p_light.position - p_hit_pos;
	float d2 = dot(to_l, to_l);
	if (p_light.type == RT_LIGHT_TYPE_AREA) {
		// One-sided: nothing reaches points behind the emitting face. The power the rectangle sends is area * cos / d^2.
		vec3 n_l = lights_rotate(p_light.orientation, vec3(0.0, 0.0, -1.0));
		float facing = dot(-to_l, n_l);
		if (facing <= 0.0) {
			return 0.0;
		}
		float d_a = sqrt(max(d2, 0.01));
		if (p_light.max_range_squared != 0.0 && d2 > p_light.max_range_squared + dot(p_light.area_size, p_light.area_size)) {
			return 0.0;
		}
		return luminance * p_light.area_size.x * p_light.area_size.y * (facing / d_a) / max(d2, 0.01);
	}
	if (p_light.max_range_squared != 0.0 && d2 > p_light.max_range_squared) {
		return 0.0;
	}
	float d = sqrt(d2);
	float weight = luminance / max(d2, 0.01);
	if (p_light.inv_max_range > 0.0) {
		weight *= pow(clamp(1.0 - d * p_light.inv_max_range, 0.0, 1.0), p_light.attenuation);
	}
	if (p_light.type == RT_LIGHT_TYPE_SPOT) {
		vec3 L = to_l / max(d, 0.0001);
		float one_minus_scos = 1.0 + dot(L, lights_rotate(p_light.orientation, vec3(0.0, 0.0, -1.0)));
		if (one_minus_scos >= p_light.one_minus_cos_spot) {
			return 0.0;
		}
	}
	return weight;
}

// Resampled importance sampling (Talbot et al. 2005) over rt_light_buffer[first, first + count): picks one light
// with a probability proportional to its estimated contribution at hit_pos, so bright and near lights are
// chosen more often than dim and far ones. A range of up to RT_LIGHT_RESERVOIR_SIZE lights is visited in full;
// larger ranges are sampled with RT_LIGHT_RESERVOIR_SIZE uniform candidates. r_select_pdf is the effective
// probability of the choice, so contribution / r_select_pdf is unbiased. Returns false if no light can reach.
bool lights_select(vec3 hit_pos, uint first, uint count, uint instance_layers, inout uint rng_state,
		out uint r_idx, out float r_select_pdf) {
	r_idx = first;
	r_select_pdf = 1.0;
	if (count == 0u) {
		return false;
	}

	const bool enumerate_all = count <= uint(RT_LIGHT_RESERVOIR_SIZE);
	const uint k = enumerate_all ? count : uint(RT_LIGHT_RESERVOIR_SIZE);
	float weight_sum = 0.0;
	float selected_weight = 0.0;

	for (uint i = 0u; i < k; i++) {
		uint idx = enumerate_all ? first + i : first + min(uint(rand(rng_state) * float(count)), count - 1u);
		float weight = lights_selection_weight(hit_pos, lights_get(idx), instance_layers);
		if (weight > 0.0) {
			weight_sum += weight;
			if (rand(rng_state) * weight_sum < weight) {
				r_idx = idx;
				selected_weight = weight;
			}
		}
	}

	if (weight_sum <= 0.0) {
		return false;
	}

	// Chosen with probability weight / weight_sum among the k candidates. Uniform candidates stand for count
	// lights, so the estimate of all weights is weight_sum * count / k.
	float pdf = selected_weight / weight_sum;
	if (!enumerate_all) {
		pdf = selected_weight * float(k) / (float(count) * weight_sum);
	}
	r_select_pdf = pdf;
	return true;
}

// A surface with backlight, subsurface or transmittance lets light through a thin object. For a light behind the surface
// the shadow ray would hit the object's own back face at once, so it starts RT_TRANSLUCENT_THICKNESS inside: parts thinner
// than that (leaves, ears, wax, a 2 cm plate) pass the light, thicker ones keep blocking it.
const float RT_TRANSLUCENT_THICKNESS = 0.05;

void lights_translucent_shadow_start(inout vec3 p_origin, vec3 p_dir, inout float p_max_dist, vec3 N, MaterialProperties material) {
	if (dot(N, p_dir) < 0.0 && any(greaterThan(material.backlight, vec3(0.0)))) {
		float d = min(RT_TRANSLUCENT_THICKNESS, p_max_dist);
		p_origin += p_dir * d;
		p_max_dist -= d;
	}
}

// Transmittance (BaseMaterial3D transmittance_*), the same model as raster's SSS(): a Gaussian of the distance the
// light travels inside the object, times clamp(boost - NdotL, 0, 1) / pi. Raster reads that distance from the shadow
// map; here a ray along the light direction finds where it leaves the object. Thick parts get nothing, so the shadow
// side of a head stays dark and only ears, fingers and thin edges glow. The shadow ray then starts at the exit point.

// Distance to the first surface along p_dir (where the light leaves the object), or -1 if there is none within p_max.
float lights_translucent_thickness(vec3 p_origin, vec3 p_dir, float p_max) {
	rayQueryEXT rq;
	rayQueryInitializeEXT(rq, tlas, gl_RayFlagsOpaqueEXT, RT_SHADOW_GROUPS_MASK, p_origin, 0.001, p_dir, p_max);
	while (rayQueryProceedEXT(rq)) {
	}
	if (rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionTriangleEXT) {
		return rayQueryGetIntersectionTEXT(rq, true);
	}
	return -1.0;
}

// Raster's profile as a function of the thickness t; rgb already holds the strength.
vec3 lights_transmittance_profile(MaterialProperties material, float t) {
	float d = (8.25 / material.transmittanceDepth) * t;
	float dd = -d * d;
	if (material.transmittanceSkin) {
		return (vec3(0.233, 0.455, 0.649) * exp(dd / 0.0064) +
				       vec3(0.1, 0.336, 0.344) * exp(dd / 0.0484) +
				       vec3(0.118, 0.198, 0.0) * exp(dd / 0.187) +
				       vec3(0.113, 0.007, 0.007) * exp(dd / 0.567) +
				       vec3(0.358, 0.004, 0.0) * exp(dd / 1.99) +
				       vec3(0.078, 0.0, 0.0) * exp(dd / 7.41)) *
				material.transmittanceColor.a;
	}
	return exp(dd) * material.transmittanceColor.rgb * material.transmittanceColor.a;
}

// Diffuse weight of the transmittance term for light direction L and the shadow ray (origin, distance) that
// belongs to it. False when the material has none or the light is blocked by the thickness.
bool lights_transmittance_setup(vec3 p_hit_pos, vec3 N, vec3 L, float p_light_dist, MaterialProperties material,
		out vec3 r_weight, out vec3 r_origin, out float r_dist) {
	r_weight = vec3(0.0);
	r_origin = p_hit_pos;
	r_dist = p_light_dist;
	if (material.transmittanceColor.a <= 0.0) {
		return false;
	}
	float NdotL = dot(N, L);
	float facing = clamp(material.transmittanceBoost - NdotL, 0.0, 1.0);
	if (facing <= 0.0) {
		return false;
	}
	if (max(material.baseColor.r, max(material.baseColor.g, material.baseColor.b)) * (1.0 - material.metalness) <= 1e-3) {
		return false;
	}
	float t = 0.0;
	if (NdotL < 0.0) {
		// Past this the profile is below 1e-8 even for skin.
		float cutoff = min(material.transmittanceDepth * (material.transmittanceSkin ? 1.6 : 0.55), p_light_dist);
		t = lights_translucent_thickness(p_hit_pos, L, cutoff);
		if (t < 0.0) {
			return false;
		}
		r_origin = p_hit_pos + L * (t + 0.002);
		r_dist = p_light_dist - t - 0.002;
		if (r_dist <= 0.0) {
			return false;
		}
	}
	r_weight = lights_transmittance_profile(material, t) * (facing * ONE_OVER_PI) * material.baseColor * (1.0 - material.metalness);
	// Too faint to see: spare the shadow ray.
	return max(r_weight.r, max(r_weight.g, r_weight.b)) > 1e-4;
}

// Clear coat (BaseMaterial3D clearcoat): the same lobe as the rasterizer. A second, nearly mirror-like GGX layer on the
// geometric normal (the coat ignores the normal map) with a Kelemen visibility and Schlick Fresnel for an IOR 1.5 coat.
// Returns the coat's specular times NdotL for one light and the factor the base layer's specular is multiplied with.
float lights_clearcoat_specular(MaterialProperties material, vec3 L, vec3 V, out float r_base_attenuation) {
	r_base_attenuation = 1.0;
	if (material.clearcoat <= 0.0) {
		return 0.0;
	}
	vec3 Ng = material.geometricNormal;
	vec3 H = normalize(V + L);
	float LdotH = clamp(dot(L, H), 0.0, 1.0);
	float ccNdotL = clamp(dot(Ng, L), 0.0, 1.0);
	float ccNdotH = clamp(dot(Ng, H), 0.0, 1.0);
	float a = mix(0.001, 0.1, material.clearcoatRoughness);
	float a2 = a * a;
	float d = ccNdotH * ccNdotH * (a2 - 1.0) + 1.0;
	float Dr = a2 / (3.14159265 * d * d);
	float Gr = clamp(0.25 / (LdotH * LdotH + 1e-4), 0.0, 1.0);
	float f5 = pow(1.0 - LdotH, 5.0);
	float Fr = mix(0.04, 1.0, f5) * material.clearcoat;
	r_base_attenuation = 1.0 - Fr;
	return Dr * Gr * Fr * ccNdotL;
}

// Anisotropic GGX specular (BaseMaterial3D anisotropy), the same terms as the rasterizer: an elongated highlight along the
// tangent. Replaces the isotropic specular of the base layer. Includes NdotL and the multiscatter compensation.
vec3 lights_anisotropic_specular(MaterialProperties material, vec3 N, vec3 L, vec3 V) {
	vec3 H = normalize(V + L);
	float cNdotL = clamp(dot(N, L), 0.0, 1.0);
	float cNdotV = max(dot(N, V), 1e-4);
	float cNdotH = clamp(dot(N, H), 0.0, 1.0);
	float cLdotH = clamp(dot(L, H), 0.0, 1.0);
	float alpha = material.roughness * material.roughness;
	float aspect = sqrt(1.0 - material.anisotropy * 0.9);
	float ax = alpha / aspect;
	float ay = alpha * aspect;
	vec3 T = material.anisotropyTangent;
	vec3 B = material.anisotropyBitangent;
	float alpha2 = ax * ay;
	vec3 v = vec3(ay * dot(T, H), ax * dot(B, H), alpha2 * cNdotH);
	float w2 = alpha2 / max(dot(v, v), 1e-8);
	float D = alpha2 * w2 * w2 * 0.31830988618;
	float Lambda_V = cNdotL * length(vec3(ax * dot(T, V), ay * dot(B, V), cNdotV));
	float Lambda_L = cNdotV * length(vec3(ax * dot(T, L), ay * dot(B, L), cNdotL));
	float G = clamp(0.5 / max(Lambda_V + Lambda_L, 1e-6), 0.0, 1.0);
	vec3 f0 = baseColorToSpecularF0(material.baseColor, material.metalness, material.dielectricF0);
	float f90 = clamp(dot(f0, vec3(50.0 * 0.33)), material.metalness, 1.0);
	vec3 F = f0 + (vec3(f90) - f0) * pow(1.0 - cLdotH, 5.0);
	return material.energyCompensation * cNdotL * D * F * G;
}

// Rim light (BaseMaterial3D rim): the rasterizer adds it to the diffuse light of every light, independent of NdotL,
// strongest where the surface turns away from the viewer; rough surfaces get a wide soft rim, smooth ones a thin edge.
vec3 lights_rim_diffuse(MaterialProperties material, vec3 N, vec3 V) {
	if (material.rim <= 0.0) {
		return vec3(0.0);
	}
	float NdotV = max(dot(N, V), 1e-4);
	float rim_light = pow(max(1e-4, 1.0 - NdotV), max(0.0, (1.0 - material.roughness) * 16.0));
	vec3 diffuse_albedo = baseColorToDiffuseReflectance(material.baseColor, material.metalness);
	return rim_light * material.rim * mix(vec3(1.0), material.baseColor, material.rimTint) * diffuse_albedo;
}

#ifdef RT_STRAND_HAIR
// Strand hair lobe of render_mode rt_strand_hair, the same model as StrandHairMaterial's light() in the rasterizer:
// a Marschner-style R / TT / TRT highlight (Karis' closed form fits of the azimuth terms) and a soft Kajiya-Kay body
// lifted by `scatter`. The results are in the units of brdf_diffuse / brdf_specular (they replace them; there is no
// NdotL, the strand direction decides). Indirect light is not affected, like in the rasterizer.
float lights_hair_gaussian(float p_width, float p_x) {
	return exp(-0.5 * p_x * p_x / (p_width * p_width)) / (p_width * 2.5066283);
}

float lights_hair_schlick(float p_f0, float p_c) {
	float m = 1.0 - clamp(p_c, 0.0, 1.0);
	float m2 = m * m;
	return p_f0 + (1.0 - p_f0) * m2 * m2 * m;
}

void lights_strand_hair(MaterialProperties material, vec3 L, vec3 V, out vec3 r_diffuse, out vec3 r_specular) {
	vec3 T = normalize(material.hairTangent);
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
	float cos_i = sqrt(max(1.0 - sin_i * sin_i, 0.0));

	float beta = mix(0.035, 0.35, clamp(material.hairA.x, 0.05, 1.0));
	// Each strand tilts its cuticle a little differently (strand_variation, strand id in hairC.y).
	float alpha = radians(material.hairA.y) * (1.0 + 1.2 * material.hairC.x * (fract(material.hairC.y * 53.3 + 0.77) - 0.5));
	float m_r = lights_hair_gaussian(beta, theta_h + 2.0 * alpha);
	float m_tt = lights_hair_gaussian(0.5 * beta, theta_h - alpha);
	float m_trt = lights_hair_gaussian(2.0 * beta, theta_h - 4.0 * alpha);

	float n_r = 0.25 * cos_half_phi;
	float n_tt = exp(-3.65 * cos_phi - 3.98);
	float n_trt = exp(17.0 * cos_phi - 16.78);

	float f_r = lights_hair_schlick(0.0465, cos_d * cos_half_phi);
	vec3 trans = pow(max(material.baseColor, vec3(0.002)), vec3(0.8 / max(cos_d, 0.2)));
	float f_in = lights_hair_schlick(0.0465, cos_d * 0.5);
	vec3 a_tt = trans * (1.0 - f_r) * (1.0 - f_r);
	vec3 a_trt = trans * trans * (1.0 - f_r) * (1.0 - f_r) * f_in;

	float inv_cos2 = 1.0 / max(cos_d * cos_d, 0.05);
	vec3 spec = vec3(f_r * m_r * n_r * material.hairA.z * 4.0);
	spec += a_tt * m_tt * n_tt * material.hairA.w;
	spec += a_trt * m_trt * n_trt * material.hairB.x;
	spec *= inv_cos2 * cos_i;
	// Baked occlusion (vertex colour alpha) scales every light term.
	r_specular = spec * ONE_OVER_PI * material.hairC.z;

	float kk = mix(cos_i, 1.0, material.hairB.z);
	r_diffuse = material.baseColor * (material.hairB.y * kk * ONE_OVER_PI * material.hairC.z);
}

// Shadow ray direction of a strand. The ribbon stands in for a round strand that no light can hide behind itself, so a
// ray that leaves a hair ribbon at a grazing angle on the far side of its plane (a light in the plane of the ribbon, the
// jitter of a soft light) would hit the ribbon it starts on and drop about half of the light. Such rays are bent to
// lie just above the plane; rays that clearly cross it (light behind the strand) are not touched.
vec3 lights_hair_shadow_dir(MaterialProperties material, vec3 L) {
	float d = dot(material.geometricNormal, L);
	if (d < 0.0 && d > -0.1) {
		L = normalize(L + material.geometricNormal * (0.002 - d));
	}
	return L;
}
#endif // RT_STRAND_HAIR

// Unweighted contribution of one rectangular area light, one point sampled uniformly on its surface and one shadow ray.
// The emitter has the radiance light.emission (the rasterizer's colour, already divided by the area when the light
// normalizes its energy), emits on the -Z side only, and the estimate is BRDF * L * cos(light) * area / d^2, so the
// penumbra and the falloff follow the size of the light. The range window uses the distance to the nearest point of
// the rectangle and the attenuation exponent like the rasterizer (it subtracts the inverse square the solid angle
// already provides), so a light that is switched to a point does not change the result at a distance.
vec3 lights_evaluate_area(RTLightData light, vec3 hit_pos, vec3 N, vec3 V, MaterialProperties material,
		inout uint rng_state, bool is_indirect_bounce, uint p_receiver_shadow_mask) {
	vec3 axis_x = lights_rotate(light.orientation, vec3(1.0, 0.0, 0.0));
	vec3 axis_y = lights_rotate(light.orientation, vec3(0.0, 1.0, 0.0));
	vec3 n_l = lights_rotate(light.orientation, vec3(0.0, 0.0, -1.0));
	float area = light.area_size.x * light.area_size.y;
	if (area <= 0.0) {
		return vec3(0.0);
	}

	vec3 from_center = hit_pos - light.position;
	if (dot(from_center, n_l) <= 0.0) {
		return vec3(0.0); // Behind the emitting face.
	}

	// Range window from the nearest point of the rectangle.
	vec2 local = vec2(dot(from_center, axis_x), dot(from_center, axis_y));
	vec2 half_size = 0.5 * light.area_size;
	vec2 nearest = clamp(local, -half_size, half_size);
	float plane_dist = dot(from_center, n_l);
	float nearest_d2 = dot(local - nearest, local - nearest) + plane_dist * plane_dist;
	if (light.max_range_squared != 0.0 && nearest_d2 > light.max_range_squared) {
		return vec3(0.0);
	}
	LightSample ls_atten;
	ls_atten.distance_sq = max(nearest_d2, 1e-8);
	float window = lights_get_attenuation(ls_atten, light.inv_max_range, light.attenuation) * ls_atten.distance_sq;

	vec2 u = rand2(rng_state);
	vec3 sample_pos = light.position + axis_x * ((u.x - 0.5) * light.area_size.x) + axis_y * ((u.y - 0.5) * light.area_size.y);
	vec3 to_light = sample_pos - hit_pos;
	float dist_sq = max(dot(to_light, to_light), 1e-6);
	float dist = sqrt(dist_sq);
	vec3 L = to_light / dist;
	float cos_light = dot(-L, n_l);
	if (cos_light <= 0.0) {
		return vec3(0.0);
	}
	float shadow_dist = max(dist - 0.001, 0.0);

	vec3 shadow_origin = hit_pos;
	lights_translucent_shadow_start(shadow_origin, L, shadow_dist, N, material);
	vec3 shadow_transmittance = lights_shadow_transmittance(light, shadow_origin, L, shadow_dist, p_receiver_shadow_mask, rng_state);

	vec3 transmit_weight, transmit_origin;
	float transmit_dist;
	vec3 transmit_light = vec3(0.0);
	if (lights_transmittance_setup(hit_pos, N, L, shadow_dist, material, transmit_weight, transmit_origin, transmit_dist)) {
		transmit_light = transmit_weight * lights_shadow_transmittance(light, transmit_origin, L, transmit_dist, p_receiver_shadow_mask, rng_state);
	}

	vec3 brdf_diffuse, brdf_specular;
	evalCombinedBRDFSeparate(N, L, V, material, brdf_diffuse, brdf_specular);
	if (material.anisotropy != 0.0) {
		brdf_specular = lights_anisotropic_specular(material, N, L, V);
	}
	float spec_mul = lights_get_specular_multiplier(light.specular_amount, material.roughness);
	float cc_base_attenuation;
	float cc_specular = lights_clearcoat_specular(material, L, V, cc_base_attenuation);
	vec3 brdf_value = brdf_diffuse + lights_rim_diffuse(material, N, V) + (brdf_specular * cc_base_attenuation + cc_specular) * spec_mul;

	float indirect_mul = is_indirect_bounce ? light.indirect_energy : 1.0;
	// Area pdf is 1 / area, the solid angle conversion is cos(light) / d^2; NdotL is already in brdf_value.
	float geometry = cos_light * area / dist_sq;
	return (brdf_value * shadow_transmittance + transmit_light) * light.emission * (window * geometry * indirect_mul);
}

// Unweighted contribution of one omni or spot light, one shadow ray.
vec3 lights_evaluate_positional(RTLightData light, vec3 hit_pos, vec3 N, vec3 V, MaterialProperties material,
		inout uint rng_state, bool is_indirect_bounce, uint p_receiver_shadow_mask) {
	if (light.type == RT_LIGHT_TYPE_AREA) {
		return lights_evaluate_area(light, hit_pos, N, V, material, rng_state, is_indirect_bounce, p_receiver_shadow_mask);
	}
	vec3 to_light = light.position - hit_pos;
	float dist_sq = dot(to_light, to_light);

	// Early out: outside max range.
	if (light.max_range_squared != 0.0 && dist_sq > light.max_range_squared) {
		return vec3(0.0);
	}

	float dist = sqrt(dist_sq);
	vec3 L;
	float shadow_dist;

	if (light.radius <= 0.01) {
		// True point light: exact direction.
		L = to_light / max(dist, 0.0001);
		shadow_dist = dist;
	} else {
		// Sphere light: cone sampling for soft shadows.
		LightSample ls = lights_prepare_sample(hit_pos, light);
		float light_pdf;
		L = lights_sample_cone(ls, rand2(rng_state), light_pdf);
		float t_center = dot(to_light, L);
		vec3 perp = to_light - t_center * L;
		float perp_sq = dot(perp, perp);
		float dt = sqrt(max(0.0, light.radius * light.radius - perp_sq));
		shadow_dist = max(0.0, t_center - dt);
	}

	// Spot cone early-out.
	float spot_atten = 1.0;
	if (light.type == RT_LIGHT_TYPE_SPOT) {
		float one_minus_scos = 1.0 + dot(L, lights_rotate(light.orientation, vec3(0.0, 0.0, -1.0)));
		if (one_minus_scos >= light.one_minus_cos_spot) {
			return vec3(0.0);
		}
		float spot_rim = max(1e-4, one_minus_scos / light.one_minus_cos_spot);
		spot_atten = 1.0 - pow(spot_rim, light.inv_spot_attenuation);
	}

	// From the light center, as in raster, so area lights keep a sharp projection.
	vec3 projector_color = lights_projector_color(light, -to_light / max(dist, 0.0001));
	if (all(lessThanEqual(projector_color, vec3(0.0)))) {
		return vec3(0.0);
	}

	vec3 shadow_origin = hit_pos;
	lights_translucent_shadow_start(shadow_origin, L, shadow_dist, N, material);
	vec3 shadow_dir = L;
#ifdef RT_STRAND_HAIR
	if (material.hairStrand) {
		shadow_dir = lights_hair_shadow_dir(material, L);
	}
#endif
	vec3 shadow_transmittance = lights_shadow_transmittance(light, shadow_origin, shadow_dir, shadow_dist, p_receiver_shadow_mask, rng_state);
#ifdef RT_STRAND_HAIR
	if (material.hairStrand) {
		shadow_transmittance = mix(shadow_transmittance, vec3(1.0), material.hairB.w); // shadow_leak
	}
#endif

	vec3 transmit_weight, transmit_origin;
	float transmit_dist;
	vec3 transmit_light = vec3(0.0);
	if (lights_transmittance_setup(hit_pos, N, L, shadow_dist, material, transmit_weight, transmit_origin, transmit_dist)) {
		transmit_light = transmit_weight * lights_shadow_transmittance(light, transmit_origin, L, transmit_dist, p_receiver_shadow_mask, rng_state);
	}

	// Evaluate BRDF (diffuse incl. backlight, specular separately for specular_amount control).
	vec3 brdf_diffuse, brdf_specular;
	evalCombinedBRDFSeparate(N, L, V, material, brdf_diffuse, brdf_specular);
	if (material.anisotropy != 0.0) {
		brdf_specular = lights_anisotropic_specular(material, N, L, V);
	}

	// Distance attenuation.
	LightSample ls_atten;
	ls_atten.distance_sq = dist_sq;
	float atten = lights_get_attenuation(ls_atten, light.inv_max_range, light.attenuation) * spot_atten;

	float spec_mul = lights_get_specular_multiplier(light.specular_amount, material.roughness);
	float cc_base_attenuation;
	float cc_specular = lights_clearcoat_specular(material, L, V, cc_base_attenuation);
	vec3 brdf_value = brdf_diffuse + lights_rim_diffuse(material, N, V) + (brdf_specular * cc_base_attenuation + cc_specular) * spec_mul;
#ifdef RT_STRAND_HAIR
	if (material.hairStrand) {
		lights_strand_hair(material, L, V, brdf_diffuse, brdf_specular);
		brdf_value = brdf_diffuse + brdf_specular;
	}
#endif

	float indirect_mul = is_indirect_bounce ? light.indirect_energy : 1.0;

	// NdotL is already included in brdf_value.
	return (brdf_value * shadow_transmittance + transmit_light) * light.emission * projector_color * atten * indirect_mul;
}

// Unweighted contribution of one directional light, one shadow ray.
vec3 lights_evaluate_directional(RTLightData light, vec3 hit_pos, vec3 N, vec3 V, MaterialProperties material,
		inout uint rng_state, bool is_indirect_bounce, uint p_receiver_shadow_mask) {
	LightSample ls = lights_prepare_sample(hit_pos, light);
	float light_pdf;
	vec3 L = lights_sample_cone(ls, rand2(rng_state), light_pdf);

	bool shades_backfacing = godotShadesBackfacingLight(material);
#ifdef RT_STRAND_HAIR
	shades_backfacing = shades_backfacing || material.hairStrand; // A strand is lit from every side.
#endif
	if (dot(N, L) <= 0.0 && !shades_backfacing) {
		return vec3(0.0);
	}

	vec3 shadow_origin = hit_pos;
	float shadow_max = ls.max_distance;
	lights_translucent_shadow_start(shadow_origin, L, shadow_max, N, material);
	vec3 shadow_dir = L;
#ifdef RT_STRAND_HAIR
	if (material.hairStrand) {
		shadow_dir = lights_hair_shadow_dir(material, L);
	}
#endif
	vec3 shadow_transmittance = lights_shadow_transmittance(light, shadow_origin, shadow_dir, shadow_max, p_receiver_shadow_mask, rng_state);
#ifdef RT_STRAND_HAIR
	if (material.hairStrand) {
		shadow_transmittance = mix(shadow_transmittance, vec3(1.0), material.hairB.w); // shadow_leak
	}
#endif

	vec3 transmit_weight, transmit_origin;
	float transmit_dist;
	vec3 transmit_light = vec3(0.0);
	if (lights_transmittance_setup(hit_pos, N, L, ls.max_distance, material, transmit_weight, transmit_origin, transmit_dist)) {
		transmit_light = transmit_weight * lights_shadow_transmittance(light, transmit_origin, L, transmit_dist, p_receiver_shadow_mask, rng_state);
	}

	vec3 brdf_diffuse, brdf_specular;
	evalCombinedBRDFSeparate(N, L, V, material, brdf_diffuse, brdf_specular);
	if (material.anisotropy != 0.0) {
		brdf_specular = lights_anisotropic_specular(material, N, L, V);
	}

	float spec_mul = lights_get_specular_multiplier(light.specular_amount, material.roughness);
	float cc_base_attenuation;
	float cc_specular = lights_clearcoat_specular(material, L, V, cc_base_attenuation);
	vec3 brdf_value = brdf_diffuse + lights_rim_diffuse(material, N, V) + (brdf_specular * cc_base_attenuation + cc_specular) * spec_mul;
#ifdef RT_STRAND_HAIR
	if (material.hairStrand) {
		lights_strand_hair(material, L, V, brdf_diffuse, brdf_specular);
		brdf_value = brdf_diffuse + brdf_specular;
	}
#endif

	float indirect_mul = is_indirect_bounce ? light.indirect_energy : 1.0;

	return (brdf_value * shadow_transmittance + transmit_light) * light.emission * indirect_mul;
}

// NEE with one shadow ray to a single light selected among all lights.
vec3 lights_evaluate_direct_lighting(
		vec3 hit_pos,
		vec3 N,
		vec3 V,
		MaterialProperties material,
		inout uint rng_state,
		bool is_indirect_bounce,
		uint light_count,
		uint instance_layers,
		uint p_receiver_shadow_mask) {
	uint idx;
	float select_pdf;
	if (!lights_select(hit_pos, 0u, light_count, instance_layers, rng_state, idx, select_pdf)) {
		return vec3(0.0);
	}

	RTLightData light = lights_get(idx);
	vec3 contribution;
	if (light.type == RT_LIGHT_TYPE_DIRECTIONAL) {
		contribution = lights_evaluate_directional(light, hit_pos, N, V, material,
				rng_state, is_indirect_bounce, p_receiver_shadow_mask);
	} else {
		contribution = lights_evaluate_positional(light, hit_pos, N, V, material,
				rng_state, is_indirect_bounce, p_receiver_shadow_mask);
	}
	return contribution / max(select_pdf, 1e-10);
}

// NEE with up to two shadow rays: one to a directional light and one to a
// positional light, each selected within its own group.
vec3 lights_evaluate_direct_lighting_per_group(
		vec3 hit_pos,
		vec3 N,
		vec3 V,
		MaterialProperties material,
		inout uint rng_state,
		bool is_indirect_bounce,
		uint light_count,
		uint instance_layers,
		uint p_receiver_shadow_mask) {
	vec3 result = vec3(0.0);
	uint directional_count = lights_directional_count(light_count);

	uint idx;
	float select_pdf;
	if (lights_select(hit_pos, 0u, directional_count, instance_layers, rng_state, idx, select_pdf)) {
		vec3 contribution = lights_evaluate_directional(lights_get(idx), hit_pos, N, V, material,
				rng_state, is_indirect_bounce, p_receiver_shadow_mask);
		result += contribution / max(select_pdf, 1e-10);
	}
	if (lights_select(hit_pos, directional_count, light_count - directional_count, instance_layers, rng_state, idx, select_pdf)) {
		vec3 contribution = lights_evaluate_positional(lights_get(idx), hit_pos, N, V, material,
				rng_state, is_indirect_bounce, p_receiver_shadow_mask);
		result += contribution / max(select_pdf, 1e-10);
	}
	return result;
}
