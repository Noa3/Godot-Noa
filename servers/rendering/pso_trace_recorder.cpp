/**************************************************************************/
/*  pso_trace_recorder.cpp                                                */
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

#include "pso_trace_recorder.h"

#ifdef DEBUG_ENABLED

PSOTraceRecorder *PSOTraceRecorder::get_singleton() {
	// A function-local static is created once, even when render and worker threads get here at the same time.
	// It lives until the process ends (debug and editor builds only).
	static PSOTraceRecorder *instance = memnew(PSOTraceRecorder);
	return instance;
}

void PSOTraceRecorder::set_recording(bool p_recording) {
	recording.set_to(p_recording);
}

void PSOTraceRecorder::clear() {
	MutexLock lock(mutex);
	surfaces.clear();
	groups.clear();
}

void PSOTraceRecorder::record_surface(const String &p_code, uint64_t p_format, uint32_t p_primitive) {
	if (!recording.is_set() || p_code.is_empty()) {
		return;
	}
	uint64_t code_hash = p_code.hash64();
	uint64_t key = uint64_t(hash_murmur3_one_64(code_hash)) | (uint64_t(hash_murmur3_one_64(p_format, hash_murmur3_one_64(p_primitive + 1))) << 32);
	MutexLock lock(mutex);
	if (surfaces.has(key)) {
		return;
	}
	Surface surface;
	surface.code = p_code;
	surface.code_hash = code_hash;
	surface.format = p_format;
	surface.primitive = p_primitive;
	surfaces[key] = surface;
}

void PSOTraceRecorder::record_group(const String &p_name) {
	if (!recording.is_set()) {
		return;
	}
	MutexLock lock(mutex);
	groups.insert(p_name);
}

LocalVector<PSOTraceRecorder::Surface> PSOTraceRecorder::get_surfaces() {
	MutexLock lock(mutex);
	LocalVector<Surface> result;
	for (const KeyValue<uint64_t, Surface> &kv : surfaces) {
		result.push_back(kv.value);
	}
	return result;
}

Vector<String> PSOTraceRecorder::get_groups() {
	MutexLock lock(mutex);
	Vector<String> result;
	for (const String &g : groups) {
		result.push_back(g);
	}
	return result;
}

#endif // DEBUG_ENABLED
