/**************************************************************************/
/*  editor_stall_log.h                                                    */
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

#include "core/os/os.h"
#include "core/os/startup_timeline.h"
#include "core/string/ustring.h"

// Measuring tool for editor stalls (Godot-Noa).
//
// Set "Editor Settings > Interface > Editor > Performance > Log Blocking Operations (ms)" to a value above 0 and the
// editor prints a line to the Output panel whenever the main thread was blocked for at least that long, and says in
// which operation. The scopes are placed around the work that runs on the main thread and can not be interrupted.
// Frames that took long without any scope being active are reported as "unknown", so gaps in coverage show up.
// Nothing is measured while the setting is 0.
class EditorStallLog {
	static uint32_t threshold_ms;
	static uint64_t last_frame_usec;
	static uint64_t scope_usec_in_frame;
	static uint32_t scope_depth;

public:
	static void set_threshold_ms(uint32_t p_ms);
	static uint32_t get_threshold_ms() { return threshold_ms; }

	// Called once per editor frame (main thread).
	static void frame_tick();

	static void scope_begin();
	static void scope_end(const char *p_name, uint64_t p_start_usec, const String &p_detail);
};

struct EditorStallScope {
	const char *name = nullptr;
	String detail;
	uint64_t start_usec = 0;

	bool log_stall = false;

	// Also feeds the start-up timeline (`--startup-timeline`), which wants every scope, not only the long ones.
	EditorStallScope(const char *p_name, const String &p_detail = String()) {
		const bool timeline = StartupTimeline::is_enabled();
		if ((EditorStallLog::get_threshold_ms() > 0 || timeline) && Thread::is_main_thread()) {
			name = p_name;
			detail = p_detail;
			start_usec = OS::get_singleton()->get_ticks_usec();
			if (EditorStallLog::get_threshold_ms() > 0) {
				log_stall = true;
				EditorStallLog::scope_begin();
			}
		}
	}
	~EditorStallScope() {
		if (name) {
			if (log_stall) {
				EditorStallLog::scope_end(name, start_usec, detail);
			}
			if (StartupTimeline::is_enabled()) {
				const uint64_t duration = OS::get_singleton()->get_ticks_usec() - start_usec;
				if (duration >= 1000) {
					StartupTimeline::span(detail.is_empty() ? String(name) : String(name) + " (" + detail + ")", start_usec, duration);
				}
			}
		}
	}
};

#define EDITOR_STALL_SCOPE(m_name) EditorStallScope _editor_stall_scope(m_name)
#define EDITOR_STALL_SCOPE_DETAIL(m_name, m_detail) EditorStallScope _editor_stall_scope(m_name, m_detail)
