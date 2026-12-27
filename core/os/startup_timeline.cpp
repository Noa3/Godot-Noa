/**************************************************************************/
/*  startup_timeline.cpp                                                 */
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

#include "startup_timeline.h"

#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/variant/dictionary.h"

static thread_local uint64_t startup_timeline_children_usec = 0;

void StartupTimeline::enable(const String &p_path) {
	output_path = p_path;
	enabled = true;
}

void StartupTimeline::_add_event(const String &p_name, uint64_t p_at, uint64_t p_duration, bool p_span) {
	Event e;
	e.name = p_name;
	e.at_usec = p_at;
	e.duration_usec = p_duration;
	e.is_span = p_span;
	e.thread = Thread::get_caller_id();
	MutexLock lock(mutex);
	events.push_back(e);
}

void StartupTimeline::mark(const String &p_name) {
	if (!enabled) {
		return;
	}
	_add_event(p_name, OS::get_singleton()->get_ticks_usec(), 0, false);
}

void StartupTimeline::mark_at(const String &p_name, uint64_t p_at_usec) {
	if (!enabled) {
		return;
	}
	_add_event(p_name, p_at_usec, 0, false);
}

void StartupTimeline::span(const String &p_name, uint64_t p_start_usec, uint64_t p_duration_usec) {
	if (!enabled) {
		return;
	}
	_add_event(p_name, p_start_usec, p_duration_usec, true);
}

void StartupTimeline::add(const String &p_category, uint64_t p_self_usec, uint64_t p_total_usec, uint64_t p_bytes) {
	if (!enabled) {
		return;
	}
	MutexLock lock(mutex);
	Counter &c = counters[p_category];
	c.count++;
	c.self_usec += p_self_usec;
	c.total_usec += p_total_usec;
	c.max_usec = MAX(c.max_usec, p_total_usec);
	c.bytes += p_bytes;
}

void StartupTimeline::note(const String &p_key, const String &p_value) {
	if (!enabled) {
		return;
	}
	MutexLock lock(mutex);
	notes[p_key] = p_value;
}

void StartupTimeline::set_busy_function(bool (*p_function)()) {
	busy_function = p_function;
}

void StartupTimeline::note_frame(uint64_t p_start_usec, uint64_t p_duration_usec, uint64_t p_simulation_usec) {
	if (!enabled) {
		return;
	}
	frame_count++;
	if (p_duration_usec >= slow_frame_threshold_usec) {
		MutexLock lock(mutex);
		if (slow_frames.size() < 4000) {
			Frame f;
			f.at_usec = p_start_usec;
			f.duration_usec = p_duration_usec;
			f.simulation_usec = p_simulation_usec;
			slow_frames.push_back(f);
		}
	}
	if (idle_reported) {
		return;
	}
	const bool busy = busy_function && busy_function();
	if (!busy && p_duration_usec < slow_frame_threshold_usec) {
		quiet_frames++;
	} else {
		quiet_frames = 0;
	}
	if (quiet_frames >= quiet_frames_needed) {
		idle_reported = true;
		// The idle point is where the quiet run began, not where we noticed it.
		_add_event("idle", p_start_usec + p_duration_usec, 0, false);
		write();
	}
}

void StartupTimeline::write() {
	if (!enabled || output_path.is_empty()) {
		return;
	}
	MutexLock lock(mutex);

	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	Dictionary root;
	root["format"] = 1;
	// Unix time at OS tick 0. A wrapper that knows when it started the process can use it
	// to find the time spent before the engine's clock began (loading libraries, static init).
	root["epoch_at_ticks0_usec"] = int64_t(Time::get_singleton()->get_unix_time_from_system() * 1000000.0) - int64_t(now);
	root["written_at_ms"] = double(now) / 1000.0;
	root["idle_reported"] = idle_reported;
	root["frames"] = int64_t(frame_count);

	Dictionary note_dict;
	for (const KeyValue<String, String> &E : notes) {
		note_dict[E.key] = E.value;
	}
	root["notes"] = note_dict;

	Array event_array;
	for (const Event &e : events) {
		Dictionary d;
		d["name"] = e.name;
		d["at_ms"] = double(e.at_usec) / 1000.0;
		if (e.is_span) {
			d["duration_ms"] = double(e.duration_usec) / 1000.0;
		}
		d["thread"] = int64_t(e.thread);
		event_array.push_back(d);
	}
	root["events"] = event_array;

	Dictionary counter_dict;
	for (const KeyValue<String, Counter> &E : counters) {
		Dictionary d;
		d["count"] = int64_t(E.value.count);
		d["self_ms"] = double(E.value.self_usec) / 1000.0;
		d["total_ms"] = double(E.value.total_usec) / 1000.0;
		d["max_ms"] = double(E.value.max_usec) / 1000.0;
		d["bytes"] = int64_t(E.value.bytes);
		counter_dict[E.key] = d;
	}
	root["counters"] = counter_dict;

	Array frame_array;
	for (const Frame &f : slow_frames) {
		Array a;
		a.push_back(double(f.at_usec) / 1000.0);
		a.push_back(double(f.duration_usec) / 1000.0);
		a.push_back(double(f.simulation_usec) / 1000.0);
		frame_array.push_back(a);
	}
	root["slow_frames"] = frame_array;
	root["slow_frame_threshold_ms"] = double(slow_frame_threshold_usec) / 1000.0;

	Ref<FileAccess> f = FileAccess::open(output_path, FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(JSON::stringify(root, "\t", false, true));
	} else {
		ERR_PRINT("Cannot write the startup timeline to '" + output_path + "'.");
	}
	written = true;
}

StartupTimelineScope::StartupTimelineScope(const char *p_category, uint64_t p_bytes) {
	if (!StartupTimeline::is_enabled()) {
		return;
	}
	active = true;
	category = p_category;
	bytes = p_bytes;
	outer_children = startup_timeline_children_usec;
	startup_timeline_children_usec = 0;
	start = OS::get_singleton()->get_ticks_usec();
}

StartupTimelineScope::StartupTimelineScope(const String &p_category, uint64_t p_bytes) {
	if (!StartupTimeline::is_enabled()) {
		return;
	}
	active = true;
	category = p_category;
	bytes = p_bytes;
	outer_children = startup_timeline_children_usec;
	startup_timeline_children_usec = 0;
	start = OS::get_singleton()->get_ticks_usec();
}

StartupTimelineScope::~StartupTimelineScope() {
	if (!active) {
		return;
	}
	const uint64_t total = OS::get_singleton()->get_ticks_usec() - start;
	const uint64_t children = MIN(startup_timeline_children_usec, total);
	StartupTimeline::add(category, total - children, total, bytes);
	startup_timeline_children_usec = outer_children + total;
}
