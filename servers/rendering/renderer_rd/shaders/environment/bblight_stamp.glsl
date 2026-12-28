#[compute]

#version 450

#VERSION_DEFINES

// BBLight: writes the shapes of moving objects (SDF proxies) into a cascade's distance field.
// The field holds the distance to the nearest solid voxel in cells, stored as (distance + 1) / 255.
// A proxy lowers the stored value (min), so every ray that marches the field sees the object.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

#ifndef MODE_BOUNCE
layout(r8, set = 0, binding = 0) uniform restrict image3D sdf;
#endif

// Six vec4 per proxy: three rows that map a voxel index (+ 0.5) to the proxy's local space in meters, then the shape, then extra data.
// shape.x: 0 = box (yzw = half extents), 1 = sphere (y = radius), 2 = capsule (y = radius, z = half length along local Y),
// 3 = mesh field (yzw = half extents of the field box, extra.x = slot in the field atlas, extra.y = distance range in meters).
// The last vec4 is the albedo (rgb, linear) of the light the object throws back.
layout(set = 0, binding = 1, std430) restrict readonly buffer Proxies {
	vec4 data[];
}
proxies;

// 4 x 4 x 4 fields of 32^3 in one 3D texture. A field is addressed by its slot.
#define FIELD_SIZE 32.0
#define ATLAS_CELLS 4
layout(set = 0, binding = 2) uniform texture3D field_atlas;
layout(set = 0, binding = 3) uniform sampler linear_sampler;

#ifdef MODE_BOUNCE
// The objects also write the light that they throw back into the light textures of the cascade (the surface cache of SDFGI).
layout(set = 0, binding = 4) uniform texture3D scene_sdf; // The field with the objects, like the direct light pass of SDFGI sees it.
layout(set = 0, binding = 10) uniform texture3D static_sdf; // The field without the objects: tells which voxels belong to static geometry.
layout(r32ui, set = 0, binding = 5) uniform restrict uimage3D dst_light;
layout(rgba8, set = 0, binding = 6) uniform restrict image3D dst_aniso0;
layout(rg8, set = 0, binding = 7) uniform restrict image3D dst_aniso1;

struct Light {
	vec3 color;
	float energy;

	vec3 direction;
	bool has_shadow;

	vec3 position;
	float attenuation;

	uint type;
	float cos_spot_angle;
	float inv_spot_attenuation;
	float radius;

	vec4 area_width;
	vec4 area_height;
	vec4 area_projector_rect;
};

layout(set = 0, binding = 8, std140) buffer restrict readonly Lights {
	Light data[];
}
lights;

// The light that SDFGI has gathered in its probes: lights the faces that the sun does not reach (multiple bounces), like the direct light pass does.
layout(set = 0, binding = 9) uniform texture2DArray lightprobe_texture;

#define LIGHT_TYPE_DIRECTIONAL 0
#define LIGHT_TYPE_OMNI 1
#define LIGHT_TYPE_SPOT 2
#endif

layout(push_constant, std430) uniform Params {
	uint first_proxy; // Index of this cascade's first proxy in the buffer.
	uint proxy_count;
	uint grid_size;
	float meters_to_cells; // min(1, y_mult) / cell_size, never overestimates the distance in the scaled space.

	vec3 cascade_offset; // Position of the cascade's voxel (0, 0, 0) corner in SDFGI space (y already multiplied by y_mult).
	uint light_count; // 0: no light is written.

	float cell_size; // In SDFGI space.
	float bounce_feedback; // Same as SDFGI: how much of the probe light the surfaces give back.
	int probe_axis_size;
	uint cascade;
}
params;

float proxy_distance(vec3 local, vec4 shape, vec4 extra) {
	if (shape.x > 2.5) {
		// Mesh field: exact inside its box, outside the box the distance to the box plus the field value at the nearest border point.
		vec3 half_size = shape.yzw;
		vec3 clamped = clamp(local, -half_size, half_size);
		// Stay half a texel inside the field, so the filter never reads the neighbor in the atlas.
		vec3 uvw = clamp(clamped / (2.0 * half_size) + 0.5, vec3(0.5 / FIELD_SIZE), vec3(1.0 - 0.5 / FIELD_SIZE));
		int slot = int(extra.x);
		vec3 origin = vec3(slot % ATLAS_CELLS, (slot / ATLAS_CELLS) % ATLAS_CELLS, slot / (ATLAS_CELLS * ATLAS_CELLS)) * FIELD_SIZE;
		vec3 atlas_uvw = (origin + uvw * FIELD_SIZE) / (FIELD_SIZE * float(ATLAS_CELLS));
		float stored = textureLod(sampler3D(field_atlas, linear_sampler), atlas_uvw, 0.0).r;
		float field_distance = (stored - 0.5) * 2.0 * extra.y;
		return field_distance + length(local - clamped);
	} else if (shape.x < 0.5) {
		vec3 q = abs(local) - shape.yzw;
		return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
	} else if (shape.x < 1.5) {
		return length(local) - shape.y;
	} else {
		local.y -= clamp(local.y, -shape.z, shape.z);
		return length(local) - shape.y;
	}
}

