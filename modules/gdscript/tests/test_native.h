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
#include "../editor/gdscript_native_export.h"
#include "../gdscript.h"
#include "../gdscript_analyzer.h"
#include "../gdscript_native.h"
#include "../gdscript_native_runtime.h"
#include "../gdscript_parser.h"
#include "../gdscript_precompiled.h"

#include "core/config/engine.h"
#include "core/os/os.h"
#include "core/os/thread.h"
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

static const char *native_diff_source = R"(extends RefCounted

var counter: int = 0
var values := PackedFloat32Array([1.5, 2.5, 3.5, 4.5])
var points := PackedVector3Array([Vector3(1, 2, 3), Vector3(-4, 5, 0.5)])

@native
func mul_add(a: int, b: int) -> int:
	return a * b + a - b

@native
func divide(a: int, b: int) -> int:
	return a / b

@native
func modulo(a: int, b: int) -> int:
	return a % b

@native
func mix(x: float, y: float) -> float:
	var r := 0.0
	for i in range(10):
		r += x * y / (i + 1.0) - r * 0.25
	return r

@native
func sum_values() -> float:
	var s := 0.0
	for i in range(values.size()):
		s += values[i] * 2.0
	return s

@native
func read_at(i: int) -> float:
	return values[i]

@native
func write_at(i: int, v: float) -> void:
	values[i] = v

@native
func bump(n: int) -> int:
	for i in range(n):
		counter += i * i
	return counter

@native
func div_then(a: int, b: int) -> int:
	var x := a / b
	return x + 5

@native
func mod_then(a: int, b: int) -> int:
	var x := a % b
	return x + 7

@native
func vec(a: Vector3, k: float) -> Vector3:
	var v := a * k + Vector3(1, 2, 3)
	return v

@native
func vec_value(i: int) -> float:
	var p := points[i]
	return p.x * p.y + p.z

