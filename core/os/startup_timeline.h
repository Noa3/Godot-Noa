/**************************************************************************/
/*  startup_timeline.h                                                   */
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

#pragma once

#include "core/os/mutex.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

// Records when things happen while the editor or a game starts, and where the time goes.
// Everything is a no-op (one flag test) unless it was switched on with
// `--startup-timeline <file>` or the GODOT_NOA_STARTUP_TIMELINE environment variable,
// so it is also safe in exported games. See docs/godot-noa/STARTUP_TIMELINE.md.
class StartupTimeline {
public:
	struct Counter {
		uint64_t count = 0;
		uint64_t self_usec = 0; // Without nested scopes on the same thread.
		uint64_t total_usec = 0;
		uint64_t max_usec = 0;
		uint64_t bytes = 0;
	};

private:
	struct Event {
		String name;
		uint64_t at_usec = 0;
		uint64_t duration_usec = 0; // 0 for an instant event.
		bool is_span = false;
		uint64_t thread = 0;
	};

	struct Frame {
		uint64_t at_usec = 0;
		uint64_t duration_usec = 0;
		uint64_t simulation_usec = 0; // The part before the rendering server's sync and draw.
	};

	static inline bool enabled = false;
	static inline String output_path;
	static inline bool quit_when_idle = false;
	static inline bool idle_reported = false;
	static inline bool written = false;
	static inline int quiet_frames = 0;
	static inline uint64_t frame_count = 0;
	// A frame longer than this is "slow": it is listed in the file and it restarts the idle count.
	static inline uint64_t slow_frame_threshold_usec = 25000;
	static inline int quiet_frames_needed = 30;
	static inline bool (*busy_function)() = nullptr;
	static inline Mutex mutex;
	static inline Vector<Event> events;
	static inline Vector<Frame> slow_frames;
	static inline HashMap<String, Counter> counters;
	static inline HashMap<String, String> notes;

	static void _add_event(const String &p_name, uint64_t p_at, uint64_t p_duration, bool p_span);

public:
	static _FORCE_INLINE_ bool is_enabled() { return enabled; }

	// Switches the timeline on. `p_path` is where write() puts the JSON file.
	static void enable(const String &p_path);
	static void set_quit_when_idle(bool p_quit) { quit_when_idle = p_quit; }
	static bool should_quit() { return enabled && quit_when_idle && idle_reported; }

	// An instant event ("window shown"). Any thread. Marking the same name twice keeps both.
	static void mark(const String &p_name);
	// The same, for a moment that was noted before the timeline could be switched on.
	static void mark_at(const String &p_name, uint64_t p_at_usec);
	// A finished piece of work that started at `p_start_usec` (OS ticks).
	static void span(const String &p_name, uint64_t p_start_usec, uint64_t p_duration_usec);
	// Adds to a named counter, for work that happens many times (resource loads, textures).
	static void add(const String &p_category, uint64_t p_self_usec, uint64_t p_total_usec, uint64_t p_bytes = 0);
	// A free text field that goes into the file ("project", "renderer").
	static void note(const String &p_key, const String &p_value);

	// The main loop calls this once per frame with the time the whole frame took.
	static void note_frame(uint64_t p_start_usec, uint64_t p_duration_usec, uint64_t p_simulation_usec);
	// While this returns true the program counts as still busy, so it cannot be idle yet
	// (the editor says so while it scans or imports). Called on the main thread.
	static void set_busy_function(bool (*p_function)());

	static void write();
};

// Measures a block and adds it to a counter. Nested scopes on one thread subtract
// each other, so the "self" column adds up. Costs one flag test when switched off.
class StartupTimelineScope {
	String category;
	uint64_t start = 0;
	uint64_t outer_children = 0;
	uint64_t bytes = 0;
	bool active = false;

public:
	explicit StartupTimelineScope(const char *p_category, uint64_t p_bytes = 0);
	explicit StartupTimelineScope(const String &p_category, uint64_t p_bytes = 0);
	~StartupTimelineScope();
	void add_bytes(uint64_t p_bytes) { bytes += p_bytes; }
};

#define STARTUP_SCOPE(m_var, m_category) StartupTimelineScope m_var(m_category)
