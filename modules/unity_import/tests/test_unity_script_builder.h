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

TEST_CASE("[UnityScriptBuilder] the missing symbol is read from the compiler message and summarized") {
	CHECK(UnityScriptBuilder::symbol_of_error("CS0103", "The name 'SystemInfo' does not exist in the current context") == "SystemInfo");
	CHECK(UnityScriptBuilder::symbol_of_error("CS1061", "'Quaternion' does not contain a definition for 'FromToRotation' and no accessible extension method") == "Quaternion.FromToRotation");
	CHECK(UnityScriptBuilder::symbol_of_error("CS0117", "'Mathf' does not contain a definition for 'Foo'") == "Mathf.Foo");
	CHECK(UnityScriptBuilder::symbol_of_error("CS0246", "The type or namespace name 'VideoPlayer' could not be found (are you missing a using directive or an assembly reference?)") == "VideoPlayer");
	CHECK(UnityScriptBuilder::symbol_of_error("CS0234", "The type or namespace name 'Video' does not exist in the namespace 'UnityEngine' (are you missing an assembly reference?)") == "UnityEngine.Video");
	CHECK(UnityScriptBuilder::symbol_of_error("CS1503", "Argument 1: cannot convert from 'int' to 'string'") == "");

	HashMap<String, Vector<UnityScriptBuilder::Result::DisabledLine>> reasons;
	UnityScriptBuilder::Result::DisabledLine a;
	a.line = 3;
	a.direct = true;
	a.code = "CS0246";
	a.symbol = "VideoPlayer";
	UnityScriptBuilder::Result::DisabledLine b = a;
	b.line = 4;
	b.direct = false;
	UnityScriptBuilder::Result::DisabledLine c;
	c.line = 9;
	c.direct = true;
	c.code = "CS1503";
	reasons["a.cs"].push_back(a);
	reasons["a.cs"].push_back(b);
	reasons["b.cs"].push_back(c);
	const String text = UnityScriptBuilder::summarize_reasons(reasons);
	CHECK(text.contains("2 line(s) had the error themselves, 1 more"));
	CHECK(text.contains("| `VideoPlayer` | 1 | 1 | 1 |"));
	CHECK(text.contains("| `CS1503` | 1 | 0 | 1 |"));
}

