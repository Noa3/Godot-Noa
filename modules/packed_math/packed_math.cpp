/**************************************************************************/
/*  packed_math.cpp                                                       */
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

#include "packed_math.h"

#include "packed_math_kernels.h"

#include "core/math/color.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/cpu_features.h"

PackedMath *PackedMath::singleton = nullptr;

namespace {

// Elements per piece of work when a calculation is split over threads.
constexpr int PIECE_SIZE = 16384;
// Elements per partial result of a reduction (sum, dot). Fixed, so the result is the same for every thread count.
constexpr int REDUCE_CHUNK = 4096;

template <typename F>
struct PieceContext {
	const F *function;
	int count;
	int grain;
};

template <typename F>
void _piece_trampoline(void *p_userdata, uint32_t p_index) {
	const PieceContext<F> *ctx = static_cast<const PieceContext<F> *>(p_userdata);
	const int begin = (int)p_index * ctx->grain;
	const int end = MIN(ctx->count, begin + ctx->grain);
	(*ctx->function)(begin, end);
}

// Calls p_function(begin, end) for pieces of p_grain items that together cover 0 to p_count. The pieces run on the
// worker threads when p_parallel is set and there is more than one piece, in order on this thread otherwise.
template <typename F>
void _for_pieces(int p_count, int p_grain, bool p_parallel, const F &p_function) {
	if (p_count <= 0) {
		return;
	}
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const int pieces = (p_count + p_grain - 1) / p_grain;
	if (!p_parallel || pieces < 2 || !pool || pool->get_thread_count() < 2) {
		for (int b = 0; b < p_count; b += p_grain) {
			p_function(b, MIN(p_count, b + p_grain));
		}
		return;
	}
	PieceContext<F> ctx = { &p_function, p_count, p_grain };
	WorkerThreadPool::GroupID group = pool->add_native_group_task(&_piece_trampoline<F>, &ctx, pieces, MIN(pieces, pool->get_thread_count()), true, "PackedMath");
	pool->wait_for_group_task_completion(group);
}

_FORCE_INLINE_ String _size_error(const char *p_method, int p_a, int p_b) {
	return vformat("PackedMath.%s: the arrays must have the same size, but they have %d and %d elements.", p_method, p_a, p_b);
}

// out[i] = fn(a[i])
template <typename R, typename T, typename Fn>
Vector<R> _map1(const Vector<T> &p_a, bool p_parallel, const Fn &p_fn) {
	const int n = p_a.size();
	Vector<R> out;
	out.resize(n);
	const T *a = p_a.ptr();
	R *o = out.ptrw();
	_for_pieces(n, PIECE_SIZE, p_parallel, [&](int p_begin, int p_end) {
		for (int i = p_begin; i < p_end; i++) {
			o[i] = p_fn(a[i]);
		}
	});
	return out;
}

// out[i] = fn(a[i], b[i])
template <typename R, typename T, typename U, typename Fn>
Vector<R> _map2(const char *p_method, const Vector<T> &p_a, const Vector<U> &p_b, bool p_parallel, const Fn &p_fn) {
	ERR_FAIL_COND_V_MSG(p_a.size() != p_b.size(), Vector<R>(), _size_error(p_method, p_a.size(), p_b.size()));
	const int n = p_a.size();
	Vector<R> out;
	out.resize(n);
	const T *a = p_a.ptr();
	const U *b = p_b.ptr();
	R *o = out.ptrw();
	_for_pieces(n, PIECE_SIZE, p_parallel, [&](int p_begin, int p_end) {
		for (int i = p_begin; i < p_end; i++) {
			o[i] = p_fn(a[i], b[i]);
		}
	});
	return out;
}

// out[i] = fn(a[i], b[i], c[i])
template <typename R, typename T, typename Fn>
Vector<R> _map3(const char *p_method, const Vector<T> &p_a, const Vector<T> &p_b, const Vector<T> &p_c, bool p_parallel, const Fn &p_fn) {
	ERR_FAIL_COND_V_MSG(p_a.size() != p_b.size(), Vector<R>(), _size_error(p_method, p_a.size(), p_b.size()));
	ERR_FAIL_COND_V_MSG(p_a.size() != p_c.size(), Vector<R>(), _size_error(p_method, p_a.size(), p_c.size()));
	const int n = p_a.size();
	Vector<R> out;
	out.resize(n);
	const T *a = p_a.ptr();
	const T *b = p_b.ptr();
	const T *c = p_c.ptr();
	R *o = out.ptrw();
	_for_pieces(n, PIECE_SIZE, p_parallel, [&](int p_begin, int p_end) {
		for (int i = p_begin; i < p_end; i++) {
			o[i] = p_fn(a[i], b[i], c[i]);
		}
	});
	return out;
}

// Sum over p_count elements in chunks of REDUCE_CHUNK: p_fn(begin, count) gives the sum of one chunk (8 running sums), and the
// chunks are added in order: the same order for any number of threads and any instruction set.
template <typename Fn>
double _reduce_sum(int p_count, bool p_parallel, const Fn &p_fn) {
	if (p_count <= 0) {
		return 0.0;
	}
	const int chunks = (p_count + REDUCE_CHUNK - 1) / REDUCE_CHUNK;
	LocalVector<double> partial;
	partial.resize(chunks);
	double *partial_ptr = partial.ptr();
	_for_pieces(chunks, 1, p_parallel, [&](int p_chunk_begin, int p_chunk_end) {
		for (int c = p_chunk_begin; c < p_chunk_end; c++) {
			const int begin = c * REDUCE_CHUNK;
			partial_ptr[c] = p_fn(begin, MIN(p_count - begin, REDUCE_CHUNK));
		}
	});
	double total = 0.0;
	for (int c = 0; c < chunks; c++) {
		total += partial_ptr[c];
	}
	return total;
}

const PackedMathKernels *_kernels() {
	switch (CPUFeatures::get_level()) {
#ifdef PACKED_MATH_HAVE_AVX512
		case CPUFeatures::LEVEL_AVX512:
			return &packed_math_kernels_avx512;
#endif
#ifdef PACKED_MATH_HAVE_AVX2
		case CPUFeatures::LEVEL_AVX2:
			return &packed_math_kernels_avx2;
#endif
		default:
			return &packed_math_kernels_baseline;
	}
}

// Runs p_fn(begin, count) over pieces of the elements 0 to p_count (on the worker threads if p_parallel).
template <typename Fn>
void _run_kernel(int p_count, bool p_parallel, const Fn &p_fn) {
	_for_pieces(p_count, PIECE_SIZE, p_parallel, [&](int p_begin, int p_end) { p_fn(p_begin, p_end - p_begin); });
}

} // namespace

