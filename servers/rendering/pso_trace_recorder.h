/**************************************************************************/
/*  pso_trace_recorder.h                                                  */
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

#ifdef DEBUG_ENABLED

#include "core/os/mutex.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"

// Godot-Noa: writes down which 3D surfaces (shader code, vertex format, primitive) and which optional shader groups
// a running game really needed, so that a later run can build them ahead of time (see the ShaderWarmup node).
//
// Only compiled into editor and debug builds. A release export contains none of it. The recorded data names
// materials, vertex formats and settings only. Nothing in it belongs to one graphics card or driver.
class PSOTraceRecorder {
public:
	struct Surface {
		String code;
		uint64_t code_hash = 0;
		uint64_t format = 0;
		uint32_t primitive = 0;
	};

private:
	// Read by render and worker threads while the main thread may switch it.
	static inline SafeFlag recording{ false };

	Mutex mutex;
	HashMap<uint64_t, Surface> surfaces;
	HashSet<String> groups;

public:
	static PSOTraceRecorder *get_singleton();
	static _FORCE_INLINE_ bool is_recording() { return recording.is_set(); }

	void set_recording(bool p_recording);
	void clear();

	// Called from the renderer for every 3D surface it builds pipelines for. Cheap when the surface is already known.
	void record_surface(const String &p_code, uint64_t p_format, uint32_t p_primitive);
	// Called when the renderer turns on an optional group of shader variants (for example "advanced").
	void record_group(const String &p_name);

	LocalVector<Surface> get_surfaces();
	Vector<String> get_groups();
};

#endif // DEBUG_ENABLED
