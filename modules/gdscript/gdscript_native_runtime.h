/**************************************************************************/
/*  gdscript_native_runtime.h                                             */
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
#include "core/variant/variant.h"

class GDScript;
class GDScriptFunction;
class GDScriptInstance;

// What a library with native functions looks like from the outside. The C code made by `GDScriptNative` has the same
// layout (see the prelude in gdscript_native.cpp). Keep both in sync and change `ABI` when the layout changes.
union GDNVal {
	int64_t i;
	double f;
	float v2[2];
	float v3[3];
	struct {
		void *p;
		int64_t n;
	} a;
};

struct GDNErr {
	int code = 0; // 1 division by zero, 2 modulo by zero, 3 out of bounds get, 4 out of bounds set, 5 array too large.
	int line = 0;
	int64_t a = 0; // The index.
	int64_t b = 0; // The Variant type of the indexed value.
	int cont = 0; // 1: division and modulo by zero give 0 and the function goes on (release builds, like the VM). 0: the function ends.
	int pending = 0; // Bit mask of the codes 1 and 2 that happened while going on.
	// Memory for arrays that a function makes. It belongs to the call and is freed by the engine after it, so the
	// function never frees anything itself (and nothing leaks on an error).
	void *(*alloc)(void *p_ctx, int64_t p_size) = nullptr;
	void *ctx = nullptr;
	int neg_resize = 0; // How often a function resized an array to a negative size (the VM prints an error each time and goes on).
};

struct GDNEntry {
	const char *script; // Path of the script, like "res://enemy.gd".
	const char *class_path; // Inner classes from the outside in, joined by "/". Empty for the script itself.
	const char *name;
	uint32_t hash; // Hash of the script as exported. A script that changed after the library was made does not use it.
	int (*fn)(GDNVal *p_args, GDNVal *p_ret, void **p_members, GDNErr *p_err);
	int argc;
	const int *arg_types; // Variant::Type of each argument.
	int ret_type;
	int member_count;
	const int *member_indices;
	const int *member_types;
	int arg_writes; // Bit per argument: elements of this packed array argument are written (the others are passed without a copy).
};

struct GDNTable {
	int abi;
	int count;
	const GDNEntry *entries;
};

// Runs functions marked with `@native` from the library that an export may have put next to the game. A game without
// the library (or an editor) never calls this and runs everything in the VM.
class GDScriptNativeRuntime {
public:
	static constexpr int ABI = 3;
	static constexpr const char *TABLE_SYMBOL = "gdscript_native_get";

	struct Failure {
		String message;
		int line = 0;
	};

	// Looks the library up once, next to the executable. Safe to call often.
	static void ensure_loaded();
	// Loads a library from a path (used by tests).
	static Error load_library(const String &p_path);
	// How many native calls ran so far. Tests use it to see that native code was really used.
	static uint64_t get_call_count();
	// Division by zero continues (release builds) or ends the function (debug builds, the default). For tests.
	static void set_continue_on_zero_division_for_tests(bool p_continue);
	// Forgets the library, functions already attached keep running. For tests only.
	static void unload_for_tests();

	// Called when a script was compiled or loaded: gives the functions that the library has native code for
	// their native entry. `p_hash` identifies the script text as it was exported.
	static void attach(GDScript *p_script, uint32_t p_hash);

	// Runs a native function. Arguments are the converted values on the VM stack. Returns false and fills the failure
	// for a runtime error (the VM reports it the way it reports its own).
	static bool call(const void *p_entry, GDScriptInstance *p_instance, Variant *p_args, Variant &r_ret, Failure &r_failure);

private:
	static String _class_path_of(const GDScript *p_script);
	static void _attach_to(GDScript *p_script, const String &p_class_path, uint32_t p_hash, const Vector<const GDNEntry *> &p_entries);
};
