/**************************************************************************/
/*  godot_noa_vram_compress.cpp                                           */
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

#include "godot_noa_vram_compress.h"

#include "core/io/marshalls.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "scene/resources/compressed_texture.h"

static constexpr int CTEX_HEADER_END = 36;
static constexpr int64_t MAX_SAMPLES = 262144;
static constexpr int MAX_LISTED = 5;

static float _srgb_to_linear(float p_c) {
	return p_c <= 0.04045f ? p_c / 12.92f : Math::pow((p_c + 0.055f) / 1.055f, 2.4f);
}

// CIE L*a*b* (D65) from 8 bit sRGB, with the sRGB decoding done by a table.
struct LabTable {
	float linear[256];
	LabTable() {
		for (int i = 0; i < 256; i++) {
			linear[i] = _srgb_to_linear(i / 255.0f);
		}
	}
	static float f(float t) {
		return t > 0.008856f ? Math::pow(t, 1.0f / 3.0f) : 7.787f * t + 16.0f / 116.0f;
	}
	Vector3 lab(const uint8_t *p_rgb) const {
		const float r = linear[p_rgb[0]];
		const float g = linear[p_rgb[1]];
		const float b = linear[p_rgb[2]];
		const float x = (0.4124f * r + 0.3576f * g + 0.1805f * b) / 0.95047f;
		const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
		const float z = (0.0193f * r + 0.1192f * g + 0.9505f * b) / 1.08883f;
		const float fx = f(x);
		const float fy = f(y);
		const float fz = f(z);
		return Vector3(116.0f * fy - 16.0f, 500.0f * (fx - fy), 200.0f * (fy - fz));
	}
};

// The normal a shader rebuilds from the red and green channel, like it does for every normal map.
static Vector3 _normal_from_rg(const uint8_t *p_rgba) {
	const float x = p_rgba[0] / 127.5f - 1.0f;
	const float y = p_rgba[1] / 127.5f - 1.0f;
	return Vector3(x, y, Math::sqrt(MAX(0.0f, 1.0f - x * x - y * y))).normalized();
}

const char *GodotNoaVramCompressPlugin::error_unit(Kind p_kind) {
	switch (p_kind) {
		case KIND_COLOUR:
			return "dE76";
		case KIND_NORMAL:
			return "degrees";
		case KIND_DATA:
			return "levels of 255";
		case KIND_HDR:
			return "stops";
	}
	return "";
}

GodotNoaVramCompressPlugin::Error GodotNoaVramCompressPlugin::measure(const Ref<Image> &p_original, const Ref<Image> &p_decoded, Kind p_kind) {
	Error result;
	const int w = p_original->get_width();
	const int h = p_original->get_height();
	Ref<Image> a = p_original->duplicate();
	Ref<Image> b = p_decoded->duplicate();
	a->clear_mipmaps();
	b->clear_mipmaps();
	const int64_t count = int64_t(w) * h;
	const int64_t step = MAX(int64_t(1), count / MAX_SAMPLES);
	Vector<float> errors;

	if (p_kind == KIND_HDR) {
		// Relative error in stops, with a floor so that the noise of near black pixels does not count.
		const float floor_value = 1.0f / 64.0f;
		for (int64_t i = 0; i < count; i += step) {
			const Color ca = a->get_pixel(i % w, i / w);
			const Color cb = b->get_pixel(i % w, i / w);
			float worst = 0;
			for (int c = 0; c < 3; c++) {
				const float va = MAX(ca[c], 0.0f) + floor_value;
				const float vb = MAX(cb[c], 0.0f) + floor_value;
				worst = MAX(worst, Math::abs(Math::log(vb / va) / Math::log(2.0f)));
			}
			errors.push_back(worst);
		}
	} else {
		a->convert(Image::FORMAT_RGBA8);
		b->convert(Image::FORMAT_RGBA8);
		const uint8_t *pa = a->get_data().ptr();
		const uint8_t *pb = b->get_data().ptr();
		static const LabTable table;
		for (int64_t i = 0; i < count; i += step) {
			const uint8_t *ra = pa + i * 4;
			const uint8_t *rb = pb + i * 4;
			float e = 0;
			switch (p_kind) {
				case KIND_COLOUR:
					e = (table.lab(ra) - table.lab(rb)).length();
					break;
				case KIND_NORMAL:
					e = Math::rad_to_deg(_normal_from_rg(ra).angle_to(_normal_from_rg(rb)));
					break;
				default:
					e = MAX(MAX(Math::abs(int(ra[0]) - int(rb[0])), Math::abs(int(ra[1]) - int(rb[1]))), Math::abs(int(ra[2]) - int(rb[2])));
					break;
			}
			errors.push_back(e);
		}
	}
	if (errors.is_empty()) {
		return result;
	}
	double sum = 0;
	for (const float e : errors) {
		sum += e;
	}
	result.mean = sum / errors.size();
	errors.sort();
	result.p99 = errors[MIN(errors.size() - 1, int(errors.size() * 0.99))];
	return result;
}

