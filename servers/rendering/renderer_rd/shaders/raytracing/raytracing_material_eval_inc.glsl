// Material evaluation result - common output format for all hit groups.
// Standard materials and custom ShaderMaterials both produce this struct.
//
// Requires (before this file): raytracing_data_inc.glsl, bindless_textures[],
// raytracing_samplers_inc.glsl.

struct MaterialResult {
	vec3 albedo;
	float alpha;
	float roughness;
	float metalness;
	float specular; // Dielectric specular reflectance control [0..1], default 0.5 -> F0 = 0.04.
	vec3 emissive;
	float emission_indirect; // EMISSION_INDIRECT: weight of emissive (and unshaded) radiance on indirect paths.
	vec3 normal; // Final shading normal (world space, after normal mapping).
	vec3 backlight; // Light "leaking through" thin/translucent surfaces (BACKLIGHT).
	float sss_strength; // SSS_STRENGTH, 0 = off.
	float ao; // AO: baked occlusion of detail the mesh does not have. Applied to ambient and diffuse bounces of camera-visible hits.
	float ao_light_affect; // AO_LIGHT_AFFECT: how much AO also darkens direct light.
	vec4 transmittance_color; // SSS_TRANSMITTANCE_COLOR (linear rgb, strength in alpha), alpha 0 = off.
	float transmittance_depth; // SSS_TRANSMITTANCE_DEPTH
	float transmittance_boost; // SSS_TRANSMITTANCE_BOOST
	float clearcoat; // CLEARCOAT, 0 = off.
	float clearcoat_roughness; // CLEARCOAT_ROUGHNESS
	float rim; // RIM, 0 = off.
	float rim_tint; // RIM_TINT
	float anisotropy; // ANISOTROPY, 0 = off.
	vec2 anisotropy_flow; // ANISOTROPY_FLOW
	float glass_ior; // Index of refraction when the surface is glass (BaseMaterial3D refraction), 0 = not glass.
#ifdef RT_STRAND_HAIR
	vec4 hair_a; // Strand hair lobe parameters, see rt_hair_a.
	vec4 hair_b;
	vec4 hair_c; // variation, strand id, occlusion
	vec3 hair_tangent; // Strand direction, root to tip, world space.
#endif
};

// Sensible default for a mid-grey diffuse surface.
MaterialResult default_material_result(vec3 geometry_normal) {
	MaterialResult r;
	r.albedo = vec3(0.8);
	r.alpha = 1.0;
	r.roughness = 0.5;
	r.metalness = 0.0;
	r.specular = 0.5;
	r.emissive = vec3(0.0);
	r.emission_indirect = 1.0;
	r.normal = geometry_normal;
	r.backlight = vec3(0.0);
	r.sss_strength = 0.0;
	r.ao = 1.0;
	r.ao_light_affect = 0.0;
	r.transmittance_color = vec4(0.0);
	r.transmittance_depth = 0.1;
	r.transmittance_boost = 0.0;
	r.clearcoat = 0.0;
	r.clearcoat_roughness = 0.5;
	r.rim = 0.0;
	r.rim_tint = 0.0;
	r.anisotropy = 0.0;
	r.anisotropy_flow = vec2(1.0, 0.0);
	r.glass_ior = 0.0;
#ifdef RT_STRAND_HAIR
	r.hair_a = vec4(0.3, 3.0, 1.0, 1.0);
	r.hair_b = vec4(1.0, 1.0, 0.5, 0.0);
	r.hair_c = vec4(0.0, 0.0, 1.0, 0.0);
	r.hair_tangent = vec3(0.0, 1.0, 0.0);
#endif
	return r;
}

// ============================================================================
// TEXTURE SAMPLING
// ============================================================================

vec4 sample_bindless_texture(uint tex_idx, vec2 uv) {
	return texture(sampler2D(bindless_textures[nonuniformEXT(tex_idx)], SAMPLER_LINEAR_WITH_MIPMAPS_REPEAT), uv);
}

