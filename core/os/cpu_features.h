/**************************************************************************/
/*  cpu_features.h                                                        */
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

#include "core/string/ustring.h"

// Which instruction sets the CPU (and the operating system) can use, and which level of hand-picked fast code paths to run.
//
// The engine itself is built for the lowest level of the platform (SSE 4.2 on x86-64). Hot loops that were measured to gain from
// wider vectors exist a second and third time, built for AVX2 and AVX-512, and are picked when the program starts to run. One
// executable runs on every CPU. The results of all levels are identical: the fast paths use no fused multiply-add and no
// reordered sums (see docs/godot-noa/CPU_FEATURES.md).
//
// The level can be capped: `--cpu-level <baseline|avx2|avx512|auto>` on the command line, the environment variable
// GODOT_CPU_LEVEL, or CPUFeatures::set_max_level() (tests, benchmarks).
class CPUFeatures {
public:
	enum Level {
		LEVEL_BASELINE, // What the build was compiled for. Always available.
		LEVEL_AVX2, // x86-64 with AVX2 (and the OS saving the AVX registers).
		LEVEL_AVX512, // x86-64 with AVX-512 F, VL, DQ and BW (and the OS saving the AVX-512 registers).
		LEVEL_MAX,
	};

private:
	static Level detect_level();

public:
	// The best level this CPU can run, whatever the cap.
	static Level get_detected_level();
	// The level to use now: the detected level, limited by the cap.
	static Level get_level();
	static void set_max_level(Level p_level);
	static Level get_max_level();
	// Reads the environment variable GODOT_CPU_LEVEL once (called by the first get_level()).
	static bool parse_level(const String &p_name, Level &r_level); // "auto" gives the highest level.
	static String get_level_name(Level p_level);

	// Single features, for code that needs one of them (and for the system information).
	static bool has_sse4_2();
	static bool has_avx2();
	static bool has_avx512();
	static bool has_fma();
	static bool has_bmi2();
	static bool has_neon();
	// For example "x86-64 sse4.2 avx2 fma bmi2 avx512".
	static String get_description();
};