// From how many elements an operation is split over the threads, by cost. Below that, one thread does it faster:
// waking threads and joining them costs tens of microseconds, and the operations are limited by memory anyway.
// Numbers from the thread-count measurement on a 16-core, 32-thread desktop processor (best of runs, ratio of the time with
// threads to the time on one thread): add 0.95 at 100k and 0.73 at 1M; vec3_distance_to 1.59 at 100k and 0.74 at 1M; vec3_transform
// 3.03 at 100k and 0.71 at 1M; sum 1.00 at 100k and 1.01 at 1M (never gains). Nothing between 100k and 1M was measured, so the
// limit is a safe one inside that range: the gain at 1M is about 27 %, the loss at 100k up to 3 times. One table, so they can be
// set in one place.
static const int AUTO_THREAD_THRESHOLD[] = {
	500000, // COST_CHEAP
	500000, // COST_MEDIUM
	500000, // COST_HEAVY
	1000000, // COST_BUFFER
	INT_MAX, // COST_REDUCE: sums and dot products are limited by memory and never gained from threads
};

bool PackedMath::_use_threads(int p_count, Cost p_cost) const {
	if (parallel_threshold < 0) {
		return false;
	}
	return p_count >= (parallel_threshold > 0 ? parallel_threshold : AUTO_THREAD_THRESHOLD[p_cost]);
}

void PackedMath::set_parallel_threshold(int p_threshold) {
	parallel_threshold = p_threshold < 0 ? -1 : p_threshold;
}

void PackedMath::set_cpu_level(const String &p_level) {
	CPUFeatures::Level level;
	ERR_FAIL_COND_MSG(!CPUFeatures::parse_level(p_level, level), vformat("PackedMath: unknown CPU level \"%s\". Use \"auto\", \"avx512\", \"avx2\" or \"baseline\".", p_level));
	CPUFeatures::set_max_level(level);
}

String PackedMath::get_cpu_level() const {
	return CPUFeatures::get_level_name(CPUFeatures::get_level());
}

String PackedMath::get_detected_cpu_level() const {
	return CPUFeatures::get_level_name(CPUFeatures::get_detected_level());
}

int PackedMath::get_parallel_threshold() const {
	return parallel_threshold;
}

// Float arrays.

PackedFloat32Array PackedMath::add(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	return _map2<float>("add", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](float a, float b) { return a + b; });
}

PackedFloat32Array PackedMath::sub(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	return _map2<float>("sub", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](float a, float b) { return a - b; });
}