Vector<uint8_t> GodotNoaVramCompressPlugin::compress_ctex(const Vector<uint8_t> &p_data, Kind p_kind, Codec p_codec, float p_limit, Error &r_error, String &r_reason, int64_t &r_vram_before, int64_t &r_vram_after) {
	GodotNoaTextureScalePlugin::CtexInfo info;
	if (!GodotNoaTextureScalePlugin::read_ctex_info(p_data, info)) {
		r_reason = "not a texture file";
		return Vector<uint8_t>();
	}
	{
		// What the picture takes now and as BC7 / BC6H, for the report of what could be saved.
		const Image::Format format = Image::Format(info.format);
		r_vram_before = Image::get_image_data_size(info.width, info.height, format == Image::FORMAT_RGB8 ? Image::FORMAT_RGBA8 : format, info.mipmaps > 0);
		Image::Format estimate = Image::FORMAT_BPTC_RGBA;
		if (p_codec == CODEC_ASTC) {
			estimate = Image::FORMAT_ASTC_4x4;
		} else if (p_codec == CODEC_ETC2) {
			estimate = format == Image::FORMAT_RGB8 ? Image::FORMAT_ETC2_RGB8 : Image::FORMAT_ETC2_RGBA8;
		}
		r_vram_after = Image::get_image_data_size((info.width + 3) & ~3, (info.height + 3) & ~3, estimate, info.mipmaps > 0);
	}
	if (info.width % 4 != 0 || info.height % 4 != 0) {
		// The compressors stretch such a picture to the next multiple of 4, which is more than a compression error.
		r_reason = "size is not a multiple of 4";
		return Vector<uint8_t>();
	}
	Ref<Image> original = GodotNoaGreyTexturesPlugin::decode_ctex(p_data, info, r_reason);
	if (original.is_null()) {
		return Vector<uint8_t>();
	}
	Ref<Image> work = original->duplicate();
	Image::CompressSource source = Image::COMPRESS_SOURCE_GENERIC;
	if (p_kind == KIND_NORMAL) {
		source = Image::COMPRESS_SOURCE_NORMAL;
	} else if (p_kind == KIND_COLOUR) {
		source = Image::COMPRESS_SOURCE_SRGB;
	}
	::Error compress_result = ERR_UNAVAILABLE;
	switch (p_codec) {
		case CODEC_BC:
			compress_result = work->compress(Image::COMPRESS_BPTC, source);
			break;
		case CODEC_ASTC:
			// The maximum quality profile is ASTC 4x4; the automatic one picks other block sizes and, for normal maps, a HDR format.
			compress_result = work->compress(Image::COMPRESS_ASTC, source, Image::COMPRESS_PROFILE_MAX_QUALITY);
			break;
		case CODEC_ETC2:
			compress_result = work->compress(Image::COMPRESS_ETC2, source);
			break;
		default:
			break;
	}
	if (compress_result != OK || !work->is_compressed()) {
		r_reason = "the compressor failed";
		return Vector<uint8_t>();
	}
	Ref<Image> decoded = work->duplicate();
	if (decoded->decompress() != OK) {
		r_reason = "the result can't be checked";
		return Vector<uint8_t>();
	}
	r_vram_before = original->get_data().size();
	if (info.format == Image::FORMAT_RGB8) {
		r_vram_before = r_vram_before / 3 * 4; // The graphics card has no 3 byte format.
	}
	r_vram_after = work->get_data().size();
	r_error = measure(original, decoded, p_kind);
	if (r_error.p99 > p_limit) {
		r_reason = vformat("error above the limit (%.2f > %.2f %s)", r_error.p99, p_limit, error_unit(p_kind));
		return Vector<uint8_t>();
	}

	const Vector<uint8_t> data = work->get_data();
	Vector<uint8_t> out;
	out.resize(CTEX_HEADER_END + 16 + data.size());
	uint8_t *w = out.ptrw();
	memcpy(w, p_data.ptr(), CTEX_HEADER_END); // Keeps the size the texture reports.
	encode_uint32(CompressedTexture2D::DATA_FORMAT_IMAGE, w + 36);
	encode_uint16(work->get_width(), w + 40);
	encode_uint16(work->get_height(), w + 42);
	encode_uint32(work->get_mipmap_count(), w + 44);
	encode_uint32(work->get_format(), w + 48);
	memcpy(w + 52, data.ptr(), data.size());
	return out;
}

void GodotNoaVramCompressPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_ENABLE, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false, true));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::FLOAT, OPTION_COLOUR_LIMIT, PROPERTY_HINT_RANGE, "0.5,50,0.1"), 8.0));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::FLOAT, OPTION_NORMAL_LIMIT, PROPERTY_HINT_RANGE, "0.5,45,0.1"), 8.0));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::FLOAT, OPTION_DATA_LIMIT, PROPERTY_HINT_RANGE, "1,64,1"), 4.0));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::FLOAT, OPTION_HDR_LIMIT, PROPERTY_HINT_RANGE, "0.02,2,0.01"), 0.25));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_EXCLUDE, PROPERTY_HINT_MULTILINE_TEXT), ""));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_MOBILE_FORMAT, PROPERTY_HINT_ENUM, "ASTC 4x4,ETC2"), MOBILE_ASTC));
}

String GodotNoaVramCompressPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_valid() && p_option == OPTION_ENABLE && bool(preset->get(OPTION_ENABLE))) {
		return TTR("Lossless textures of 3D materials and HDR skies are stored VRAM compressed in this export (BC7 / BC6H on desktop, ASTC 4x4 or ETC2 on phones). This is not exact: each texture is measured against the original and kept lossless when its error is above the limit set here. Texture2D.get_image() on a converted texture returns a decompressed image. Compressing takes time (every export, nothing is cached yet).");
	}
	return String();
}

bool GodotNoaVramCompressPlugin::_is_excluded(const String &p_source_path) const {
	for (const String &pattern : exclude) {
		if (p_source_path.matchn(pattern) || p_source_path.matchn("res://" + pattern)) {
			return true;
		}
		if (pattern.ends_with("/") && p_source_path.to_lower().begins_with(pattern.to_lower())) {
			return true;
		}
		if (pattern.begins_with("res://") && !pattern.contains_char('*') && p_source_path.to_lower().begins_with(pattern.to_lower().path_join(""))) {
			return true;
		}
	}
	return false;
}

void GodotNoaVramCompressPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	stats = Stats();
	usage = GodotNoaGreyTexturesPlugin::Usage();
	enabled = false;
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || !bool(preset->get(OPTION_ENABLE))) {
		return;
	}
	enabled = true;
	codec = CODEC_NONE;
	if (p_features.has("s3tc") || p_features.has("bptc")) {
		codec = CODEC_BC;
	} else if (p_features.has("astc") || p_features.has("etc2")) {
		const bool want_etc2 = int(preset->get(OPTION_MOBILE_FORMAT)) == MOBILE_ETC2;
		if (want_etc2 && p_features.has("etc2")) {
			codec = CODEC_ETC2;
		} else if (p_features.has("astc")) {
			codec = CODEC_ASTC;
		} else {
			codec = CODEC_ETC2;
		}
	}
	limits[KIND_COLOUR] = float(preset->get(OPTION_COLOUR_LIMIT));
	limits[KIND_NORMAL] = float(preset->get(OPTION_NORMAL_LIMIT));
	limits[KIND_DATA] = float(preset->get(OPTION_DATA_LIMIT));
	limits[KIND_HDR] = float(preset->get(OPTION_HDR_LIMIT));
	exclude.clear();
	for (const String &part : String(preset->get(OPTION_EXCLUDE)).replace("\n", ",").split(",", false)) {
		const String s = part.strip_edges();
		if (!s.is_empty()) {
			exclude.push_back(s);
		}
	}
	if (codec != CODEC_NONE) {
		GodotNoaGreyTexturesPlugin::scan_project("res://", 0, usage);
	}
}

