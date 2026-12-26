#[versions]

mip_down = "#define PASS_MIP";
encode = "#define PASS_ENCODE";

#[compute]
#version 450

#VERSION_DEFINES

// Last step of the GPU upscaling: builds the mipmap chain and packs every level into a desktop block-compressed
// format (BC1, BC3 or BC5), so the result needs a quarter to a half of the memory of an uncompressed texture.
// The encoders are the classic fast ones: BC1 uses the principal colour axis of the 4x4 block and picks the
// nearest of four palette colours, BC4 (alpha, and the two channels of BC5) uses the block's minimum and maximum
// and picks the nearest of eight values. The quality is that of a quick real-time compressor.

layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D src_tex;
#ifdef PASS_MIP
layout(set = 0, binding = 1, rgba8) uniform restrict writeonly image2D dst_image;
#else
layout(set = 0, binding = 1, std430) restrict writeonly buffer OutBlocks {
	uint blocks[];
}
out_buf;
#endif

layout(push_constant, std430) uniform Params {
	ivec2 src_size; // Mip pass: the larger level. Encode pass: the level that is encoded.
	ivec2 dst_size; // Mip pass: the smaller level. Encode pass: the number of blocks.
	int mode; // Encode pass: 0 BC1, 1 BC3, 2 BC5.
	int normals; // Mip pass: renormalise normal map vectors.
	int offset; // Encode pass: where this level starts in the buffer, in uints.
	int row_offset; // First row of this dispatch (the work can be cut into bands).
}
params;

uint to565(vec3 c) {
	uint r = uint(clamp(round(c.r * 31.0 / 255.0), 0.0, 31.0));
	uint g = uint(clamp(round(c.g * 63.0 / 255.0), 0.0, 63.0));
	uint b = uint(clamp(round(c.b * 31.0 / 255.0), 0.0, 31.0));
	return (r << 11) | (g << 5) | b;
}

vec3 from565(uint v) {
	uint r = (v >> 11) & 31u;
	uint g = (v >> 5) & 63u;
	uint b = v & 31u;
	return vec3(float((r << 3) | (r >> 2)), float((g << 2) | (g >> 4)), float((b << 3) | (b >> 2)));
}

uvec2 encode_bc1(vec3 px[16]) {
	vec3 mean = vec3(0.0);
	for (int i = 0; i < 16; i++) {
		mean += px[i];
	}
	mean /= 16.0;

	// Covariance of the block, then the main direction by a few power iterations.
	float xx = 0.0, xy = 0.0, xz = 0.0, yy = 0.0, yz = 0.0, zz = 0.0;
	for (int i = 0; i < 16; i++) {
		vec3 d = px[i] - mean;
		xx += d.x * d.x;
		xy += d.x * d.y;
		xz += d.x * d.z;
		yy += d.y * d.y;
		yz += d.y * d.z;
		zz += d.z * d.z;
	}
	vec3 axis = vec3(0.57735, 0.57735, 0.57735);
	for (int it = 0; it < 4; it++) {
		vec3 n = vec3(xx * axis.x + xy * axis.y + xz * axis.z, xy * axis.x + yy * axis.y + yz * axis.z, xz * axis.x + yz * axis.y + zz * axis.z);
		float len = length(n);
		if (len < 1e-6) {
			break;
		}
		axis = n / len;
	}

	float tmin = 1e9;
	float tmax = -1e9;
	for (int i = 0; i < 16; i++) {
		float t = dot(px[i] - mean, axis);
		tmin = min(tmin, t);
		tmax = max(tmax, t);
	}
	// Pull the end points in a little: the extremes are rare, the middle matters more.
	float inset = (tmax - tmin) / 16.0;
	tmin += inset;
	tmax -= inset;
	vec3 hi_col = clamp(mean + axis * tmax, vec3(0.0), vec3(255.0));
	vec3 lo_col = clamp(mean + axis * tmin, vec3(0.0), vec3(255.0));

	uint c0 = to565(hi_col);
	uint c1 = to565(lo_col);
	if (c0 == c1) {
		return uvec2(c0 | (c1 << 16), 0u); // One colour: every index 0.
	}
	if (c0 < c1) {
		uint t = c0;
		c0 = c1;
		c1 = t;
	}
	vec3 pal[4];
	pal[0] = from565(c0);
	pal[1] = from565(c1);
	pal[2] = (2.0 * pal[0] + pal[1]) / 3.0;
	pal[3] = (pal[0] + 2.0 * pal[1]) / 3.0;

	uint indices = 0u;
	for (int i = 0; i < 16; i++) {
		float best = 1e30;
		uint best_index = 0u;
		for (uint k = 0u; k < 4u; k++) {
			vec3 d = px[i] - pal[k];
			float dist = dot(d, d);
			if (dist < best) {
				best = dist;
				best_index = k;
			}
		}
		indices |= best_index << uint(2 * i);
	}
	return uvec2(c0 | (c1 << 16), indices);
}

