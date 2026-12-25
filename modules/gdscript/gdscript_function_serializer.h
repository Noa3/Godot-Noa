/**************************************************************************/
/*  gdscript_function_serializer.h                                        */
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

#include "core/error/error_list.h"
#include "core/object/ref_counted.h"
#include "core/templates/vector.h"
#include "core/variant/variant.h"

class GDScript;
class GDScriptDataType;
class GDScriptFunction;

/**
 * Saves a compiled `GDScriptFunction` to bytes and loads it back, without parsing or compiling the source.
 *
 * A compiled function contains raw pointers into the engine (operator evaluators, setters, method binds, ...), which
 * cannot be stored. They are stored as descriptions (e.g. "operator +, int, float" or "class Node2D, method set_position")
 * and resolved again when loading. If a function holds something that has no description (for example an object that is
 * not a script, a native class or a saved resource), saving fails and the caller keeps using the normal compile path.
 *
 * Only the function bodies live here. The state of the owning `GDScript` (members, constants, signals, ...) is not part
 * of this format.
 */
class GDScriptFunctionSerializer {
	struct Writer;
	struct Reader;

#ifdef TOOLS_ENABLED
	static bool _write_function(Writer &r_writer, const GDScriptFunction *p_function);
	static bool _write_script(Writer &r_writer, const GDScript *p_script);
	static bool _write_type(Writer &r_writer, const GDScriptDataType &p_type);
	static bool _write_variant(Writer &r_writer, const Variant &p_variant);
#endif
	static GDScriptFunction *_read_function(Reader &r_reader, GDScript *p_script);
	static Ref<GDScript> _read_script(Reader &r_reader, GDScript *p_context);
	static bool _read_type(Reader &r_reader, GDScript *p_context, GDScriptDataType &r_type);
	static bool _read_variant(Reader &r_reader, GDScript *p_context, Variant &r_variant);

public:
	// Bump when the layout changes. Caches written by another version are never read.
	static constexpr uint32_t FORMAT_VERSION = 1;

#ifdef TOOLS_ENABLED
	// Saves the function and all its lambdas. Fails with `ERR_UNAVAILABLE` if something cannot be described.
	static Error serialize(const GDScriptFunction *p_function, Vector<uint8_t> &r_data);

	// Test aid: replaces every compiled function of the script (and its inner classes) with a copy that went through
	// `serialize()` and `deserialize()`. Functions that cannot be saved stay as they are. Used to prove that a script
	// behaves the same after loading. Enabled with the environment variable `GODOT_GDSCRIPT_ROUNDTRIP`.
	static void roundtrip(GDScript *p_script, int &r_replaced, int &r_skipped);
#endif

	// Loads a function for `p_script`. Returns null and sets `r_error` if the data is damaged, from another version or
	// refers to something that no longer exists.
	static GDScriptFunction *deserialize(const Vector<uint8_t> &p_data, GDScript *p_script, Error &r_error);
};
