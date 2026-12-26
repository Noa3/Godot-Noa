/**************************************************************************/
/*  save_cloud_provider.cpp                                               */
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

#include "save_cloud_provider.h"

#include "core/object/class_db.h"

void SaveCloudProvider::_bind_methods() {
	GDVIRTUAL_BIND(_get_provider_name);
	GDVIRTUAL_BIND(_is_available);
	GDVIRTUAL_BIND(_upload_slot, "slot", "file_data", "sequence");
	GDVIRTUAL_BIND(_list_remote_slots);
	GDVIRTUAL_BIND(_download_slot, "slot");
	GDVIRTUAL_BIND(_delete_slot, "slot");
}

String SaveCloudProvider::get_provider_name() const {
	String ret;
	if (GDVIRTUAL_CALL(_get_provider_name, ret)) {
		return ret;
	}
	return String();
}

bool SaveCloudProvider::is_available() const {
	bool ret = false;
	if (GDVIRTUAL_CALL(_is_available, ret)) {
		return ret;
	}
	return false;
}

void SaveCloudProvider::upload_slot(const String &p_slot, const PackedByteArray &p_file_data, int64_t p_sequence) {
	GDVIRTUAL_CALL(_upload_slot, p_slot, p_file_data, p_sequence);
}

TypedArray<Dictionary> SaveCloudProvider::list_remote_slots() {
	TypedArray<Dictionary> ret;
	GDVIRTUAL_CALL(_list_remote_slots, ret);
	return ret;
}

PackedByteArray SaveCloudProvider::download_slot(const String &p_slot) {
	PackedByteArray ret;
	GDVIRTUAL_CALL(_download_slot, p_slot, ret);
	return ret;
}

void SaveCloudProvider::delete_slot(const String &p_slot) {
	GDVIRTUAL_CALL(_delete_slot, p_slot);
}
