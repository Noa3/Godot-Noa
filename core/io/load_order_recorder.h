/**************************************************************************/
/*  load_order_recorder.h                                                */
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

#include "core/os/mutex.h"
#include "core/string/ustring.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"

// Records the order in which a running game asks the ResourceLoader for files, and saves it as a text file (one
// `res://` path per line, first request first). An export preset can use that file to lay the files out in the pack in the
// order the game needs them (`godot_noa/load_order_file`). Everything is a no-op (one flag test) unless it was switched
// on with `--record-load-order <file>`. See docs/godot-noa/SCENE_LOADING.md.
class LoadOrderRecorder {
	static inline bool recording = false;
	static inline String output_path;
	static inline Mutex mutex;
	static inline HashSet<String> seen;
	static inline Vector<String> order;

public:
	static void enable(const String &p_output_path);
	static _FORCE_INLINE_ bool is_recording() { return recording; }
	// Called for every load request; only the first request of a path counts.
	static void note(const String &p_path);
	// Saves the file. Does nothing when not recording.
	static void write();
};
