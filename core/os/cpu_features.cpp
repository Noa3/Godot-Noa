/**************************************************************************/
/*  cpu_features.cpp                                                      */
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

#include "cpu_features.h"

#include "core/os/os.h"
#include "core/templates/safe_refcount.h"

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define CPU_FEATURES_X86
#if defined(_MSC_VER)
#include <immintrin.h>
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

namespace {

struct Detected {
	bool sse4_2 = false;
	bool avx2 = false;
	bool avx512 = false;
	bool fma = false;
	bool bmi2 = false;
	bool neon = false;
	CPUFeatures::Level level = CPUFeatures::LEVEL_BASELINE;
};

#ifdef CPU_FEATURES_X86
void _cpuid(int p_leaf, int p_sub, unsigned int r_regs[4]) {
#if defined(_MSC_VER)
	int regs[4];
	__cpuidex(regs, p_leaf, p_sub);
	for (int i = 0; i < 4; i++) {
		r_regs[i] = (unsigned int)regs[i];
	}
#else
	__cpuid_count(p_leaf, p_sub, r_regs[0], r_regs[1], r_regs[2], r_regs[3]);
#endif
}

// The registers the operating system saves for us (XCR0).
uint64_t _xgetbv0() {
#if defined(_MSC_VER)
	return _xgetbv(0);
#else
	unsigned int eax, edx;
	__asm__ volatile("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
	return ((uint64_t)edx << 32) | eax;
#endif
}
#endif

Detected _detect() {
	Detected d;
#ifdef CPU_FEATURES_X86
	unsigned int r[4] = { 0, 0, 0, 0 };
	_cpuid(0, 0, r);
	const unsigned int max_leaf = r[0];
	if (max_leaf < 1) {
		return d;
	}
	_cpuid(1, 0, r);
	const unsigned int ecx1 = r[2];
	d.sse4_2 = (ecx1 & (1u << 20)) != 0;
	const bool osxsave = (ecx1 & (1u << 27)) != 0;
	const bool avx = (ecx1 & (1u << 28)) != 0;
	d.fma = (ecx1 & (1u << 12)) != 0;
	uint64_t xcr0 = 0;
	if (osxsave) {
		xcr0 = _xgetbv0();
	}
	const bool os_avx = osxsave && avx && (xcr0 & 0x6) == 0x6; // XMM and YMM state.
	const bool os_avx512 = os_avx && (xcr0 & 0xE0) == 0xE0; // Opmask, upper ZMM, ZMM16-31.
	if (max_leaf >= 7) {
		_cpuid(7, 0, r);
		const unsigned int ebx7 = r[1];
		d.bmi2 = (ebx7 & (1u << 8)) != 0;
		d.avx2 = os_avx && (ebx7 & (1u << 5)) != 0;
		const bool f = (ebx7 & (1u << 16)) != 0;
		const bool dq = (ebx7 & (1u << 17)) != 0;
		const bool bw = (ebx7 & (1u << 30)) != 0;
		const bool vl = (ebx7 & (1u << 31)) != 0;
		d.avx512 = d.avx2 && os_avx512 && f && dq && bw && vl;
	}
	if (d.avx512) {
		d.level = CPUFeatures::LEVEL_AVX512;
	} else if (d.avx2) {
		d.level = CPUFeatures::LEVEL_AVX2;
	}
#elif defined(__aarch64__) || defined(_M_ARM64)
	d.neon = true; // Part of every 64-bit ARM CPU; the build uses it everywhere.
#endif
	return d;
}

const Detected &_get_detected() {
	static const Detected detected = _detect();
	return detected;
}

SafeNumeric<int> max_level(CPUFeatures::LEVEL_MAX - 1);
SafeFlag environment_read;

} // namespace

CPUFeatures::Level CPUFeatures::get_detected_level() {
	return _get_detected().level;
}

CPUFeatures::Level CPUFeatures::get_level() {
	if (!environment_read.is_set()) {
		environment_read.set();
		if (OS::get_singleton()) {
			const String name = OS::get_singleton()->get_environment("GODOT_CPU_LEVEL");
			Level level;
			if (!name.is_empty() && parse_level(name, level)) {
				max_level.set(level);
			}
		}
	}
	const Level detected = get_detected_level();
	const Level cap = (Level)max_level.get();
	return cap < detected ? cap : detected;
}

void CPUFeatures::set_max_level(Level p_level) {
	environment_read.set(); // An explicit choice wins over the environment.
	max_level.set(CLAMP((int)p_level, 0, (int)LEVEL_MAX - 1));
}

CPUFeatures::Level CPUFeatures::get_max_level() {
	return (Level)max_level.get();
}

bool CPUFeatures::parse_level(const String &p_name, Level &r_level) {
	const String name = p_name.strip_edges().to_lower();
	if (name == "auto" || name == "avx512" || name == "avx-512") {
		r_level = name == "auto" ? (Level)(LEVEL_MAX - 1) : LEVEL_AVX512;
		return true;
	}
	if (name == "avx2") {
		r_level = LEVEL_AVX2;
		return true;
	}
	if (name == "baseline" || name == "sse4.2" || name == "sse42" || name == "none") {
		r_level = LEVEL_BASELINE;
		return true;
	}
	return false;
}

String CPUFeatures::get_level_name(Level p_level) {
	switch (p_level) {
		case LEVEL_AVX2:
			return "avx2";
		case LEVEL_AVX512:
			return "avx512";
		default:
			return "baseline";
	}
}

bool CPUFeatures::has_sse4_2() {
	return _get_detected().sse4_2;
}

bool CPUFeatures::has_avx2() {
	return _get_detected().avx2;
}

bool CPUFeatures::has_avx512() {
	return _get_detected().avx512;
}

bool CPUFeatures::has_fma() {
	return _get_detected().fma;
}

bool CPUFeatures::has_bmi2() {
	return _get_detected().bmi2;
}

bool CPUFeatures::has_neon() {
	return _get_detected().neon;
}

String CPUFeatures::get_description() {
	const Detected &d = _get_detected();
	String out;
#ifdef CPU_FEATURES_X86
	out = "x86";
	if (d.sse4_2) {
		out += " sse4.2";
	}
	if (d.avx2) {
		out += " avx2";
	}
	if (d.fma) {
		out += " fma";
	}
	if (d.bmi2) {
		out += " bmi2";
	}
	if (d.avx512) {
		out += " avx512";
	}
#else
	out = d.neon ? "arm64 neon" : "other";
#endif
	return out;
}
