/**************************************************************************/
/*  env.h                                                                 */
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

#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/math/vector4.h"
#include "core/object/object.h"
#include "core/os/mutex.h"
#include "core/templates/pair.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

// The ENV singleton: reads ".env" files into a cache, falls back to the
// operating system environment, and offers typed getters on top.
class ENV : public Object {
	GDCLASS(ENV, Object);

	static ENV *singleton;

	mutable Mutex mutex;
	Dictionary cache; // String -> Variant, in load order.
	Vector<String> loaded_files;
	Callable resolver;
	Vector<String> true_terms;
	Vector<String> false_terms;
	bool prioritize_os = false;
	bool debug = false;

	void _debug_print(const String &p_message) const;
	bool _lookup(const String &p_key, Variant &r_value) const;
	String _lookup_string(const String &p_key, bool &r_found) const;
	Dictionary _read_file(const String &p_file, bool &r_ok) const;
	Dictionary _apply(const Dictionary &p_values, bool p_override, Vector<Pair<String, String>> &r_updates);
	void _emit_updates(const Vector<Pair<String, String>> &p_updates);

protected:
	static void _bind_methods();

public:
	static ENV *get_singleton() { return singleton; }

	// Plain parsing, usable without the singleton state.
	static Dictionary parse_text(const String &p_text);
	static String serialize(const Dictionary &p_values);

	// Loading.
	Dictionary config(const String &p_file, bool p_override = true);
	Dictionary load_env_file(const String &p_file, bool p_override = true);
	void auto_config(const String &p_dir = "res://", const String &p_mode = "");
	Dictionary refresh(bool p_override = false);
	Dictionary get_envs_from_file(const String &p_file);
	Dictionary parse(const String &p_data);
	Dictionary parse_buffer(const PackedByteArray &p_data);
	Dictionary populate(const Dictionary &p_env, bool p_override = false);
	TypedArray<String> get_env_files() const;
	bool has_env_file(const String &p_file) const;

	// Access.
	Variant get_env(const String &p_key, const Variant &p_default = Variant()) const;
	bool has_env(const String &p_key) const;
	void set_env(const String &p_key, const Variant &p_value);
	void remove_env(const String &p_key);
	void clear();
	Dictionary get_all_env() const;
	Dictionary get_env_group(const String &p_prefix) const;
	Dictionary get_envs_matching(const String &p_pattern) const;
	TypedArray<String> get_missing_envs(const TypedArray<String> &p_keys) const;
	bool require_envs(const TypedArray<String> &p_keys) const;

	// Typed getters.
	bool get_env_bool(const String &p_key, bool p_default = false) const;
	int64_t get_env_int(const String &p_key, int64_t p_default = 0) const;
	double get_env_float(const String &p_key, double p_default = 0.0) const;
	TypedArray<String> get_env_array(const String &p_key, const TypedArray<String> &p_default = TypedArray<String>(), const String &p_delimiter = ",") const;
	Dictionary get_env_dict(const String &p_key, const Dictionary &p_default = Dictionary()) const;
	Color get_env_color(const String &p_key, const Color &p_default = Color(0, 0, 0, 1)) const;
	Vector2 get_env_vector2(const String &p_key, const Vector2 &p_default = Vector2()) const;
	Vector3 get_env_vector3(const String &p_key, const Vector3 &p_default = Vector3()) const;
	Vector4 get_env_vector4(const String &p_key, const Vector4 &p_default = Vector4()) const;

	// Settings.
	void set_bool_whitelist(const TypedArray<String> &p_true_terms, const TypedArray<String> &p_false_terms);
	void set_prioritize_os_env(bool p_prioritize);
	bool get_prioritize_os_env() const;
	void set_resolver(const Callable &p_callable);
	void set_debug(bool p_debug);
	bool get_debug() const;

	// Output.
	String expand_string(const String &p_text) const;
	void save(const String &p_file) const;
	void export_json(const String &p_file) const;
	void generate_example(const String &p_file) const;
	void push_to_os_env() const;
	void bind_env(Object *p_node, const Dictionary &p_property_map) const;

	ENV();
	~ENV();
};
