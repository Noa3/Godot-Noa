/**************************************************************************/
/*  gdscript_precompiled.h                                                */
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

#include "gdscript.h"
#include "gdscript_function_serializer.h"

#include "core/error/error_list.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"

/**
 * Saves the compiled state of a GDScript (and its inner classes) and loads it back without parsing, analyzing or
 * compiling the source. See `docs/godot-noa/precompiled-scripts.md`.
 *
 * The data starts with a header that ties it to the exact engine build and to the source it was made from, followed by a
 * SHA-256 check value of the rest. Anything that does not match, is damaged or fails a check makes `load()` fail. The
 * caller then compiles the script the normal way, so a bad file can never be worse than no file.
 */
class GDScriptPrecompiled {
	using Serializer = GDScriptFunctionSerializer;

#ifdef TOOLS_ENABLED
	static bool _write_member_info(Serializer::Writer &w, const StringName &p_name, const GDScript::MemberInfo &p_info);
	static bool _write_tree(Serializer::Writer &w, const GDScript *p_script);
	static bool _write_function_blob(Serializer::Writer &w, const GDScriptFunction *p_function);
	static bool _write_payload(Serializer::Writer &w, const GDScript *p_script);
	static bool _write_payloads(Serializer::Writer &w, const GDScript *p_script);
#endif
	static bool _read_member_info(Serializer::Reader &r, GDScript *p_script, StringName &r_name, GDScript::MemberInfo &r_info);
	static bool _read_tree(Serializer::Reader &r, GDScript *p_script, Vector<GDScript *> &r_scripts, int p_depth);
	static void _clear_compiled_state(GDScript *p_script);
	static GDScriptFunction *_read_function_blob(Serializer::Reader &r, GDScript *p_script);
	static bool _read_payload(Serializer::Reader &r, GDScript *p_script);

public:
	// Bump when the layout changes. Data written by another version is never read.
	static constexpr uint32_t FORMAT_VERSION = 4;
	// File extension of a precompiled script, appended to the (remapped) path of the script, e.g. `player.gdc.gdpc`.
	static constexpr const char *FILE_EXTENSION = "gdpc";

	// Same value `GDScript::reload()` uses to see whether the source changed.
	static uint32_t hash_source(const String &p_source, const Vector<uint8_t> &p_binary_tokens);

	// Returns the saved data for the script at `p_script_path`, or an empty vector if there is none.
	static Vector<uint8_t> find(const String &p_script_path);

	// Fills `p_root` (a script that was not compiled yet) from the data. On failure the script may be partly filled; the
	// normal compile clears that. `p_source_hash` is the hash of the source the script loaded.
	static Error load(GDScript *p_root, const Vector<uint8_t> &p_data, uint32_t p_source_hash);

	// Checks the header, the version data and the check value without loading anything. `OK` means the file is intact and
	// made by this engine for a script with this hash.
	static Error check(const Vector<uint8_t> &p_data, uint32_t p_source_hash);

#ifdef TOOLS_ENABLED
	// Saves a compiled root script. Fails with `ERR_UNAVAILABLE` if something in it cannot be saved.
	static Error save(const GDScript *p_root, uint32_t p_source_hash, Vector<uint8_t> &r_data);

	// Test aid: saves the compiled script and loads it back over itself. Enabled with `GODOT_GDSCRIPT_ROUNDTRIP=2`.
	static Error roundtrip(GDScript *p_root, uint32_t p_source_hash);
#endif
};
