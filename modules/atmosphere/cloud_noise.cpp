/**************************************************************************/
/*  cloud_noise.cpp                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "cloud_noise.h"

#include "core/math/math_funcs.h"
#include "core/os/mutex.h"
#include "core/templates/vector.h"

#include <algorithm>

Vector<uint8_t> CloudNoise::shape_data;
Vector<uint8_t> CloudNoise::coverage_data;
Ref<ImageTexture3D> CloudNoise::shape_texture;
Ref<ImageTexture> CloudNoise::coverage_texture;

static Mutex noise_mutex;

static uint32_t _hash3(int p_x, int p_y, int p_z, uint32_t p_seed) {
	uint32_t h = uint32_t(p_x) * 0x8da6b343u ^ uint32_t(p_y) * 0xd8163841u ^ uint32_t(p_z) * 0xcb1ab31fu ^ p_seed * 0x165667b1u;
	h ^= h >> 15;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return h;
}

static float _rnd(uint32_t p_hash) {
	return float(p_hash & 0xFFFFFFu) / 16777216.0f;
}

static int _wrap(int p_value, int p_period) {
	int m = p_value % p_period;
	return m < 0 ? m + p_period : m;
}

// Distance to the nearest feature point (0 at a point, about 1 far from all of them), repeating every p_period cells.
static float _worley(const Vector3 &p_pos, int p_period, uint32_t p_seed) {
	const Vector3 base = p_pos.floor();
	const Vector3 f = p_pos - base;
	float nearest = 1e9f;
	for (int k = -1; k <= 1; k++) {
		for (int j = -1; j <= 1; j++) {
			for (int i = -1; i <= 1; i++) {
				const int cx = _wrap(int(base.x) + i, p_period);
				const int cy = _wrap(int(base.y) + j, p_period);
				const int cz = _wrap(int(base.z) + k, p_period);
				const Vector3 point(
						_rnd(_hash3(cx, cy, cz, p_seed)) + i,
						_rnd(_hash3(cx, cy, cz, p_seed + 1)) + j,
						_rnd(_hash3(cx, cy, cz, p_seed + 2)) + k);
				nearest = MIN(nearest, (point - f).length_squared());
			}
		}
	}
	return Math::sqrt(nearest);
}

static float _grad(uint32_t p_hash, float p_x, float p_y, float p_z) {
	switch (p_hash & 15u) {
		case 0:
			return p_x + p_y;
		case 1:
			return -p_x + p_y;
		case 2:
			return p_x - p_y;
		case 3:
			return -p_x - p_y;
		case 4:
			return p_x + p_z;
		case 5:
			return -p_x + p_z;
		case 6:
			return p_x - p_z;
		case 7:
			return -p_x - p_z;
		case 8:
			return p_y + p_z;
		case 9:
			return -p_y + p_z;
		case 10:
			return p_y - p_z;
		case 11:
			return -p_y - p_z;
		case 12:
			return p_y + p_x;
		case 13:
			return -p_y + p_z;
		case 14:
			return p_y - p_x;
		default:
			return -p_y - p_z;
	}
}

static float _fade(float p_t) {
	return p_t * p_t * p_t * (p_t * (p_t * 6.0f - 15.0f) + 10.0f);
}

// Gradient noise in roughly -1..1, repeating every p_period cells.
static float _perlin(const Vector3 &p_pos, int p_period, uint32_t p_seed) {
	const Vector3 base = p_pos.floor();
	const Vector3 f = p_pos - base;
	const int x0 = _wrap(int(base.x), p_period);
	const int y0 = _wrap(int(base.y), p_period);
	const int z0 = _wrap(int(base.z), p_period);
	const int x1 = _wrap(x0 + 1, p_period);
	const int y1 = _wrap(y0 + 1, p_period);
	const int z1 = _wrap(z0 + 1, p_period);
	const float u = _fade(f.x);
	const float v = _fade(f.y);
	const float w = _fade(f.z);

	const float n000 = _grad(_hash3(x0, y0, z0, p_seed), f.x, f.y, f.z);
	const float n100 = _grad(_hash3(x1, y0, z0, p_seed), f.x - 1, f.y, f.z);
	const float n010 = _grad(_hash3(x0, y1, z0, p_seed), f.x, f.y - 1, f.z);
	const float n110 = _grad(_hash3(x1, y1, z0, p_seed), f.x - 1, f.y - 1, f.z);
	const float n001 = _grad(_hash3(x0, y0, z1, p_seed), f.x, f.y, f.z - 1);
	const float n101 = _grad(_hash3(x1, y0, z1, p_seed), f.x - 1, f.y, f.z - 1);
	const float n011 = _grad(_hash3(x0, y1, z1, p_seed), f.x, f.y - 1, f.z - 1);
	const float n111 = _grad(_hash3(x1, y1, z1, p_seed), f.x - 1, f.y - 1, f.z - 1);

	const float a = Math::lerp(Math::lerp(n000, n100, u), Math::lerp(n010, n110, u), v);
	const float b = Math::lerp(Math::lerp(n001, n101, u), Math::lerp(n011, n111, u), v);
	return Math::lerp(a, b, w) * 0.5f;
}

static float _to_byte(float p_value) {
	return CLAMP(p_value, 0.0f, 1.0f) * 255.0f + 0.5f;
}

void CloudNoise::_generate() {
	const int n = SHAPE_SIZE;
	shape_data.resize(n * n * n * 4);
	uint8_t *shape = shape_data.ptrw();

	for (int z = 0; z < n; z++) {
		for (int y = 0; y < n; y++) {
			for (int x = 0; x < n; x++) {
				const Vector3 uvw((x + 0.5f) / n, (y + 0.5f) / n, (z + 0.5f) / n);
				// Worley noise, inverted so that the cells are blobs, at 4, 8 and 16 cells across the texture.
				const float w4 = 1.0f - CLAMP(_worley(uvw * 4.0f, 4, 11), 0.0f, 1.0f);
				const float w8 = 1.0f - CLAMP(_worley(uvw * 8.0f, 8, 23), 0.0f, 1.0f);
				const float w16 = 1.0f - CLAMP(_worley(uvw * 16.0f, 16, 37), 0.0f, 1.0f);
				const float worley_fbm = w4 * 0.625f + w8 * 0.25f + w16 * 0.125f;
				// Perlin noise with three octaves, then lifted by the Worley noise: puffy blobs with a fluffy edge.
				const float perlin = _perlin(uvw * 4.0f, 4, 5) + 0.5f * _perlin(uvw * 8.0f, 8, 7) + 0.25f * _perlin(uvw * 16.0f, 16, 9);
				const float perlin01 = CLAMP(0.5f + perlin * 0.75f, 0.0f, 1.0f);
				const float perlin_worley = worley_fbm + perlin01 * (1.0f - worley_fbm);

				const int i = ((z * n + y) * n + x) * 4;
				shape[i + 0] = uint8_t(_to_byte(perlin_worley));
				shape[i + 1] = uint8_t(_to_byte(w4));
				shape[i + 2] = uint8_t(_to_byte(w8));
				shape[i + 3] = uint8_t(_to_byte(w16));
			}
		}
	}

	// Coverage: a flat Perlin fbm, spread evenly over 0..1 afterwards, so that a coverage of 0.3 covers about 30 % of
	// the sky.
	const int c = COVERAGE_SIZE;
	Vector<float> values;
	values.resize(c * c);
	float *v = values.ptrw();
	for (int y = 0; y < c; y++) {
		for (int x = 0; x < c; x++) {
			const Vector3 uvw((x + 0.5f) / c, (y + 0.5f) / c, 0.37f);
			v[y * c + x] = _perlin(uvw * 4.0f, 4, 101) + 0.5f * _perlin(uvw * 8.0f, 8, 103) + 0.25f * _perlin(uvw * 16.0f, 16, 107) + 0.125f * _perlin(uvw * 32.0f, 32, 109);
		}
	}
	Vector<float> sorted = values;
	std::sort(sorted.ptrw(), sorted.ptrw() + sorted.size());
	coverage_data.resize(c * c);
	uint8_t *cov = coverage_data.ptrw();
	for (int i = 0; i < c * c; i++) {
		const float *begin = sorted.ptr();
		const float rank = float(std::lower_bound(begin, begin + sorted.size(), v[i]) - begin);
		cov[i] = uint8_t(_to_byte(rank / float(c * c - 1)));
	}
}

void CloudNoise::ensure() {
	MutexLock lock(noise_mutex);
	if (shape_texture.is_valid()) {
		return;
	}
	_generate();

	const int n = SHAPE_SIZE;
	Vector<Ref<Image>> layers;
	for (int z = 0; z < n; z++) {
		Vector<uint8_t> slice;
		slice.resize(n * n * 4);
		memcpy(slice.ptrw(), shape_data.ptr() + z * n * n * 4, n * n * 4);
		layers.push_back(Image::create_from_data(n, n, false, Image::FORMAT_RGBA8, slice));
	}
	shape_texture.instantiate();
	shape_texture->create(Image::FORMAT_RGBA8, n, n, n, false, layers);
	coverage_texture = ImageTexture::create_from_image(Image::create_from_data(COVERAGE_SIZE, COVERAGE_SIZE, false, Image::FORMAT_L8, coverage_data));
}

Ref<ImageTexture3D> CloudNoise::get_shape_texture() {
	ensure();
	return shape_texture;
}

Ref<ImageTexture> CloudNoise::get_coverage_texture() {
	ensure();
	return coverage_texture;
}

Vector4 CloudNoise::sample_shape(const Vector3 &p_uvw) {
	ensure();
	const int n = SHAPE_SIZE;
	const Vector3 p = p_uvw * float(n) - Vector3(0.5f, 0.5f, 0.5f);
	const Vector3 base = p.floor();
	const Vector3 f = p - base;
	const uint8_t *d = shape_data.ptr();
	Vector4 result;
	for (int k = 0; k < 2; k++) {
		for (int j = 0; j < 2; j++) {
			for (int i = 0; i < 2; i++) {
				const int x = _wrap(int(base.x) + i, n);
				const int y = _wrap(int(base.y) + j, n);
				const int z = _wrap(int(base.z) + k, n);
				const float w = (i ? f.x : 1.0f - f.x) * (j ? f.y : 1.0f - f.y) * (k ? f.z : 1.0f - f.z);
				const uint8_t *t = d + ((z * n + y) * n + x) * 4;
				result += Vector4(t[0], t[1], t[2], t[3]) * (w / 255.0f);
			}
		}
	}
	return result;
}

float CloudNoise::sample_coverage(const Vector2 &p_uv) {
	ensure();
	const int n = COVERAGE_SIZE;
	const Vector2 p = p_uv * float(n) - Vector2(0.5f, 0.5f);
	const Vector2 base = p.floor();
	const Vector2 f = p - base;
	const uint8_t *d = coverage_data.ptr();
	float result = 0.0f;
	for (int j = 0; j < 2; j++) {
		for (int i = 0; i < 2; i++) {
			const int x = _wrap(int(base.x) + i, n);
			const int y = _wrap(int(base.y) + j, n);
			result += float(d[y * n + x]) * (i ? f.x : 1.0f - f.x) * (j ? f.y : 1.0f - f.y);
		}
	}
	return result / 255.0f;
}

void CloudNoise::cleanup() {
	shape_texture.unref();
	coverage_texture.unref();
	shape_data.clear();
	coverage_data.clear();
}
