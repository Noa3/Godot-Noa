/**************************************************************************/
/*  godot_noa_texture_scale.cpp                                           */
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

#include "godot_noa_texture_scale.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/marshalls.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/file_system/editor_paths.h"
#include "scene/resources/compressed_texture.h"

// Layout of a .ctex (see ResourceImporterTexture::_save_ctex and CompressedTexture2D::_load_data):
//   0  "GST2", u32 version, u32 original width, u32 original height, u32 flags, u32 mipmap limit, 3 x u32 reserved
//  36  u32 data format, u16 width, u16 height, u32 mipmap count, u32 image format
//  52  the pixel data: PNG and WebP store one (u32 size, bytes) per level, raw images store all levels as one block.
// The original width and height at the start are what the texture reports as its size, so storing fewer pixels
// below does not change how big anything is drawn.
static constexpr int CTEX_SCALE_DATA_START = 52;
static constexpr int64_t CACHE_LIMIT = int64_t(2) * 1024 * 1024 * 1024;
static constexpr int CACHE_VERSION = 1;
static const char *NO_MIPMAPS_REASON = "no mipmaps (2D)";

static void _level_dims(int p_width, int p_height, int p_level, int &r_width, int &r_height) {
	r_width = p_width;
	r_height = p_height;
	for (int i = 0; i < p_level; i++) {
		r_width = MAX(r_width >> 1, 1);
		r_height = MAX(r_height >> 1, 1);
	}
}

bool GodotNoaTextureScalePlugin::read_ctex_info(const Vector<uint8_t> &p_data, CtexInfo &r_info) {
	if (p_data.size() < CTEX_SCALE_DATA_START) {
		return false;
	}
	const uint8_t *r = p_data.ptr();
	if (r[0] != 'G' || r[1] != 'S' || r[2] != 'T' || r[3] != '2') {
		return false;
	}
	if (decode_uint32(r + 4) > CompressedTexture2D::FORMAT_VERSION) {
		return false;
	}
	r_info.data_format = decode_uint32(r + 36);
	r_info.width = decode_uint16(r + 40);
	r_info.height = decode_uint16(r + 42);
	r_info.mipmaps = decode_uint32(r + 44);
	r_info.format = decode_uint32(r + 48);
	return r_info.width > 0 && r_info.height > 0 && r_info.mipmaps >= 0 && r_info.mipmaps < 32 && r_info.format >= 0 && r_info.format < Image::FORMAT_MAX;
}

static void _put_u32(Vector<uint8_t> &r_out, uint32_t p_value) {
	const int at = r_out.size();
	r_out.resize(at + 4);
	encode_uint32(p_value, r_out.ptrw() + at);
}

static void _put_bytes(Vector<uint8_t> &r_out, const uint8_t *p_bytes, int64_t p_size) {
	const int at = r_out.size();
	r_out.resize(at + p_size);
	if (p_size > 0) {
		memcpy(r_out.ptrw() + at, p_bytes, p_size);
	}
}

// Writes the 52 byte start of a .ctex: the first 36 bytes (including the original size) come from the old file.
static Vector<uint8_t> _start_ctex(const Vector<uint8_t> &p_old, uint32_t p_data_format, int p_width, int p_height, int p_mipmaps, int p_format) {
	Vector<uint8_t> out;
	_put_bytes(out, p_old.ptr(), 36);
	_put_u32(out, p_data_format);
	const int at = out.size();
	out.resize(at + 4);
	encode_uint16(p_width, out.ptrw() + at);
	encode_uint16(p_height, out.ptrw() + at + 2);
	_put_u32(out, p_mipmaps);
	_put_u32(out, p_format);
	return out;
}

