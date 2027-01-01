#[compute]
#version 450

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

// Runs after the opaque pass: brightens what the scene has already lit and shadowed, below the water level.
layout(set = 0, binding = 0, rgba16f) uniform image2D color_image;
layout(set = 0, binding = 1) uniform sampler2D depth_texture;
layout(set = 0, binding = 2) uniform sampler2D caustic_map;
layout(set = 0, binding = 3, std430) restrict readonly buffer ApplyBuffer {
	mat4 inv_projection;
	mat4 camera_to_world;
	mat4 world_to_clip;
	vec4 window; // origin x, origin z, size in meters, water level
	vec4 tint; // rgb, strength
	vec4 limits; // fade depth, raster width, raster height, flip y (1 or -1)
	vec4 sun; // direction to the sun, how much the occlusion test counts
	vec4 shadow; // reach in meters, thickness in meters, steps
}
A;

vec3 world_at(ivec2 px, vec2 raster) {
	float d = texelFetch(depth_texture, px, 0).r;
	vec2 uv = (vec2(px) + 0.5) / raster;
	vec4 ndc = vec4(uv.x * 2.0 - 1.0, (uv.y * 2.0 - 1.0) * A.limits.w, d, 1.0);
	vec4 v = A.inv_projection * ndc;
	return (A.camera_to_world * vec4(v.xyz / v.w, 1.0)).xyz;
}

// Whether the sun reaches this point: a short march towards the sun, tested against the depth buffer. It sees
// what is on the screen, so an occluder behind the camera or off to the side casts no shadow here.
float sun_visibility(vec3 p, ivec2 px, vec2 raster) {
	if (A.sun.w <= 0.0) {
		return 1.0;
	}
	int steps = int(A.shadow.z);
	float jitter = fract(sin(dot(vec2(px), vec2(12.9898, 78.233))) * 43758.5453);
	for (int i = 0; i < steps; i++) {
		float t = (float(i) + jitter) / float(steps) * A.shadow.x + 0.1;
		vec4 clip = A.world_to_clip * vec4(p + A.sun.xyz * t, 1.0);
		if (clip.w <= 0.0) {
			break;
		}
		vec3 ndc = clip.xyz / clip.w;
		vec2 uv = vec2(ndc.x * 0.5 + 0.5, ndc.y * A.limits.w * 0.5 + 0.5);
		if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) {
			break;
		}
		float ds = texelFetch(depth_texture, ivec2(uv * raster), 0).r;
		if (ds <= 0.0000001) {
			continue;
		}
		vec4 vs = A.inv_projection * vec4(ndc.x, ndc.y, ds, 1.0);
		float z_scene = -vs.z / vs.w;
		float z_ray = clip.w;
		if (z_ray > z_scene + 0.05 && z_ray - z_scene < A.shadow.y) {
			return 1.0 - A.sun.w;
		}
	}
	return 1.0;
}

void main() {
	ivec2 px = ivec2(gl_GlobalInvocationID.xy);
	vec2 raster = A.limits.yz;
	if (px.x >= int(raster.x) || px.y >= int(raster.y)) {
		return;
	}
	float d = texelFetch(depth_texture, px, 0).r;
	if (d <= 0.0000001) {
		return; // sky (reverse depth)
	}
	vec3 p = world_at(px, raster);
	float level = A.window.w;
	if (p.y > level + 0.02) {
		return;
	}
	vec2 uv = (p.xz - A.window.xy) / A.window.z;
	if (uv.x <= 0.0 || uv.y <= 0.0 || uv.x >= 1.0 || uv.y >= 1.0) {
		return;
	}
	// Surface direction from the neighbors, so that walls do not get a stretched pattern.
	ivec2 px_x = min(px + ivec2(1, 0), ivec2(raster) - 1);
	ivec2 px_y = min(px + ivec2(0, 1), ivec2(raster) - 1);
	vec3 n = normalize(cross(world_at(px_x, raster) - p, world_at(px_y, raster) - p));
	float facing = smoothstep(0.35, 0.75, abs(n.y));

	float depth = level - p.y;
	float in_water = smoothstep(0.0, 0.25, depth);
	float absorb = exp(-max(depth, 0.0) / max(A.limits.x, 0.1));
	// Light is moved, not made: the floor is multiplied by the ratio to flat water, brighter in the lines and
	// darker between them, so the mean brightness stays. Pattern strength falls with depth and in shadow.
	float ratio = textureLod(caustic_map, uv, 0.0).r;
	float reach = in_water * absorb * facing * sun_visibility(p, px, raster);
	vec3 change = A.tint.rgb * (A.tint.w * (ratio - 1.0) * reach);
	vec4 col = imageLoad(color_image, px);
	col.rgb *= max(vec3(1.0) + change, vec3(0.0));
	imageStore(color_image, px, col);
}
