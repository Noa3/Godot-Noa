// Godot-Noa: reading the shadow maps of the lights at any point of the view space, for spatial shaders that march through a volume
// (fog zones, light beams). Shared by the clustered and the mobile renderer, which both bind the same light and shadow data.
//
// The lights are not known to the shader by number: a shader finds the light that sits at a given place or points in a given
// direction (what a node knows from its Light3D), and then asks for the shadow at a point. Everything comes from the data the
// renderer already uploaded for this render (matrices, bias, atlas rectangles), so cached or staggered shadow maps stay valid.
// All positions and directions are in view space, the same space as VERTEX in fragment().
// A light without a shadow, or a scene without shadows, gives 1.0 (fully lit).

#if defined(MODE_RENDER_DEPTH) || defined(SHADOWS_DISABLED)

int shadow_find_directional(vec3 p_to_light) {
	return -1;
}
int shadow_find_omni(vec3 p_position) {
	return -1;
}
int shadow_find_spot(vec3 p_position) {
	return -1;
}
float shadow_directional(int p_index, vec3 p_position) {
	return 1.0;
}
float shadow_omni(int p_index, vec3 p_position) {
	return 1.0;
}
float shadow_spot(int p_index, vec3 p_position) {
	return 1.0;
}

#else

// The directional light whose direction (toward the light) is closest to the given one, or -1.
int shadow_find_directional(vec3 p_to_light) {
	vec3 wanted = normalize(p_to_light);
	int best = -1;
	float best_dot = 0.99;
	for (uint i = 0; i < 8; i++) {
		if (i >= scene_data_block.data.directional_light_count) {
			break;
		}
		float d = dot(normalize(directional_lights.data[i].direction), wanted);
		if (d > best_dot) {
			best_dot = d;
			best = int(i);
		}
	}
	return best;
}

// The omni light closest to the given position (within half a meter), or -1.
int shadow_find_omni(vec3 p_position) {
	int best = -1;
	float best_distance = 0.5;
	uint count = scene_data_block.data.light_counts & 0xFFFFu;
	for (uint i = 0; i < count; i++) {
		float d = distance(omni_lights.data[i].position, p_position);
		if (d < best_distance) {
			best_distance = d;
			best = int(i);
		}
	}
	return best;
}

int shadow_find_spot(vec3 p_position) {
	int best = -1;
	float best_distance = 0.5;
	uint count = scene_data_block.data.light_counts >> 16;
	for (uint i = 0; i < count; i++) {
		float d = distance(spot_lights.data[i].position, p_position);
		if (d < best_distance) {
			best_distance = d;
			best = int(i);
		}
	}
	return best;
}

float shadow_directional(int p_index, vec3 p_position) {
	if (p_index < 0 || directional_lights.data[p_index].shadow_opacity <= 0.001) {
		return 1.0;
	}
	uint i = uint(p_index);
	float depth_z = -p_position.z;
	vec3 light_dir = directional_lights.data[i].direction;
	vec4 v;
	vec4 coord;
	// The splits as the renderer delivered them for this render.
	if (depth_z < directional_lights.data[i].shadow_split_offsets.x) {
		v = vec4(p_position + light_dir * directional_lights.data[i].shadow_bias.x, 1.0);
		coord = directional_lights.data[i].shadow_matrix1 * v;
	} else if (depth_z < directional_lights.data[i].shadow_split_offsets.y) {
		v = vec4(p_position + light_dir * directional_lights.data[i].shadow_bias.y, 1.0);
		coord = directional_lights.data[i].shadow_matrix2 * v;
	} else if (depth_z < directional_lights.data[i].shadow_split_offsets.z) {
		v = vec4(p_position + light_dir * directional_lights.data[i].shadow_bias.z, 1.0);
		coord = directional_lights.data[i].shadow_matrix3 * v;
	} else {
		v = vec4(p_position + light_dir * directional_lights.data[i].shadow_bias.w, 1.0);
		coord = directional_lights.data[i].shadow_matrix4 * v;
	}
	coord /= coord.w;
	float shadow = textureProj(sampler2DShadow(directional_shadow_atlas, shadow_sampler), vec4(coord.xy, coord.z, 1.0));
	shadow = mix(1.0, shadow, directional_lights.data[i].shadow_opacity);
	// The shadow fades out with distance, as on surfaces (the fade distances are negative view depths).
	return mix(shadow, 1.0, smoothstep(directional_lights.data[i].fade_from, directional_lights.data[i].fade_to, p_position.z));
}

float shadow_omni(int p_index, vec3 p_position) {
	if (p_index < 0 || omni_lights.data[p_index].shadow_opacity <= 0.001) {
		return 1.0;
	}
	uint idx = uint(p_index);
	vec2 texel_size = scene_data_block.data.shadow_atlas_pixel_size;
	vec4 uv_rect = omni_lights.data[idx].atlas_rect;
	uv_rect.xy += texel_size;
	uv_rect.zw -= texel_size * 2.0;
	// Omni lights use direction.xy to store the offset between the two paraboloid regions.
	vec2 flip_offset = omni_lights.data[idx].direction.xy;

	vec3 local_vert = (omni_lights.data[idx].shadow_matrix * vec4(p_position, 1.0)).xyz;
	float shadow_len = length(local_vert);
	vec3 shadow_sample = normalize(local_vert);
	if (shadow_sample.z >= 0.0) {
		uv_rect.xy += flip_offset;
	}
	shadow_sample.z = 1.0 + abs(shadow_sample.z);
	vec2 pos = shadow_sample.xy / shadow_sample.z;
	pos = pos * 0.5 + 0.5;
	pos = uv_rect.xy + pos * uv_rect.zw;
	float depth = 1.0 - (shadow_len - omni_lights.data[idx].shadow_bias) * omni_lights.data[idx].inv_radius;
	float shadow = textureProj(sampler2DShadow(shadow_atlas, shadow_sampler), vec4(pos, depth, 1.0));
	return mix(1.0, shadow, omni_lights.data[idx].shadow_opacity);
}

float shadow_spot(int p_index, vec3 p_position) {
	if (p_index < 0 || spot_lights.data[p_index].shadow_opacity <= 0.001) {
		return 1.0;
	}
	uint idx = uint(p_index);
	vec4 splane = spot_lights.data[idx].shadow_matrix * vec4(p_position, 1.0);
	if (splane.w <= 0.0) {
		return 1.0; // Behind the light.
	}
	splane.z += spot_lights.data[idx].shadow_bias;
	splane /= splane.w;
	vec2 shadow_uv = splane.xy * spot_lights.data[idx].atlas_rect.zw + spot_lights.data[idx].atlas_rect.xy;
	float shadow = textureProj(sampler2DShadow(shadow_atlas, shadow_sampler), vec4(shadow_uv, splane.z, 1.0));
	return mix(1.0, shadow, spot_lights.data[idx].shadow_opacity);
}

#endif // MODE_RENDER_DEPTH || SHADOWS_DISABLED