// Distance to the nearest proxy in meters. r_proxy receives the index of that proxy.
float scene_distance(vec3 p, out uint r_proxy) {
	float best = 1.0e6;
	r_proxy = 0;
	for (uint i = 0; i < params.proxy_count; i++) {
		uint base = (params.first_proxy + i) * 6;
		vec4 r0 = proxies.data[base + 0];
		vec4 r1 = proxies.data[base + 1];
		vec4 r2 = proxies.data[base + 2];
		vec4 shape = proxies.data[base + 3];
		vec4 extra = proxies.data[base + 4];

		vec3 local = vec3(dot(r0.xyz, p) + r0.w, dot(r1.xyz, p) + r1.w, dot(r2.xyz, p) + r2.w);
		float d = proxy_distance(local, shape, extra);
		if (d < best) {
			best = d;
			r_proxy = i;
		}
	}
	return best;
}

#ifdef MODE_BOUNCE
uint rgbe9995(vec3 color) {
	const float pow2to9 = 512.0f;
	const float B = 15.0f;
	const float N = 9.0f;
	const float LN2 = 0.6931471805599453094172321215;

	float cRed = clamp(color.r, 0.0, 65408.0);
	float cGreen = clamp(color.g, 0.0, 65408.0);
	float cBlue = clamp(color.b, 0.0, 65408.0);
	float cMax = max(cRed, max(cGreen, cBlue));
	float expp = max(-B - 1.0f, floor(log(cMax) / LN2)) + 1.0f + B;
	float sMax = floor((cMax / pow(2.0f, expp - B - N)) + 0.5f);
	float exps = expp + 1.0f;
	if (0.0 <= sMax && sMax < pow2to9) {
		exps = expp;
	}
	float sRed = floor((cRed / pow(2.0f, exps - B - N)) + 0.5f);
	float sGreen = floor((cGreen / pow(2.0f, exps - B - N)) + 0.5f);
	float sBlue = floor((cBlue / pow(2.0f, exps - B - N)) + 0.5f);
	return (uint(sRed) & 0x1FF) | ((uint(sGreen) & 0x1FF) << 9) | ((uint(sBlue) & 0x1FF) << 18) | ((uint(exps) & 0x1F) << 27);
}

vec2 octahedron_wrap(vec2 v) {
	vec2 signVal;
	signVal.x = v.x >= 0.0 ? 1.0 : -1.0;
	signVal.y = v.y >= 0.0 ? 1.0 : -1.0;
	return (1.0 - abs(v.yx)) * signVal;
}

vec2 octahedron_encode(vec3 n) {
	n /= (abs(n.x) + abs(n.y) + abs(n.z));
	n.xy = n.z >= 0.0 ? n.xy : octahedron_wrap(n.xy);
	n.xy = n.xy * 0.5 + 0.5;
	return n.xy;
}

// How much of a light reaches the voxel at p (cells): the same march as the direct light pass of SDFGI (start next to the voxel, a step is
// the distance to the nearest solid voxel, the smallest distance on the way is a soft shadow), in the field with the objects.
float light_visibility(vec3 p, vec3 dir, float max_cells) {
	vec3 inv_grid = vec3(1.0 / float(params.grid_size));
	vec3 start = p + sign(dir) * 0.48 + dir * 0.4;
	float advance = 0.0;
	float occlusion = 1.0;
	for (int i = 0; i < 32; i++) {
		vec3 q = start + dir * advance;
		if (any(lessThan(q, vec3(0.0))) || any(greaterThanEqual(q, vec3(float(params.grid_size))))) {
			break; // Left the cascade: the coarser cascades are not looked at, the light counts as free.
		}
		float d = textureLod(sampler3D(scene_sdf, linear_sampler), q * inv_grid, 0.0).r * 255.0 - 1.0;
		if (d < 0.001) {
			return 0.0;
		}
		occlusion = min(occlusion, d);
		advance += max(d, 0.05);
		if (advance >= max_cells) {
			break;
		}
	}
	return occlusion;
}

