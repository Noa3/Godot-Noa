#[closest_hit]

#version 460

#VERSION_DEFINES

#pragma shader_stage(closest_hit)
#extension GL_EXT_ray_tracing : enable

// Placeholder for hit group slots that have no shader yet (pending or failed compilation, and the
// trailing sentinel). A hit group library needs at least one real stage to be valid Vulkan, and
// these slots are never hit, so this does nothing.
void main() {
}
