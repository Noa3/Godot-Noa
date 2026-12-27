/**************************************************************************/
/*  godot_noa_grey_textures.h                                             */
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

#pragma once

#include "core/io/image.h"
#include "core/templates/hash_set.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/godot_noa_texture_scale.h"

// Godot-Noa: export option "Convert Grey Textures". A lossless texture whose three colour channels are always equal
// (an ambient occlusion, roughness or depth map saved as RGB) is stored as a one channel texture in the export copy.
// The graphics card then needs 1 byte per pixel instead of 4, and what is drawn stays bit-identical.
//
// One channel textures have no sRGB view, so a texture is only converted when the project provably reads it as linear
// data: it is assigned to a linear slot of a StandardMaterial3D or ORMMaterial3D in a text resource or scene, and
// nothing else mentions it. Project files are never changed. See docs/godot-noa/GREY_TEXTURES.md.
class GodotNoaGreyTexturesPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaGreyTexturesPlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_ENABLE = "godot_noa/convert_grey_textures";
	static constexpr const char *OPTION_EXCLUDE = "godot_noa/convert_grey_textures_exclude";

	// What the scan of the project found out about how textures are used.
	struct Usage {
		HashSet<String> linear; // Assigned to a linear slot of a BaseMaterial3D.
		HashSet<String> normal; // Assigned to the normal map slot.
		HashSet<String> colour; // Assigned to a colour slot (albedo, emission, detail albedo).
		HashSet<String> other; // Used any other way (node, array, binary resource, ...).
		String loose_text; // Scripts, shaders and settings: any mention of a texture there keeps it as it is.
	};

	enum UseKind {
		USE_UNKNOWN,
		USE_LINEAR,
		USE_NORMAL,
		USE_COLOUR,
	};

	// How a slot of a StandardMaterial3D / ORMMaterial3D reads its texture (USE_UNKNOWN for slots that are not listed).
	static UseKind slot_kind(const String &p_material_type, const String &p_property);
	// True when the slot is read as linear data (no sRGB decoding).
	static bool is_linear_slot(const String &p_material_type, const String &p_property);
	// Reads the references out of a text resource or scene and adds them to r_usage.
	static void scan_text_resource(const String &p_text, Usage &r_usage);
	// Reads every text resource, scene, script and imported scene of the project (res://) into r_usage.
	static void scan_project(const String &p_dir, int p_depth, Usage &r_usage);
	// Whether the project may read p_path as anything but linear data.
	static bool is_only_linear(const Usage &p_usage, const String &p_path);
	// How the project reads p_path, if it reads it in exactly one known way, else USE_UNKNOWN. r_reason says why not.
	static UseKind use_kind(const Usage &p_usage, const String &p_path, String &r_reason);
	// A texture file in the format the texture loader hands to the graphics card, with every mip level. Empty with a
	// reason when it can't be decoded (VRAM compressed, Basis Universal, damaged).
	static Ref<Image> decode_ctex(const Vector<uint8_t> &p_data, const GodotNoaTextureScalePlugin::CtexInfo &p_info, String &r_reason);

	// Returns the converted .ctex, or an empty vector (and a reason) when the texture is not grey or can't be converted.
	// r_vram_before / r_vram_after are the bytes the graphics card needs for the picture.
	static Vector<uint8_t> convert_ctex(const Vector<uint8_t> &p_data, String &r_reason, int64_t &r_vram_before, int64_t &r_vram_after);

private:
	struct Item {
		String path;
		int width = 0;
		int height = 0;
		int64_t file_before = 0;
		int64_t file_after = 0;
		int64_t vram_before = 0;
		int64_t vram_after = 0;
	};
	struct Stats {
		Vector<Item> items;
		HashMap<String, int> skipped;
		// Grey textures that were left alone because of how the project uses them, by reason. Converting them would
		// save graphics memory, so the developer can see what could be gained.
		HashMap<String, Vector<Item>> held_back;
	};

	bool enabled = false;
	Vector<String> exclude;
	Usage usage;
	Stats stats;

	bool _is_excluded(const String &p_source_path) const;

protected:
	String get_name() const override { return "GodotNoaGreyTextures"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	String _get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_end() override;
	Vector<uint8_t> _convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) override;
};