PackedFloat32Array PackedMath::mul(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	return _map2<float>("mul", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](float a, float b) { return a * b; });
}

PackedFloat32Array PackedMath::div(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	return _map2<float>("div", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](float a, float b) { return a / b; });
}

PackedFloat32Array PackedMath::min(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	ERR_FAIL_COND_V_MSG(p_a.size() != p_b.size(), PackedFloat32Array(), _size_error("min", p_a.size(), p_b.size()));
	const int n = p_a.size();
	PackedFloat32Array out;
	out.resize(n);
	float *o = out.ptrw();
	const float *a = p_a.ptr();
	const float *b = p_b.ptr();
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_CHEAP), [=](int p_begin, int p_count) { k->min2(o + p_begin, a + p_begin, b + p_begin, p_count); });
	return out;
}

PackedFloat32Array PackedMath::max(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	ERR_FAIL_COND_V_MSG(p_a.size() != p_b.size(), PackedFloat32Array(), _size_error("max", p_a.size(), p_b.size()));
	const int n = p_a.size();
	PackedFloat32Array out;
	out.resize(n);
	float *o = out.ptrw();
	const float *a = p_a.ptr();
	const float *b = p_b.ptr();
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_CHEAP), [=](int p_begin, int p_count) { k->max2(o + p_begin, a + p_begin, b + p_begin, p_count); });
	return out;
}

PackedFloat32Array PackedMath::add_scalar(const PackedFloat32Array &p_a, float p_value) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_value](float a) { return a + p_value; });
}

PackedFloat32Array PackedMath::mul_scalar(const PackedFloat32Array &p_a, float p_value) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_value](float a) { return a * p_value; });
}

PackedFloat32Array PackedMath::mul_add(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b, const PackedFloat32Array &p_c) const {
	// Two roundings (multiply, then add), never a fused multiply-add, so the result is the same on every machine.
	return _map3<float>("mul_add", p_a, p_b, p_c, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](float a, float b, float c) {
		const float product = a * b;
		return product + c;
	});
}

PackedFloat32Array PackedMath::lerp(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b, float p_weight) const {
	return _map2<float>("lerp", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_weight](float a, float b) { return Math::lerp(a, b, p_weight); });
}

PackedFloat32Array PackedMath::clamp(const PackedFloat32Array &p_a, float p_min, float p_max) const {
	ERR_FAIL_COND_V_MSG(p_min > p_max, PackedFloat32Array(), "PackedMath.clamp: the minimum must not be larger than the maximum.");
	const int n = p_a.size();
	PackedFloat32Array out;
	out.resize(n);
	float *o = out.ptrw();
	const float *a = p_a.ptr();
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_CHEAP), [=](int p_begin, int p_count) { k->clamp(o + p_begin, a + p_begin, p_min, p_max, p_count); });
	return out;
}

PackedFloat32Array PackedMath::abs(const PackedFloat32Array &p_a) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](float a) { return a < 0.0f ? -a : a; });
}

PackedFloat32Array PackedMath::sqrt(const PackedFloat32Array &p_a) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](float a) { return Math::sqrt(a); });
}

double PackedMath::sum(const PackedFloat32Array &p_a) const {
	const float *a = p_a.ptr();
	const PackedMathKernels *k = _kernels();
	return _reduce_sum(p_a.size(), _use_threads(p_a.size(), PackedMath::COST_REDUCE), [a, k](int p_begin, int p_count) { return k->sum_chunk(a + p_begin, p_count); });
}

double PackedMath::dot(const PackedFloat32Array &p_a, const PackedFloat32Array &p_b) const {
	ERR_FAIL_COND_V_MSG(p_a.size() != p_b.size(), 0.0, _size_error("dot", p_a.size(), p_b.size()));
	const float *a = p_a.ptr();
	const float *b = p_b.ptr();
	const PackedMathKernels *k = _kernels();
	return _reduce_sum(p_a.size(), _use_threads(p_a.size(), PackedMath::COST_REDUCE), [a, b, k](int p_begin, int p_count) { return k->dot_chunk(a + p_begin, b + p_begin, p_count); });
}

float PackedMath::min_value(const PackedFloat32Array &p_a) const {
	ERR_FAIL_COND_V_MSG(p_a.is_empty(), 0.0f, "PackedMath.min_value: the array is empty.");
	const float *a = p_a.ptr();
	float result = a[0];
	for (int i = 1; i < p_a.size(); i++) {
		result = a[i] < result ? a[i] : result;
	}
	return result;
}

