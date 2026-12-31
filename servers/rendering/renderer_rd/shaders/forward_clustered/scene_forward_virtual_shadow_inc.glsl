// Godot-Noa: the sun's virtual shadow map (design: docs/godot-noa/VIRTUAL_SHADOW_MAPS.md).
//
// The sun's shadow is kept as clip levels around the camera, each cut into pages of 128 x 128 texels. A pixel uses the
// level whose texels are about as big as the pixel, looks the page of its position up in the page table (virtual_shadow_table,
// wrap-around, so a window that follows the camera keeps its pages) and compares its depth with the page in the pool.
// virtual_shadow_header holds, in vec4s: 0-2 the rows of the map from view space to light space (x, y: the plane the
// pages lie in; z points towards the light), 3 = level count, level scale, bias, normal bias; 4 = 1 / pool width,
// 1 / pool height, pages per row; 5 + L = level L: z of the near plane, depth range, page size, texel size.

#define VIRTUAL_SHADOW_LEVEL_PAGES 64u
#define VIRTUAL_SHADOW_PAGE_TEXELS 128.0

// Where p_ls (light space x, y) is in the pool: the texel coordinate, inside its page by at least a texel so that the filter
// of the compare stays in the page. False if the page of the level has no valid content.
bool virtual_shadow_locate_in_level(uint p_level, vec2 p_ls, out vec2 r_pool_texel) {
	float page_size = virtual_shadow_header[5u + p_level].z;
	vec2 page_position = p_ls / page_size;
	ivec2 page = ivec2(floor(page_position));
	uvec2 wrapped = uvec2(page) & uvec2(VIRTUAL_SHADOW_LEVEL_PAGES - 1u);
	uvec2 entry = virtual_shadow_table[(p_level * VIRTUAL_SHADOW_LEVEL_PAGES + wrapped.y) * VIRTUAL_SHADOW_LEVEL_PAGES + wrapped.x];
	uint coordinates = (uint(page.x) & 0xFFFFu) | ((uint(page.y) & 0xFFFFu) << 16u);
	if ((entry.x & 0x80000000u) == 0u || entry.y != coordinates) {
		return false;
	}
	uint physical = entry.x & 0x3FFFFFFFu;
	uint pages_per_row = uint(virtual_shadow_header[4].z);
	vec2 corner = vec2(float(physical % pages_per_row), float(physical / pages_per_row)) * VIRTUAL_SHADOW_PAGE_TEXELS;
	r_pool_texel = corner + clamp(fract(page_position) * VIRTUAL_SHADOW_PAGE_TEXELS, vec2(1.0), vec2(VIRTUAL_SHADOW_PAGE_TEXELS - 1.0));
	return true;
}

// The same, for the level a pixel wants or, if its page is not there, the next coarser ones.
bool virtual_shadow_locate(uint p_level, uint p_level_count, vec2 p_ls, out vec2 r_pool_texel, out uint r_level) {
	for (uint l = p_level; l < p_level_count && l < p_level + 3u; l++) {
		if (virtual_shadow_locate_in_level(l, p_ls, r_pool_texel)) {
			r_level = l;
			return true;
		}
	}
	return false;
}