TEST_CASE("[UnityScriptBuilder] a disabled return keeps returning a value") {
	CHECK(UnityScriptBuilder::disabled_line_text("\t\treturn Foo.Bar(x);", false).begins_with("return default; //"));
	CHECK(UnityScriptBuilder::disabled_line_text("return (a + b);", false).begins_with("return default;"));
	CHECK(UnityScriptBuilder::disabled_line_text("    return", false).begins_with("return default;"));
	CHECK(UnityScriptBuilder::disabled_line_text("return;", false).begins_with("// [unity_import]"));
	CHECK(UnityScriptBuilder::disabled_line_text("yield return new WaitForSeconds(1);", false).begins_with("// [unity_import]"));
	CHECK(UnityScriptBuilder::disabled_line_text("returnValue = 3;", false).begins_with("// [unity_import]"));
	CHECK(UnityScriptBuilder::disabled_line_text("Foo();", true).begins_with("; //"));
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

TEST_CASE("[UnityScriptBuilder] the body of a control statement without braces is replaced by an empty statement") {
	// The exact forms of a UI script: `if (x != null)` and the call on the next line, with else, loops and a following block.
	const Vector<String> text = lines_of(
			"class A {\n"
			"  void F() {\n"
			"    if (panel != null)\n" // 2
			"      panel.RegisterUIReloadCallback(cb);\n" // 3, the error line
			"    if (a)\n" // 4
			"      Ok();\n" // 5
			"    else\n" // 6
			"      Missing.Call();\n" // 7, error
			"    for (int i = 0; i < 3; i++)\n" // 8
			"      Missing.Other(i);\n" // 9, error
			"    Done();\n" // 10
			"  }\n"
			"}");
	Vector<int> errors;
	errors.push_back(4);
	errors.push_back(8);
	errors.push_back(10);
	HashSet<int> empty;
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors, &empty);
	REQUIRE(blank.size() == 3);
	CHECK(blank[0] == 3);
	CHECK(blank[1] == 7);
	CHECK(blank[2] == 9);
	// Each disabled body keeps a `;`, so the header still has a statement and `else` still follows an `if`.
	CHECK(empty.has(3));
	CHECK(empty.has(7));
	CHECK(empty.has(9));
	// A statement inside braces needs no empty statement.
	const Vector<String> braced = lines_of("void F() {\n  if (a)\n  {\n    Missing();\n  }\n}");
	Vector<int> e2;
	e2.push_back(4);
	HashSet<int> empty2;
	UnityScriptBuilder::blank_lines(braced, e2, &empty2);
	CHECK(empty2.is_empty());
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] an error on a later line of a split statement blanks the whole statement") {
	const Vector<String> text = lines_of("class A {\n  void F() {\n    var ok = !Check(a.b) ||\n        c != null ||\n        Missing.Call(d);\n    if (ok) { G(); }\n  }\n}");
	CHECK(UnityScriptBuilder::statement_start(text, 3) == 2);
	CHECK(UnityScriptBuilder::statement_start(text, 4) == 2);
	CHECK(UnityScriptBuilder::statement_start(text, 5) == 5);
	Vector<int> errors;
	errors.push_back(4); // 1-based line of `c != null ||`
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors);
	CHECK(blank.size() == 3);
	CHECK(blank[0] == 2);
	CHECK(blank[2] == 4);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] a disabled declaration with an explicit type keeps the variable") {
	const Vector<String> text = lines_of("class A {\n  void F() {\n    CameraData data = Missing.Get();\n    var other = Missing.Get();\n    data.x = 1;\n  }\n}");
	Vector<int> errors;
	errors.push_back(3);
	errors.push_back(4);
	HashSet<int> empty;
	HashMap<int, String> kept;
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors, &empty, &kept);
	CHECK(blank.size() == 2);
	CHECK(kept.has(2));
	CHECK(kept[2].contains("CameraData data = default;"));
	CHECK_FALSE(kept.has(3)); // `var` has no type to keep.
	HashSet<int> hard;
	hard.insert(2);
	HashMap<int, String> kept_hard;
	UnityScriptBuilder::blank_lines(text, errors, &empty, &kept_hard, &hard);
	CHECK_FALSE(kept_hard.has(2));
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] a return inside a disabled member is not left behind") {
	const Vector<String> text = lines_of("class A {\n  private Pad GetPad()\n  {\n    if (cache == null) { cache = Find<Pad>(); }\n    return cache;\n  }\n  void Ok() { }\n}");
	Vector<int> errors;
	errors.push_back(2); // CS0246 on the header
	HashSet<int> empty, starts;
	HashMap<int, String> kept;
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors, &empty, &kept, nullptr, &starts);
	REQUIRE(blank.size() == 5);
	CHECK(starts.has(1));
	CHECK_FALSE(starts.has(4));
	CHECK(UnityScriptBuilder::disabled_line_text(text[4], false, starts.has(4)).begins_with("// [unity_import]"));
	CHECK(UnityScriptBuilder::disabled_line_text("return Foo();", false, true).begins_with("return default;"));
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] attributes go with a blanked declaration, preprocessor lines stay") {
	const Vector<String> text = lines_of("class A {\n  [SerializeField]\n  [Tooltip(\"x\")]\n  private Missing a;\n  [SerializeField]\n  private int b;\n}");
	Vector<int> errors;
	errors.push_back(4);
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors);
	REQUIRE(blank.size() == 3);
	CHECK(blank[0] == 1);
	CHECK(blank[2] == 3);

	const Vector<String> pre = lines_of("void F() {\n  if (!x) { return; }\n#if UNITY_EDITOR\n  Log();\n#endif\n  Missing.Call();\n}");
	CHECK(UnityScriptBuilder::statement_start(pre, 5) == 5);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] a catch clause with an unknown exception type catches System.Exception instead of being blanked") {
	const Vector<String> text = lines_of("void F() {\n  try { Run(); }\n  catch (MissingException e) { Log(); }\n  catch (Missing) { }\n}");
	Vector<int> errors;
	errors.push_back(3);
	errors.push_back(4);
	HashSet<int> empty;
	HashMap<int, String> kept;
	HashSet<int> starts;
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors, &empty, &kept, nullptr, &starts);
	REQUIRE(blank.size() == 2);
	CHECK(kept[2] == "  catch (System.Exception e) { Log(); }");
	CHECK(kept[3] == "  catch (System.Exception) { }");
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] an arm of a switch expression that spans lines is blanked as a whole arm") {
	const Vector<String> text = lines_of("void F() {\n  try {\n    var g = kind switch {\n      A => Foo(),\n      B or C =>\n        x ||\n        Missing.Call(),\n      _ => null\n    };\n  } catch (System.Exception) { }\n}");
	Vector<int> errors;
	errors.push_back(7);
	const Vector<int> blank = UnityScriptBuilder::blank_lines(text, errors);
	// Only the arm (lines 5 to 7) goes; the declaration and the other arms stay.
	REQUIRE(blank.size() == 3);
	CHECK(blank[0] == 4);
	CHECK(blank[2] == 6);
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] a stray NUnit using does not make a runtime script test code") {
	CHECK_FALSE(UnityScriptBuilder::is_test_code("using NUnit.Framework.Constraints;\nusing UnityEngine;\npublic class Haptics : MonoBehaviour { void Update() {} }"));
	CHECK_FALSE(UnityScriptBuilder::is_test_code("using UnityEngine.TestTools;\nusing UnityEngine.Assertions;\nclass A { void F() { Assert.IsNotNull(x); } }"));
	CHECK_FALSE(UnityScriptBuilder::is_test_code("using NUnit.Framework;\nusing UnityEngine.Assertions;\nclass A { void F() { Assert.IsTrue(x); } }"));
	CHECK(UnityScriptBuilder::is_test_code("using NUnit.Framework;\nclass T {\n  [Test]\n  public void Works() {}\n}"));
	CHECK(UnityScriptBuilder::is_test_code("using NUnit.Framework;\nclass T {\n  [UnityTest] public System.Collections.IEnumerator Runs() { yield return null; }\n}"));
	CHECK(UnityScriptBuilder::is_test_code("using NUnit.Framework;\nclass H { static void Check(int a) { Assert.AreEqual(1, a); } }"));
	UnityScriptBuilder::release_statics();
}

TEST_CASE("[UnityScriptBuilder] File names are escaped for MSBuild and XML") {
	CHECK(UnityScriptBuilder::msbuild_item("Assets/Art & Sound/a.cs") == "Assets/Art &amp; Sound/a.cs");
	CHECK(UnityScriptBuilder::msbuild_item("Assets/100%/a;b$(c)@d*e?.cs") == "Assets/100%25/a%3Bb%24%28c%29%40d%2Ae%3F.cs");
	CHECK(UnityScriptBuilder::msbuild_item("Editor/\"/><Target Name=\"x\"") == "Editor/&quot;/&gt;&lt;Target Name=&quot;x&quot;");
	CHECK(UnityScriptBuilder::msbuild_item("plain/Name.cs") == "plain/Name.cs");
}

} // namespace TestUnityScriptBuilder