// Writes the light of the surface voxel at pos: the light of every light source on the faces that look along the surface normal,
// in the same format as the direct light pass of SDFGI (rgbe9995 plus one weight per face direction).
void write_bounce(ivec3 pos, vec3 p, vec3 albedo, vec3 normal) {
	const vec3 aniso_dir[6] = vec3[](vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(-1, 0, 0), vec3(0, -1, 0), vec3(0, 0, -1));
	vec3 light_accum[6] = vec3[](vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));

	// Everything here is in SDFGI space, where the voxels are cubes (the lights are given in it as well).
	vec3 world = params.cascade_offset + p * params.cell_size;

	for (uint i = 0; i < params.light_count; i++) {
		float attenuation = 1.0;
		vec3 direction;
		float light_distance = 1e20;

		if (lights.data[i].type == LIGHT_TYPE_DIRECTIONAL) {
			direction = -lights.data[i].direction;
		} else {
			vec3 rel_vec = lights.data[i].position - world;
			direction = normalize(rel_vec);
			light_distance = length(rel_vec);
			float nd = light_distance / lights.data[i].radius;
			nd *= nd;
			nd *= nd;
			nd = max(1.0 - nd, 0.0);
			attenuation = nd * nd * pow(max(light_distance, 0.0001), -lights.data[i].attenuation);
			if (lights.data[i].type == LIGHT_TYPE_SPOT) {
				float cos_angle = dot(-direction, lights.data[i].direction);
				if (cos_angle < lights.data[i].cos_spot_angle) {
					continue;
				}
				float scos = max(cos_angle, lights.data[i].cos_spot_angle);
				float spot_rim = max(0.0001, (1.0 - scos) / (1.0 - lights.data[i].cos_spot_angle));
				attenuation *= 1.0 - pow(spot_rim, lights.data[i].inv_spot_attenuation);
			} else if (lights.data[i].type != LIGHT_TYPE_OMNI) {
				continue; // Area lights are not used for objects.
			}
		}
		if (attenuation < 0.001) {
			continue;
		}

		float cells_to_light = light_distance / params.cell_size;
		float visibility = lights.data[i].has_shadow ? light_visibility(p, direction, min(cells_to_light, 96.0)) : 1.0;
		if (visibility <= 0.0) {
			continue;
		}
		attenuation *= visibility;

		vec3 light = albedo * lights.data[i].color * lights.data[i].energy * attenuation;
		for (int j = 0; j < 6; j++) {
			if (dot(aniso_dir[j], normal) > 0.25) {
				light_accum[j] += max(0.0, dot(aniso_dir[j], direction)) * light;
			}
		}
	}

	// Light from the probes on the faces that look out of the surface, as the direct light pass does it for static voxels.
	if (params.bounce_feedback > 0.001) {
		vec3 feedback = (params.bounce_feedback < 1.0) ? (albedo * params.bounce_feedback) : mix(albedo, vec3(1.0), params.bounce_feedback - 1.0);
		vec3 ppos = p * float(params.probe_axis_size - 1) / float(params.grid_size);
		ivec3 probe_base_pos = ivec3(ppos);

		ivec3 tex_pos = ivec3(probe_base_pos.xy, int(params.cascade));
		tex_pos.x += probe_base_pos.z * params.probe_axis_size;
		tex_pos.xy = tex_pos.xy * (OCT_SIZE + 2) + ivec2(1);

		vec3 base_tex_posf = vec3(tex_pos);
		vec2 tex_pixel_size = 1.0 / vec2(ivec2((OCT_SIZE + 2) * params.probe_axis_size * params.probe_axis_size, (OCT_SIZE + 2) * params.probe_axis_size));
		vec3 probe_uv_offset = vec3(ivec3(OCT_SIZE + 2, OCT_SIZE + 2, (OCT_SIZE + 2) * params.probe_axis_size)) * tex_pixel_size.xyx;

		vec3 indirect[6] = vec3[](vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
		float weight_accum[6] = float[](0.0, 0.0, 0.0, 0.0, 0.0, 0.0);

		for (uint j = 0; j < 8; j++) {
			ivec3 offset = (ivec3(j) >> ivec3(0, 1, 2)) & ivec3(1, 1, 1);
			ivec3 probe_posi = probe_base_pos + offset;
			vec3 probe_to_pos = ppos - vec3(probe_posi);
			vec3 probe_dir = normalize(-probe_to_pos);
			vec3 trilinear = vec3(1.0) - abs(probe_to_pos);

			for (uint k = 0; k < 6; k++) {
				if (dot(aniso_dir[k], normal) > 0.25) {
					vec3 n = aniso_dir[k];
					float weight = trilinear.x * trilinear.y * trilinear.z * max(0.0, dot(n, probe_dir));
					if (weight > 0.0) {
						vec3 tex_posf = base_tex_posf + vec3(octahedron_encode(n) * float(OCT_SIZE), 0.0);
						tex_posf.xy *= tex_pixel_size;
						vec3 pos_uvw = tex_posf;
						pos_uvw.xy += vec2(offset.xy) * probe_uv_offset.xy;
						pos_uvw.x += float(offset.z) * probe_uv_offset.z;
						indirect[k] += textureLod(sampler2DArray(lightprobe_texture, linear_sampler), pos_uvw, 0.0).rgb * weight;
						weight_accum[k] += weight;
					}
				}
			}
		}
		for (uint k = 0; k < 6; k++) {
			if (weight_accum[k] > 0.0) {
				light_accum[k] += indirect[k] / weight_accum[k] * feedback;
			}
		}
	}

	float lumas[6];
	vec3 light_total = vec3(0.0);
	for (int j = 0; j < 6; j++) {
		light_total += light_accum[j];
		lumas[j] = max(light_accum[j].r, max(light_accum[j].g, light_accum[j].b));
	}
	float luma_total = max(light_total.r, max(light_total.g, light_total.b));

	if (luma_total < 1e-6) {
		// Dark side: a black object, the same as the objects without bounce.
		imageStore(dst_light, pos, uvec4(0u));
		imageStore(dst_aniso0, pos, vec4(0.0));
		imageStore(dst_aniso1, pos, vec4(0.0));
		return;
	}

	imageStore(dst_light, pos, uvec4(rgbe9995(light_total)));
	imageStore(dst_aniso0, pos, vec4(lumas[0], lumas[1], lumas[2], lumas[3]) / luma_total);
	imageStore(dst_aniso1, pos, vec4(lumas[4] / luma_total, lumas[5] / luma_total, 0.0, 0.0));
}
#endif