Vector<uint8_t> GodotNoaTextureScalePlugin::reduce_ctex(const Vector<uint8_t> &p_data, int p_steps, bool p_normal_map, bool p_lossy, float p_lossy_quality, String &r_reason, bool &r_reencoded) {
	r_reencoded = false;
	CtexInfo info;
	if (p_steps <= 0 || !read_ctex_info(p_data, info)) {
		r_reason = "not a texture file";
		return Vector<uint8_t>();
	}
	const Image::Format format = Image::Format(info.format);
	int nw = 0;
	int nh = 0;

	if (info.data_format == CompressedTexture2D::DATA_FORMAT_BASIS_UNIVERSAL) {
		r_reason = "Basis Universal";
		return Vector<uint8_t>();
	}

	if (info.mipmaps >= p_steps) {
		// The smaller levels are already in the file: drop the biggest ones, nothing is decoded or compressed again.
		_level_dims(info.width, info.height, p_steps, nw, nh);
		const int new_mipmaps = info.mipmaps - p_steps;

		if (info.data_format == CompressedTexture2D::DATA_FORMAT_PNG || info.data_format == CompressedTexture2D::DATA_FORMAT_WEBP) {
			int64_t at = CTEX_SCALE_DATA_START;
			int64_t keep_from = -1;
			for (int i = 0; i <= info.mipmaps; i++) {
				if (i == p_steps) {
					keep_from = at;
				}
				if (at + 4 > p_data.size()) {
					r_reason = "damaged file";
					return Vector<uint8_t>();
				}
				const int64_t size = decode_uint32(p_data.ptr() + at);
				at += 4 + size;
				if (at > p_data.size()) {
					r_reason = "damaged file";
					return Vector<uint8_t>();
				}
			}
			Vector<uint8_t> out = _start_ctex(p_data, info.data_format, nw, nh, new_mipmaps, info.format);
			_put_bytes(out, p_data.ptr() + keep_from, at - keep_from);
			return out;
		}

		if (info.data_format == CompressedTexture2D::DATA_FORMAT_IMAGE) {
			const int64_t total = Image::get_image_data_size(info.width, info.height, format, info.mipmaps > 0);
			if (CTEX_SCALE_DATA_START + total > p_data.size()) {
				r_reason = "damaged file";
				return Vector<uint8_t>();
			}
			int64_t offset = 0;
			int lw = info.width;
			int lh = info.height;
			for (int i = 0; i < p_steps; i++) {
				offset += Image::get_image_data_size(lw, lh, format, false);
				lw = MAX(lw >> 1, 1);
				lh = MAX(lh >> 1, 1);
			}
			const int64_t rest = total - offset;
			if (rest != Image::get_image_data_size(nw, nh, format, new_mipmaps > 0) || (new_mipmaps > 0 && new_mipmaps != Image::get_image_required_mipmaps(nw, nh, format))) {
				r_reason = "unusual mipmap chain";
				return Vector<uint8_t>();
			}
			Vector<uint8_t> out = _start_ctex(p_data, info.data_format, nw, nh, new_mipmaps, info.format);
			_put_bytes(out, p_data.ptr() + CTEX_SCALE_DATA_START + offset, rest);
			return out;
		}
		r_reason = "unknown data format";
		return Vector<uint8_t>();
	}

	if (info.mipmaps > 0) {
		r_reason = "fewer mipmap levels than needed";
		return Vector<uint8_t>();
	}

	// Without mipmaps there is nothing to drop: decode the picture, make it smaller and store it the same way.
	_level_dims(info.width, info.height, p_steps, nw, nh);
	Ref<Image> img;
	if (info.data_format == CompressedTexture2D::DATA_FORMAT_IMAGE) {
		if (Image::is_format_compressed(format)) {
			r_reason = "VRAM compressed without mipmaps";
			return Vector<uint8_t>();
		}
		const int64_t size = Image::get_image_data_size(info.width, info.height, format, false);
		if (CTEX_SCALE_DATA_START + size > p_data.size()) {
			r_reason = "damaged file";
			return Vector<uint8_t>();
		}
		Vector<uint8_t> raw;
		raw.resize(size);
		memcpy(raw.ptrw(), p_data.ptr() + CTEX_SCALE_DATA_START, size);
		img = Image::create_from_data(info.width, info.height, false, format, raw);
	} else {
		if (CTEX_SCALE_DATA_START + 4 > p_data.size()) {
			r_reason = "damaged file";
			return Vector<uint8_t>();
		}
		const int64_t size = decode_uint32(p_data.ptr() + CTEX_SCALE_DATA_START);
		if (CTEX_SCALE_DATA_START + 4 + size > p_data.size()) {
			r_reason = "damaged file";
			return Vector<uint8_t>();
		}
		Vector<uint8_t> blob;
		blob.resize(size);
		memcpy(blob.ptrw(), p_data.ptr() + CTEX_SCALE_DATA_START + 4, size);
		if (info.data_format == CompressedTexture2D::DATA_FORMAT_PNG && Image::png_unpacker) {
			img = Image::png_unpacker(blob);
		} else if (info.data_format == CompressedTexture2D::DATA_FORMAT_WEBP && Image::webp_unpacker) {
			img = Image::webp_unpacker(blob);
		}
	}
	if (img.is_null() || img->is_empty() || img->is_compressed()) {
		r_reason = "can't read the picture";
		return Vector<uint8_t>();
	}
	if (img->get_format() != format) {
		img->convert(format);
	}

	Ref<Image> small = img->duplicate();
	if (p_normal_map) {
		// A normal map has to stay unit length: let the mipmap code do the average and normalize.
		small->generate_mipmaps(true);
		small = small->get_image_from_mipmap(p_steps);
	} else {
		small->resize(nw, nh, Image::INTERPOLATE_LANCZOS);
	}
	if (small.is_null() || small->is_empty() || small->get_width() != nw || small->get_height() != nh || small->get_format() != format) {
		r_reason = "can't resize this format";
		return Vector<uint8_t>();
	}

	Vector<uint8_t> out = _start_ctex(p_data, info.data_format, nw, nh, 0, info.format);
	if (info.data_format == CompressedTexture2D::DATA_FORMAT_IMAGE) {
		const Vector<uint8_t> raw = small->get_data();
		_put_bytes(out, raw.ptr(), raw.size());
	} else {
		Vector<uint8_t> blob;
		if (info.data_format == CompressedTexture2D::DATA_FORMAT_PNG) {
			blob = Image::png_packer(small);
		} else if (p_lossy) {
			blob = Image::webp_lossy_packer(small, p_lossy_quality);
		} else {
			blob = Image::webp_lossless_packer(small);
		}
		if (blob.is_empty()) {
			r_reason = "can't store the smaller picture";
			return Vector<uint8_t>();
		}
		_put_u32(out, blob.size());
		_put_bytes(out, blob.ptr(), blob.size());
	}
	r_reencoded = true;
	return out;
}

void GodotNoaTextureScalePlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_SCALE, PROPERTY_HINT_ENUM, "Original,Half,Quarter,Eighth,Maximum Size", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), SCALE_ORIGINAL, true));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_MAX_SIZE, PROPERTY_HINT_RANGE, "64,16384,1"), 1024));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_MIN_SIZE, PROPERTY_HINT_RANGE, "1,16384,1"), 256));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_SCOPE, PROPERTY_HINT_ENUM, "Textures With Mipmaps (3D),All Textures"), SCOPE_MIPMAPPED));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_EXCLUDE, PROPERTY_HINT_MULTILINE_TEXT), ""));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_CACHE), true));
}

String GodotNoaTextureScalePlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null()) {
		return String();
	}
	if (p_option == OPTION_SCALE && int(preset->get(OPTION_SCALE)) != SCALE_ORIGINAL) {
		return TTR("Imported textures are stored with fewer pixels in this export; the project is not changed. A texture still reports its original size, but scripts that read its pixels (Texture2D.get_image()) get the smaller picture. Use the exclude list or the texture's Import settings (Export > Lower Resolution) to keep single textures.");
	}
	if (p_option == OPTION_SCOPE && int(preset->get(OPTION_SCALE)) != SCALE_ORIGINAL && int(preset->get(OPTION_SCOPE)) == SCOPE_ALL) {
		return TTR("2D textures are also made smaller. They are drawn at the same size but look softer, and tile sets with little space between tiles can show seams. Pixel art is left alone when the project uses Nearest as default filter.");
	}
	return String();
}

static Vector<String> _split_patterns_scale(const String &p_text) {
	Vector<String> result;
	for (const String &part : p_text.replace("\n", ",").split(",", false)) {
		const String s = part.strip_edges();
		if (!s.is_empty()) {
			result.push_back(s);
		}
	}
	return result;
}

void GodotNoaTextureScalePlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	stats = Stats();
	enabled = false;
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null()) {
		return;
	}
	scale_mode = int(preset->get(OPTION_SCALE));
	if (scale_mode == SCALE_ORIGINAL) {
		return;
	}
	enabled = true;
	max_size = MAX(1, int(preset->get(OPTION_MAX_SIZE)));
	min_size = MAX(1, int(preset->get(OPTION_MIN_SIZE)));
	scope = int(preset->get(OPTION_SCOPE));
	use_cache = bool(preset->get(OPTION_CACHE));
	exclude = _split_patterns_scale(String(preset->get(OPTION_EXCLUDE)));
	// Default texture filter 0 is Nearest: most likely pixel art.
	nearest_default = int(GLOBAL_GET("rendering/textures/canvas_textures/default_texture_filter")) == 0;
	cache_dir = use_cache ? EditorPaths::get_singleton()->get_cache_dir().path_join("godot_noa_texture_scale") : String();
	if (!cache_dir.is_empty()) {
		DirAccess::make_dir_recursive_absolute(cache_dir);
	}
}

