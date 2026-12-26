/**************************************************************************/
/*  gdscript_native.h                                                     */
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

#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"

class GDScript;
class GDScriptFunction;
class GDScriptParser;

// Translates the compiled bytecode of a statically typed function into C (used when a game is exported, see `@native`).
// The VM's own compiler has already resolved the types, so the translation works on exactly what the VM would run.
class GDScriptNative {
public:
	struct FunctionInfo {
		Vector<Variant::Type> arg_types;
		Variant::Type ret_type = Variant::NIL;
		// Bit per argument: the function writes elements of this packed array argument (the others are read without a copy).
		int arg_writes = 0;
		// Members of the instance the function uses (indices into the member array), in the order the native function receives them.
		Vector<int> member_indices;
		Vector<Variant::Type> member_types;
	};

	struct Result {
		bool ok = false;
		String reason; // Why the function cannot be translated. Empty when ok.
		int line = 0; // Source line (1-based) of the first thing that cannot be translated, 0 if unknown.
		String code; // C source of the function when ok.
		FunctionInfo info;
	};

	struct Issue {
		int line = 0; // 1-based line to point at.
		String function;
		String message;
	};

	// A translated function together with what the game needs to find it again.
	struct LibraryFunction {
		String script; // Path of the script as the game loads it, like "res://enemy.gd".
		String class_path; // Inner classes from the outside in, joined by "/".
		String name;
		uint32_t hash = 0; // See GDScriptPrecompiled::hash_source().
		String symbol; // Name of the C function.
		String code;
		FunctionInfo info;
	};

	// For the editor: looks at the functions marked `@native` of an analyzed script and reports those that cannot be
	// translated, with the line of the first problem and the reason. Does nothing for a script without `@native`.
	static void check(const GDScriptParser *p_parser, const String &p_path, Vector<Issue> &r_issues);

	// Translates all functions marked `@native` of a script that was parsed and analyzed. Functions that cannot be translated
	// are reported in `r_issues` (and left out). `p_symbol_start` numbers the C functions; `p_hash` goes into each entry.
	static void translate_script(const GDScriptParser *p_parser, const String &p_path, uint32_t p_hash, int p_symbol_start, Vector<LibraryFunction> &r_functions, Vector<Issue> &r_issues);

	// The whole C file for a game: prelude, all functions and the table the engine reads (see GDScriptNativeRuntime).
	static String make_library_source(const Vector<LibraryFunction> &p_functions);

	// The C code every translated file starts with (types and helper functions).
	static String get_prelude();

	// Translates one function of a compiled script. `p_symbol` is the name of the generated C function.
	static Result translate(const GDScript *p_script, const GDScriptFunction *p_function, const String &p_symbol);
};

#endif // TOOLS_ENABLED
