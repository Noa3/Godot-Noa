/**************************************************************************/
/*  dotini_file.h                                                         */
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

#include "core/io/config_file.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "core/variant/typed_array.h"

// An INI file that keeps its own layout: comments, blank lines, spacing and
// unknown lines survive a load and save unchanged. On top of plain INI it has
// typed values (read like ConfigFile values), "%(key)s" references to keys of
// the same section, "${macro}" macros, "@include path" lines, type constraints,
// read-only mode and autosave.
class DotIniFile : public RefCounted {
	GDCLASS(DotIniFile, RefCounted);

	struct Entry {
		enum Kind {
			KEY,
			STRAY, // a line we do not understand, kept as it is
			INCLUDE, // "@include path"
		};
		Kind kind = KEY;
		String key;
		String text; // KEY: the value text as written (may end in a comment); STRAY: the line; INCLUDE: the path
		String pre_key; // spacing before the key
		String post_key; // spacing between the key and "="
		String pre_val; // spacing after "="
		String post_val; // spacing after the value
		Vector<String> comments; // comment lines above, with their marker
		int blank_before = 0;
		Variant value; // parsed from text, or the value that was set
		bool value_valid = false;
	};

	struct Section {
		String name;
		Vector<String> comments;
		int blank_before = 0;
		Vector<Entry> entries;
	};

	Vector<Section> sections;
	Vector<String> footer; // comment and blank lines after the last entry
	HashMap<String, String> macros;
	HashMap<String, int> constraints; // "section\nkey" -> Variant::Type
	Vector<Ref<DotIniFile>> includes;

	String path;
	uint64_t loaded_modified_time = 0;
	bool autosave = false;
	bool read_only = false;
	String pad_pre_key, pad_post_key, pad_pre_val, pad_post_val;

	static Ref<DotIniFile> global_fallback;

	int _find_section(const String &p_name) const;
	int _find_key(const Section &p_section, const String &p_key) const; // last match, or -1
	int _ensure_section(const String &p_name);
	static String _constraint_id(const String &p_section, const String &p_key);
	bool _check_constraint(const String &p_section, const String &p_key, Variant &r_value) const;
	void _parse_text(const String &p_text, Vector<Section> &r_sections, Vector<String> &r_footer) const;
	void _merge_sections(Vector<Section> &p_from, bool p_overwrite);
	Error _load_text(const String &p_text, bool p_append, const String &p_base_dir, int p_depth);
	Error _load_includes(const String &p_base_dir, int p_depth);
	Error _load_path(const String &p_path, bool p_append, const Vector<uint8_t> &p_key, const String &p_pass, int p_mode, int p_depth);
	Error _write_path(const String &p_path, const Vector<uint8_t> &p_key, const String &p_pass, int p_mode) const;
	const Variant &_entry_value(Entry &p_entry) const;
	bool _lookup(const String &p_section, const String &p_key, Variant &r_value, String *r_text = nullptr, int p_depth = 0) const;
	String _interpolate(const String &p_section, const String &p_text, int p_depth) const;
	Variant _interpolate_variant(const String &p_section, const Variant &p_value, bool p_interpolate) const;
	bool _can_modify() const;
	void _changed();
	Entry *_set_entry(const String &p_section, const String &p_key, const Variant &p_value);

protected:
	static void _bind_methods();

public:
	static Ref<DotIniFile> get_global_fallback();
	static void set_global_fallback(const Ref<DotIniFile> &p_fallback);

	// Loading and saving.
	Error load(const String &p_path, bool p_append = false);
	Error load_encrypted(const String &p_path, const Vector<uint8_t> &p_key, bool p_append = false);
	Error load_encrypted_pass(const String &p_path, const String &p_pass, bool p_append = false);
	Error load_from_string(const String &p_string, bool p_append = false);
	Error load_from_buffer(const Vector<uint8_t> &p_buffer, bool p_append = false);
	Error load_from_base64(const String &p_base64, bool p_append = false);
	Error save(const String &p_path = "");
	Error save_all();
	Error save_encrypted(const String &p_path, const Vector<uint8_t> &p_key);
	Error save_encrypted_pass(const String &p_path, const String &p_pass);
	String save_to_string() const;
	Vector<uint8_t> save_to_buffer() const;
	String save_to_base64() const;
	bool check_for_updates();

	// Values.
	void set_value(const String &p_section, const String &p_key, const Variant &p_value);
	void set_value_b64(const String &p_section, const String &p_key, const String &p_utf8_string);
	void append_value(const String &p_section, const String &p_key, const Variant &p_value);
	Variant ensure_value(const String &p_section, const String &p_key, const Variant &p_default);
	Variant get_value(const String &p_section, const String &p_key, const Variant &p_default = Variant(), bool p_interpolate = true) const;
	Array get_value_array(const String &p_section, const String &p_key, bool p_interpolate = true) const;
	String get_value_b64(const String &p_section, const String &p_key, const String &p_default = "") const;
	bool get_value_bool(const String &p_section, const String &p_key, bool p_default = false, bool p_interpolate = true) const;
	double get_value_float(const String &p_section, const String &p_key, double p_default = 0.0, bool p_interpolate = true) const;
	int64_t get_value_int(const String &p_section, const String &p_key, int64_t p_default = 0, bool p_interpolate = true) const;
	String get_value_raw(const String &p_section, const String &p_key, const String &p_default = "") const;
	String get_value_string(const String &p_section, const String &p_key, const String &p_default = "", bool p_interpolate = true) const;

	// Structure.
	bool has_section(const String &p_section) const;
	bool has_section_key(const String &p_section, const String &p_key) const;
	Vector<String> get_sections() const;
	Vector<String> get_section_keys(const String &p_section) const;
	Vector<String> get_keys_matching(const String &p_section, const String &p_pattern) const;
	Dictionary get_section_as_dict(const String &p_section) const;
	void clear();
	void clear_section(const String &p_section);
	void erase_section(const String &p_section);
	void erase_section_key(const String &p_section, const String &p_key);
	void rename_key(const String &p_section, const String &p_old_key, const String &p_new_key);
	void rename_section(const String &p_old_section, const String &p_new_section);
	void sort_section_keys(const String &p_section, bool p_ascending = true);

	// Comments.
	void set_section_comment(const String &p_section, const String &p_comment);
	String get_section_comment(const String &p_section) const;
	void set_key_comment(const String &p_section, const String &p_key, const String &p_comment);
	String get_key_comment(const String &p_section, const String &p_key) const;

	// Macros and constraints.
	void add_macro(const String &p_name, const String &p_value);
	String get_macro(const String &p_name) const;
	void add_type_constraint(const String &p_section, const String &p_key, Variant::Type p_type);
	void remove_type_constraint(const String &p_section, const String &p_key);

	// Settings.
	void set_autosave(bool p_enabled);
	bool is_autosave_enabled() const;
	void set_read_only(bool p_read_only);
	bool is_read_only() const;
	void set_default_padding(const String &p_pre_key, const String &p_post_key, const String &p_pre_val, const String &p_post_val);

	// Conversion.
	Ref<DotIniFile> clone() const;
	void merge_with(const Ref<DotIniFile> &p_other, bool p_overwrite = true);
	TypedArray<DotIniFile> get_included_files() const;
	Dictionary to_dictionary() const;
	void from_dictionary(const Dictionary &p_dict);
	Ref<ConfigFile> to_config_file() const;
	void from_config_file(const Ref<ConfigFile> &p_config);
};