float PackedMath::max_value(const PackedFloat32Array &p_a) const {
	ERR_FAIL_COND_V_MSG(p_a.is_empty(), 0.0f, "PackedMath.max_value: the array is empty.");
	const float *a = p_a.ptr();
	float result = a[0];
	for (int i = 1; i < p_a.size(); i++) {
		result = a[i] > result ? a[i] : result;
	}
	return result;
}

// Vector3 arrays.

PackedVector3Array PackedMath::vec3_add(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const {
	return _map2<Vector3>("vec3_add", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector3 &a, const Vector3 &b) { return a + b; });
}

PackedVector3Array PackedMath::vec3_sub(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const {
	return _map2<Vector3>("vec3_sub", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector3 &a, const Vector3 &b) { return a - b; });
}

PackedVector3Array PackedMath::vec3_scale(const PackedVector3Array &p_a, float p_factor) const {
	return _map1<Vector3>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_factor](const Vector3 &a) { return a * p_factor; });
}

PackedVector3Array PackedMath::vec3_scale_each(const PackedVector3Array &p_a, const PackedFloat32Array &p_factors) const {
	return _map2<Vector3>("vec3_scale_each", p_a, p_factors, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector3 &a, float f) { return a * f; });
}

PackedVector3Array PackedMath::vec3_lerp(const PackedVector3Array &p_a, const PackedVector3Array &p_b, float p_weight) const {
	return _map2<Vector3>("vec3_lerp", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_weight](const Vector3 &a, const Vector3 &b) { return a.lerp(b, p_weight); });
}

PackedVector3Array PackedMath::vec3_cross(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const {
	return _map2<Vector3>("vec3_cross", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector3 &a, const Vector3 &b) { return a.cross(b); });
}

PackedVector3Array PackedMath::vec3_normalize(const PackedVector3Array &p_a) const {
	return _map1<Vector3>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector3 &a) { return a.normalized(); });
}

PackedVector3Array PackedMath::vec3_transform(const PackedVector3Array &p_a, const Transform3D &p_transform) const {
#ifndef REAL_T_IS_DOUBLE
	const int n = p_a.size();
	PackedVector3Array out;
	out.resize(n);
	float *o = reinterpret_cast<float *>(out.ptrw());
	const float *a = reinterpret_cast<const float *>(p_a.ptr());
	const float m[12] = {
		p_transform.basis.rows[0][0], p_transform.basis.rows[0][1], p_transform.basis.rows[0][2],
		p_transform.basis.rows[1][0], p_transform.basis.rows[1][1], p_transform.basis.rows[1][2],
		p_transform.basis.rows[2][0], p_transform.basis.rows[2][1], p_transform.basis.rows[2][2],
		p_transform.origin.x, p_transform.origin.y, p_transform.origin.z
	};
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_HEAVY), [=](int p_begin, int p_count) { k->vec3_transform(o + p_begin * 3, a + p_begin * 3, m, p_count); });
	return out;
#else
	return _map1<Vector3>(p_a, _use_threads(p_a.size(), PackedMath::COST_HEAVY), [&p_transform](const Vector3 &a) { return p_transform.xform(a); });
#endif
}

PackedFloat32Array PackedMath::vec3_length(const PackedVector3Array &p_a) const {
#ifndef REAL_T_IS_DOUBLE
	const int n = p_a.size();
	PackedFloat32Array out;
	out.resize(n);
	float *o = out.ptrw();
	const float *a = reinterpret_cast<const float *>(p_a.ptr());
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_MEDIUM), [=](int p_begin, int p_count) { k->vec3_length(o + p_begin, a + p_begin * 3, p_count); });
	return out;
#else
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector3 &a) { return (float)a.length(); });
#endif
}

PackedFloat32Array PackedMath::vec3_length_squared(const PackedVector3Array &p_a) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector3 &a) { return (float)a.length_squared(); });
}

PackedFloat32Array PackedMath::vec3_dot(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const {
	return _map2<float>("vec3_dot", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector3 &a, const Vector3 &b) { return (float)a.dot(b); });
}

PackedFloat32Array PackedMath::vec3_distance(const PackedVector3Array &p_a, const PackedVector3Array &p_b) const {
	return _map2<float>("vec3_distance", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector3 &a, const Vector3 &b) { return (float)a.distance_to(b); });
}

PackedFloat32Array PackedMath::vec3_distance_to(const PackedVector3Array &p_a, const Vector3 &p_point) const {
#ifndef REAL_T_IS_DOUBLE
	const int n = p_a.size();
	PackedFloat32Array out;
	out.resize(n);
	float *o = out.ptrw();
	const float *a = reinterpret_cast<const float *>(p_a.ptr());
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_MEDIUM), [=](int p_begin, int p_count) { k->vec3_distance_to(o + p_begin, a + p_begin * 3, p_point.x, p_point.y, p_point.z, p_count); });
	return out;
