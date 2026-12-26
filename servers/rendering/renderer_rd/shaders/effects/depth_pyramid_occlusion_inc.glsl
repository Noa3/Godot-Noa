// Occlusion test against a depth pyramid built by RendererRD::DepthPyramid (farthest chain).
//
// The pyramid texture has its mip 0 at half the depth buffer size; every texel holds the farthest
// depth of the region it covers (Godot uses reversed Z: near = 1, far = 0, so "farthest" = smallest).
// `view_projection` must be the matrix the pyramid was built with (DepthPyramid::get_view_projection),
// `p_pyramid_size` the size of mip 0 and `p_mip_count` its number of mips.
//
// Both functions are conservative: when the object touches or crosses the near plane they return false
// (visible). They only look at what is behind the old depth, so objects that just became visible must be
// handled by a second pass with the new pyramid.

bool depth_pyramid_is_aabb_occluded(sampler2D p_pyramid, mat4 p_view_projection, vec3 p_aabb_min, vec3 p_aabb_max, vec2 p_pyramid_size, int p_mip_count) {
	vec2 uv_min = vec2(1e30);
	vec2 uv_max = vec2(-1e30);
	float nearest = 0.0; // Reversed Z: the nearest point of the box has the largest depth.

	for (int i = 0; i < 8; i++) {
		vec3 corner = vec3((i & 1) != 0 ? p_aabb_max.x : p_aabb_min.x, (i & 2) != 0 ? p_aabb_max.y : p_aabb_min.y, (i & 4) != 0 ? p_aabb_max.z : p_aabb_min.z);
		vec4 clip = p_view_projection * vec4(corner, 1.0);
		if (clip.w <= 0.0001) {
			return false; // Behind or at the camera plane: treat as visible.
		}
		vec3 ndc = clip.xyz / clip.w;
		vec2 uv = ndc.xy * 0.5 + 0.5;
		uv_min = min(uv_min, uv);
		uv_max = max(uv_max, uv);
		nearest = max(nearest, ndc.z);
	}

	if (any(greaterThan(uv_min, vec2(1.0))) || any(lessThan(uv_max, vec2(0.0)))) {
		return false; // Outside the old view: no information.
	}
	uv_min = clamp(uv_min, vec2(0.0), vec2(1.0));
	uv_max = clamp(uv_max, vec2(0.0), vec2(1.0));

	vec2 extent_px = (uv_max - uv_min) * p_pyramid_size;
	float mip = ceil(log2(max(max(extent_px.x, extent_px.y), 1.0)));
	mip = clamp(mip, 0.0, float(p_mip_count - 1));

	// At this mip the rectangle covers at most 2x2 texels.
	float farthest = textureLod(p_pyramid, vec2(uv_min.x, uv_min.y), mip).x;
	farthest = min(farthest, textureLod(p_pyramid, vec2(uv_max.x, uv_min.y), mip).x);
	farthest = min(farthest, textureLod(p_pyramid, vec2(uv_min.x, uv_max.y), mip).x);
	farthest = min(farthest, textureLod(p_pyramid, vec2(uv_max.x, uv_max.y), mip).x);

	// Hidden when even the nearest point of the object is behind the farthest occluder depth.
	return nearest < farthest;
}

bool depth_pyramid_is_sphere_occluded(sampler2D p_pyramid, mat4 p_view_projection, vec3 p_center, float p_radius, vec2 p_pyramid_size, int p_mip_count) {
	return depth_pyramid_is_aabb_occluded(p_pyramid, p_view_projection, p_center - vec3(p_radius), p_center + vec3(p_radius), p_pyramid_size, p_mip_count);
}
