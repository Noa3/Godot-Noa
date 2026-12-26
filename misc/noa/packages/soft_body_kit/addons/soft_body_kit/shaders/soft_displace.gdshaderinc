// Soft Body Kit: moves the vertices of a soft region by the displacement that the simulation computed.
//
// Use it in the vertex() function of your own spatial shader:
//
//     #include "res://addons/soft_body_kit/shaders/soft_displace.gdshaderinc"
//     void vertex() {
//         soft_displace(VERTEX, NORMAL, CUSTOM0, CUSTOM1);
//     }
//
// The SoftBodyRig3D fills CUSTOM0 and CUSTOM1 of the mesh (where in the lattice the vertex is, and how
// much it belongs to the region) and the uniforms below. Call it before any other change to VERTEX.

uniform sampler3D soft_atlas : filter_linear, repeat_disable;
uniform vec3 soft_atlas_size = vec3(1.0);
uniform float soft_amount : hint_range(0.0, 1.0) = 1.0;

vec3 soft_sample(vec3 texel) {
	return textureLod(soft_atlas, (texel + vec3(0.5)) / soft_atlas_size, 0.0).xyz;
}

void soft_displace(inout vec3 soft_vertex, inout vec3 soft_normal, vec4 soft_c0, vec4 soft_c1) {
	vec3 offset = vec3(0.0);
	if (soft_c0.w > 0.0) {
		offset += soft_sample(soft_c0.xyz) * soft_c0.w;
	}
	if (soft_c1.w > 0.0) {
		offset += soft_sample(soft_c1.xyz) * soft_c1.w;
	}
	soft_vertex += offset * soft_amount;
}
