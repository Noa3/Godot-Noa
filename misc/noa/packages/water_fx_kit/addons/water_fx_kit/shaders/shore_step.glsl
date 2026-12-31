#[compute]
#version 450

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

#include "res://addons/water_fx_kit/shaders/shore_common.glslinc"

layout(set = 0, binding = 4, std430) restrict buffer PosBuffer {
	vec4 pos[];
};
layout(set = 0, binding = 5, std430) restrict buffer VelBuffer {
	vec4 vel[];
};
layout(set = 0, binding = 6, rgba32f) uniform restrict writeonly image2D pos_image;

float life_of(float kind) {
	return kind < 1.5 ? SPRAY_LIFE * 1.25 : (kind < 2.5 ? P[9].w * 2.0 : BUBBLE_LIFE * 1.4);
}

// Moves every tracer: spray flies and falls back into the water where it becomes foam, foam rides on the surface and
// fades, bubbles rise and burst into foam. The positions go into a texture for the drawing shader.
void main() {
	uint i = gl_GlobalInvocationID.x;
	uint cap = uint(P[8].y + 0.5);
	if (i >= cap) {
		return;
	}
	ivec2 texel = ivec2(int(i & 255u), int(i >> 8u));
	vec4 p4 = pos[i];
	vec4 v4 = vel[i];
	float dt = P[8].w;
	if (p4.w <= 0.0) {
		imageStore(pos_image, texel, vec4(0.0));
		return;
	}
	vec3 p = p4.xyz;
	vec3 v = v4.xyz;
	float kind = v4.w;
	float life = p4.w - dt;
	uint rng = hash_u(i * 7919u + uint(P[10].z) * 104729u);
	if (life > 0.0) {
		vec3 wv;
		if (kind < 1.5) {
			v.y -= P[9].y * dt;
			v *= 1.0 - 0.6 * dt;
			p += v * dt;
			float h = surface_at(p.xz, wv);
			if (p.y < h && v.y < 0.0) {
				// Falls back: most drops are gone, the rest stay a while as foam.
				if (rand01(rng) < 0.55) {
					kind = KIND_FOAM;
					p.y = h;
					v = vec3(wv.x * 0.5, 0.0, wv.z * 0.5);
					life = P[9].w * (0.4 + 0.6 * rand01(rng));
				} else {
					life = 0.0;
				}
			}
		} else if (kind < 2.5) {
			float h = surface_at(p.xz, wv);
			v.xz = mix(v.xz, wv.xz * 0.6, min(dt * 1.5, 1.0));
			p.xz += v.xz * dt;
			h = surface_at(p.xz, wv);
			p.y = h + 0.06;
		} else {
			float h = surface_at(p.xz, wv);
			float wob = sin(P[8].z * 3.0 + float(i) * 1.7);
			v = vec3(wob * 0.08, 0.35 + 0.1 * wob, -wob * 0.08) + wv * vec3(0.5, 0.0, 0.5);
			p += v * dt;
			if (p.y > h - 0.03) {
				kind = KIND_FOAM;
				p.y = h;
				life = P[9].w * 0.5;
				v = vec3(wv.x * 0.5, 0.0, wv.z * 0.5);
			}
		}
	}
	if (life <= 0.0) {
		pos[i] = vec4(p, 0.0);
		imageStore(pos_image, texel, vec4(0.0));
		return;
	}
	float lmax = life_of(kind);
	float fade = clamp(life / lmax * 2.5, 0.0, 1.0) * clamp((lmax - life) * 6.0 + 0.2, 0.0, 1.0);
	pos[i] = vec4(p, life);
	vel[i] = vec4(v, kind);
	imageStore(pos_image, texel, vec4(p, kind + clamp(fade, 0.01, 0.99)));
}