#else
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [&p_point](const Vector3 &a) { return (float)a.distance_to(p_point); });
#endif
}

PackedFloat32Array PackedMath::vec3_distance_squared_to(const PackedVector3Array &p_a, const Vector3 &p_point) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [&p_point](const Vector3 &a) { return (float)a.distance_squared_to(p_point); });
}

// Vector2 arrays.

PackedVector2Array PackedMath::vec2_add(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const {
	return _map2<Vector2>("vec2_add", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector2 &a, const Vector2 &b) { return a + b; });
}

PackedVector2Array PackedMath::vec2_sub(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const {
	return _map2<Vector2>("vec2_sub", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector2 &a, const Vector2 &b) { return a - b; });
}

PackedVector2Array PackedMath::vec2_scale(const PackedVector2Array &p_a, float p_factor) const {
	return _map1<Vector2>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_factor](const Vector2 &a) { return a * p_factor; });
}

PackedVector2Array PackedMath::vec2_scale_each(const PackedVector2Array &p_a, const PackedFloat32Array &p_factors) const {
	return _map2<Vector2>("vec2_scale_each", p_a, p_factors, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector2 &a, float f) { return a * f; });
}

PackedVector2Array PackedMath::vec2_lerp(const PackedVector2Array &p_a, const PackedVector2Array &p_b, float p_weight) const {
	return _map2<Vector2>("vec2_lerp", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [p_weight](const Vector2 &a, const Vector2 &b) { return a.lerp(b, p_weight); });
}

PackedVector2Array PackedMath::vec2_normalize(const PackedVector2Array &p_a) const {
	return _map1<Vector2>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector2 &a) { return a.normalized(); });
}

PackedVector2Array PackedMath::vec2_transform(const PackedVector2Array &p_a, const Transform2D &p_transform) const {
#ifndef REAL_T_IS_DOUBLE
	const int n = p_a.size();
	PackedVector2Array out;
	out.resize(n);
	float *o = reinterpret_cast<float *>(out.ptrw());
	const float *a = reinterpret_cast<const float *>(p_a.ptr());
	const float m[6] = {
		p_transform.columns[0][0], p_transform.columns[1][0], p_transform.columns[0][1], p_transform.columns[1][1],
		p_transform.columns[2][0], p_transform.columns[2][1]
	};
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_HEAVY), [=](int p_begin, int p_count) { k->vec2_transform(o + p_begin * 2, a + p_begin * 2, m, p_count); });
	return out;
#else
	return _map1<Vector2>(p_a, _use_threads(p_a.size(), PackedMath::COST_HEAVY), [&p_transform](const Vector2 &a) { return p_transform.xform(a); });
#endif
}

PackedVector2Array PackedMath::vec2_warp(const PackedVector2Array &p_points, const PackedVector2Array &p_lattice, const Rect2 &p_rect, int p_columns, int p_rows) const {
	ERR_FAIL_COND_V_MSG(p_columns < 1 || p_rows < 1, PackedVector2Array(), "PackedMath.vec2_warp: columns and rows must be at least 1.");
	ERR_FAIL_COND_V_MSG(p_rect.size.x <= 0.0 || p_rect.size.y <= 0.0, PackedVector2Array(), "PackedMath.vec2_warp: the rectangle must have a positive size.");
	const int stride = p_columns + 1;
	ERR_FAIL_COND_V_MSG(p_lattice.size() != stride * (p_rows + 1), PackedVector2Array(),
			vformat("PackedMath.vec2_warp: a lattice of %d columns and %d rows needs %d points, but it has %d.", p_columns, p_rows, stride * (p_rows + 1), p_lattice.size()));
	const Vector2 *lattice = p_lattice.ptr();
	const Vector2 origin = p_rect.position;
	const real_t scale_x = p_columns / p_rect.size.x;
	const real_t scale_y = p_rows / p_rect.size.y;
	return _map1<Vector2>(p_points, _use_threads(p_points.size(), PackedMath::COST_MEDIUM), [&](const Vector2 &p) {
		const real_t u = (p.x - origin.x) * scale_x;
		const real_t v = (p.y - origin.y) * scale_y;
		const int i = CLAMP((int)Math::floor(u), 0, p_columns - 1);
		const int j = CLAMP((int)Math::floor(v), 0, p_rows - 1);
		const real_t fu = u - i;
		const real_t fv = v - j;
		const Vector2 &a = lattice[j * stride + i];
		const Vector2 &b = lattice[j * stride + i + 1];
		const Vector2 &c = lattice[(j + 1) * stride + i];
		const Vector2 &d = lattice[(j + 1) * stride + i + 1];
		return a.lerp(b, fu).lerp(c.lerp(d, fu), fv);
	});
}

