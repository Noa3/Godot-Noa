/**************************************************************************/
/*  pso_trace.h                                                           */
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

#include "core/object/object.h"
#include "core/variant/dictionary.h"

// Records which 3D surfaces (shader code, vertex format, primitive) and optional shader groups a game really used,
// and saves them as a `.psotrace` file that ShaderWarmup can replay. Recording works in editor and debug builds only.
// A release export has no recorder; replaying and merging files work everywhere.
class PSOTrace : public Object {
	GDCLASS(PSOTrace, Object);

	static PSOTrace *singleton;

	static Dictionary _make_empty();
	static void _merge_into(Dictionary &r_dst, const Dictionary &p_src);

protected:
	static void _bind_methods();

public:
	static PSOTrace *get_singleton() { return singleton; }

	// Reads a trace file. Returns an error if the file is missing or is not a trace.
	static Error load_file(const String &p_path, Dictionary &r_data);

	bool is_recording_supported() const;
	void start_recording();
	void stop_recording();
	bool is_recording() const;
	void clear();
	int get_recorded_surface_count() const;
	Error save(const String &p_path, bool p_merge_existing = true);
	Error merge_files(const PackedStringArray &p_paths, const String &p_output_path);
	Dictionary get_info(const String &p_path) const;

	PSOTrace();
	~PSOTrace();
};
