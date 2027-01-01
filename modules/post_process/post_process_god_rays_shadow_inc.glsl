// Shared by the shadow-map light shafts (post_process_god_rays_shadow.glsl, post_process_god_rays_blend.glsl). The including
// shader declares the push constant `params` (ray, sun_view, shape, phase and depth are used here).

// The depth a shaft pixel is compared by: the view depth of the surface, or far beyond the largest distance for the sky.
float shaft_depth(float p_depth_buffer) {
	if (p_depth_buffer <= 0.000001) { // Reversed depth: 0 is the far plane, nothing was drawn there.
		return params.shape.w * 4.0;
	}
	float z = params.depth.x * p_depth_buffer + params.depth.y;
	float w = params.depth.z * p_depth_buffer + params.depth.w;
	return abs(z / w);
}

// Henyey-Greenstein, divided by its value toward the sun (1 looking at the sun, smaller the farther away), plus a share that
// scatters evenly in all directions so that the shafts also show with the sun off the screen.
float phase_ratio(float p_cos) {
	float g = params.phase.x;
	float one_minus = 1.0 - g;
	float denominator = max(1.0 + g * g - 2.0 * g * p_cos, 0.0001);
	float lobe = pow((one_minus * one_minus) / denominator, 1.5);
	return mix(lobe, 1.0, params.phase.z);
}

// Not normalized, the z is -1: a point of the ray at view depth t is at ray * t.
vec3 view_ray(vec2 p_uv) {
	vec2 ndc = p_uv * 2.0 - 1.0;
	return vec3((ndc.x + params.ray.y) * params.ray.x, (ndc.y + params.ray.w) * params.ray.z, -1.0);
}
