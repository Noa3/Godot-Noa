/**************************************************************************/
/*  unity_script_builder.h                                                */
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

#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

class EditorBackgroundTask;

// Compiles the C# scripts of an imported Unity project (the converted copy, never the original Unity folder).
// Scripts that use an API the UnityEngine compatibility layer does not have are not dropped: only the statements
// or members that fail are disabled, and every such place is reported as a warning with file and line.
// Port of tools/godot-noa/unity_build_scripts.py, which stays as the reference for the tests.
class UnityScriptBuilder {
public:
	struct Result {
		bool ok = false;
		bool sdk_missing = false;
		String message; // Why it failed, or a one line summary.
		int editor_test = 0;
		int left_out = 0;
		int stubbed = 0; // Scripts that did not build but whose types and member signatures are kept as a stub.
		int disabled_statements = 0;
		int patched_scripts = 0;
		// {script path: [line numbers]} of disabled statements.
		HashMap<String, Vector<int>> disabled;
		// Why each of those lines was disabled: the compiler error that hit the line itself (direct) or, for the other lines
		// of the same statement or member, the error of the statement that took them along.
		struct DisabledLine {
			int line = 0;
			bool direct = false;
			String code; // CSxxxx
			String symbol; // The missing name, such as Quaternion.FromToRotation or Foo; empty when the message has none.
			String message;
		};
		HashMap<String, Vector<DisabledLine>> reasons;
		// What became of every script that is not compiled as it is: kind is "not in the build" (editor or test code),
		// "stub" or "left out"; first_error is the first compiler error of the script and errors lists up to 12 more
		// (code, symbol, line, message), so the report can say why.
		struct ScriptFate {
			String kind;
			String reason;
			String first_error;
			Vector<String> errors;
		};
		HashMap<String, ScriptFate> fates;
	};

	// The name a compiler message is about (CS0103 "The name 'X' ...", CS1061/CS0117 "'T' does not contain a definition for 'M'", CS0246/CS0234 types
	// and namespaces); empty for other messages.
	static String symbol_of_error(const String &p_code, const String &p_message);
	// The summary by symbol that goes into the import report.
	static String summarize_reasons(const HashMap<String, Vector<Result::DisabledLine>> &p_reasons, int p_max_symbols = 40);

	// Starts the build once per project and session when the project is a converted Unity project with C# that was
	// not built yet. In the editor it runs as a background task; without a window (headless import) it blocks.
	static void maybe_start();

	// The build itself. `p_task` may be null.
	static Result build(const String &p_project_dir, const Ref<EditorBackgroundTask> &p_task);

	// Releases the regular expressions held at file scope; call before the engine shuts down.
	static void release_statics();

	// Pure helpers (unit tested).
	// A file name as it goes into an MSBuild item inside an XML attribute (MSBuild and XML escapes).
	static String msbuild_item(const String &p_path);
	static int statement_start(const Vector<String> &p_lines, int p_index);
	static void statement_range(const Vector<String> &p_lines, int p_index, int &r_start, int &r_end);
	// True for a C# file that declares or runs NUnit tests (see the definition for what does not count).
	static bool is_test_code(const String &p_text);

	// Line indexes (0-based) to disable for the 1-based error lines. A statement that is the body of a control statement without
	// braces (`if (x != null)` and `x.F();` on the next line) is replaced by an empty statement: its first line is also put into
	// r_empty_statement, and the caller writes `;` there instead of a bare comment so the header keeps a body.
	// The text that replaces a disabled line: "return value;" becomes "return default;" so the method still returns.
	static String disabled_line_text(const String &p_original, bool p_empty_statement, bool p_statement_start = true);
	static Vector<int> blank_lines(const Vector<String> &p_lines, const Vector<int> &p_error_lines, HashSet<int> *r_empty_statement = nullptr, HashMap<int, String> *r_kept_declaration = nullptr, const HashSet<int> *p_hard = nullptr, HashSet<int> *r_starts = nullptr);

private:
	static void _work(const Ref<EditorBackgroundTask> &p_task, const String &p_dir);
	static void _finished(const Ref<EditorBackgroundTask> &p_task);
	static void _present(const String &p_dir, const Result &p_result);
	static void _start_build(const String &p_dir);
	static void _ask(const String &p_dir);
	static void _start_confirmed(Object *p_dialog, const String &p_dir);
	static void _ask_canceled(Object *p_dialog);
};