Vector<uint8_t> GodotNoaVramCompressPlugin::_convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) {
	if (!enabled || codec == CODEC_NONE || p_imported_path.get_extension() != "ctex") {
		return p_data;
	}
	GodotNoaTextureScalePlugin::CtexInfo info;
	if (!GodotNoaTextureScalePlugin::read_ctex_info(p_data, info)) {
		return p_data;
	}
	if (info.data_format != CompressedTexture2D::DATA_FORMAT_IMAGE && info.data_format != CompressedTexture2D::DATA_FORMAT_PNG && info.data_format != CompressedTexture2D::DATA_FORMAT_WEBP) {
		return p_data;
	}
	const Image::Format format = Image::Format(info.format);
	const bool hdr = format == Image::FORMAT_RGBE9995 || format == Image::FORMAT_RGBH || format == Image::FORMAT_RGBF || format == Image::FORMAT_RGBAH || format == Image::FORMAT_RGBAF;
	if (!hdr && format != Image::FORMAT_RGB8 && format != Image::FORMAT_RGBA8) {
		return p_data; // Already VRAM compressed, or one or two channels (left to the exact grey conversion).
	}
	if (_is_excluded(p_source_path)) {
		stats.skipped["in the exclude list"]++;
		return p_data;
	}
	const String ext = p_source_path.get_extension().to_lower();
	if (ext == "svg" || ext == "svgz") {
		return p_data;
	}

	if (hdr && codec != CODEC_BC) {
		stats.skipped["HDR (BC6H only, phones need ASTC HDR)"]++;
		return p_data;
	}
	Kind kind = KIND_HDR;
	String held_reason;
	if (!hdr) {
		if (info.mipmaps == 0) {
			stats.skipped["no mipmaps (2D)"]++;
			return p_data;
		}
		GodotNoaGreyTexturesPlugin::UseKind use = GodotNoaGreyTexturesPlugin::use_kind(usage, p_source_path, held_reason);
		if (use == GodotNoaGreyTexturesPlugin::USE_UNKNOWN && p_import_config.is_valid() && int(p_import_config->get_value("params", "compress/normal_map", 0)) == 1 && held_reason.is_empty()) {
			use = GodotNoaGreyTexturesPlugin::USE_NORMAL;
		}
		switch (use) {
			case GodotNoaGreyTexturesPlugin::USE_COLOUR:
				kind = KIND_COLOUR;
				break;
			case GodotNoaGreyTexturesPlugin::USE_NORMAL:
				kind = KIND_NORMAL;
				break;
			case GodotNoaGreyTexturesPlugin::USE_LINEAR:
				kind = KIND_DATA;
				break;
			default:
				kind = KIND_COLOUR;
				break;
		}
		if (use == GodotNoaGreyTexturesPlugin::USE_UNKNOWN) {
			// Still measured to tell what it would have saved, but never converted: the right kind of error is not known.
			held_reason = "how the project reads it is not known: " + held_reason;
		}
	}

	String reason;
	Error error;
	int64_t vram_before = 0;
	int64_t vram_after = 0;
	Vector<uint8_t> out = compress_ctex(p_data, kind, codec, limits[kind], error, reason, vram_before, vram_after);

	Item item;
	item.path = p_source_path;
	item.width = info.width;
	item.height = info.height;
	item.kind = kind;
	item.file_before = p_data.size();
	item.vram_before = vram_before;
	item.vram_after = vram_after;
	item.limit = limits[kind];
	item.error = error;
	if (out.is_empty()) {
		if (reason.begins_with("error above")) {
			stats.held_back[reason.substr(0, reason.find(" ("))].push_back(item);
		} else if (reason.begins_with("size is not")) {
			stats.held_back["size is not a multiple of 4 (compressing would stretch it; resize the source)"].push_back(item);
		} else {
			stats.skipped[reason]++;
		}
		return p_data;
	}
	item.file_after = out.size();
	if (!held_reason.is_empty()) {
		stats.held_back[held_reason].push_back(item);
		return p_data;
	}
	stats.items.push_back(item);
	return out;
}

