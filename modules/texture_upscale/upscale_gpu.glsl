#[versions]

lanczos_h = "#define PASS_LANCZOS_H";
lanczos_v = "#define PASS_LANCZOS_V";
blur_h = "#define PASS_BLUR_H";
final_pass = "#define PASS_FINAL";

#[compute]
#version 450

#VERSION_DEFINES

// Texture upscaling: the same filter as the CPU code in texture_upscaler.cpp.
//   1. Lanczos horizontally, 2. Lanczos vertically (both with wrap-around or edge handling like the CPU),
//   3. Gaussian blur horizontally (for sharpening), 4. final pass: vertical blur, unsharp mask, grain, normals.
// All values are kept in 0..255 units inside the passes, stored as 0..1.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D src_tex;
#ifdef PASS_FINAL
layout(set = 0, binding = 1) uniform sampler2D blur_tex;
layout(set = 0, binding = 2, rgba8) uniform restrict writeonly image2D dst_image;
#else
layout(set = 0, binding = 2, rgba16f) uniform restrict writeonly image2D dst_image;
#endif

layout(push_constant, std430) uniform Params {
	ivec2 src_size; // Size of the texture read by this pass.
	ivec2 dst_size; // Size written by this pass.
	int scale;
	int wrap; // 1: tiling texture, edges wrap around.
	int use_blur; // Final pass: 1 when the blur texture holds something.
	int normals; // Final pass: renormalise as a normal map.
	float sharpen;
	float sigma; // Blur sigma in pixels of the destination.
	float grain_amplitude; // Already multiplied by the inverse standard deviation of the noise.
	int row_offset; // First row of this dispatch (the work can be cut into bands).
}
params;

const float LANCZOS_A = 3.0;
const float PI = 3.14159265358979;

float sincn(float x) {
	if (abs(x) < 1e-6) {
		return 1.0;
	}
	float px = PI * x;
	return sin(px) / px;
}

float lanczos(float x) {
	return abs(x) >= LANCZOS_A ? 0.0 : sincn(x) * sincn(x / LANCZOS_A);
}

int fix_index(int i, int n, out bool valid) {
	valid = true;
	if (params.wrap != 0) {
		return ((i % n) + n) % n;
	}
	if (i < 0 || i >= n) {
		valid = false;
	}
	return clamp(i, 0, n - 1);
}

uint hash_pixel(int x, int y) {
	uint v = uint(x) * 0x9E3779B1u ^ uint(y) * 0x85EBCA77u ^ 0xC2B2AE3Du;
	v ^= v >> 15;
	v *= 0x2C1B3C6Du;
	v ^= v >> 12;
	v *= 0x297A2D39u;
	v ^= v >> 15;
	return v;
}

float noise_at(int x, int y, ivec2 size) {
	bool vx, vy;
	int px = fix_index(x, size.x, vx);
	int py = fix_index(y, size.y, vy);
	uint v = hash_pixel(px, py);
	return float((v & 255u) + ((v >> 8) & 255u) + ((v >> 16) & 255u) + ((v >> 24) & 255u)) / 255.0 - 2.0;
}

// Noise with the coarse part taken out: the pixel's noise minus a Gaussian (sigma 1) blur of the noise around it.
float grain_at(int x, int y, ivec2 size) {
	const int radius = 3;
	float wsum = 0.0;
	float acc = 0.0;
	for (int j = -radius; j <= radius; j++) {
		float wy = exp(-float(j * j) / 2.0);
		for (int i = -radius; i <= radius; i++) {
			float w = wy * exp(-float(i * i) / 2.0);
			wsum += w;
			acc += w * noise_at(x + i, y + j, size);
		}
	}
	return noise_at(x, y, size) - acc / wsum;
}

void main() {
	ivec2 p = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, params.row_offset);
	if (p.x >= params.dst_size.x || p.y >= params.dst_size.y) {
		return;
	}

#if defined(PASS_LANCZOS_H) || defined(PASS_LANCZOS_V)
#ifdef PASS_LANCZOS_H
	const bool horizontal = true;
#else
	const bool horizontal = false;
#endif
	int n_src = horizontal ? params.src_size.x : params.src_size.y;
	int coord = horizontal ? p.x : p.y;
	float src_pos = (float(coord) + 0.5) / float(params.scale);
	int first = int(src_pos) - 2;
	vec4 acc = vec4(0.0);
	float weight = 0.0;
	for (int t = first; t <= first + 5; t++) {
		bool valid;
		int ti = fix_index(t, n_src, valid);
		if (!valid) {
			continue;
		}
		float w = lanczos(float(t) + 0.5 - src_pos);
		weight += w;
		ivec2 sp = horizontal ? ivec2(ti, p.y) : ivec2(p.x, ti);
		acc += w * texelFetch(src_tex, sp, 0);
	}
	vec4 filtered = acc / weight;
#ifdef PASS_LANCZOS_V
	// The CPU code stores this stage as 8-bit values; do the same so the sharpening sees the same picture.
	filtered = clamp(round(filtered * 255.0), vec4(0.0), vec4(255.0)) / 255.0;
#endif
	imageStore(dst_image, p, filtered);

#elif defined(PASS_BLUR_H)
	int radius = max(1, int(ceil(params.sigma * 3.0)));
	float wsum = 0.0;
	vec4 acc = vec4(0.0);
	for (int k = -radius; k <= radius; k++) {
		float w = exp(-float(k * k) / (2.0 * params.sigma * params.sigma));
		bool valid;
		int xi = fix_index(p.x + k, params.src_size.x, valid);
		wsum += w;
		acc += w * texelFetch(src_tex, ivec2(xi, p.y), 0);
	}
	imageStore(dst_image, p, acc / wsum);

#else // PASS_FINAL
	vec4 v = texelFetch(src_tex, p, 0) * 255.0;
	if (params.use_blur != 0) {
		int radius = max(1, int(ceil(params.sigma * 3.0)));
		float wsum = 0.0;
		vec4 acc = vec4(0.0);
		for (int k = -radius; k <= radius; k++) {
			float w = exp(-float(k * k) / (2.0 * params.sigma * params.sigma));
			bool valid;
			int yi = fix_index(p.y + k, params.dst_size.y, valid);
			wsum += w;
			acc += w * texelFetch(blur_tex, ivec2(p.x, yi), 0);
		}
		vec4 blurred = acc / wsum * 255.0;
		v.rgb += params.sharpen * (v.rgb - blurred.rgb);
	}
	if (params.grain_amplitude != 0.0) {
		v.rgb += params.grain_amplitude * grain_at(p.x, p.y, params.dst_size);
	}
	v = clamp(round(v), vec4(0.0), vec4(255.0));
	if (params.normals != 0) {
		vec3 n = v.rgb / 255.0 * 2.0 - 1.0;
		float len = length(n);
		if (len > 1e-6) {
			n /= len;
			v.rgb = clamp(round((n * 0.5 + 0.5) * 255.0), vec3(0.0), vec3(255.0));
		}
	}
	imageStore(dst_image, p, v / 255.0);
#endif
}
