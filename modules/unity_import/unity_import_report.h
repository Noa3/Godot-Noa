/**************************************************************************/
/*  unity_import_report.h                                                 */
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
#include "core/templates/hash_map.h"

// Collects what the Unity import could not take over, as counts per kind of thing (component, shader, importer
// setting, package, warning), and writes them to `unity_import_report.md` in the project. Counts are kept per file and
// appended to `.godot/unity_import_stats.jsonl`, so a large import can be interrupted and continued, re-importing a file
// replaces its numbers, and nothing but small counters stays in memory.
// With the project setting `unity_import/report/summary_only` the report contains no file or asset names at all.
class UnityImportReport {
public:
	// Importers call begin_file, then count() while converting, then end_file. Importing runs on one thread.
	static void begin_file(const String &p_file);
	static void count(const String &p_key, int p_amount = 1);
	// Wraps a file or object name in a report line: summary mode replaces the whole name (spaces included) with <name>, the full report
	// shows it as it is.
	static String unmark(const String &p_text);
	static String mark(const String &p_name) { return String::chr(0x2063) + p_name + String::chr(0x2064); }
	static void end_file();

	// Removes asset names from a free-form warning so equal warnings of different files add up.
	static String normalize_message(const String &p_message);

	// A fixed text block (e.g. the package list) that is written into the report. p_project_dir is a filesystem path.
	static void add_section(const String &p_project_dir, const String &p_name, const String &p_text);

	// True in a project that was converted from Unity (the converter writes unity_import/source_unity_version).
	// In every other project the module writes nothing: no report, no statistics, and its importers stay idle.
	static bool is_active();
	// Writes the file only when its text differs from what is there. Returns true if it wrote.
	static bool write_if_changed(const String &p_path, const String &p_text);

	static bool is_summary_only();
	static void flush(bool p_force = false);
	static void reset_for_tests();

	// Builds the markdown (also used by the tests).
	static String build_markdown(bool p_summary_only);
};
