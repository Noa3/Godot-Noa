/**************************************************************************/
/*  godot_noa_vram_compress.h                                             */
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

#include "editor/export/godot_noa_grey_textures.h"

// Godot-Noa: export option "Compress Lossless Textures". Textures that the project imported as lossless (RGB8/RGBA8
// with mipmaps, or HDR skies stored as RGBE9995) are stored VRAM compressed (BC7, BC6H for HDR) in the export copy: 4x
// less graphics memory and no decoding while loading. This is not exact, so every texture is measured against the
// original with a limit the developer sets, per way the texture is used (colour, normal map, data, HDR), and kept as it
// was when the error is above the limit. A texture that is held back is listed with the reason. Project files and
// import settings are never changed. See docs/godot-noa/VRAM_COMPRESS.md.
class GodotNoaVramCompressPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaVramCompressPlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_ENABLE = "godot_noa/vram_compress";
	static constexpr const char *OPTION_COLOUR_LIMIT = "godot_noa/vram_compress_colour_limit";
	static constexpr const char *OPTION_NORMAL_LIMIT = "godot_noa/vram_compress_normal_limit";
	static constexpr const char *OPTION_DATA_LIMIT = "godot_noa/vram_compress_data_limit";
	static constexpr const char *OPTION_HDR_LIMIT = "godot_noa/vram_compress_hdr_limit";
	static constexpr const char *OPTION_EXCLUDE = "godot_noa/vram_compress_exclude";
	static constexpr const char *OPTION_MOBILE_FORMAT = "godot_noa/vram_compress_mobile_format";

	// The compressed format used for a platform.
	enum Codec {
		CODEC_NONE,
		CODEC_BC, // BC7 / BC6H: desktop, and consoles' PC-like GPUs.
		CODEC_ASTC, // ASTC 4x4: iOS, Android, Apple silicon.
		CODEC_ETC2, // ETC2 / EAC: every OpenGL ES 3 phone.
	};
	enum MobileFormat {
		MOBILE_ASTC,
		MOBILE_ETC2,
	};

	enum Kind {
		KIND_COLOUR,
		KIND_NORMAL,
		KIND_DATA,
		KIND_HDR,
	};

	// The error of a texture against its original, in the unit of its kind (see error_unit): the value that 99 % of the
	// pixels stay below, and the average.
	struct Error {
		float p99 = 0;
		float mean = 0;
	};

	// Measures p_compressed (decompressed with p_decoded) against p_original, level 0 only.
	static Error measure(const Ref<Image> &p_original, const Ref<Image> &p_decoded, Kind p_kind);
	static const char *error_unit(Kind p_kind);

	// Compresses the decoded texture and checks it. Returns the new .ctex, or an empty vector and a reason (r_error is
	// set when the reason is the error limit).
	static Vector<uint8_t> compress_ctex(const Vector<uint8_t> &p_data, Kind p_kind, Codec p_codec, float p_limit, Error &r_error, String &r_reason, int64_t &r_vram_before, int64_t &r_vram_after);

private:
	struct Item {
		String path;
		int width = 0;
		int height = 0;
		Kind kind = KIND_COLOUR;
		int64_t file_before = 0;
		int64_t file_after = 0;
		int64_t vram_before = 0;
		int64_t vram_after = 0;
		Error error;
		float limit = 0;
	};
	struct Stats {
		Vector<Item> items;
		HashMap<String, Vector<Item>> held_back; // Not converted, by reason, with what it would have saved.
		HashMap<String, int> skipped;
	};

	bool enabled = false;
	Codec codec = CODEC_NONE;
	float limits[4] = { 8.0f, 8.0f, 4.0f, 0.25f };
	Vector<String> exclude;
	GodotNoaGreyTexturesPlugin::Usage usage;
	Stats stats;

	bool _is_excluded(const String &p_source_path) const;

protected:
	String get_name() const override { return "GodotNoaVramCompress"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	String _get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_end() override;
	Vector<uint8_t> _convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) override;
};
