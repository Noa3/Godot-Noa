/**************************************************************************/
/*  godot_noa_compress_files.cpp                                          */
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

#include "godot_noa_compress_files.h"

#include "core/config/project_settings.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"

void GodotNoaCompressFilesPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	// Project templates switch this project setting on, so that the export presets the developer adds later
	// start with Compress Files on. It is off for all other projects.
	const bool on_for_new_presets = GLOBAL_GET(SETTING_DEFAULT_ON);
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_COMPRESS), on_for_new_presets));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_LEVEL, PROPERTY_HINT_ENUM, "Fast,Balanced,Strong,Maximum"), 2));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_CACHE), true));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_EXCLUDE, PROPERTY_HINT_MULTILINE_TEXT), "*.ogv, *.webm, *.mp4, *.mkv, *.mov, *.audiodata"));
	// Pack the files in the order a game run asked for them (made with `--record-load-order`). Empty: the usual order.
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_SMALL_BLOCKS), false));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_LOAD_ORDER_FILE, PROPERTY_HINT_GLOBAL_FILE, "*.txt"), String()));
	// Only in a build that has the texture transform (modules/texture_transform).
	if (EditorExportPlatform::texture_transform_encoder.encode) {
		r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_TEXTURE_TRANSFORM), false));
	}
}

String GodotNoaCompressFilesPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	if (p_option == OPTION_COMPRESS) {
		const Ref<EditorExportPreset> preset = get_export_preset();
		if (preset.is_valid() && bool(preset->get(OPTION_COMPRESS))) {
			return TTR("A pack with compressed files can only be read by GodotN; other Godot builds refuse it. Only files that get at least 10% smaller are compressed. Not used for ZIP exports, sparse packs or patch deltas.");
		}
	}
	if (p_option == OPTION_LOAD_ORDER_FILE) {
		const Ref<EditorExportPreset> preset = get_export_preset();
		if (preset.is_valid() && !String(preset->get(OPTION_LOAD_ORDER_FILE)).strip_edges().is_empty()) {
			return TTR("The files named in this text file are packed first, in this order; this helps a game that starts from a slow disk. Make it by running the game with --record-load-order <file>. Files that are not in the pack are skipped and the pack stays readable by every build.");
		}
	}
	if (p_option == OPTION_SMALL_BLOCKS) {
		const Ref<EditorExportPreset> preset = get_export_preset();
		if (preset.is_valid() && bool(preset->get(OPTION_SMALL_BLOCKS))) {
			return TTR("Small text-like files (scripts, scenes, resources, configuration, up to 64 KiB) are compressed together in blocks of up to 256 KiB: about a quarter smaller than compressing each file alone. Loading one such file unpacks its block (about 0.2 ms); the last blocks are kept for the next file. A pack made this way can only be read by a GodotN build that knows this option; older builds refuse those files with a message. Not used together with a load order file. Only has an effect when Compress Files is on.");
		}
	}
	if (p_option == OPTION_TEXTURE_TRANSFORM) {
		const Ref<EditorExportPreset> preset = get_export_preset();
		if (preset.is_valid() && bool(preset->get(OPTION_TEXTURE_TRANSFORM))) {
			return TTR("Block textures (BC1, BC3, BC4, BC5, ETC2; BC7 only in a build that includes it) are re-ordered before they are compressed (smaller by about 4 to 5 points). A pack made this way can only be read by a GodotN build that contains the texture transform; older builds and builds without it refuse the textures with a message. Only has an effect when Compress Files is on.");
		}
	}
	return String();
}
