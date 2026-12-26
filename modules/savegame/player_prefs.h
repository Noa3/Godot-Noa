/**************************************************************************/
/*  player_prefs.h                                                        */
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

#include "core/object/object.h"
#include "core/variant/dictionary.h"

// A small key and value store for settings and progress flags, in the style game developers know from other engines
// (set a value, read it with a default, it stays between runs). Values are int, float, bool or String. The data lives in
// one file that is written safely and in the background, like save slots.
class PlayerPrefs : public Object {
	GDCLASS(PlayerPrefs, Object);

	static inline PlayerPrefs *singleton = nullptr;

	Dictionary values;
	bool loaded = false;
	bool dirty = false;
	int in_flight = 0;
	String path_override;
	double idle = 0.0;
	double since_dirty = 0.0;

	String _get_path() const;
	void _ensure_loaded();
	void _mark_dirty();
	Variant _get_typed(const String &p_key, Variant::Type p_type);

protected:
	static void _bind_methods();

public:
	static PlayerPrefs *get_singleton() { return singleton; }

	void set_int(const String &p_key, int64_t p_value);
	int64_t get_int(const String &p_key, int64_t p_default = 0);
	void set_float(const String &p_key, double p_value);
	double get_float(const String &p_key, double p_default = 0.0);
	void set_bool(const String &p_key, bool p_value);
	bool get_bool(const String &p_key, bool p_default = false);
	void set_string(const String &p_key, const String &p_value);
	String get_string(const String &p_key, const String &p_default = String());

	bool has_key(const String &p_key);
	void delete_key(const String &p_key);
	void delete_all();
	PackedStringArray get_keys();

	// Starts writing the file if something changed. With p_wait the call returns when the file is written.
	void save(bool p_wait = false);
	bool is_dirty() const { return dirty; }

	void set_file_path(const String &p_path);
	String get_file_path() const { return _get_path(); }

	// Driven by the hook node: writes a few seconds after the last change.
	void tick(double p_delta);
	void on_saved(Error p_error, const String &p_message);

	PlayerPrefs();
	~PlayerPrefs();
};