PackedFloat32Array PackedMath::vec2_length(const PackedVector2Array &p_a) const {
#ifndef REAL_T_IS_DOUBLE
	const int n = p_a.size();
	PackedFloat32Array out;
	out.resize(n);
	float *o = out.ptrw();
	const float *a = reinterpret_cast<const float *>(p_a.ptr());
	const PackedMathKernels *k = _kernels();
	_run_kernel(n, _use_threads(n, PackedMath::COST_MEDIUM), [=](int p_begin, int p_count) { k->vec2_length(o + p_begin, a + p_begin * 2, p_count); });
	return out;
#else
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector2 &a) { return (float)a.length(); });
#endif
}

PackedFloat32Array PackedMath::vec2_length_squared(const PackedVector2Array &p_a) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector2 &a) { return (float)a.length_squared(); });
}

PackedFloat32Array PackedMath::vec2_dot(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const {
	return _map2<float>("vec2_dot", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [](const Vector2 &a, const Vector2 &b) { return (float)a.dot(b); });
}

PackedFloat32Array PackedMath::vec2_distance(const PackedVector2Array &p_a, const PackedVector2Array &p_b) const {
	return _map2<float>("vec2_distance", p_a, p_b, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [](const Vector2 &a, const Vector2 &b) { return (float)a.distance_to(b); });
}

PackedFloat32Array PackedMath::vec2_distance_to(const PackedVector2Array &p_a, const Vector2 &p_point) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_MEDIUM), [&p_point](const Vector2 &a) { return (float)a.distance_to(p_point); });
}

PackedFloat32Array PackedMath::vec2_distance_squared_to(const PackedVector2Array &p_a, const Vector2 &p_point) const {
	return _map1<float>(p_a, _use_threads(p_a.size(), PackedMath::COST_CHEAP), [&p_point](const Vector2 &a) { return (float)a.distance_squared_to(p_point); });
}

// MultiMesh buffers. The layout is the one of MultiMesh.buffer: per instance the transform (8 floats in 2D, 12 in 3D, as rows),
// then the color (4 floats) when colors are given.

PackedFloat32Array PackedMath::multimesh_buffer_2d(const PackedVector2Array &p_positions, const PackedFloat32Array &p_angles, const PackedVector2Array &p_scales, const PackedColorArray &p_colors) const {
	const int n = p_positions.size();
	ERR_FAIL_COND_V_MSG(!p_angles.is_empty() && p_angles.size() != n, PackedFloat32Array(), _size_error("multimesh_buffer_2d", n, p_angles.size()));
	ERR_FAIL_COND_V_MSG(!p_scales.is_empty() && p_scales.size() != n, PackedFloat32Array(), _size_error("multimesh_buffer_2d", n, p_scales.size()));
	ERR_FAIL_COND_V_MSG(!p_colors.is_empty() && p_colors.size() != n, PackedFloat32Array(), _size_error("multimesh_buffer_2d", n, p_colors.size()));
	const int stride = p_colors.is_empty() ? 8 : 12;
	PackedFloat32Array out;
	out.resize((int64_t)n * stride);
	float *o = out.ptrw();
	const Vector2 *pos = p_positions.ptr();
	const float *angle = p_angles.is_empty() ? nullptr : p_angles.ptr();
	const Vector2 *scale = p_scales.is_empty() ? nullptr : p_scales.ptr();
	const Color *color = p_colors.is_empty() ? nullptr : p_colors.ptr();
	_for_pieces(n, PIECE_SIZE, _use_threads(n, PackedMath::COST_BUFFER), [&](int p_begin, int p_end) {
		for (int i = p_begin; i < p_end; i++) {
			const Transform2D t(angle ? angle[i] : 0.0f, scale ? scale[i] : Vector2(1, 1), 0.0f, pos[i]);
			float *d = o + (int64_t)i * stride;
			d[0] = t.columns[0][0];
			d[1] = t.columns[1][0];
			d[2] = 0;
			d[3] = t.columns[2][0];
			d[4] = t.columns[0][1];
			d[5] = t.columns[1][1];
			d[6] = 0;
			d[7] = t.columns[2][1];
			if (color) {
				d[8] = color[i].r;
				d[9] = color[i].g;
				d[10] = color[i].b;
				d[11] = color[i].a;
			}
		}
	});
	return out;
}

