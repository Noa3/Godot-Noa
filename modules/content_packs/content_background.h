/**************************************************************************/
/*  content_background.h                                                  */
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

// Godot-Noa: lets the operating system download a pack while the game is closed or in the background.
//
// Android: the system's DownloadManager (no service of our own, no extra permission, the system shows the progress and
// keeps going when the game is closed). The game picks the finished file up the next time it looks for the pack, and
// checks its hash like any other pack. Other platforms: not supported (the download goes on while the game runs).
// For tests, GODOT_NOA_CONTENT_FAKE_BACKGROUND=<folder> plays the system's part: requests are written to
// <folder>/queue and the test finishes them.
struct ContentBackground {
	enum Status {
		BACKGROUND_UNKNOWN,
		BACKGROUND_PENDING,
		BACKGROUND_RUNNING,
		BACKGROUND_PAUSED,
		BACKGROUND_SUCCESSFUL,
		BACKGROUND_FAILED,
	};

	static bool is_supported();
	// Folder where the system puts the packs ("" if not supported). The game can read it without any permission.
	static String download_dir();
	static bool enqueue(const String &p_url, const String &p_file_name, const String &p_title, bool p_wifi_only, int64_t &r_id, String &r_error);
	static Status query(int64_t p_id, int64_t &r_bytes, int64_t &r_total);
	static void cancel(int64_t p_id);
};