void main() {
	ivec3 pos = ivec3(gl_GlobalInvocationID);
	if (any(greaterThanEqual(pos, ivec3(params.grid_size)))) {
		return;
	}

	vec3 p = vec3(pos) + 0.5;
	uint nearest;
	float best = scene_distance(p, nearest);

	// Meters to cells. A voxel counts as solid when its center is within half a cell of the surface,
	// like the voxelization of static meshes, so objects smaller than a cell still block rays.
	// The field of static meshes holds the distance to the nearest solid voxel center, so a voxel next to a solid one is at least
	// one cell away: without this floor the ray test (hit below 0.05 cells) would reach up to a cell further out than for static geometry.
	float raw_cells = best * params.meters_to_cells - 0.5;
	float cells = raw_cells <= 0.0 ? 0.0 : max(raw_cells, 1.0);
	float value = min(cells + 1.0, 255.0) / 255.0;

#ifndef MODE_BOUNCE
	float old = imageLoad(sdf, pos).r;
	if (value < old) {
		imageStore(sdf, pos, vec4(value));
	}
#endif

#ifdef MODE_BOUNCE
	// The solid voxels and the ring around them get light, like the voxels of static geometry. Voxels of static geometry keep theirs.
	if (params.light_count > 0 && raw_cells < 1.25) {
		float static_value = texelFetch(sampler3D(static_sdf, linear_sampler), pos, 0).r;
		if (static_value > 1.5 / 255.0) {
			// Normal of the nearest object from the gradient of the distance with respect to the voxel coordinates. This is the surface
			// normal in SDFGI space (the grid is isotropic there, and a normal is stretched the other way round than a position).
			vec3 g = vec3(0.0);
			uint unused;
			const vec3 e = vec3(0.5, 0.0, 0.0);
			g.x = scene_distance(p + e.xyz, unused) - scene_distance(p - e.xyz, unused);
			g.y = scene_distance(p + e.yxz, unused) - scene_distance(p - e.yxz, unused);
			g.z = scene_distance(p + e.yzx, unused) - scene_distance(p - e.yzx, unused);
			float len = length(g);
			vec3 normal = len > 1e-6 ? g / len : vec3(0.0, 1.0, 0.0);
			vec3 albedo = proxies.data[(params.first_proxy + nearest) * 6 + 5].rgb;
			write_bounce(pos, p, albedo, normal);
		}
	}
#endif
}
