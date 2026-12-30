/**************************************************************************/
/*  test_packed_math.h                                                    */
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

#pragma once

#include "../packed_math.h"

#include "core/math/random_number_generator.h"
#include "core/os/cpu_features.h"
#include "tests/test_macros.h"

namespace TestPackedMath {

static PackedFloat32Array random_floats(int p_count, uint64_t p_seed) {
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(p_seed);
	PackedFloat32Array out;
	out.resize(p_count);
	for (int i = 0; i < p_count; i++) {
		out.write[i] = rng->randf_range(-50.0f, 50.0f);
	}
	return out;
}

static PackedVector3Array random_vec3(int p_count, uint64_t p_seed) {
	PackedFloat32Array f = random_floats(p_count * 3, p_seed);
	PackedVector3Array out;
	out.resize(p_count);
	for (int i = 0; i < p_count; i++) {
		out.write[i] = Vector3(f[i * 3], f[i * 3 + 1], f[i * 3 + 2]);
	}
	return out;
}

static PackedVector2Array random_vec2(int p_count, uint64_t p_seed) {
	PackedFloat32Array f = random_floats(p_count * 2, p_seed);
	PackedVector2Array out;
	out.resize(p_count);
	for (int i = 0; i < p_count; i++) {
		out.write[i] = Vector2(f[i * 2], f[i * 2 + 1]);
	}
	return out;
}

// Runs a calculation without and with threads and returns both results.
template <typename Fn>
static void both_ways(Fn p_fn, Variant &r_single, Variant &r_threaded) {
	PackedMath *pm = PackedMath::get_singleton();
	pm->set_parallel_threshold(-1);
	r_single = p_fn(pm);
	pm->set_parallel_threshold(1);
	r_threaded = p_fn(pm);
	pm->set_parallel_threshold(0);
}

TEST_CASE("[Modules][PackedMath] float arrays match the same loop element by element") {
	const int n = 70001; // Not a multiple of the piece size.
	PackedFloat32Array a = random_floats(n, 1);
	PackedFloat32Array b = random_floats(n, 2);
	PackedFloat32Array c = random_floats(n, 3);
	PackedMath *pm = PackedMath::get_singleton();
	pm->set_parallel_threshold(1);

	PackedFloat32Array add = pm->add(a, b);
	PackedFloat32Array sub = pm->sub(a, b);
	PackedFloat32Array mul = pm->mul(a, b);
	PackedFloat32Array div = pm->div(a, b);
	PackedFloat32Array mn = pm->min(a, b);
	PackedFloat32Array mx = pm->max(a, b);
	PackedFloat32Array mul_add = pm->mul_add(a, b, c);
	PackedFloat32Array lerp = pm->lerp(a, b, 0.3f);
	PackedFloat32Array clamp = pm->clamp(a, -10.0f, 20.0f);
	PackedFloat32Array abs = pm->abs(a);
	PackedFloat32Array sq = pm->sqrt(pm->abs(a));
	PackedFloat32Array adds = pm->add_scalar(a, 1.5f);
	PackedFloat32Array muls = pm->mul_scalar(a, -2.0f);
	pm->set_parallel_threshold(0);

	bool ok = add.size() == n && sub.size() == n && mul.size() == n && div.size() == n;
	for (int i = 0; i < n && ok; i++) {
		const float product = a[i] * b[i];
		ok = add[i] == a[i] + b[i] && sub[i] == a[i] - b[i] && mul[i] == a[i] * b[i] && div[i] == a[i] / b[i] &&
				mn[i] == MIN(a[i], b[i]) && mx[i] == MAX(a[i], b[i]) && mul_add[i] == product + c[i] &&
				lerp[i] == Math::lerp(a[i], b[i], 0.3f) && clamp[i] == CLAMP(a[i], -10.0f, 20.0f) &&
				abs[i] == Math::abs(a[i]) && sq[i] == Math::sqrt(Math::abs(a[i])) && adds[i] == a[i] + 1.5f && muls[i] == a[i] * -2.0f;
	}
	CHECK(ok);
}

TEST_CASE("[Modules][PackedMath] vector arrays match the engine's own vector functions") {
	const int n = 50021;
	PackedVector3Array a = random_vec3(n, 4);
	PackedVector3Array b = random_vec3(n, 5);
	PackedFloat32Array f = random_floats(n, 6);
	Transform3D xf(Basis(Vector3(0.3f, 1.1f, -0.4f).normalized(), 0.7f), Vector3(1, 2, 3));
	PackedMath *pm = PackedMath::get_singleton();
	pm->set_parallel_threshold(1);
	PackedVector3Array add = pm->vec3_add(a, b);
	PackedVector3Array scale = pm->vec3_scale_each(a, f);
	PackedVector3Array lerp = pm->vec3_lerp(a, b, 0.25f);
	PackedVector3Array cross = pm->vec3_cross(a, b);
	PackedVector3Array norm = pm->vec3_normalize(a);
	PackedVector3Array xform = pm->vec3_transform(a, xf);
	PackedFloat32Array len = pm->vec3_length(a);
	PackedFloat32Array dot = pm->vec3_dot(a, b);
	PackedFloat32Array dist = pm->vec3_distance(a, b);
	PackedFloat32Array dist_to = pm->vec3_distance_to(a, Vector3(1, 2, 3));
	PackedFloat32Array dist2_to = pm->vec3_distance_squared_to(a, Vector3(1, 2, 3));
	pm->set_parallel_threshold(0);
	bool ok = true;
	for (int i = 0; i < n && ok; i++) {
		ok = add[i] == a[i] + b[i] && scale[i] == a[i] * f[i] && lerp[i] == a[i].lerp(b[i], 0.25f) && cross[i] == a[i].cross(b[i]) &&
				norm[i] == a[i].normalized() && xform[i] == xf.xform(a[i]) && len[i] == (float)a[i].length() && dot[i] == (float)a[i].dot(b[i]) &&
				dist[i] == (float)a[i].distance_to(b[i]) && dist_to[i] == (float)a[i].distance_to(Vector3(1, 2, 3)) &&
				dist2_to[i] == (float)a[i].distance_squared_to(Vector3(1, 2, 3));
	}
	CHECK(ok);

	PackedVector2Array a2 = random_vec2(n, 7);
	PackedVector2Array b2 = random_vec2(n, 8);
	Transform2D xf2(0.6f, Vector2(2, -1));
	pm->set_parallel_threshold(1);
	PackedVector2Array add2 = pm->vec2_add(a2, b2);
	PackedVector2Array norm2 = pm->vec2_normalize(a2);
	PackedVector2Array xform2 = pm->vec2_transform(a2, xf2);
	PackedFloat32Array len2 = pm->vec2_length(a2);
	PackedFloat32Array dist2 = pm->vec2_distance_to(a2, Vector2(1, 2));
	pm->set_parallel_threshold(0);
	ok = true;
	for (int i = 0; i < n && ok; i++) {
		ok = add2[i] == a2[i] + b2[i] && norm2[i] == a2[i].normalized() && xform2[i] == xf2.xform(a2[i]) &&
				len2[i] == (float)a2[i].length() && dist2[i] == (float)a2[i].distance_to(Vector2(1, 2));
	}
	CHECK(ok);
}

TEST_CASE("[Modules][PackedMath] vec2_warp bends points with a lattice") {
	PackedMath *pm = PackedMath::get_singleton();
	const Rect2 rect(-10, -20, 40, 60);
	PackedVector2Array lattice;
	for (int j = 0; j <= 3; j++) {
		for (int i = 0; i <= 2; i++) {
			lattice.push_back(rect.position + Vector2(rect.size.x * i / 2, rect.size.y * j / 3));
		}
	}
	PackedVector2Array points;
	points.push_back(Vector2(0, 0));
	points.push_back(Vector2(25, 33));
	points.push_back(Vector2(-30, -50)); // outside the rectangle
	// At rest the warp changes nothing.
	PackedVector2Array rest = pm->vec2_warp(points, lattice, rect, 2, 3);
	CHECK(rest.size() == 3);
	for (int i = 0; i < 3; i++) {
		CHECK(rest[i].is_equal_approx(points[i]));
	}
	// Moving every control point moves every point by the same amount.
	for (int i = 0; i < lattice.size(); i++) {
		lattice.write[i] += Vector2(5, -3);
	}
	PackedVector2Array moved = pm->vec2_warp(points, lattice, rect, 2, 3);
	for (int i = 0; i < 3; i++) {
		CHECK(moved[i].is_equal_approx(points[i] + Vector2(5, -3)));
	}
}

TEST_CASE("[Modules][PackedMath] threads do not change any result") {
	const int n = 300007;
	PackedFloat32Array a = random_floats(n, 11);
	PackedFloat32Array b = random_floats(n, 12);
	PackedVector3Array v = random_vec3(n, 13);
	Variant single;
	Variant threaded;

	both_ways([&](PackedMath *pm) -> Variant { return pm->sum(a); }, single, threaded);
	CHECK(single == threaded);
	both_ways([&](PackedMath *pm) -> Variant { return pm->dot(a, b); }, single, threaded);
	CHECK(single == threaded);
	both_ways([&](PackedMath *pm) -> Variant { return pm->mul_add(a, b, a); }, single, threaded);
	CHECK(single == threaded);
	both_ways([&](PackedMath *pm) -> Variant { return pm->vec3_normalize(v); }, single, threaded);
	CHECK(single == threaded);
	both_ways([&](PackedMath *pm) -> Variant { return pm->vec3_distance_to(v, Vector3(5, 6, 7)); }, single, threaded);
	CHECK(single == threaded);
}

TEST_CASE("[Modules][PackedMath] sum and dot are close to a plain sum") {
	const int n = 200000;
	PackedFloat32Array a = random_floats(n, 21);
	PackedFloat32Array b = random_floats(n, 22);
	double plain_sum = 0.0;
	double plain_dot = 0.0;
	for (int i = 0; i < n; i++) {
		plain_sum += a[i];
		plain_dot += (double)(a[i] * b[i]);
	}
	PackedMath *pm = PackedMath::get_singleton();
	CHECK(Math::abs(pm->sum(a) - plain_sum) < 1e-6 * (Math::abs(plain_sum) + 1000.0));
	CHECK(Math::abs(pm->dot(a, b) - plain_dot) < 1e-6 * (Math::abs(plain_dot) + 1000.0));
	CHECK(pm->sum(PackedFloat32Array()) == 0.0);
	PackedFloat32Array small;
	small.push_back(1.5f);
	small.push_back(2.5f);
	small.push_back(-1.0f);
	CHECK(pm->sum(small) == 3.0);
	CHECK(pm->min_value(small) == -1.0f);
	CHECK(pm->max_value(small) == 2.5f);
}

TEST_CASE("[Modules][PackedMath] arrays of different size give an error and an empty array") {
	PackedMath *pm = PackedMath::get_singleton();
	PackedFloat32Array a = random_floats(10, 31);
	PackedFloat32Array b = random_floats(9, 32);
	ERR_PRINT_OFF;
	CHECK(pm->add(a, b).is_empty());
	CHECK(pm->mul_add(a, a, b).is_empty());
	CHECK(pm->vec3_add(random_vec3(3, 1), random_vec3(4, 2)).is_empty());
	CHECK(pm->dot(a, b) == 0.0);
	CHECK(pm->min_value(PackedFloat32Array()) == 0.0f);
	CHECK(pm->clamp(a, 5.0f, 1.0f).is_empty());
	ERR_PRINT_ON;
	CHECK(pm->add(PackedFloat32Array(), PackedFloat32Array()).is_empty());
}

TEST_CASE("[Modules][PackedMath] MultiMesh buffers have the layout of MultiMesh.buffer") {
	const int n = 40009;
	PackedVector2Array pos2 = random_vec2(n, 41);
	PackedFloat32Array angles = random_floats(n, 42);
	PackedVector2Array scales2 = random_vec2(n, 43);
	PackedColorArray colors;
	colors.resize(n);
	for (int i = 0; i < n; i++) {
		colors.write[i] = Color(0.1f * (i % 10), 0.2f, 0.3f, 1.0f);
	}
	PackedMath *pm = PackedMath::get_singleton();
	pm->set_parallel_threshold(1);
	PackedFloat32Array plain = pm->multimesh_buffer_2d(pos2, PackedFloat32Array(), PackedVector2Array(), PackedColorArray());
	PackedFloat32Array full = pm->multimesh_buffer_2d(pos2, angles, scales2, colors);
	PackedFloat32Array only_pos3;
	PackedVector3Array pos3 = random_vec3(n, 44);
	PackedVector3Array scales3 = random_vec3(n, 45);
	PackedFloat32Array full3 = pm->multimesh_buffer_3d(pos3, angles, scales3, colors);
	PackedFloat32Array plain3 = pm->multimesh_buffer_3d(pos3, PackedFloat32Array(), PackedVector3Array(), PackedColorArray());
	pm->set_parallel_threshold(0);

	REQUIRE(plain.size() == n * 8);
	REQUIRE(full.size() == n * 12);
	REQUIRE(full3.size() == n * 16);
	REQUIRE(plain3.size() == n * 12);
	bool ok = true;
	for (int i = 0; i < n && ok; i++) {
		// Plain: identity rotation and scale, 2D layout is x axis, y axis, 0, origin per row.
		ok = plain[i * 8 + 0] == 1.0f && plain[i * 8 + 1] == 0.0f && plain[i * 8 + 2] == 0.0f && plain[i * 8 + 3] == pos2[i].x &&
				plain[i * 8 + 4] == 0.0f && plain[i * 8 + 5] == 1.0f && plain[i * 8 + 7] == pos2[i].y;
		const Transform2D t(angles[i], scales2[i], 0.0f, pos2[i]);
		ok = ok && full[i * 12 + 0] == t.columns[0][0] && full[i * 12 + 1] == t.columns[1][0] && full[i * 12 + 3] == t.columns[2][0] &&
				full[i * 12 + 4] == t.columns[0][1] && full[i * 12 + 5] == t.columns[1][1] && full[i * 12 + 7] == t.columns[2][1] &&
				full[i * 12 + 8] == colors[i].r && full[i * 12 + 11] == colors[i].a;
		Basis b(Vector3(0, 1, 0), angles[i]);
		b.scale_local(scales3[i]);
		ok = ok && full3[i * 16 + 0] == b.rows[0][0] && full3[i * 16 + 2] == b.rows[0][2] && full3[i * 16 + 3] == pos3[i].x &&
				full3[i * 16 + 5] == b.rows[1][1] && full3[i * 16 + 7] == pos3[i].y && full3[i * 16 + 8] == b.rows[2][0] &&
				full3[i * 16 + 11] == pos3[i].z && full3[i * 16 + 12] == colors[i].r;
		ok = ok && plain3[i * 12 + 0] == 1.0f && plain3[i * 12 + 5] == 1.0f && plain3[i * 12 + 10] == 1.0f && plain3[i * 12 + 3] == pos3[i].x;
	}
	CHECK(ok);

	ERR_PRINT_OFF;
	CHECK(pm->multimesh_buffer_2d(pos2, random_floats(5, 1), PackedVector2Array(), PackedColorArray()).is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[Modules][PackedMath] CPU levels: parsing, capping and the detected level") {
	CPUFeatures::Level level;
	CHECK(CPUFeatures::parse_level("avx2", level));
	CHECK(level == CPUFeatures::LEVEL_AVX2);
	CHECK(CPUFeatures::parse_level(" AVX512 ", level));
	CHECK(level == CPUFeatures::LEVEL_AVX512);
	CHECK(CPUFeatures::parse_level("baseline", level));
	CHECK(level == CPUFeatures::LEVEL_BASELINE);
	CHECK(CPUFeatures::parse_level("sse4.2", level));
	CHECK(level == CPUFeatures::LEVEL_BASELINE);
	CHECK(CPUFeatures::parse_level("auto", level));
	CHECK(level == CPUFeatures::LEVEL_AVX512);
	CHECK_FALSE(CPUFeatures::parse_level("avx9000", level));

	const CPUFeatures::Level detected = CPUFeatures::get_detected_level();
	CPUFeatures::set_max_level(CPUFeatures::LEVEL_BASELINE);
	CHECK(CPUFeatures::get_level() == CPUFeatures::LEVEL_BASELINE);
	CHECK(CPUFeatures::get_detected_level() == detected);
	CPUFeatures::set_max_level(CPUFeatures::LEVEL_AVX512);
	CHECK(CPUFeatures::get_level() == detected);
	// A level the CPU does not have is never used, whatever is asked for.
	if (detected < CPUFeatures::LEVEL_AVX512) {
		CHECK(CPUFeatures::get_level() < CPUFeatures::LEVEL_AVX512);
	}
	// Features and level agree.
	CHECK((detected >= CPUFeatures::LEVEL_AVX2) == CPUFeatures::has_avx2());
	CHECK((detected >= CPUFeatures::LEVEL_AVX512) == CPUFeatures::has_avx512());

	PackedMath *pm = PackedMath::get_singleton();
	pm->set_cpu_level("baseline");
	CHECK(pm->get_cpu_level() == "baseline");
	ERR_PRINT_OFF;
	pm->set_cpu_level("nonsense");
	ERR_PRINT_ON;
	CHECK(pm->get_cpu_level() == "baseline");
	pm->set_cpu_level("auto");
	CHECK(pm->get_cpu_level() == CPUFeatures::get_level_name(detected));
}

// Runs every loop that has several builds at every level this CPU supports. The results must be bit for bit the same.
TEST_CASE("[Modules][PackedMath] every CPU level gives the same results, with and without threads") {
	const int n = 70003;
	PackedFloat32Array a = random_floats(n, 51);
	PackedFloat32Array b = random_floats(n, 52);
	PackedVector3Array v3 = random_vec3(n, 53);
	PackedVector2Array v2 = random_vec2(n, 54);
	Transform3D xf3(Basis(Vector3(0.2f, 0.9f, -0.3f).normalized(), 0.9f).scaled(Vector3(1.5f, 0.7f, 2.0f)), Vector3(3, -4, 5));
	Transform2D xf2(0.4f, Vector2(1.5f, 0.6f), 0.1f, Vector2(7, -2));
	PackedMath *pm = PackedMath::get_singleton();
	const CPUFeatures::Level detected = CPUFeatures::get_detected_level();

	Array reference;
	for (int level = 0; level <= (int)detected; level++) {
		for (int threads = 0; threads < 2; threads++) {
			CPUFeatures::set_max_level((CPUFeatures::Level)level);
			pm->set_parallel_threshold(threads ? 1 : -1);
			Array results;
			results.push_back(pm->sum(a));
			results.push_back(pm->dot(a, b));
			results.push_back(pm->clamp(a, -5.0f, 12.0f));
			results.push_back(pm->min(a, b));
			results.push_back(pm->max(a, b));
			results.push_back(pm->vec3_length(v3));
			results.push_back(pm->vec3_distance_to(v3, Vector3(1, -2, 3)));
			results.push_back(pm->vec3_transform(v3, xf3));
			results.push_back(pm->vec2_length(v2));
			results.push_back(pm->vec2_transform(v2, xf2));
			if (reference.is_empty()) {
				reference = results;
			} else {
				bool same = true;
				for (int i = 0; i < results.size(); i++) {
					same = same && results[i] == reference[i];
				}
				CHECK_MESSAGE(same, "level ", level, " threads ", threads);
			}
		}
	}
	// The reference (baseline, one thread) is itself the engine's own calculation.
	bool matches_engine = true;
	for (int i = 0; i < n && matches_engine; i += 17) {
		matches_engine = PackedFloat32Array(reference[5])[i] == (float)v3[i].length() &&
				PackedVector3Array(reference[7])[i] == xf3.xform(v3[i]) &&
				PackedFloat32Array(reference[8])[i] == (float)v2[i].length() &&
				PackedVector2Array(reference[9])[i] == xf2.xform(v2[i]) &&
				PackedFloat32Array(reference[6])[i] == (float)v3[i].distance_to(Vector3(1, -2, 3));
	}
	CHECK(matches_engine);
	CPUFeatures::set_max_level(CPUFeatures::LEVEL_AVX512);
	pm->set_parallel_threshold(0);
}

} // namespace TestPackedMath