@native
func squares(from: int, to: int, data: PackedFloat32Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = data[i] * data[i]
	return out

@native
func ids(from: int, to: int) -> PackedInt32Array:
	var out := PackedInt32Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = i * 3 - 1
	return out

@native
func points_2d(from: int, to: int, scale: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = Vector2(i * 1.0, i * 2.0) * scale
	return out

@native
func points_3d(from: int, to: int, data: PackedVector3Array) -> PackedVector3Array:
	var out := PackedVector3Array()
	out.resize(to - from)
	for i in range(from, to):
		out[i - from] = data[i] * 2.0 + Vector3(1, 2, 3)
	return out

@native
func write_arg(data: PackedFloat32Array) -> PackedFloat32Array:
	data[0] = 99.0
	return data

@native
func copy_then_write(data: PackedFloat32Array) -> float:
	var c := data
	c[0] = 5.0
	return data[0] * 10.0 + c[0]

@native
func grow_twice(n: int) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(n)
	for i in range(n):
		out[i] = i + 1.0
	out.resize(n * 2)
	out[n * 2 - 1] = 7.0
	return out

@native
func resize_result(n: int) -> int:
	var out := PackedInt32Array()
	var r := out.resize(n)
	return r + out.size()
)";

struct NativeDiffErrors {
	Vector<String> messages;
	ErrorHandlerList handler;

	static void _catch(void *p_self, const char *p_func, const char *p_file, int p_line, const char *p_error, const char *p_errorexp, bool p_editor_notify, ErrorHandlerType p_type) {
		static_cast<NativeDiffErrors *>(p_self)->messages.push_back(vformat("%d: %s", p_line, p_error));
	}

	NativeDiffErrors() {
		handler.errfunc = _catch;
		handler.userdata = this;
		add_error_handler(&handler);
	}

	~NativeDiffErrors() {
		remove_error_handler(&handler);
	}
};

static Variant native_diff_call(Object *p_object, const StringName &p_method, const Vector<Variant> &p_args) {
	Vector<const Variant *> storage;
	for (const Variant &a : p_args) {
		storage.push_back(&a);
	}
	Callable::CallError error;
	return p_object->callp(p_method, (const Variant **)storage.ptr(), storage.size(), error);
}

TEST_CASE("[Modules][GDScript][Native] native functions give the same results and errors as the VM") {
	GDScriptLanguage::get_singleton()->init();

	const String source = native_diff_source;
	const String vm_path = "res://native_diff_vm.gd";
	const String native_path = "res://native_diff_native.gd";

	// Translate the functions the way an export does.
	GDScriptParser parser;
	REQUIRE(parser.parse(source, native_path, false) == OK);
	GDScriptAnalyzer analyzer(&parser);
	REQUIRE(analyzer.analyze() == OK);
	Vector<GDScriptNative::LibraryFunction> functions;
	Vector<GDScriptNative::Issue> issues;
	GDScriptNative::translate_script(&parser, native_path, GDScriptPrecompiled::hash_source(source, Vector<uint8_t>()), 0, functions, issues);
	for (const GDScriptNative::Issue &issue : issues) {
		MESSAGE(issue.message);
	}
	REQUIRE(issues.is_empty());
	REQUIRE(functions.size() == 20);

	// Build the library with a C compiler of this computer (the test is skipped when there is none).
	HashSet<String> features;
	features.insert("linux");
	// The library has to be one this computer can load, so the test follows the processor of the computer.
	features.insert(Engine::get_singleton()->get_architecture_name() == "arm64" ? "arm64" : "x86_64");
	GDScriptNativeExport::Target target;
	String reason;
	if (!GDScriptNativeExport::get_target(features, target, reason)) {
		GDScriptLanguage::get_singleton()->finish();
		return;
	}
	GDScriptNativeExport::Compiler compiler;
	if (!OS::get_singleton()->has_feature("linux") || !GDScriptNativeExport::find_compiler(String(), target, compiler, reason)) {
		MESSAGE("No C compiler found, the differential test is skipped.");
		GDScriptLanguage::get_singleton()->finish();
		return;
	}
	String library;
	String log;
	bool from_cache = false;
	const String cache_dir = OS::get_singleton()->get_cache_path().path_join("gdscript_native_test");
	const Error build_err = GDScriptNativeExport::build_library(functions, target, compiler, library, from_cache, log, cache_dir);
	if (build_err != OK) {
		MESSAGE(log);
	}
	REQUIRE(build_err == OK);

	// One script runs in the VM (made before the library is known), one with the native functions.
	Ref<GDScript> vm_script;
	vm_script.instantiate();
	vm_script->set_source_code(source);
	vm_script->set_path_cache(vm_path);
	REQUIRE(vm_script->reload() == OK);

	REQUIRE(GDScriptNativeRuntime::load_library(library) == OK);
	Ref<GDScript> native_script;
	native_script.instantiate();
	native_script->set_source_code(source);
	native_script->set_path_cache(native_path);
	REQUIRE(native_script->reload() == OK);

	Callable::CallError error;
	Variant vm_variant = Object::cast_to<Object>(vm_script.ptr())->callp("new", nullptr, 0, error);
	Variant native_variant = Object::cast_to<Object>(native_script.ptr())->callp("new", nullptr, 0, error);
	Object *vm_object = vm_variant;
	Object *native_object = native_variant;
	REQUIRE(vm_object != nullptr);
	REQUIRE(native_object != nullptr);

	struct Call {
		const char *method;
		Vector<Variant> args;
	};
	const int64_t max = INT64_MAX;
	const int64_t min = INT64_MIN;
	const Call calls[] = {
		{ "mul_add", { 3, 4 } },
		{ "mul_add", { max, 2 } }, // Overflow wraps around.
		{ "mul_add", { min, 3 } },
		{ "mul_add", { max, max } },
		{ "divide", { 7, 2 } },
		{ "divide", { -7, 2 } },
		{ "divide", { 7, 0 } }, // Error, the function ends and returns the default value.
		{ "modulo", { 7, 3 } },
		{ "modulo", { -7, 3 } },
		{ "modulo", { 7, 0 } },
		{ "div_then", { 7, 0 } }, // The function ends (debug builds).
		{ "div_then", { min, -1 } }, // INT64_MIN / -1 does not trap.
		{ "mod_then", { min, -1 } },
		{ "mix", { 1.5, 2.25 } },
		{ "mix", { -0.0, 3.0 } },
		{ "mix", { 1e300, 1e300 } },
		{ "sum_values", {} },
		{ "read_at", { 2 } },
		{ "read_at", { -1 } }, // Negative indices count from the end.
		{ "read_at", { 4 } }, // Out of bounds.
		{ "read_at", { -5 } },
		{ "write_at", { 1, 9.5 } },
		{ "write_at", { 7, 1.0 } }, // Out of bounds.
		{ "sum_values", {} },
		{ "bump", { 10 } },
		{ "bump", { 5 } },
		{ "vec", { Vector3(1, 2, 3), 0.5 } },
		{ "vec", { Vector3(1e30, -1e30, 0), 1e30 } },
		{ "vec_value", { 0 } },
		{ "vec_value", { 1 } },
		{ "vec_value", { 2 } }, // Out of bounds.
		{ "squares", { 0, 4, PackedFloat32Array({ 1.5, 2.5, 3.5, 4.5 }) } },
		{ "squares", { 1, 3, PackedFloat32Array({ 1.5, 2.5, 3.5, 4.5 }) } },
		{ "squares", { 2, 2, PackedFloat32Array({ 1.5, 2.5, 3.5, 4.5 }) } }, // Empty result.
		{ "squares", { 0, 5, PackedFloat32Array({ 1.5, 2.5, 3.5, 4.5 }) } }, // Reads out of bounds, the function ends.
		{ "squares", { 3, 1, PackedFloat32Array({ 1.5, 2.5, 3.5, 4.5 }) } }, // Negative size: message, then goes on.
		{ "ids", { 0, 6 } },
		{ "ids", { -2, 3 } },
		{ "ids", { 5, 5 } },
		{ "points_2d", { 0, 5, 0.5 } },
		{ "points_3d", { 0, 2, PackedVector3Array({ Vector3(1, 2, 3), Vector3(-4, 5, 0.5) }) } },
		{ "points_3d", { 0, 3, PackedVector3Array({ Vector3(1, 2, 3), Vector3(-4, 5, 0.5) }) } }, // Out of bounds.
		{ "write_arg", { PackedFloat32Array({ 1, 2, 3 }) } },
		{ "write_arg", { PackedFloat32Array() } }, // Out of bounds.
		{ "copy_then_write", { PackedFloat32Array({ 1, 2, 3 }) } },
		{ "grow_twice", { 3 } },
		{ "grow_twice", { 0 } }, // Writes outside of the empty array.
		{ "resize_result", { 4 } },
		{ "resize_result", { -1 } },
	};

	const uint64_t calls_before = GDScriptNativeRuntime::get_call_count();
	int call_total = 0;
	for (const Call &call : calls) {
		call_total++;
		NativeDiffErrors vm_errors;
		const Variant expected = native_diff_call(vm_object, call.method, call.args);
		const Vector<String> expected_messages = vm_errors.messages;
		vm_errors.messages.clear();
		const Variant actual = native_diff_call(native_object, call.method, call.args);

		INFO(call.method);
		CHECK_MESSAGE(expected.hash_compare(actual), vformat("%s: VM gives %s, native gives %s", call.method, expected, actual));
		CHECK(vm_errors.messages == expected_messages);
	}

	// All calls on the second object really ran native code (and none on the first).
	CHECK(GDScriptNativeRuntime::get_call_count() - calls_before == (uint64_t)call_total);

	// A packed array that is only read stays shared with the caller: no copy is made for the call.
	{
		PackedFloat32Array shared = PackedFloat32Array({ 1.5, 2.5, 3.5, 4.5 });
		const PackedFloat32Array other = shared;
		const float *before = shared.ptr();
		const Variant result = native_diff_call(native_object, "squares", { 0, 4, shared });
		CHECK(PackedFloat32Array(result).size() == 4);
		CHECK(shared.ptr() == before);
		CHECK(other.ptr() == before);
		// An array the function writes is the function's own copy: the caller's array stays as it was.
		const Variant written = native_diff_call(native_object, "write_arg", { shared });
		CHECK(PackedFloat32Array(written)[0] == 99.0f);
		CHECK(shared[0] == 1.5f);
		CHECK(other[0] == 1.5f);
	}

	// Many calls at the same time (as a job does): the results are the same as in a single thread.
	{
		PackedFloat32Array data;
		data.resize(1000);
		for (int i = 0; i < 1000; i++) {
			data.write[i] = i * 0.5f;
		}
		const Variant expected = native_diff_call(vm_object, "squares", { 0, 1000, data });
		struct Work {
			Object *object;
			const PackedFloat32Array *data;
			const Variant *expected;
			int wrong = 0;
		};
		Work work[4];
		Thread threads[4];
		for (int t = 0; t < 4; t++) {
			work[t] = { native_object, &data, &expected };
			threads[t].start([](void *p_work) {
				Work *w = static_cast<Work *>(p_work);
				for (int k = 0; k < 200; k++) {
					if (!w->expected->hash_compare(native_diff_call(w->object, "squares", { 0, 1000, *w->data }))) {
						w->wrong++;
					}
				}
			},
					&work[t]);
		}
		for (int t = 0; t < 4; t++) {
			threads[t].wait_to_finish();
			CHECK(work[t].wrong == 0);
		}
	}

	// The state of both objects must be the same afterwards.
	for (const char *property : { "counter", "values", "points" }) {
		CHECK_MESSAGE(vm_object->get(property).hash_compare(native_object->get(property)), property);
	}

	// Release builds go on with 0 after the message, like the VM there (the VM of this test is a debug build, so only native code is checked).
	GDScriptNativeRuntime::set_continue_on_zero_division_for_tests(true);
	CHECK(int64_t(native_diff_call(native_object, "div_then", { 7, 0 })) == 5);
	CHECK(int64_t(native_diff_call(native_object, "mod_then", { 7, 0 })) == 7);
	CHECK(int64_t(native_diff_call(native_object, "div_then", { 9, 3 })) == 8);
	GDScriptNativeRuntime::set_continue_on_zero_division_for_tests(false);
	CHECK(int64_t(native_diff_call(native_object, "div_then", { 7, 0 })) == 0);

	// Without the library a script of another path runs in the VM only.
	GDScriptNativeRuntime::unload_for_tests();
	GDScriptLanguage::get_singleton()->finish();
}

} // namespace GDScriptTests

#endif // TOOLS_ENABLED