// Sample with point/nearest filtering (for pixel art textures).
vec4 sample_bindless_texture_point(uint tex_idx, vec2 uv) {
	return texture(sampler2D(bindless_textures[nonuniformEXT(tex_idx)], SAMPLER_NEAREST_REPEAT), uv);
}

// Sample a MaterialData *_texture with the appropriate filter based on material flags.
vec4 sample_material_texture(uint p_texture, vec2 uv, uint mat_flags) {
	uint tex_idx = rt_texture_index(p_texture);
	if ((mat_flags & RT_MAT_FLAG_POINT_FILTER) != 0u) {
		return sample_bindless_texture_point(tex_idx, uv);
	}
	return sample_bindless_texture(tex_idx, uv);
}

// ============================================================================
// UV ADDRESSING (plain UV1/UV2 or triplanar)
// ============================================================================

// Resolved texture addressing for one hit. Mirrors the UV setup that
// BaseMaterial3D generates for the rasterizer, so both mapping modes can be
// sampled through a single entry point.
struct MaterialUV {
	vec2 uv; // Mesh UV with scale/offset applied (plain mapping).
	vec3 triplanar_pos; // Scaled/offset position, object or world space.
	vec3 triplanar_weight; // Per-axis blend weights, normalized to sum 1.
	vec3 blend_normal; // Normal the weights came from, in the mapping space.
	bool triplanar;
	bool object_space; // Triplanar mapping runs in model space, not world space.
};

// Addressing parameters of one BaseMaterial3D UV channel.
struct MaterialUVChannel {
	vec3 scale;
	vec3 offset;
	float blend_sharpness;
	bool triplanar;
	bool object_space;
};

MaterialUVChannel material_uv1_channel(MaterialData mat) {
	MaterialUVChannel ch;
	ch.scale = mat.uv1_scale;
	ch.offset = mat.uv1_offset;
	ch.blend_sharpness = unpackHalf2x16(mat.blend_sharpness).x;
	ch.triplanar = (mat.flags & RT_MAT_FLAG_TRIPLANAR) != 0u;
	ch.object_space = (mat.flags & RT_MAT_FLAG_TRIPLANAR_WORLD) == 0u;
	return ch;
}

MaterialUVChannel material_uv2_channel(MaterialData mat) {
	MaterialUVChannel ch;
	vec2 z = unpackHalf2x16(mat.uv2_scale_offset_z);
	ch.scale = vec3(unpackHalf2x16(mat.uv2_scale_xy), z.x);
	ch.offset = vec3(unpackHalf2x16(mat.uv2_offset_xy), z.y);
	ch.blend_sharpness = unpackHalf2x16(mat.blend_sharpness).y;
	ch.triplanar = (mat.flags & RT_MAT_FLAG_UV2_TRIPLANAR) != 0u;
	ch.object_space = (mat.flags & RT_MAT_FLAG_UV2_TRIPLANAR_WORLD) == 0u;
	return ch;
}

// Build the addressing for a hit. `object_pos`/`object_normal` must be in
// decompressed model space (what the rasterizer sees as VERTEX/NORMAL);
// `world_pos`/`world_normal` are only used by world triplanar mode.
MaterialUV material_uv_compute(MaterialUVChannel ch, vec2 mesh_uv,
		vec3 object_pos, vec3 object_normal, vec3 world_pos, vec3 world_normal) {
	MaterialUV muv;
	muv.uv = mesh_uv * ch.scale.xy + ch.offset.xy;
	muv.triplanar_pos = vec3(0.0);
	muv.triplanar_weight = vec3(0.0);
	muv.blend_normal = world_normal;
	muv.triplanar = ch.triplanar;
	muv.object_space = ch.object_space;

	if (muv.triplanar) {
		vec3 pos = muv.object_space ? object_pos : world_pos;
		muv.blend_normal = muv.object_space ? object_normal : world_normal;

		vec3 weight = pow(abs(muv.blend_normal), vec3(ch.blend_sharpness));
		muv.triplanar_weight = weight / max(dot(weight, vec3(1.0)), 0.0001);

		muv.triplanar_pos = (pos * ch.scale + ch.offset) * vec3(1.0, -1.0, 1.0);
	}

	return muv;
}

