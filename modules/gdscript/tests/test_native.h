/**************************************************************************/
/*  test_native.h                                                         */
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

#ifdef TOOLS_ENABLED

#include "../editor/gdscript_editor_language.h"
#include "../gdscript.h"
#include "../gdscript_native.h"

#include "tests/test_macros.h"

namespace GDScriptTests {

static const char *native_check_source = R"(extends RefCounted

@native
func scaled(a: float, b: float) -> float:
	var r := a * b + 1.0
	return r

@native
func with_print(x: int) -> int:
	var y := x + 1
	print(y)
	return y

@native
func untyped(v) -> int:
	return v

func not_marked(x) -> void:
	print(x)
)";

TEST_CASE("[Modules][GDScript][Native] the editor reports @native functions that cannot be translated, at the line") {
	GDScriptLanguage::get_singleton()->init();
	LocalVector<EditorLanguage::Diagnostic> diagnostics;
	const bool valid = GDScriptEditorLanguage::get_singleton()->validate(native_check_source, "res://native_check_test.gd", &diagnostics, nullptr, nullptr);
	CHECK(valid);

	int native_count = 0;
	bool print_reported = false;
	bool untyped_reported = false;
	for (const EditorLanguage::Diagnostic &d : diagnostics) {
		if (d.code != "NATIVE_FUNCTION_NOT_TRANSLATABLE") {
			continue;
		}
		native_count++;
		if (d.message.contains("with_print")) {
			print_reported = true;
			// `print(y)` is on line 11 (zero-based 10).
			CHECK(d.range.start_line == 10);
			CHECK(d.message.contains("calls a utility function"));
		}
		if (d.message.contains("untyped")) {
			untyped_reported = true;
		}
		CHECK_FALSE(d.message.contains("scaled"));
		CHECK_FALSE(d.message.contains("not_marked"));
	}
	CHECK(native_count == 2);
	CHECK(print_reported);
	CHECK(untyped_reported);
	GDScriptLanguage::get_singleton()->finish();
}

TEST_CASE("[Modules][GDScript][Native] a script without @native gets no native diagnostics") {
	GDScriptLanguage::get_singleton()->init();
	LocalVector<EditorLanguage::Diagnostic> diagnostics;
	GDScriptEditorLanguage::get_singleton()->validate("extends RefCounted\n\nfunc f(x: int) -> int:\n\tprint(x)\n\treturn x\n", "res://native_check_test2.gd", &diagnostics, nullptr, nullptr);
	for (const EditorLanguage::Diagnostic &d : diagnostics) {
		CHECK(d.code != "NATIVE_FUNCTION_NOT_TRANSLATABLE");
	}
	GDScriptLanguage::get_singleton()->finish();
}

} // namespace GDScriptTests

#endif // TOOLS_ENABLED