static String _format_size_vram(int64_t p_bytes) {
	if (p_bytes >= 1024 * 1024) {
		return vformat("%.2f MiB", p_bytes / (1024.0 * 1024.0));
	}
	return vformat("%.1f KiB", p_bytes / 1024.0);
}

void GodotNoaVramCompressPlugin::_export_end() {
	if (!enabled) {
		return;
	}
	enabled = false;

	String report;
	if (codec == CODEC_NONE) {
		report = TTR("This platform has no texture format this option can write: no texture was compressed.");
	} else if (stats.items.is_empty()) {
		report = TTR("No lossless texture was compressed.");
	} else {
		int64_t file_before = 0;
		int64_t file_after = 0;
		int64_t vram_before = 0;
		int64_t vram_after = 0;
		for (const Item &item : stats.items) {
			file_before += item.file_before;
			file_after += item.file_after;
			vram_before += item.vram_before;
			vram_after += item.vram_after;
		}
		const String codec_name = codec == CODEC_BC ? "BC7/BC6H" : (codec == CODEC_ASTC ? "ASTC 4x4" : "ETC2");
		report = vformat(TTR("%d lossless textures stored VRAM compressed (%s): graphics memory %s -> %s, file size %s -> %s."), stats.items.size(), codec_name, _format_size_vram(vram_before), _format_size_vram(vram_after), _format_size_vram(file_before), _format_size_vram(file_after));
		struct BiggestSaving {
			bool operator()(const Item &a, const Item &b) const { return (a.vram_before - a.vram_after) > (b.vram_before - b.vram_after); }
		};
		Vector<Item> items = stats.items;
		items.sort_custom<BiggestSaving>();
		for (const Item &item : items) {
			report += vformat("\n  %s (%dx%d): graphics memory %s -> %s, file %s -> %s, error %.2f (99%% of pixels, mean %.2f) of limit %.2f %s", item.path, item.width, item.height, _format_size_vram(item.vram_before), _format_size_vram(item.vram_after), _format_size_vram(item.file_before), _format_size_vram(item.file_after), item.error.p99, item.error.mean, item.limit, error_unit(item.kind));
		}
	}
	if (!stats.held_back.is_empty()) {
		report += "\n" + TTR("Kept lossless:");
		for (const KeyValue<String, Vector<Item>> &kv : stats.held_back) {
			int64_t saved = 0;
			for (const Item &item : kv.value) {
				saved += item.vram_before - item.vram_after;
			}
			report += vformat("\n  %d x %s (%s of graphics memory could be saved)", kv.value.size(), kv.key, _format_size_vram(saved));
			for (int i = 0; i < MIN(MAX_LISTED, kv.value.size()); i++) {
				const Item &item = kv.value[i];
				report += "\n    " + item.path;
				if (item.error.p99 > 0) {
					report += vformat(" (error %.2f %s)", item.error.p99, error_unit(item.kind));
				}
			}
			if (kv.value.size() > MAX_LISTED) {
				report += "\n    " + vformat(TTR("... and %d more."), kv.value.size() - MAX_LISTED);
			}
		}
	}
	if (!stats.skipped.is_empty()) {
		report += "\n" + TTR("Left as they were:");
		for (const KeyValue<String, int> &kv : stats.skipped) {
			report += vformat("\n  %d x %s", kv.value, kv.key);
		}
	}
	Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_valid()) {
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Compress Lossless Textures"), report);
	} else {
		print_line(report);
	}
}
