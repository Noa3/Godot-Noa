/**************************************************************************/
/*  godot_noa_hdr_hint.cpp                                                */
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

#include "godot_noa_hdr_hint.h"

#include "core/io/image.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/godot_noa_texture_scale.h"

void GodotNoaHdrHintPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	items.clear();
}

Vector<uint8_t> GodotNoaHdrHintPlugin::_convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) {
	if (p_imported_path.get_extension() != "ctex" || p_data.size() < MIN_BYTES) {
		return p_data;
	}
	GodotNoaTextureScalePlugin::CtexInfo info;
	if (!GodotNoaTextureScalePlugin::read_ctex_info(p_data, info) || info.data_format != 0) {
		return p_data; // Not a plain image: PNG, WebP and Basis data are no HDR, and VRAM formats are already small.
	}
	switch (info.format) {
		case Image::FORMAT_RGBF:
		case Image::FORMAT_RGBAF:
		case Image::FORMAT_RGBH:
		case Image::FORMAT_RGBAH:
		case Image::FORMAT_RGBE9995: {
			Item item;
			item.path = p_source_path;
			item.bytes = p_data.size();
			items.push_back(item);
		} break;
		default:
			break;
	}
	return p_data;
}

void GodotNoaHdrHintPlugin::_export_end() {
	if (items.is_empty()) {
		return;
	}
	items.sort();
	int64_t total = 0;
	for (const Item &item : items) {
		total += item.bytes;
	}
	String text = vformat(TTR("%d HDR textures are stored uncompressed and take %s. Importing them as \"VRAM Compressed\" (Import dock, Compress > Mode) stores them about four times smaller (BC6H on desktop) with hardly any visible difference. This was not changed. The biggest:"), items.size(), String::humanize_size(total));
	for (int i = 0; i < MIN(5, items.size()); i++) {
		text += vformat("\n  %s  %s", String::humanize_size(items[i].bytes), items[i].path);
	}
	items.clear();
	Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_valid()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("HDR Textures"), text);
	} else {
		print_line(text);
	}
}
