#[compute]

#version 450

#VERSION_DEFINES

// Godot-Noa: copies the measured ambient light of each reflection probe (see probe_light_meter.glsl) into the per-frame
// reflection data buffer. The buffer is rebuilt on the CPU every frame in sorted order, so the value is patched in on the GPU
// by the atlas layer of each entry. The value lives in the field the structure called pad0.

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0, std430) restrict readonly buffer Meter {
	float values[];
}
meter;

layout(set = 0, binding = 1, std430) restrict buffer Reflections {
	float data[];
}
reflections;

layout(push_constant, std430) uniform Params {
	uint count;
	uint stride; // floats per entry
	uint index_offset; // float offset of the atlas layer
	uint target_offset; // float offset of the field that takes the value
	uint layer_count;
	uint pad0;
	uint pad1;
	uint pad2;
}
params;

void main() {
	uint i = gl_GlobalInvocationID.x;
	if (i >= params.count) {
		return;
	}
	float layer_f = reflections.data[i * params.stride + params.index_offset];
	float value = 0.0;
	if (layer_f > -0.5) {
		uint layer = uint(layer_f + 0.5);
		if (layer < params.layer_count) {
			value = meter.values[layer];
		}
	}
	reflections.data[i * params.stride + params.target_offset] = value;
}