uvec2 encode_bc4(float v[16]) {
	float mn = 255.0;
	float mx = 0.0;
	for (int i = 0; i < 16; i++) {
		mn = min(mn, v[i]);
		mx = max(mx, v[i]);
	}
	uint a0 = uint(clamp(round(mx), 0.0, 255.0));
	uint a1 = uint(clamp(round(mn), 0.0, 255.0));
	if (a0 == a1) {
		return uvec2(a0 | (a1 << 8), 0u);
	}
	float pal[8];
	pal[0] = float(a0);
	pal[1] = float(a1);
	for (int k = 2; k < 8; k++) {
		pal[k] = (float(8 - k) * pal[0] + float(k - 1) * pal[1]) / 7.0;
	}
	uint lo = 0u; // Bits 0 to 31 of the 48 bit index stream.
	uint hi = 0u; // Bits 32 to 47.
	for (int i = 0; i < 16; i++) {
		float best = 1e30;
		uint best_index = 0u;
		for (uint k = 0u; k < 8u; k++) {
			float d = v[i] - pal[k];
			float dist = d * d;
			if (dist < best) {
				best = dist;
				best_index = k;
			}
		}
		int bitpos = 3 * i;
		if (bitpos < 32) {
			lo |= best_index << uint(bitpos);
			if (bitpos + 3 > 32) {
				hi |= best_index >> uint(32 - bitpos);
			}
		} else {
			hi |= best_index << uint(bitpos - 32);
		}
	}
	return uvec2(a0 | (a1 << 8) | (lo << 16), (lo >> 16) | (hi << 16));
}

void main() {
	ivec2 p = ivec2(gl_GlobalInvocationID.xy) + ivec2(0, params.row_offset);

#ifdef PASS_MIP
	if (p.x >= params.dst_size.x || p.y >= params.dst_size.y) {
		return;
	}
	ivec2 s = p * 2;
	ivec2 m = params.src_size - 1;
	vec4 sum = texelFetch(src_tex, min(s, m), 0) + texelFetch(src_tex, min(s + ivec2(1, 0), m), 0) + texelFetch(src_tex, min(s + ivec2(0, 1), m), 0) + texelFetch(src_tex, min(s + ivec2(1, 1), m), 0);
	vec4 v = clamp(round(sum * 255.0 / 4.0), vec4(0.0), vec4(255.0));
	if (params.normals != 0) {
		vec3 n = v.rgb / 255.0 * 2.0 - 1.0;
		float len = length(n);
		if (len > 1e-6) {
			n /= len;
			v.rgb = clamp(round((n * 0.5 + 0.5) * 255.0), vec3(0.0), vec3(255.0));
		}
	}
	imageStore(dst_image, p, v / 255.0);

#else // PASS_ENCODE
	if (p.x >= params.dst_size.x || p.y >= params.dst_size.y) {
		return;
	}
	vec4 px4[16];
	ivec2 last = params.src_size - 1;
	for (int j = 0; j < 4; j++) {
		for (int i = 0; i < 4; i++) {
			px4[j * 4 + i] = texelFetch(src_tex, min(p * 4 + ivec2(i, j), last), 0) * 255.0;
		}
	}
	uint block = uint(p.y * params.dst_size.x + p.x);

	if (params.mode == 2) { // BC5: red block, then green block.
		float r[16];
		float g[16];
		for (int i = 0; i < 16; i++) {
			r[i] = px4[i].r;
			g[i] = px4[i].g;
		}
		uvec2 br = encode_bc4(r);
		uvec2 bg = encode_bc4(g);
		uint at = uint(params.offset) + block * 4u;
		out_buf.blocks[at] = br.x;
		out_buf.blocks[at + 1u] = br.y;
		out_buf.blocks[at + 2u] = bg.x;
		out_buf.blocks[at + 3u] = bg.y;
	} else {
		vec3 rgb[16];
		for (int i = 0; i < 16; i++) {
			rgb[i] = px4[i].rgb;
		}
		uvec2 bc = encode_bc1(rgb);
		if (params.mode == 1) { // BC3: alpha block, then colour block.
			float a[16];
			for (int i = 0; i < 16; i++) {
				a[i] = px4[i].a;
			}
			uvec2 ba = encode_bc4(a);
			uint at = uint(params.offset) + block * 4u;
			out_buf.blocks[at] = ba.x;
			out_buf.blocks[at + 1u] = ba.y;
			out_buf.blocks[at + 2u] = bc.x;
			out_buf.blocks[at + 3u] = bc.y;
		} else { // BC1.
			uint at = uint(params.offset) + block * 2u;
			out_buf.blocks[at] = bc.x;
			out_buf.blocks[at + 1u] = bc.y;
		}
	}
#endif
}
