#[compute]

#version 460

#VERSION_DEFINES

#extension GL_EXT_ray_query : require

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

// Debug pass of the scene request interface (rt_scene_request.h): one ray per thread, straight down from a grid above
// the camera, against the requested scene acceleration structure. Counts the hits and sums their distances in mm.

layout(set = 0, binding = 0) uniform accelerationStructureEXT tlas;

layout(set = 0, binding = 1, std430) buffer Result {
	uint hit_count;
	uint distance_sum_mm;
}
result;

layout(push_constant, std430) uniform Params {
	vec3 origin;
	float spacing;
}
params;

void main() {
	ivec2 id = ivec2(gl_GlobalInvocationID.xy);
	if (id.x >= 32 || id.y >= 32) {
		return;
	}
	vec3 origin = params.origin + vec3(float(id.x - 16), 0.0, float(id.y - 16)) * params.spacing;

	rayQueryEXT rq;
	rayQueryInitializeEXT(rq, tlas, gl_RayFlagsOpaqueEXT, 0xFF, origin, 0.001, vec3(0.0, -1.0, 0.0), 500.0);
	while (rayQueryProceedEXT(rq)) {
	}
	if (rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT) {
		atomicAdd(result.hit_count, 1u);
		atomicAdd(result.distance_sum_mm, uint(rayQueryGetIntersectionTEXT(rq, true) * 1000.0));
	}
}
