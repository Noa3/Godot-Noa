/**************************************************************************/
/*  test_unity_script_builder.h                                           */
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

#include "../unity_script_builder.h"

#include "tests/test_macros.h"

namespace TestUnityScriptBuilder {

static Vector<String> lines_of(const String &p_text) {
	return p_text.split("\n", true);
}

TEST_CASE("[UnityScriptBuilder] a single statement is blanked alone") {
	const Vector<String> text = lines_of("class A {\n  void F() {\n    var x = Missing.Call();\n    y = 1;\n  }\n}");
	int a, b;
	UnityScriptBuilder::statement_range(text, 2, a, b);
	CHECK(a == 2);
	CHECK(b == 2);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] a method header takes its body with it") {
	const Vector<String> text = lines_of("class A {\n  void F(Missing m)\n  {\n    Do();\n    if (x) { Y(); }\n  }\n  int z;\n}");
	int a, b;
	UnityScriptBuilder::statement_range(text, 1, a, b);
	CHECK(a == 1);
	CHECK(b == 5);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] an if with a failing condition takes its else branch") {
	const Vector<String> text = lines_of("void F() {\n  if (Missing.X) {\n    A();\n  }\n  else\n  {\n    B();\n  }\n  C();\n}");
	int a, b;
	UnityScriptBuilder::statement_range(text, 1, a, b);
	CHECK(a == 1);
	CHECK(b == 7);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] brackets in strings and comments do not count") {
	const Vector<String> text = lines_of("void F() {\n  var s = \"{ not a block (\"; // ) }\n  Missing();\n}");
	int a, b;
	UnityScriptBuilder::statement_range(text, 1, a, b);
	CHECK(b == 1);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] blank_lines merges ranges and sorts") {
	const Vector<String> text = lines_of("void F() {\n  A(1);\n  B(2);\n  C(3);\n}");
	Vector<int> errors;
	errors.push_back(3); // 1-based
	errors.push_back(2);
	errors.push_back(3);
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors);
	REQUIRE(blank.size() == 2);
	CHECK(blank[0] == 1);
	CHECK(blank[1] == 2);
	UnityScriptBuilder::release_statics();
}

} // namespace TestUnityScriptBuilder
