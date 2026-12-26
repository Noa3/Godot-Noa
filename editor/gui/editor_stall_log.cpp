/**************************************************************************/
/*  editor_stall_log.cpp                                                  */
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

#include "editor_stall_log.h"

#include "core/os/thread.h"
#include "servers/display/display_server.h"

uint32_t EditorStallLog::threshold_ms = 0;
uint64_t EditorStallLog::last_frame_usec = 0;
uint64_t EditorStallLog::scope_usec_in_frame = 0;
uint32_t EditorStallLog::scope_depth = 0;

void EditorStallLog::set_threshold_ms(uint32_t p_ms) {
	threshold_ms = p_ms;
	last_frame_usec = 0;
	scope_usec_in_frame = 0;
}

void EditorStallLog::scope_begin() {
	scope_depth++;
}

void EditorStallLog::scope_end(const char *p_name, uint64_t p_start_usec, const String &p_detail) {
	if (scope_depth > 0) {
		scope_depth--;
	}
	const uint64_t elapsed = OS::get_singleton()->get_ticks_usec() - p_start_usec;
	if (scope_depth == 0) {
		// Only the outermost scope counts, so nested scopes are not summed twice.
		scope_usec_in_frame += elapsed;
	}
	if (threshold_ms > 0 && elapsed >= uint64_t(threshold_ms) * 1000) {
		print_line(vformat("[Godot-Noa] Editor blocked for %d ms: %s%s", int(elapsed / 1000), p_name, p_detail.is_empty() ? String() : " (" + p_detail + ")"));
	}
}

void EditorStallLog::frame_tick() {
	if (threshold_ms == 0) {
		return;
	}
	if (!DisplayServer::get_singleton()->window_is_focused()) {
		// The editor deliberately runs slowly while it is in the background.
		last_frame_usec = 0;
		scope_usec_in_frame = 0;
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	if (last_frame_usec != 0) {
		const uint64_t frame = now - last_frame_usec;
		if (frame >= uint64_t(threshold_ms) * 1000 && scope_usec_in_frame < frame / 2) {
			// Long frame that no scope explains: something that is not measured yet, or rendering itself.
			print_line(vformat("[Godot-Noa] Editor frame took %d ms, cause unknown (measured scopes: %d ms).", int(frame / 1000), int(scope_usec_in_frame / 1000)));
		}
	}
	last_frame_usec = now;
	scope_usec_in_frame = 0;
}
