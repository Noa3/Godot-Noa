/**************************************************************************/
/*  save_types.h                                                          */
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

#include "save_container.h"

#include "core/io/image.h"
#include "core/object/ref_counted.h"

// What the slot list shows about one save.
class SaveSlotInfo : public RefCounted {
	GDCLASS(SaveSlotInfo, RefCounted);

	String slot;
	String display_name;
	int64_t saved_at = 0;
	double play_time = 0.0;
	int64_t save_version = 1;
	int64_t sequence = 0;
	int64_t size_bytes = 0;
	bool recovered = false;
	String source = "main";
	Dictionary metadata;
	Vector<uint8_t> thumbnail_png;

protected:
	static void _bind_methods();

public:
	static Ref<SaveSlotInfo> create(const String &p_slot, const SaveContainerHeader &p_header, int64_t p_size, const String &p_source);

	String get_slot() const { return slot; }
	String get_display_name() const { return display_name; }
	int64_t get_saved_at() const { return saved_at; }
	double get_play_time() const { return play_time; }
	int64_t get_save_version() const { return save_version; }
	int64_t get_sequence() const { return sequence; }
	int64_t get_size_bytes() const { return size_bytes; }
	bool is_recovered() const { return recovered && source != "damaged"; }
	bool is_damaged() const { return source == "damaged"; }
	String get_source() const { return source; }
	Dictionary get_metadata() const { return metadata; }
	bool has_thumbnail() const { return !thumbnail_png.is_empty(); }
	Ref<Image> get_thumbnail() const;
};

// The outcome of loading a slot.
class SaveLoadResult : public RefCounted {
	GDCLASS(SaveLoadResult, RefCounted);

	Error error = OK;
	String message;
	Dictionary data;
	Ref<SaveSlotInfo> info;
	String source;
	int64_t migrated_from = -1;
	int damaged_files = 0;

protected:
	static void _bind_methods();

public:
	void set_error(Error p_error, const String &p_message) {
		error = p_error;
		message = p_message;
	}
	void set_data(const Dictionary &p_data) { data = p_data; }
	void set_info(const Ref<SaveSlotInfo> &p_info) { info = p_info; }
	void set_source(const String &p_source) { source = p_source; }
	void set_migrated_from(int64_t p_version) { migrated_from = p_version; }
	void set_damaged_files(int p_count) { damaged_files = p_count; }

	bool is_ok() const { return error == OK; }
	int get_error() const { return error; }
	String get_message() const { return message; }
	Dictionary get_data() const { return data; }
	Ref<SaveSlotInfo> get_info() const { return info; }
	String get_source() const { return source; }
	int64_t get_migrated_from() const { return migrated_from; }
	int get_damaged_files() const { return damaged_files; }
};