// Ray-tracing stages only carry world-space hit data, so recover the model
// space that local triplanar mapping needs.
MaterialUV material_uv_channel_from_world(MaterialUVChannel ch, vec2 mesh_uv,
		vec3 world_pos, vec3 world_normal) {
	vec3 object_pos = vec3(0.0);
	vec3 object_normal = vec3(0.0);

	if (ch.triplanar && ch.object_space) {
		mat4 world_to_model = mat4(gl_WorldToObjectEXT);
		object_pos = (world_to_model * vec4(world_pos, 1.0)).xyz;
		object_normal = normalize(mat3(world_to_model) * world_normal);
	}

	return material_uv_compute(ch, mesh_uv, object_pos, object_normal, world_pos, world_normal);
}

MaterialUV material_uv_from_world(MaterialData mat, GeometryData geom, vec2 mesh_uv,
		vec3 world_pos, vec3 world_normal) {
	return material_uv_channel_from_world(material_uv1_channel(mat), mesh_uv, world_pos, world_normal);
}

// Sample a material texture through the resolved addressing.
vec4 material_uv_sample(uint tex_idx, MaterialUV muv, uint mat_flags) {
	if (!muv.triplanar) {
		return sample_material_texture(tex_idx, muv.uv, mat_flags);
	}

	vec3 p = muv.triplanar_pos;
	vec3 w = muv.triplanar_weight;
	vec4 samp = sample_material_texture(tex_idx, p.xy, mat_flags) * w.z;
	samp += sample_material_texture(tex_idx, p.xz, mat_flags) * w.y;
	samp += sample_material_texture(tex_idx, p.zy * vec2(-1.0, 1.0), mat_flags) * w.x;
	return samp;
}

// BaseMaterial3D heightmap (parallax mapping) like the generated fragment code: shifts the plain UV along the view
// direction in tangent space. Not combined with triplanar mapping.
float material_heightmap_depth(MaterialData mat, vec2 uv) {
	float h = sample_material_texture(mat.heightmap_texture, uv, mat.flags).r;
	return (mat.flags & RT_MAT_FLAG_HEIGHTMAP_INVERT) != 0u ? h : 1.0 - h;
}

vec2 material_heightmap_uv(MaterialData mat, vec2 base_uv, vec3 view_world, vec3 tangent, vec3 bitangent, vec3 normal) {
	vec2 flip = unpackHalf2x16(mat.heightmap_flip);
	vec3 view_dir = normalize(vec3(dot(view_world, tangent * flip.x), dot(view_world, -bitangent * flip.y), dot(view_world, normal)));
	if ((mat.flags & RT_MAT_FLAG_HEIGHTMAP_DEEP) == 0u) {
		float depth = material_heightmap_depth(mat, base_uv);
		return base_uv - view_dir.xy * depth * mat.heightmap_scale * 0.01;
	}
	float min_layers = float(mat.heightmap_layers & 0xFFFFu);
	float max_layers = float(mat.heightmap_layers >> 16u);
	float num_layers = mix(max_layers, min_layers, abs(view_dir.z));
	float layer_depth = 1.0 / num_layers;
	vec2 delta = view_dir.xy * mat.heightmap_scale * 0.01 / num_layers;
	vec2 ofs = base_uv;
	float depth = material_heightmap_depth(mat, ofs);
	float current_depth = 0.0;
	for (int i = 0; i < 64 && current_depth < depth; i++) {
		ofs -= delta;
		depth = material_heightmap_depth(mat, ofs);
		current_depth += layer_depth;
	}
	vec2 prev_ofs = ofs + delta;
	float after_depth = depth - current_depth;
	float before_depth = material_heightmap_depth(mat, prev_ofs) - current_depth + layer_depth;
	float weight = after_depth / (after_depth - before_depth);
	return mix(ofs, prev_ofs, weight);
}

