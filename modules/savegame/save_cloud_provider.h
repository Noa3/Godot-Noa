/**************************************************************************/
/*  save_cloud_provider.h                                                 */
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

#include "core/object/gdvirtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

// The place where a package (Steam, a console service, a game's own server) plugs in cloud saves. The engine itself does
// not talk to any service. A provider is told about every finished local save and can be asked for files of other devices.
// Everything here is called on the main thread; a provider that needs the network must not block.
class SaveCloudProvider : public RefCounted {
	GDCLASS(SaveCloudProvider, RefCounted);

protected:
	static void _bind_methods();

	GDVIRTUAL0RC(String, _get_provider_name)
	GDVIRTUAL0RC(bool, _is_available)
	GDVIRTUAL3(_upload_slot, String, PackedByteArray, int64_t)
	GDVIRTUAL0R(TypedArray<Dictionary>, _list_remote_slots)
	GDVIRTUAL1R(PackedByteArray, _download_slot, String)
	GDVIRTUAL1(_delete_slot, String)

public:
	String get_provider_name() const;
	bool is_available() const;
	void upload_slot(const String &p_slot, const PackedByteArray &p_file_data, int64_t p_sequence);
	TypedArray<Dictionary> list_remote_slots();
	PackedByteArray download_slot(const String &p_slot);
	void delete_slot(const String &p_slot);
};