bool GodotNoaTextureScalePlugin::_is_excluded(const String &p_source_path) const {
	for (const String &pattern : exclude) {
		if (p_source_path.matchn(pattern) || p_source_path.matchn("res://" + pattern)) {
			return true;
		}
		if (pattern.ends_with("/") && p_source_path.to_lower().begins_with(pattern.to_lower())) {
			return true;
		}
		if (pattern.begins_with("res://") && !pattern.contains_char('*') && p_source_path.to_lower().begins_with(pattern.to_lower().path_join(""))) {
			return true; // A folder written without the closing slash.
		}
	}
	return false;
}

// How many times to halve a texture with these pixel dimensions, before the minimum size is applied.
int GodotNoaTextureScalePlugin::_steps_for(int p_width, int p_height) const {
	int steps = 0;
	switch (scale_mode) {
		case SCALE_HALF:
			steps = 1;
			break;
		case SCALE_QUARTER:
			steps = 2;
			break;
		case SCALE_EIGHTH:
			steps = 3;
			break;
		case SCALE_MAX_SIZE: {
			while (steps < 15 && MAX(p_width >> steps, p_height >> steps) > max_size) {
				steps++;
			}
		} break;
		default:
			break;
	}
	while (steps > 0 && MAX(p_width >> steps, p_height >> steps) < min_size) {
		steps--;
	}
	return steps;
}

Vector<uint8_t> GodotNoaTextureScalePlugin::_convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) {
	if (!enabled || p_imported_path.get_extension() != "ctex") {
		return p_data;
	}
	CtexInfo info;
	if (!read_ctex_info(p_data, info)) {
		return p_data; // Not a 2D texture (cube maps and arrays use other files).
	}

	const String ext = p_source_path.get_extension().to_lower();
	if (ext == "svg" || ext == "svgz") {
		stats.skip("vector graphics", p_data.size());
		return p_data;
	}

	int steps = 0;
	int override_mode = 0;
	bool normal_map = false;
	bool lossy = false;
	float quality = 0.7;
	if (p_import_config.is_valid()) {
		override_mode = int(p_import_config->get_value("params", "export/lower_resolution", 0));
		normal_map = int(p_import_config->get_value("params", "compress/normal_map", 0)) == 1;
		lossy = int(p_import_config->get_value("params", "compress/mode", 0)) == 1;
		quality = float(p_import_config->get_value("params", "compress/lossy_quality", 0.7));
	}

	if (override_mode == 1) {
		stats.skip("kept in the import settings", p_data.size());
		return p_data;
	}
	if (override_mode >= 2) {
		steps = override_mode - 1; // Half, Quarter, Eighth.
		steps = MIN(steps, 15);
		while (steps > 0 && MAX(info.width >> steps, info.height >> steps) < 1) {
			steps--;
		}
	} else {
		if (_is_excluded(p_source_path)) {
			stats.skip("in the exclude list", p_data.size());
			return p_data;
		}
		if (scope == SCOPE_MIPMAPPED && info.mipmaps == 0) {
			stats.skip(NO_MIPMAPS_REASON, p_data.size());
			return p_data;
		}
		if (info.mipmaps == 0 && nearest_default) {
			stats.skip("no mipmaps, project uses Nearest (pixel art)", p_data.size());
			return p_data;
		}
		steps = _steps_for(info.width, info.height);
	}
	if (steps <= 0) {
		stats.skip("already small enough", p_data.size());
		return p_data;
	}

	// Results that needed decoding are kept, so the next export doesn't have to do it again.
	Vector<uint8_t> out;
	String cache_file;
	if (!cache_dir.is_empty() && info.mipmaps < steps) {
		unsigned char hash[16];
		CryptoCore::md5(p_data.ptr(), p_data.size(), hash);
		String key;
		for (int i = 0; i < 16; i++) {
			key += String::num_int64(hash[i], 16, false).lpad(2, "0");
		}
		key += vformat("_%d_%d_%d_%d_%d", int(p_data.size()), steps, normal_map ? 1 : 0, lossy ? int(quality * 100) : -1, CACHE_VERSION);
		cache_file = cache_dir.path_join(key + ".ctex");
		if (FileAccess::exists(cache_file)) {
			out = FileAccess::get_file_as_bytes(cache_file);
		}
	}
	if (out.is_empty()) {
		String reason;
		bool reencoded = false;
		out = reduce_ctex(p_data, steps, normal_map, lossy, quality, reason, reencoded);
		if (out.is_empty()) {
			stats.skip(reason, p_data.size());
			return p_data;
		}
		if (reencoded && !cache_file.is_empty()) {
			Ref<FileAccess> cf = FileAccess::open(cache_file, FileAccess::WRITE);
			if (cf.is_valid()) {
				cf->store_buffer(out.ptr(), out.size());
			}
		}
	}
	if (out.size() >= p_data.size()) {
		stats.skip("would not get smaller", p_data.size());
		return p_data;
	}

	CtexInfo after;
	read_ctex_info(out, after);
	stats.converted++;
	stats.bytes_before += p_data.size();
	stats.bytes_after += out.size();
	Stats::Item item;
	item.path = p_source_path;
	item.saved = int64_t(p_data.size()) - int64_t(out.size());
	item.from_w = info.width;
	item.from_h = info.height;
	item.to_w = after.width;
	item.to_h = after.height;
	stats.items.push_back(item);
	return out;
}