// BaseMaterial3D detail layers: the albedo and normal textures blend in by the detail albedo's alpha, the result by the mask.
struct MaterialDetail {
	vec4 albedo_tex;
	vec4 normal_tex;
	float mask;
};

MaterialDetail material_detail_sample(MaterialData mat, MaterialUV muv, vec2 mesh_uv2, vec3 world_pos, vec3 world_normal) {
	MaterialDetail d;
	MaterialUV detail_uv = muv;
	if ((mat.flags & RT_MAT_FLAG_DETAIL_UV2) != 0u) {
		detail_uv = material_uv_channel_from_world(material_uv2_channel(mat), mesh_uv2, world_pos, world_normal);
	}
	d.albedo_tex = material_uv_sample(mat.detail_albedo_texture, detail_uv, mat.flags);
	d.normal_tex = material_uv_sample(mat.detail_normal_texture, detail_uv, mat.flags);
	d.mask = material_uv_sample(mat.detail_mask_texture, muv, mat.flags).r;
	return d;
}

vec3 material_detail_albedo(MaterialData mat, MaterialDetail d, vec3 albedo) {
	vec3 detail;
	if (mat.detail_blend_mode == 1u) {
		detail = mix(albedo, albedo + d.albedo_tex.rgb, d.albedo_tex.a);
	} else if (mat.detail_blend_mode == 2u) {
		detail = mix(albedo, albedo - d.albedo_tex.rgb, d.albedo_tex.a);
	} else if (mat.detail_blend_mode == 3u) {
		detail = mix(albedo, albedo * d.albedo_tex.rgb, d.albedo_tex.a);
	} else {
		detail = mix(albedo, d.albedo_tex.rgb, d.albedo_tex.a);
	}
	return mix(albedo, detail, d.mask);
}

// p_normal_xy is the base normal map's xy in [0, 1] (0.5 = flat). Returns the combined xy in [0, 1].
vec2 material_detail_normal_xy(MaterialData mat, MaterialDetail d, vec2 p_normal_xy) {
	vec2 combined;
	if ((mat.flags & RT_MAT_FLAG_DETAIL_WHITEOUT) != 0u) {
		vec3 base_n = vec3(p_normal_xy * 2.0 - 1.0, 0.0);
		base_n.z = sqrt(max(0.0, 1.0 - dot(base_n.xy, base_n.xy)));
		vec3 detail_n = vec3(d.normal_tex.xy * 2.0 - 1.0, 0.0);
		detail_n.z = sqrt(max(0.0, 1.0 - dot(detail_n.xy, detail_n.xy)));
		detail_n = normalize(vec3(base_n.xy + detail_n.xy, base_n.z * detail_n.z));
		combined = mix(p_normal_xy, detail_n.xy * 0.5 + 0.5, d.albedo_tex.a);
	} else {
		combined = mix(p_normal_xy, d.normal_tex.xy, d.albedo_tex.a);
	}
	return mix(p_normal_xy, combined, d.mask);
}

