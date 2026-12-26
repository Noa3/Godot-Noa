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

uniform float soft_normal_amount : hint_range(0.0, 1.0) = 1.0;

vec4 soft_sample4(vec3 texel) {
	return textureLod(soft_atlas, (texel + vec3(0.5)) / soft_atlas_size, 0.0);
}

vec3 soft_sample(vec3 texel) {
	return soft_sample4(texel).xyz;
}

// The displacement of one region at a vertex, and the change of the surface normal that comes with it.
// The alpha channel of the atlas holds the edge length of the lattice cell, so the slope of the
// displacement can be taken from the texels around the vertex.
void soft_region_apply(vec3 texel, float weight, vec3 soft_normal, inout vec3 offset, inout vec3 normal_change) {
	vec4 centre = soft_sample4(texel);
	offset += centre.xyz * weight;
	if (soft_normal_amount > 0.0 && centre.w > 0.0) {
		vec3 dx = soft_sample(texel + vec3(1.0, 0.0, 0.0)) - soft_sample(texel - vec3(1.0, 0.0, 0.0));
		vec3 dy = soft_sample(texel + vec3(0.0, 1.0, 0.0)) - soft_sample(texel - vec3(0.0, 1.0, 0.0));
		vec3 dz = soft_sample(texel + vec3(0.0, 0.0, 1.0)) - soft_sample(texel - vec3(0.0, 0.0, 1.0));
		// Normals move with the inverse transpose of (1 + slope): n' = n - slope^T n for a small slope.
		vec3 change = vec3(dot(dx, soft_normal), dot(dy, soft_normal), dot(dz, soft_normal)) / (2.0 * centre.w);
		normal_change += change * weight;
	}
}

void soft_displace(inout vec3 soft_vertex, inout vec3 soft_normal, vec4 soft_c0, vec4 soft_c1) {
	vec3 offset = vec3(0.0);
	vec3 normal_change = vec3(0.0);
	if (soft_c0.w > 0.0) {
		soft_region_apply(soft_c0.xyz, soft_c0.w, soft_normal, offset, normal_change);
	}
	if (soft_c1.w > 0.0) {
		soft_region_apply(soft_c1.xyz, soft_c1.w, soft_normal, offset, normal_change);
	}
	soft_vertex += offset * soft_amount;
	vec3 changed = soft_normal - normal_change * soft_amount * soft_normal_amount;
	float len = length(changed);
	if (len > 0.2) {
		soft_normal = changed / len;
	}
}
