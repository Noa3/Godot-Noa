/**************************************************************************/
/*  gdscript_string_obfuscator.h                                          */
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
#include "core/templates/vector.h"

// Build protection: hides string literals of an exported script (option `gdscript/obfuscate_strings`).
//
// A literal such as `"Game over"` is replaced by `__gdnoa_s("...")`, where the argument is the
// scrambled text; the engine turns it back into exactly the same value when the game runs (see
// `GDScriptStringCodec` and the hidden utility functions in `gdscript_utility_functions.cpp`).
// `&"name"` and `^"path"` literals become `__gdnoa_n(...)` and `__gdnoa_p(...)`.
//
// This is a hurdle, not secrecy: the method is open source, and a language model reads scrambled
// code more easily than a person does. Real secrets belong on a server or in a native extension.
//
// Like the local-name obfuscator, it takes its facts from Godot's own parser (the flat node list
// `GDScriptParser::list`), not from a walker of its own, and it never trusts a position blindly:
// every literal is tokenized again from the source text found at the position the parser reports,
// and must give back the same value. Rules that keep the game's behaviour unchanged:
//  * only literals inside function bodies (never class-level code, so `@export` defaults, enum
//    values, signal declarations and `class_name`/`extends` text are never touched);
//  * never a place that needs a constant (local `const`, `match` patterns, annotation arguments,
//    `preload()` paths, Lua-style dictionary keys, a bare string used as a comment);
//  * never inside a function marked `@native` (its code is translated from the original file);
//  * strings passed straight to calls that look things up by name (`call()`, `get()`, `connect()`,
//    `emit_signal()`, `get_node()`, `tr()`, `play()`, `is_action_pressed()` ...) stay readable, to be
//    on the safe side, and are listed in the report;
//  * after the change the script is analyzed again; if the analyzer objects to a replacement, that
//    replacement is dropped, and if it still objects, the whole script is left unchanged.
class GDScriptStringObfuscator {
public:
	struct Result {
		String source; // The (possibly) changed source. Always set, even when nothing changed.
		int total_count = 0; // Every String/StringName/NodePath literal the parser found.
		int hidden_count = 0;
		int kept_count = 0; // total_count - hidden_count.
		HashMap<String, int> kept_by_reason; // Why literals stayed readable, counted per reason.
		Vector<String> kept_report; // "line N: reason: preview", for the export report (not for short strings).
	};

	// r_skip_reason is set only when the whole file was left alone (parse/analyzer error, or the
	// analyzer rejected the result); that is not an export failure, the file is exported as before.
	static void obfuscate(const String &p_path, const String &p_source, Result &r_result, String &r_skip_reason);
};
