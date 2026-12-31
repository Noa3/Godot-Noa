/**************************************************************************/
/*  godot_noa_compress_files.h                                            */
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

#include "editor/export/editor_export_plugin.h"

// Godot-Noa: export options for "Compress Files". The compression itself happens where the pack is written
// (EditorExportPlatform::_save_pack_file); this plugin only offers the options and a warning. See
// docs/godot-noa/PCK_COMPRESSION.md.
class GodotNoaCompressFilesPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaCompressFilesPlugin, EditorExportPlugin);

public:
	// Project setting: new export presets start with Compress Files on (set by the project templates).
	static constexpr const char *SETTING_DEFAULT_ON = "export/compress_files/default_for_new_presets";
	static constexpr const char *OPTION_COMPRESS = "godot_noa/compress_files";
	static constexpr const char *OPTION_LEVEL = "godot_noa/compress_files_level";
	static constexpr const char *OPTION_CACHE = "godot_noa/compress_files_cache";
	static constexpr const char *OPTION_EXCLUDE = "godot_noa/compress_files_exclude";
	static constexpr const char *OPTION_TEXTURE_TRANSFORM = "godot_noa/compress_files_texture_transform";
	static constexpr const char *OPTION_SMALL_BLOCKS = "godot_noa/compress_files_small_blocks";
	static constexpr const char *OPTION_LOAD_ORDER_FILE = "godot_noa/load_order_file";

protected:
	String get_name() const override { return "GodotNoaCompressFiles"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	String _get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const override;
};