// The shadow of directional light p_light at p_vertex (view space), 1 = lit. r_found is false if no page can tell: the caller uses the cascades.
float virtual_shadow_directional(uint p_light, vec3 p_vertex, vec3 p_geo_normal, vec3 p_light_dir, float p_depth_z, float p_taa_frame_count, out bool r_found) {
	r_found = false;

	uint level_count = uint(virtual_shadow_header[3].x);
	float level_scale = virtual_shadow_header[3].y;
	uint level = uint(clamp(floor(log2(max(p_depth_z, 0.0001)) + level_scale + 0.5), 0.0, float(level_count - 1u)));

	vec4 level_data = virtual_shadow_header[5u + level];
	float zfar = level_data.y;
	float texel_size = level_data.w;

	// Bias like the cascades: along the light by a part of the depth range, along the surface by texels.
	float soft_scale = max(directional_lights.data[p_light].soft_shadow_scale, 1.0);
	vec3 biased = p_vertex + p_light_dir * (virtual_shadow_header[3].z * zfar * soft_scale);
	vec3 base_normal_bias = p_geo_normal * (1.0 - max(0.0, dot(p_light_dir, -p_geo_normal)));
	vec3 normal_bias = base_normal_bias * (virtual_shadow_header[3].w * texel_size);
	normal_bias -= p_light_dir * dot(p_light_dir, normal_bias);
	biased += normal_bias;

	vec4 row0 = virtual_shadow_header[0];
	vec4 row1 = virtual_shadow_header[1];
	vec4 row2 = virtual_shadow_header[2];
	vec3 ls = vec3(dot(row0.xyz, biased) + row0.w, dot(row1.xyz, biased) + row1.w, dot(row2.xyz, biased) + row2.w);

	// Depth of the receiver in the pool: 1 at the near plane of the pages, 0 at their far plane.
	float depth = 1.0 - (level_data.x - ls.z) / zfar;

	// How the depth of the receiver's plane changes with the position, in light space (meters), so that a filter that
	// reaches over a few texels does not shadow the surface itself.
	vec3 normal_ls = vec3(dot(row0.xyz, p_geo_normal), dot(row1.xyz, p_geo_normal), dot(row2.xyz, p_geo_normal));
	vec2 slope = vec2(0.0);
	if (normal_ls.z > 0.05) {
		slope = -normal_ls.xy / (normal_ls.z * zfar);
		float slope_length = length(slope);
		float slope_limit = 5.0 / zfar;
		if (slope_length > slope_limit) {
			slope *= slope_limit / slope_length;
		}
	}

	vec2 center_texel;
	uint level_used;
	if (!virtual_shadow_locate(level, level_count, ls.xy, center_texel, level_used)) {
		return 1.0;
	}
	r_found = true;

	vec2 pool_size_inverse = virtual_shadow_header[4].xy;
	float used_texel_size = virtual_shadow_header[5u + level_used].w;
	float used_zfar = virtual_shadow_header[5u + level_used].y;
	// The depth of the same point in the level that was found (a coarser level has its own near plane and range).
	float used_depth = 1.0 - (virtual_shadow_header[5u + level_used].x - ls.z) / used_zfar;
	vec2 used_slope = slope * zfar / used_zfar;

	float center = textureProj(sampler2DShadow(virtual_shadow_pool, shadow_sampler), vec4(center_texel * pool_size_inverse, used_depth, 1.0));
	if (sc_directional_soft_shadow_samples() == 0) {
		return center;
	}

	mat2 disk_rotation;
	{
		float r = quick_hash(gl_FragCoord.xy + vec2(p_taa_frame_count * 5.588238)) * 2.0 * M_PI;
		float sr = sin(r);
		float cr = cos(r);
		disk_rotation = mat2(vec2(cr, -sr), vec2(sr, cr));
	}

	float sum = 0.0;
	float kernel_scale = directional_lights.data[p_light].soft_shadow_scale;

	SPEC_CONSTANT_LOOP_ANNOTATION
	for (uint i = 0; i < sc_directional_soft_shadow_samples(); i++) {
		vec2 offset_texels = kernel_scale * (disk_rotation * scene_data_block.data.directional_soft_shadow_kernel[i].xy);
		vec2 offset = offset_texels * used_texel_size;
		vec2 tap_texel;
		uint tap_level;
		float tap = center;
		if (virtual_shadow_locate(level_used, level_count, ls.xy + offset, tap_texel, tap_level) && tap_level == level_used) {
			tap = textureProj(sampler2DShadow(virtual_shadow_pool, shadow_sampler), vec4(tap_texel * pool_size_inverse, used_depth + dot(offset, used_slope), 1.0));
		}
		sum += tap;
	}
	return sum * (1.0 / float(sc_directional_soft_shadow_samples()));
}
