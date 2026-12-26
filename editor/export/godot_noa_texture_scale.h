/**************************************************************************/
/*  godot_noa_texture_scale.h                                             */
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

// Godot-Noa: export option "Lower Texture Resolution". Imported textures (.ctex) are stored with fewer pixels in the
// export, the project files and their import settings stay untouched. The texture keeps reporting its original size,
// because a .ctex stores that size in its header separately from the pixel data. See docs/godot-noa/TEXTURE_SCALE.md.
class GodotNoaTextureScalePlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaTextureScalePlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_SCALE = "godot_noa/texture_scale";
	static constexpr const char *OPTION_MAX_SIZE = "godot_noa/texture_max_size";
	static constexpr const char *OPTION_MIN_SIZE = "godot_noa/texture_min_size";
	static constexpr const char *OPTION_SCOPE = "godot_noa/texture_scale_scope";
	static constexpr const char *OPTION_EXCLUDE = "godot_noa/texture_scale_exclude";
	static constexpr const char *OPTION_CACHE = "godot_noa/texture_scale_cache";

	enum Scale {
		SCALE_ORIGINAL,
		SCALE_HALF,
		SCALE_QUARTER,
		SCALE_EIGHTH,
		SCALE_MAX_SIZE,
	};

	enum Scope {
		SCOPE_MIPMAPPED, // Textures with mipmaps, which is what 3D uses.
		SCOPE_ALL,
	};

	// What the plugin could read from a .ctex without decoding it.
	struct CtexInfo {
		uint32_t data_format = 0;
		int width = 0; // Pixels stored for the biggest level.
		int height = 0;
		int mipmaps = 0; // Levels below the biggest one.
		int format = 0; // Image::Format.
	};

	static bool read_ctex_info(const Vector<uint8_t> &p_data, CtexInfo &r_info);
	// Drops p_steps levels (each one halves the size). Returns an empty vector and sets r_reason when it can't.
	static Vector<uint8_t> reduce_ctex(const Vector<uint8_t> &p_data, int p_steps, bool p_normal_map, bool p_lossy, float p_lossy_quality, String &r_reason, bool &r_reencoded);

private:
	struct Stats {
		int converted = 0;
		int64_t bytes_before = 0;
		int64_t bytes_after = 0;
		HashMap<String, int> skipped;
		HashMap<String, int64_t> skipped_bytes;
		void skip(const String &p_reason, int64_t p_bytes) {
			skipped[p_reason]++;
			skipped_bytes[p_reason] += p_bytes;
		}
		struct Item {
			String path;
			int64_t saved = 0;
			int from_w = 0;
			int from_h = 0;
			int to_w = 0;
			int to_h = 0;
		};
		Vector<Item> items;
	};

	bool enabled = false;
	int scale_mode = SCALE_ORIGINAL;
	int max_size = 1024;
	int min_size = 256;
	int scope = SCOPE_MIPMAPPED;
	bool use_cache = true;
	bool nearest_default = false;
	Vector<String> exclude;
	String cache_dir;
	Stats stats;

	int _steps_for(int p_width, int p_height) const;
	bool _is_excluded(const String &p_source_path) const;

protected:
	String get_name() const override { return "GodotNoaTextureScale"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	String _get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_end() override;
	Vector<uint8_t> _convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) override;
};
