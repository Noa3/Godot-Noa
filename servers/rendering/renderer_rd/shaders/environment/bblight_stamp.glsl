#[compute]

#version 450

#VERSION_DEFINES

// BBLight: writes the shapes of moving objects (SDF proxies) into a cascade's distance field.
// The field holds the distance to the nearest solid voxel in cells, stored as (distance + 1) / 255.
// A proxy lowers the stored value (min), so every ray that marches the field sees the object.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(r8, set = 0, binding = 0) uniform restrict image3D sdf;

// Four vec4 per proxy: three rows that map a voxel index (+ 0.5) to the proxy's local space in meters, then the shape.
// shape.x: 0 = box (yzw = half extents), 1 = sphere (y = radius), 2 = capsule (y = radius, z = half length along local Y).
layout(set = 0, binding = 1, std430) restrict readonly buffer Proxies {
	vec4 data[];
}
proxies;

layout(push_constant, std430) uniform Params {
	uint first_proxy; // Index of this cascade's first proxy in the buffer.
	uint proxy_count;
	uint grid_size;
	float meters_to_cells; // min(1, y_mult) / cell_size, never overestimates the distance in the scaled space.
}
params;

float proxy_distance(vec3 local, vec4 shape) {
	if (shape.x < 0.5) {
		vec3 q = abs(local) - shape.yzw;
		return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
	} else if (shape.x < 1.5) {
		return length(local) - shape.y;
	} else {
		local.y -= clamp(local.y, -shape.z, shape.z);
		return length(local) - shape.y;
	}
}

void main() {
	ivec3 pos = ivec3(gl_GlobalInvocationID);
	if (any(greaterThanEqual(pos, ivec3(params.grid_size)))) {
		return;
	}

	vec3 p = vec3(pos) + 0.5;
	float best = 1.0e6;

	for (uint i = 0; i < params.proxy_count; i++) {
		uint base = (params.first_proxy + i) * 4;
		vec4 r0 = proxies.data[base + 0];
		vec4 r1 = proxies.data[base + 1];
		vec4 r2 = proxies.data[base + 2];
		vec4 shape = proxies.data[base + 3];

		vec3 local = vec3(dot(r0.xyz, p) + r0.w, dot(r1.xyz, p) + r1.w, dot(r2.xyz, p) + r2.w);
		best = min(best, proxy_distance(local, shape));
	}

	// Meters to cells. A voxel counts as solid when its center is within half a cell of the surface,
	// like the voxelization of static meshes, so objects smaller than a cell still block rays.
	float cells = max(best * params.meters_to_cells - 0.5, 0.0);
	float value = min(cells + 1.0, 255.0) / 255.0;

	float old = imageLoad(sdf, pos).r;
	if (value < old) {
		imageStore(sdf, pos, vec4(value));
	}
}