PackedFloat32Array PackedMath::multimesh_buffer_3d(const PackedVector3Array &p_positions, const PackedFloat32Array &p_yaw_angles, const PackedVector3Array &p_scales, const PackedColorArray &p_colors) const {
	const int n = p_positions.size();
	ERR_FAIL_COND_V_MSG(!p_yaw_angles.is_empty() && p_yaw_angles.size() != n, PackedFloat32Array(), _size_error("multimesh_buffer_3d", n, p_yaw_angles.size()));
	ERR_FAIL_COND_V_MSG(!p_scales.is_empty() && p_scales.size() != n, PackedFloat32Array(), _size_error("multimesh_buffer_3d", n, p_scales.size()));
	ERR_FAIL_COND_V_MSG(!p_colors.is_empty() && p_colors.size() != n, PackedFloat32Array(), _size_error("multimesh_buffer_3d", n, p_colors.size()));
	const int stride = p_colors.is_empty() ? 12 : 16;
	PackedFloat32Array out;
	out.resize((int64_t)n * stride);
	float *o = out.ptrw();
	const Vector3 *pos = p_positions.ptr();
	const float *yaw = p_yaw_angles.is_empty() ? nullptr : p_yaw_angles.ptr();
	const Vector3 *scale = p_scales.is_empty() ? nullptr : p_scales.ptr();
	const Color *color = p_colors.is_empty() ? nullptr : p_colors.ptr();
	_for_pieces(n, PIECE_SIZE, _use_threads(n, PackedMath::COST_BUFFER), [&](int p_begin, int p_end) {
		for (int i = p_begin; i < p_end; i++) {
			Basis b = yaw ? Basis(Vector3(0, 1, 0), yaw[i]) : Basis();
			if (scale) {
				b.scale_local(scale[i]);
			}
			float *d = o + (int64_t)i * stride;
			d[0] = b.rows[0][0];
			d[1] = b.rows[0][1];
			d[2] = b.rows[0][2];
			d[3] = pos[i].x;
			d[4] = b.rows[1][0];
			d[5] = b.rows[1][1];
			d[6] = b.rows[1][2];
			d[7] = pos[i].y;
			d[8] = b.rows[2][0];
			d[9] = b.rows[2][1];
			d[10] = b.rows[2][2];
			d[11] = pos[i].z;
			if (color) {
				d[12] = color[i].r;
				d[13] = color[i].g;
				d[14] = color[i].b;
				d[15] = color[i].a;
			}
		}
	});
	return out;
}

