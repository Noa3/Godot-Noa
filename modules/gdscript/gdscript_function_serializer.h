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
#include "core/io/marshalls.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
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
public:
	// Small helpers to write and read the format. Integers are little endian, strings are UTF-8 with a 32 bit length.
	struct Writer {
		Vector<uint8_t> data;
		// Script files other than `own_path` that the written data refers to. They must be loaded before it is used.
		String own_path;
		HashSet<String> dependencies;

		void bytes(const uint8_t *p_bytes, int p_count) {
			const int old_size = data.size();
			data.resize(old_size + p_count);
			if (p_count > 0) {
				memcpy(data.ptrw() + old_size, p_bytes, p_count);
			}
		}
		void u8(uint8_t p_value) { data.push_back(p_value); }
		void u32(uint32_t p_value) {
			uint8_t buffer[4];
			encode_uint32(p_value, buffer);
			bytes(buffer, 4);
		}
		void i32(int32_t p_value) { u32((uint32_t)p_value); }
		void str(const String &p_string) {
			const CharString utf8 = p_string.utf8();
			u32(utf8.length());
			bytes((const uint8_t *)utf8.get_data(), utf8.length());
		}
		void name(const StringName &p_name) { str(String(p_name)); }
	};

	struct Reader {
		const uint8_t *data = nullptr;
		int size = 0;
		int pos = 0;
		bool failed = false;

		bool has(int p_count) {
			if (failed || p_count < 0 || size - pos < p_count) {
				failed = true;
				return false;
			}
			return true;
		}
		uint8_t u8() {
			if (!has(1)) {
				return 0;
			}
			return data[pos++];
		}
		uint32_t u32() {
			if (!has(4)) {
				return 0;
			}
			const uint32_t value = decode_uint32(data + pos);
			pos += 4;
			return value;
		}
		int32_t i32() { return (int32_t)u32(); }
		// Reads an element count and rejects counts that cannot fit in the rest of the data (every element needs a byte).
		uint32_t count() {
			const uint32_t value = u32();
			if (value > (uint32_t)(size - pos)) {
				failed = true;
				return 0;
			}
			return value;
		}
		String str() {
			const uint32_t length = count();
			if (failed) {
				return String();
			}
			String result = String::utf8((const char *)data + pos, length);
			pos += length;
			return result;
		}
		StringName name() { return StringName(str()); }
	};

#ifdef TOOLS_ENABLED
	static bool _write_function(Writer &r_writer, const GDScriptFunction *p_function);
	static bool _write_script(Writer &r_writer, const GDScript *p_script);
	static bool _write_type(Writer &r_writer, const GDScriptDataType &p_type);
	static bool _write_property_info(Writer &r_writer, const PropertyInfo &p_info);
	static bool _write_method_info(Writer &r_writer, const MethodInfo &p_info);
	static bool _write_variant(Writer &r_writer, const Variant &p_variant);
#endif
	static GDScriptFunction *_read_function(Reader &r_reader, GDScript *p_script, bool p_allow_members);
	// Checks that the bytecode only does things the VM can safely do (see the comment above the implementation).
	// `r_global_positions` gets the position of every operand that is an index into the global array of the language.
	// `r_named_global_positions` gets the position of every `STORE_NAMED_GLOBAL` instruction (a global that only the editor has).
	static bool _verify(const GDScriptFunction *p_function, const GDScript *p_script, bool p_allow_members, LocalVector<int> *r_global_positions = nullptr, LocalVector<int> *r_named_global_positions = nullptr);
	static Ref<GDScript> _read_script(Reader &r_reader, GDScript *p_context);
	static bool _read_type(Reader &r_reader, GDScript *p_context, GDScriptDataType &r_type);
	static bool _read_property_info(Reader &r_reader, PropertyInfo &r_info);
	static bool _read_method_info(Reader &r_reader, GDScript *p_context, MethodInfo &r_info);
	static bool _read_variant(Reader &r_reader, GDScript *p_context, Variant &r_variant);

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

	// The line in the serializer where the last save failed (0 if it did not fail), to find out why something cannot be saved.
	static int get_failure_line();
	static void reset_failure_line();

	// Used by the tests to check a function without loading it.
	static bool verify(const GDScriptFunction *p_function, const GDScript *p_script) { return _verify(p_function, p_script, true); }
};
