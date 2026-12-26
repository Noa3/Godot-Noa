/**************************************************************************/
/*  save_types.cpp                                                        */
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

#include "save_types.h"

#include "core/object/class_db.h"

Ref<SaveSlotInfo> SaveSlotInfo::create(const String &p_slot, const SaveContainerHeader &p_header, int64_t p_size, const String &p_source) {
	Ref<SaveSlotInfo> info;
	info.instantiate();
	info->slot = p_slot;
	info->display_name = p_header.display_name;
	info->saved_at = p_header.saved_at;
	info->play_time = p_header.play_time;
	info->save_version = p_header.version;
	info->sequence = p_header.sequence;
	info->size_bytes = p_size;
	info->source = p_source;
	info->recovered = p_source != "main";
	info->metadata = p_header.metadata;
	info->thumbnail_png = p_header.thumbnail;
	return info;
}

Ref<Image> SaveSlotInfo::get_thumbnail() const {
	if (thumbnail_png.is_empty()) {
		return Ref<Image>();
	}
	Ref<Image> image;
	image.instantiate();
	if (image->load_png_from_buffer(thumbnail_png) != OK) {
		return Ref<Image>();
	}
	return image;
}

void SaveSlotInfo::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_slot"), &SaveSlotInfo::get_slot);
	ClassDB::bind_method(D_METHOD("get_display_name"), &SaveSlotInfo::get_display_name);
	ClassDB::bind_method(D_METHOD("get_saved_at"), &SaveSlotInfo::get_saved_at);
	ClassDB::bind_method(D_METHOD("get_play_time"), &SaveSlotInfo::get_play_time);
	ClassDB::bind_method(D_METHOD("get_save_version"), &SaveSlotInfo::get_save_version);
	ClassDB::bind_method(D_METHOD("get_sequence"), &SaveSlotInfo::get_sequence);
	ClassDB::bind_method(D_METHOD("get_size_bytes"), &SaveSlotInfo::get_size_bytes);
	ClassDB::bind_method(D_METHOD("is_recovered"), &SaveSlotInfo::is_recovered);
	ClassDB::bind_method(D_METHOD("is_damaged"), &SaveSlotInfo::is_damaged);
	ClassDB::bind_method(D_METHOD("get_source"), &SaveSlotInfo::get_source);
	ClassDB::bind_method(D_METHOD("get_metadata"), &SaveSlotInfo::get_metadata);
	ClassDB::bind_method(D_METHOD("has_thumbnail"), &SaveSlotInfo::has_thumbnail);
	ClassDB::bind_method(D_METHOD("get_thumbnail"), &SaveSlotInfo::get_thumbnail);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "slot", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_slot");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "display_name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_display_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "saved_at", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_saved_at");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "play_time", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_play_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "save_version", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_save_version");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sequence", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_sequence");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "size_bytes", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_size_bytes");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "recovered", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "is_recovered");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "metadata", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_metadata");
}

void SaveLoadResult::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_ok"), &SaveLoadResult::is_ok);
	ClassDB::bind_method(D_METHOD("get_error"), &SaveLoadResult::get_error);
	ClassDB::bind_method(D_METHOD("get_message"), &SaveLoadResult::get_message);
	ClassDB::bind_method(D_METHOD("get_data"), &SaveLoadResult::get_data);
	ClassDB::bind_method(D_METHOD("get_info"), &SaveLoadResult::get_info);
	ClassDB::bind_method(D_METHOD("get_source"), &SaveLoadResult::get_source);
	ClassDB::bind_method(D_METHOD("get_migrated_from"), &SaveLoadResult::get_migrated_from);
	ClassDB::bind_method(D_METHOD("get_damaged_files"), &SaveLoadResult::get_damaged_files);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "error", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_error");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "message", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_message");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "info", PROPERTY_HINT_RESOURCE_TYPE, "SaveSlotInfo", PROPERTY_USAGE_NONE), "", "get_info");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "migrated_from", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_migrated_from");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "damaged_files", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_damaged_files");
}