// World-space tangent frame implied by triplanar mapping. Normal maps on a
// triplanar material are authored against these axes rather than the mesh
// tangents, so they replace the fetched frame.
void material_uv_triplanar_tangents(MaterialUV muv, out vec3 tangent, out vec3 binormal) {
	vec3 n = abs(muv.blend_normal);

	tangent = vec3(0.0, 0.0, -1.0) * n.x;
	tangent += vec3(1.0, 0.0, 0.0) * n.y;
	tangent += vec3(1.0, 0.0, 0.0) * n.z;
	tangent = normalize(tangent);

	binormal = vec3(0.0, 1.0, 0.0) * n.x;
	binormal += vec3(0.0, 0.0, -1.0) * n.y;
	binormal += vec3(0.0, 1.0, 0.0) * n.z;
	binormal = normalize(binormal);

	if (muv.object_space) {
		// Match compute_hit_data: normalized columns keep uniformly scaled
		// instances from skewing the frame.
		mat3 model_rotation = mat3(gl_ObjectToWorldEXT);
		mat3 object_to_world = mat3(
				normalize(model_rotation[0]),
				normalize(model_rotation[1]),
				normalize(model_rotation[2]));
		tangent = normalize(object_to_world * tangent);
		binormal = normalize(object_to_world * binormal);
	}
}

// ============================================================================
// ROUGHNESS / METALLIC / AO
// ============================================================================

// dot(texel, mask) with the BaseMaterial3D texture channel mask of p_texture.
float material_texture_channel(vec4 p_texel, uint p_texture) {
	uint channel = rt_texture_channel(p_texture);
	return channel == RT_TEXTURE_CHANNEL_GRAYSCALE ? dot(p_texel.rgb, vec3(0.333333)) : p_texel[channel];
}

// ROUGHNESS and METALLIC (x, y) of BaseMaterial3D from already sampled textures.
vec2 material_roughness_metallic_from_texels(MaterialData mat, vec4 p_roughness_tex, vec4 p_metallic_tex) {
	vec3 params = rt_material_surface_params(mat);
	return clamp(vec2(
						 material_texture_channel(p_roughness_tex, mat.roughness_texture) * params.x,
						 material_texture_channel(p_metallic_tex, mat.metallic_texture) * params.y),
			0.0, 1.0);
}

// ROUGHNESS and METALLIC (x, y) of BaseMaterial3D. ORM materials share one texture fetch.
vec2 material_roughness_metallic(MaterialData mat, MaterialUV muv) {
	vec4 roughness_tex = material_uv_sample(mat.roughness_texture, muv, mat.flags);
	vec4 metallic_tex = rt_texture_index(mat.metallic_texture) == rt_texture_index(mat.roughness_texture)
			? roughness_tex
			: material_uv_sample(mat.metallic_texture, muv, mat.flags);
	return material_roughness_metallic_from_texels(mat, roughness_tex, metallic_tex);
}

// AO of BaseMaterial3D (1.0 when disabled). UV1 only: AO on UV2 is not mirrored. The baked value is applied once, at
// the hit seen by the camera (see rt_ao_ambient_factor()), on top of the occlusion the path tracer traces itself.
float material_ao(MaterialData mat, MaterialUV muv) {
	return material_texture_channel(material_uv_sample(mat.ao_texture, muv, mat.flags), mat.ao_texture);
}

// ============================================================================
// EMISSION
// ============================================================================

// Raw emission output of BaseMaterial3D for one hit (before exposure
// normalization). Mirrors the generated fragment code: the emission texture
// defaults to black, and the operator combines it with the emission color.
vec3 material_emission(MaterialData mat, MaterialUV uv1, vec2 mesh_uv2, vec3 world_pos, vec3 world_normal) {
	vec3 emission_tex = vec3(0.0);
	if ((mat.flags & RT_MAT_FLAG_HAS_EMISSION_TEX) != 0u) {
		MaterialUV muv = uv1;
		if ((mat.flags & RT_MAT_FLAG_EMISSION_UV2) != 0u) {
			muv = material_uv_channel_from_world(material_uv2_channel(mat), mesh_uv2, world_pos, world_normal);
		}
		emission_tex = material_uv_sample(mat.emission_texture, muv, mat.flags).rgb;
	}
	vec3 emission = (mat.flags & RT_MAT_FLAG_EMISSION_ADD) != 0u
			? mat.emission_color + emission_tex
			: mat.emission_color * emission_tex;
	return emission * mat.emission_strength;
}