static String _format_size_scale(int64_t p_bytes) {
	if (p_bytes >= 1024 * 1024) {
		return vformat("%.1f MiB", p_bytes / (1024.0 * 1024.0));
	}
	return vformat("%.1f KiB", p_bytes / 1024.0);
}

void GodotNoaTextureScalePlugin::_export_end() {
	if (!enabled) {
		return;
	}
	enabled = false;

	if (!cache_dir.is_empty()) {
		// Keep the cache below its limit, oldest results go first.
		Ref<DirAccess> da = DirAccess::open(cache_dir);
		if (da.is_valid()) {
			struct Entry {
				String path;
				uint64_t time;
				uint64_t size;
			};
			Vector<Entry> entries;
			uint64_t total = 0;
			for (const String &name : da->get_files()) {
				const String path = cache_dir.path_join(name);
				Ref<FileAccess> fa = FileAccess::open(path, FileAccess::READ);
				const uint64_t size = fa.is_valid() ? fa->get_length() : 0;
				entries.push_back({ path, FileAccess::get_modified_time(path), size });
				total += size;
			}
			if (total > uint64_t(CACHE_LIMIT)) {
				struct OldestFirst {
					bool operator()(const Entry &a, const Entry &b) const { return a.time < b.time; }
				};
				entries.sort_custom<OldestFirst>();
				for (const Entry &e : entries) {
					if (total <= uint64_t(CACHE_LIMIT) * 3 / 4) {
						break;
					}
					da->remove(e.path);
					total -= MIN(total, e.size);
				}
			}
		}
	}

	String report;
	if (stats.converted == 0) {
		report = TTR("No texture was made smaller.");
	} else {
		const int64_t saved = stats.bytes_before - stats.bytes_after;
		report = vformat(TTR("%d textures stored smaller: %s -> %s (%d%% less)."), stats.converted, _format_size_scale(stats.bytes_before), _format_size_scale(stats.bytes_after), int(saved * 100 / MAX(stats.bytes_before, int64_t(1))));
		struct BiggestSaving {
			bool operator()(const Stats::Item &a, const Stats::Item &b) const { return a.saved > b.saved; }
		};
		Vector<Stats::Item> items = stats.items;
		items.sort_custom<BiggestSaving>();
		report += "\n" + TTR("Biggest savings:");
		for (int i = 0; i < MIN(5, items.size()); i++) {
			report += vformat("\n  %s: %dx%d -> %dx%d pixels, %s less", items[i].path, items[i].from_w, items[i].from_h, items[i].to_w, items[i].to_h, _format_size_scale(items[i].saved));
		}
	}
	if (!stats.skipped.is_empty()) {
		report += "\n" + TTR("Left as they were:");
		for (const KeyValue<String, int> &kv : stats.skipped) {
			report += vformat("\n  %d x %s (%s)", kv.value, kv.key, _format_size_scale(stats.skipped_bytes[kv.key]));
		}
	}
	if (scope == SCOPE_MIPMAPPED && stats.skipped_bytes.has(NO_MIPMAPS_REASON) && stats.skipped_bytes[NO_MIPMAPS_REASON] >= 1024 * 1024) {
		report += "\n" + vformat(TTR("Textures without mipmaps (2D, skies, backgrounds) take %s and were not touched. Set the scope to \"All Textures\" to include them."), _format_size_scale(stats.skipped_bytes[NO_MIPMAPS_REASON]));
	}
	Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_valid()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Lower Texture Resolution"), report);
	} else {
		print_line(report);
	}
}
