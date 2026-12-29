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

#include "load_order_recorder.h"

#include "core/io/file_access.h"

void LoadOrderRecorder::enable(const String &p_output_path) {
	output_path = p_output_path;
	recording = !p_output_path.is_empty();
}

void LoadOrderRecorder::note(const String &p_path) {
	if (!p_path.begins_with("res://")) {
		return; // user:// files and absolute paths are not in a pack.
	}
	MutexLock lock(mutex);
	if (seen.has(p_path)) {
		return;
	}
	seen.insert(p_path);
	order.push_back(p_path);
}

void LoadOrderRecorder::write() {
	if (!recording) {
		return;
	}
	recording = false;
	String text;
	{
		MutexLock lock(mutex);
		for (const String &path : order) {
			text += path + "\n";
		}
	}
	Ref<FileAccess> f = FileAccess::open(output_path, FileAccess::WRITE);
	if (f.is_null()) {
		ERR_PRINT(vformat("Could not write the load order to '%s'.", output_path));
		return;
	}
	f->store_string(text);
}
