/**************************************************************************/
/*  player_prefs.cpp                                                      */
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

#include "player_prefs.h"

#include "save_container.h"
#include "save_system.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"

String PlayerPrefs::_get_path() const {
	return path_override.is_empty() ? String(GLOBAL_GET("savegame/prefs_path")) : path_override;
}

void PlayerPrefs::_ensure_loaded() {
	if (loaded) {
		return;
	}
	loaded = true;
	SaveSystem *system = SaveSystem::get_singleton();
	ERR_FAIL_NULL(system);
	String message;
	Dictionary data;
	const Error err = system->read_file_best(_get_path(), data, message);
	if (err == OK) {
		values = data;
	} else if (err != ERR_FILE_NOT_FOUND) {
		WARN_PRINT("PlayerPrefs: the preferences file could not be read, starting empty. " + message);
	}
}

void PlayerPrefs::_mark_dirty() {
	dirty = true;
	idle = 0.0;
	SaveSystem::ensure_hook();
}

Variant PlayerPrefs::_get_typed(const String &p_key, Variant::Type p_type) {
	_ensure_loaded();
	const Variant v = values.get(p_key, Variant());
	return v.get_type() == p_type ? v : Variant();
}

void PlayerPrefs::set_int(const String &p_key, int64_t p_value) {
	_ensure_loaded();
	values[p_key] = p_value;
	_mark_dirty();
}

int64_t PlayerPrefs::get_int(const String &p_key, int64_t p_default) {
	const Variant v = _get_typed(p_key, Variant::INT);
	return v.get_type() == Variant::INT ? (int64_t)v : p_default;
}

void PlayerPrefs::set_float(const String &p_key, double p_value) {
	_ensure_loaded();
	values[p_key] = p_value;
	_mark_dirty();
}

double PlayerPrefs::get_float(const String &p_key, double p_default) {
	const Variant v = _get_typed(p_key, Variant::FLOAT);
	return v.get_type() == Variant::FLOAT ? (double)v : p_default;
}

void PlayerPrefs::set_bool(const String &p_key, bool p_value) {
	_ensure_loaded();
	values[p_key] = p_value;
	_mark_dirty();
}

bool PlayerPrefs::get_bool(const String &p_key, bool p_default) {
	const Variant v = _get_typed(p_key, Variant::BOOL);
	return v.get_type() == Variant::BOOL ? (bool)v : p_default;
}

void PlayerPrefs::set_string(const String &p_key, const String &p_value) {
	_ensure_loaded();
	values[p_key] = p_value;
	_mark_dirty();
}

String PlayerPrefs::get_string(const String &p_key, const String &p_default) {
	const Variant v = _get_typed(p_key, Variant::STRING);
	return v.get_type() == Variant::STRING ? (String)v : p_default;
}

bool PlayerPrefs::has_key(const String &p_key) {
	_ensure_loaded();
	return values.has(p_key);
}

void PlayerPrefs::delete_key(const String &p_key) {
	_ensure_loaded();
	if (values.erase(p_key)) {
		_mark_dirty();
	}
}

void PlayerPrefs::delete_all() {
	_ensure_loaded();
	if (!values.is_empty()) {
		values.clear();
		_mark_dirty();
	}
}

PackedStringArray PlayerPrefs::get_keys() {
	_ensure_loaded();
	PackedStringArray keys;
	const Array k = values.keys();
	for (int i = 0; i < k.size(); i++) {
		keys.push_back(k[i]);
	}
	keys.sort();
	return keys;
}

void PlayerPrefs::save(bool p_wait) {
	SaveSystem *system = SaveSystem::get_singleton();
	ERR_FAIL_NULL(system);
	if (dirty) {
		dirty = false;
		since_dirty = 0.0;
		Vector<uint8_t> raw;
		String message;
		const Error err = SaveContainer::encode_payload(values, SaveContainer::HARD_MAX_PAYLOAD, raw, message);
		if (err != OK) {
			dirty = true;
			WARN_PRINT("PlayerPrefs: could not save. " + message);
			return;
		}
		in_flight++;
		system->queue_prefs_save(_get_path(), raw);
	}
	if (p_wait) {
		system->flush();
	}
}

void PlayerPrefs::set_file_path(const String &p_path) {
	if (loaded) {
		save(true);
	}
	path_override = p_path;
	values.clear();
	loaded = false;
	dirty = false;
}

void PlayerPrefs::tick(double p_delta) {
	if (!dirty) {
		return;
	}
	const double delay = GLOBAL_GET("savegame/prefs_autosave_delay");
	if (delay <= 0.0) {
		return;
	}
	idle += p_delta;
	since_dirty += p_delta;
	// Write a moment after the last change, but at the latest after a while of constant changes.
	if (idle >= delay || since_dirty >= delay * 10.0) {
		save();
	}
}

void PlayerPrefs::on_saved(Error p_error, const String &p_message) {
	in_flight = MAX(0, in_flight - 1);
	if (p_error != OK && p_error != ERR_SKIP) {
		dirty = true;
		WARN_PRINT("PlayerPrefs: writing the preferences file failed. " + p_message);
	}
}

void PlayerPrefs::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_int", "key", "value"), &PlayerPrefs::set_int);
	ClassDB::bind_method(D_METHOD("get_int", "key", "default"), &PlayerPrefs::get_int, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("set_float", "key", "value"), &PlayerPrefs::set_float);
	ClassDB::bind_method(D_METHOD("get_float", "key", "default"), &PlayerPrefs::get_float, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("set_bool", "key", "value"), &PlayerPrefs::set_bool);
	ClassDB::bind_method(D_METHOD("get_bool", "key", "default"), &PlayerPrefs::get_bool, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("set_string", "key", "value"), &PlayerPrefs::set_string);
	ClassDB::bind_method(D_METHOD("get_string", "key", "default"), &PlayerPrefs::get_string, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("has_key", "key"), &PlayerPrefs::has_key);
	ClassDB::bind_method(D_METHOD("delete_key", "key"), &PlayerPrefs::delete_key);
	ClassDB::bind_method(D_METHOD("delete_all"), &PlayerPrefs::delete_all);
	ClassDB::bind_method(D_METHOD("get_keys"), &PlayerPrefs::get_keys);
	ClassDB::bind_method(D_METHOD("save", "wait"), &PlayerPrefs::save, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("is_dirty"), &PlayerPrefs::is_dirty);
	ClassDB::bind_method(D_METHOD("set_file_path", "path"), &PlayerPrefs::set_file_path);
	ClassDB::bind_method(D_METHOD("get_file_path"), &PlayerPrefs::get_file_path);
}

PlayerPrefs::PlayerPrefs() {
	singleton = this;
}

PlayerPrefs::~PlayerPrefs() {
	if (loaded && SaveSystem::get_singleton()) {
		save(true);
	}
	singleton = nullptr;
}
