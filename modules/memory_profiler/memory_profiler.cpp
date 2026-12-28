/**************************************************************************/
/*  memory_profiler.cpp                                                   */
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

#include "memory_profiler.h"

#include "core/config/engine.h"
#include "core/debugger/engine_debugger.h"
#include "core/object/class_db.h"
#include "core/variant/typed_array.h"

void MemoryProfiler::initialize() {
	ERR_FAIL_COND(singleton != nullptr);
	memnew(MemoryProfiler);
	Engine::get_singleton()->add_singleton(Engine::Singleton("MemoryProfiler", singleton));
	EngineDebugger::register_message_capture("memory_profiler", EngineDebugger::Capture(nullptr, MemoryProfiler::_parse_message));
}

void MemoryProfiler::deinitialize() {
	if (singleton == nullptr) {
		return;
	}
	EngineDebugger::unregister_message_capture("memory_profiler");
	Engine::get_singleton()->remove_singleton("MemoryProfiler");
	memdelete(singleton);
}

MemoryProfiler::MemoryProfiler() {
	singleton = this;
}

MemoryProfiler::~MemoryProfiler() {
	singleton = nullptr;
}

Dictionary MemoryProfiler::take_snapshot() {
	MemorySnapshot snapshot;
	MemorySnapshot::collect(snapshot);
	return snapshot.to_dictionary();
}

TypedArray<Dictionary> MemoryProfiler::compare_snapshots(const Dictionary &p_before, const Dictionary &p_after) {
	TypedArray<Dictionary> result;
	MemorySnapshot before;
	MemorySnapshot after;
	ERR_FAIL_COND_V_MSG(!MemorySnapshot::from_dictionary(p_before, before), result, "The first snapshot is not a dictionary from take_snapshot().");
	ERR_FAIL_COND_V_MSG(!MemorySnapshot::from_dictionary(p_after, after), result, "The second snapshot is not a dictionary from take_snapshot().");
	static const char *const change_names[] = { "same", "new", "removed", "grew", "shrank" };
	static const char *const kind_names[] = { "resource", "resource_group", "nodes", "orphan_nodes", "gpu_only" };
	for (const MemorySnapshot::Difference &d : MemorySnapshot::compare(before, after)) {
		Dictionary entry;
		entry["name"] = d.name;
		entry["type"] = d.type;
		entry["kind"] = kind_names[d.kind];
		entry["change"] = change_names[d.change];
		entry["count_before"] = d.count_before;
		entry["count_after"] = d.count_after;
		entry["cpu_before"] = d.cpu_before;
		entry["cpu_after"] = d.cpu_after;
		entry["gpu_before"] = d.gpu_before;
		entry["gpu_after"] = d.gpu_after;
		entry["delta"] = d.get_delta();
		result.push_back(entry);
	}
	return result;
}

Error MemoryProfiler::_parse_message(void *p_user, const String &p_msg, const Array &p_args, bool &r_captured) {
	r_captured = true;
	if (p_msg == "snapshot") {
		MemorySnapshot snapshot;
		MemorySnapshot::collect(snapshot);
		Array message;
		message.push_back(snapshot.to_packed_bytes());
		EngineDebugger::get_singleton()->send_message("memory_profiler:snapshot", message);
		return OK;
	}
	r_captured = false;
	return ERR_SKIP;
}

void MemoryProfiler::_bind_methods() {
	ClassDB::bind_method(D_METHOD("take_snapshot"), &MemoryProfiler::take_snapshot);
	ClassDB::bind_method(D_METHOD("compare_snapshots", "before", "after"), &MemoryProfiler::compare_snapshots);
}