void PackedMath::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_parallel_threshold", "threshold"), &PackedMath::set_parallel_threshold);
	ClassDB::bind_method(D_METHOD("get_parallel_threshold"), &PackedMath::get_parallel_threshold);

	ClassDB::bind_method(D_METHOD("add", "a", "b"), &PackedMath::add);
	ClassDB::bind_method(D_METHOD("sub", "a", "b"), &PackedMath::sub);
	ClassDB::bind_method(D_METHOD("mul", "a", "b"), &PackedMath::mul);
	ClassDB::bind_method(D_METHOD("div", "a", "b"), &PackedMath::div);
	ClassDB::bind_method(D_METHOD("min", "a", "b"), &PackedMath::min);
	ClassDB::bind_method(D_METHOD("max", "a", "b"), &PackedMath::max);
	ClassDB::bind_method(D_METHOD("add_scalar", "a", "value"), &PackedMath::add_scalar);
	ClassDB::bind_method(D_METHOD("mul_scalar", "a", "value"), &PackedMath::mul_scalar);
	ClassDB::bind_method(D_METHOD("mul_add", "a", "b", "c"), &PackedMath::mul_add);
	ClassDB::bind_method(D_METHOD("lerp", "a", "b", "weight"), &PackedMath::lerp);
	ClassDB::bind_method(D_METHOD("clamp", "a", "min", "max"), &PackedMath::clamp);
	ClassDB::bind_method(D_METHOD("abs", "a"), &PackedMath::abs);
	ClassDB::bind_method(D_METHOD("sqrt", "a"), &PackedMath::sqrt);
	ClassDB::bind_method(D_METHOD("sum", "a"), &PackedMath::sum);
	ClassDB::bind_method(D_METHOD("dot", "a", "b"), &PackedMath::dot);
	ClassDB::bind_method(D_METHOD("min_value", "a"), &PackedMath::min_value);
	ClassDB::bind_method(D_METHOD("max_value", "a"), &PackedMath::max_value);

	ClassDB::bind_method(D_METHOD("vec3_add", "a", "b"), &PackedMath::vec3_add);
	ClassDB::bind_method(D_METHOD("vec3_sub", "a", "b"), &PackedMath::vec3_sub);
	ClassDB::bind_method(D_METHOD("vec3_scale", "a", "factor"), &PackedMath::vec3_scale);
	ClassDB::bind_method(D_METHOD("vec3_scale_each", "a", "factors"), &PackedMath::vec3_scale_each);
	ClassDB::bind_method(D_METHOD("vec3_lerp", "a", "b", "weight"), &PackedMath::vec3_lerp);
	ClassDB::bind_method(D_METHOD("vec3_cross", "a", "b"), &PackedMath::vec3_cross);
	ClassDB::bind_method(D_METHOD("vec3_normalize", "a"), &PackedMath::vec3_normalize);
	ClassDB::bind_method(D_METHOD("vec3_transform", "a", "transform"), &PackedMath::vec3_transform);
	ClassDB::bind_method(D_METHOD("vec3_length", "a"), &PackedMath::vec3_length);
	ClassDB::bind_method(D_METHOD("vec3_length_squared", "a"), &PackedMath::vec3_length_squared);
	ClassDB::bind_method(D_METHOD("vec3_dot", "a", "b"), &PackedMath::vec3_dot);
	ClassDB::bind_method(D_METHOD("vec3_distance", "a", "b"), &PackedMath::vec3_distance);
	ClassDB::bind_method(D_METHOD("vec3_distance_to", "a", "point"), &PackedMath::vec3_distance_to);
	ClassDB::bind_method(D_METHOD("vec3_distance_squared_to", "a", "point"), &PackedMath::vec3_distance_squared_to);

	ClassDB::bind_method(D_METHOD("vec2_add", "a", "b"), &PackedMath::vec2_add);
	ClassDB::bind_method(D_METHOD("vec2_sub", "a", "b"), &PackedMath::vec2_sub);
	ClassDB::bind_method(D_METHOD("vec2_scale", "a", "factor"), &PackedMath::vec2_scale);
	ClassDB::bind_method(D_METHOD("vec2_scale_each", "a", "factors"), &PackedMath::vec2_scale_each);
	ClassDB::bind_method(D_METHOD("vec2_lerp", "a", "b", "weight"), &PackedMath::vec2_lerp);
	ClassDB::bind_method(D_METHOD("vec2_normalize", "a"), &PackedMath::vec2_normalize);
	ClassDB::bind_method(D_METHOD("vec2_transform", "a", "transform"), &PackedMath::vec2_transform);
	ClassDB::bind_method(D_METHOD("vec2_warp", "points", "lattice", "rect", "columns", "rows"), &PackedMath::vec2_warp);
	ClassDB::bind_method(D_METHOD("vec2_length", "a"), &PackedMath::vec2_length);
	ClassDB::bind_method(D_METHOD("vec2_length_squared", "a"), &PackedMath::vec2_length_squared);
	ClassDB::bind_method(D_METHOD("vec2_dot", "a", "b"), &PackedMath::vec2_dot);
	ClassDB::bind_method(D_METHOD("vec2_distance", "a", "b"), &PackedMath::vec2_distance);
	ClassDB::bind_method(D_METHOD("vec2_distance_to", "a", "point"), &PackedMath::vec2_distance_to);
	ClassDB::bind_method(D_METHOD("vec2_distance_squared_to", "a", "point"), &PackedMath::vec2_distance_squared_to);

	ClassDB::bind_method(D_METHOD("multimesh_buffer_2d", "positions", "angles", "scales", "colors"), &PackedMath::multimesh_buffer_2d, DEFVAL(PackedFloat32Array()), DEFVAL(PackedVector2Array()), DEFVAL(PackedColorArray()));
	ClassDB::bind_method(D_METHOD("multimesh_buffer_3d", "positions", "yaw_angles", "scales", "colors"), &PackedMath::multimesh_buffer_3d, DEFVAL(PackedFloat32Array()), DEFVAL(PackedVector3Array()), DEFVAL(PackedColorArray()));

	ClassDB::bind_method(D_METHOD("set_cpu_level", "level"), &PackedMath::set_cpu_level);
	ClassDB::bind_method(D_METHOD("get_cpu_level"), &PackedMath::get_cpu_level);
	ClassDB::bind_method(D_METHOD("get_detected_cpu_level"), &PackedMath::get_detected_cpu_level);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "cpu_level", PROPERTY_HINT_ENUM, "auto,avx512,avx2,baseline"), "set_cpu_level", "get_cpu_level");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "parallel_threshold"), "set_parallel_threshold", "get_parallel_threshold");
}

PackedMath::PackedMath() {
	singleton = this;
}

PackedMath::~PackedMath() {
	singleton = nullptr;
}
