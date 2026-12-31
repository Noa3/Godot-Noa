/**************************************************************************/
/*  godot_noa_grey_textures.cpp                                           */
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

#include "godot_noa_grey_textures.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/marshalls.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/export/godot_noa_texture_scale.h"
#include "scene/resources/compressed_texture.h"

// Start of the pixel data in a .ctex, and where the Image::Format sits (see godot_noa_texture_scale.cpp).
static constexpr int CTEX_DATA_START = 52;
static constexpr int CTEX_FORMAT_AT = 48;
static constexpr int64_t MAX_SCANNED_FILE = 16 * 1024 * 1024;
static constexpr int MAX_REPORTED = 25;

GodotNoaGreyTexturesPlugin::UseKind GodotNoaGreyTexturesPlugin::slot_kind(const String &p_material_type, const String &p_property) {
	if (p_material_type != "StandardMaterial3D" && p_material_type != "ORMMaterial3D") {
		return USE_UNKNOWN;
	}
	// Not listed: the packed ORM texture, the bent normal map, the detail normal map, the transmittance and backlight maps.
	static const char *linear_slots[] = {
		"metallic_texture",
		"roughness_texture",
		"ao_texture",
		"heightmap_texture",
		"rim_texture",
		"clearcoat_texture",
		"anisotropy_flowmap",
		"subsurf_scatter_texture",
		"refraction_texture",
		"detail_mask",
		nullptr,
	};
	for (int i = 0; linear_slots[i]; i++) {
		if (p_property == linear_slots[i]) {
			return USE_LINEAR;
		}
	}
	if (p_property == "normal_texture") {
		return USE_NORMAL;
	}
	if (p_property == "albedo_texture" || p_property == "emission_texture" || p_property == "detail_albedo") {
		return USE_COLOUR;
	}
	return USE_UNKNOWN;
}

bool GodotNoaGreyTexturesPlugin::is_linear_slot(const String &p_material_type, const String &p_property) {
	return slot_kind(p_material_type, p_property) == USE_LINEAR;
}

// The value of key="..." in a section header like [ext_resource type="Texture2D" path="res://a.png" id="1"].
static String _attribute(const String &p_header, const String &p_key) {
	const String needle = " " + p_key + "=\"";
	const int at = p_header.find(needle);
	if (at < 0) {
		return String();
	}
	const int start = at + needle.length();
	const int end = p_header.find_char('"', start);
	return end < 0 ? String() : p_header.substr(start, end - start);
}

void GodotNoaGreyTexturesPlugin::scan_text_resource(const String &p_text, Usage &r_usage) {
	HashMap<String, String> ids;
	String file_type;
	String section_type;
	const String marker = "ExtResource(\"";

	for (const String &raw : p_text.split("\n")) {
		const String line = raw.strip_edges();
		if (line.begins_with("[")) {
			if (line.begins_with("[gd_resource") || line.begins_with("[gd_scene")) {
				file_type = _attribute(line, "type");
				section_type = String();
			} else if (line.begins_with("[ext_resource")) {
				String path = _attribute(line, "path");
				if (path.is_empty()) {
					const String uid = _attribute(line, "uid");
					if (!uid.is_empty()) {
						const ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(uid);
						if (ResourceUID::get_singleton()->has_id(id)) {
							path = ResourceUID::get_singleton()->get_id_path(id);
						}
					}
				}
				ids[_attribute(line, "id")] = path;
			} else if (line.begins_with("[sub_resource")) {
				section_type = _attribute(line, "type");
			} else if (line.begins_with("[resource]")) {
				section_type = file_type;
			} else {
				section_type = String(); // A node or a connection: a texture set there is not a material slot.
			}
			continue;
		}

		int from = 0;
		int count = 0;
		while (true) {
			const int at = line.find(marker, from);
			if (at < 0) {
				break;
			}
			count++;
			const int start = at + marker.length();
			const int end = line.find_char('"', start);
			if (end < 0) {
				break;
			}
			const String id = line.substr(start, end - start);
			from = end;
			if (!ids.has(id) || ids[id].is_empty()) {
				continue;
			}
			// "property = ExtResource("id")" and nothing else on the line is an assignment to a slot.
			UseKind kind = USE_UNKNOWN;
			if (count == 1 && line.ends_with(marker + id + "\")")) {
				const int eq = line.find(" = ");
				if (eq > 0 && eq + 3 == at) {
					kind = slot_kind(section_type, line.substr(0, eq));
				}
			}
			switch (kind) {
				case USE_LINEAR:
					r_usage.linear.insert(ids[id]);
					break;
				case USE_NORMAL:
					r_usage.normal.insert(ids[id]);
					break;
				case USE_COLOUR:
					r_usage.colour.insert(ids[id]);
					break;
				default:
					r_usage.other.insert(ids[id]);
					break;
			}
		}
	}
}

static bool _mentions_folder(const String &p_text, const String &p_folder) {
	// A script that builds a path ends a string with the folder: "res://textures/" + name.
	const String bare = p_folder.trim_suffix("/");
	return p_text.contains(p_folder + "\"") || p_text.contains(p_folder + "'") || p_text.contains(bare + "\"") || p_text.contains(bare + "'");
}

GodotNoaGreyTexturesPlugin::UseKind GodotNoaGreyTexturesPlugin::use_kind(const Usage &p_usage, const String &p_path, String &r_reason) {
	const bool linear = p_usage.linear.has(p_path);
	const bool normal = p_usage.normal.has(p_path);
	const bool colour = p_usage.colour.has(p_path);
	if (!linear && !normal && !colour) {
		r_reason = p_usage.other.has(p_path) ? "used by a node, shader or imported model, not by a material slot" : "not assigned to a material slot in a text resource";
		return USE_UNKNOWN;
	}
	if (p_usage.other.has(p_path)) {
		r_reason = "also used by a node, shader or imported model";
		return USE_UNKNOWN;
	}
	if (int(linear) + int(normal) + int(colour) > 1) {
		r_reason = "used both as colour and as data";
		return USE_UNKNOWN;
	}
	if (p_usage.loose_text.contains(p_path) || p_usage.loose_text.contains(p_path.get_file())) {
		r_reason = "named in a script or other text file";
		return USE_UNKNOWN;
	}
	String folder = p_path.get_base_dir();
	while (folder.length() > String("res://").length()) {
		if (_mentions_folder(p_usage.loose_text, folder.path_join(""))) {
			r_reason = "its folder is built in a script";
			return USE_UNKNOWN;
		}
		folder = folder.get_base_dir();
	}
	return linear ? USE_LINEAR : (normal ? USE_NORMAL : USE_COLOUR);
}

bool GodotNoaGreyTexturesPlugin::is_only_linear(const Usage &p_usage, const String &p_path) {
	String reason;
	return use_kind(p_usage, p_path, reason) == USE_LINEAR;
}

static int64_t _chain_bytes(int p_width, int p_height, int p_levels, int p_bytes_per_pixel) {
	int64_t total = 0;
	int w = p_width;
	int h = p_height;
	for (int i = 0; i < p_levels; i++) {
		total += int64_t(w) * h * p_bytes_per_pixel;
		w = MAX(w >> 1, 1);
		h = MAX(h >> 1, 1);
	}
	return total;
}

// p_pixels holds p_channels bytes per pixel (3 or 4). Returns false when the colour channels ever differ.
static bool _is_grey(const uint8_t *p_pixels, int64_t p_count, int p_channels, bool &r_alpha_used) {
	for (int64_t i = 0; i < p_count; i++) {
		const uint8_t *p = p_pixels + i * p_channels;
		if (p[0] != p[1] || p[0] != p[2]) {
			return false;
		}
		if (p_channels == 4 && p[3] != 255) {
			r_alpha_used = true;
		}
	}
	return true;
}

Ref<Image> GodotNoaGreyTexturesPlugin::decode_ctex(const Vector<uint8_t> &p_data, const GodotNoaTextureScalePlugin::CtexInfo &p_info, String &r_reason) {
	const Image::Format format = Image::Format(p_info.format);
	const int levels = p_info.mipmaps + 1;
	if (Image::is_format_compressed(format)) {
		r_reason = "already VRAM compressed";
		return Ref<Image>();
	}
	if (p_info.data_format == CompressedTexture2D::DATA_FORMAT_IMAGE) {
		const int64_t size = Image::get_image_data_size(p_info.width, p_info.height, format, p_info.mipmaps > 0);
		if (CTEX_DATA_START + size > p_data.size()) {
			r_reason = "damaged file";
			return Ref<Image>();
		}
		Vector<uint8_t> raw;
		raw.resize(size);
		memcpy(raw.ptrw(), p_data.ptr() + CTEX_DATA_START, size);
		Ref<Image> img = Image::create_from_data(p_info.width, p_info.height, p_info.mipmaps > 0, format, raw);
		if (img.is_null() || img->is_empty()) {
			r_reason = "can't read the picture";
			return Ref<Image>();
		}
		return img;
	}
	if (p_info.data_format != CompressedTexture2D::DATA_FORMAT_PNG && p_info.data_format != CompressedTexture2D::DATA_FORMAT_WEBP) {
		r_reason = "not a lossless texture";
		return Ref<Image>();
	}
	// One picture per level, stored one after the other; the loader joins them like this.
	Vector<uint8_t> joined;
	int64_t at = CTEX_DATA_START;
	for (int i = 0; i < levels; i++) {
		if (at + 4 > p_data.size()) {
			r_reason = "damaged file";
			return Ref<Image>();
		}
		const int64_t size = decode_uint32(p_data.ptr() + at);
		if (at + 4 + size > p_data.size()) {
			r_reason = "damaged file";
			return Ref<Image>();
		}
		Vector<uint8_t> blob;
		blob.resize(size);
		memcpy(blob.ptrw(), p_data.ptr() + at + 4, size);
		at += 4 + size;
		Ref<Image> img;
		if (p_info.data_format == CompressedTexture2D::DATA_FORMAT_PNG && Image::png_unpacker) {
			img = Image::png_unpacker(blob);
		} else if (p_info.data_format == CompressedTexture2D::DATA_FORMAT_WEBP && Image::webp_unpacker) {
			img = Image::webp_unpacker(blob);
		}
		if (img.is_null() || img->is_empty() || img->is_compressed()) {
			r_reason = "can't read the picture";
			return Ref<Image>();
		}
		// What the texture loader does with it.
		if (img->get_format() != format) {
			img->convert(format);
		}
		joined.append_array(img->get_data());
	}
	Ref<Image> result = Image::create_from_data(p_info.width, p_info.height, p_info.mipmaps > 0, format, joined);
	if (result.is_null() || result->is_empty()) {
		r_reason = "can't read the picture";
		return Ref<Image>();
	}
	return result;
}

Vector<uint8_t> GodotNoaGreyTexturesPlugin::convert_ctex(const Vector<uint8_t> &p_data, String &r_reason, int64_t &r_vram_before, int64_t &r_vram_after) {
	GodotNoaTextureScalePlugin::CtexInfo info;
	if (!GodotNoaTextureScalePlugin::read_ctex_info(p_data, info)) {
		r_reason = "not a texture file";
		return Vector<uint8_t>();
	}
	const Image::Format format = Image::Format(info.format);
	if (format != Image::FORMAT_RGB8 && format != Image::FORMAT_RGBA8) {
		r_reason = "not RGB or RGBA";
		return Vector<uint8_t>();
	}
	const int channels = format == Image::FORMAT_RGB8 ? 3 : 4;
	const int levels = info.mipmaps + 1;

	// Every level, in the format the texture is loaded in.
	Ref<Image> img = decode_ctex(p_data, info, r_reason);
	if (img.is_null()) {
		return Vector<uint8_t>();
	}
	const Vector<uint8_t> original = img->get_data();
	bool alpha_used = false;
	if (!_is_grey(original.ptr(), original.size() / channels, channels, alpha_used)) {
		r_reason = "colour channels differ";
		return Vector<uint8_t>();
	}
	const Image::Format target = alpha_used ? Image::FORMAT_LA8 : Image::FORMAT_L8;

	// Prove it: converting back to the original format must give back every byte.
	Ref<Image> small = img->duplicate();
	small->convert(target);
	Ref<Image> back = small->duplicate();
	back->convert(format);
	if (back->get_data() != original) {
		r_reason = "would not be bit-identical";
		return Vector<uint8_t>();
	}

	Vector<uint8_t> out;
	if (info.data_format == CompressedTexture2D::DATA_FORMAT_IMAGE) {
		const Vector<uint8_t> raw = small->get_data();
		out.resize(CTEX_DATA_START + raw.size());
		memcpy(out.ptrw(), p_data.ptr(), CTEX_DATA_START);
		memcpy(out.ptrw() + CTEX_DATA_START, raw.ptr(), raw.size());
	} else {
		// The picture inside is read back as the format in the header, so only the header changes.
		out = p_data;
	}
	encode_uint32(target, out.ptrw() + CTEX_FORMAT_AT);

	r_vram_before = _chain_bytes(info.width, info.height, levels, 4); // The graphics card has no 3 byte format.
	r_vram_after = _chain_bytes(info.width, info.height, levels, target == Image::FORMAT_L8 ? 1 : 2);
	return out;
}

void GodotNoaGreyTexturesPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_ENABLE, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), false, true));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_EXCLUDE, PROPERTY_HINT_MULTILINE_TEXT), ""));
}

String GodotNoaGreyTexturesPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_valid() && p_option == OPTION_ENABLE && bool(preset->get(OPTION_ENABLE))) {
		return TTR("Grey textures that materials read as linear data (roughness, ambient occlusion, ...) are stored as one channel in this export, which is bit-identical on screen and needs a quarter of the graphics memory. Texture2D.get_image() on such a texture returns a Luminance (L8) image instead of RGB8. Use the exclude list to keep single files.");
	}
	return String();
}

void GodotNoaGreyTexturesPlugin::scan_project(const String &p_dir, int p_depth, Usage &r_usage) {
	if (p_depth > 32) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	Vector<String> dirs;
	Vector<String> files;
	da->list_dir_begin();
	for (String name = da->get_next(); !name.is_empty(); name = da->get_next()) {
		if (name.begins_with(".")) {
			continue;
		}
		if (da->current_is_dir()) {
			dirs.push_back(p_dir.path_join(name));
		} else {
			files.push_back(p_dir.path_join(name));
		}
	}
	da->list_dir_end();

	static const char *loose_extensions[] = { "gd", "cs", "gdshader", "gdshaderinc", "shader", "cfg", "json", "txt", "csv", "godot", "xml", nullptr };
	static const char *text_resource_extensions[] = { "tres", "tscn", "material", nullptr };
	static const char *not_scanned_importers[] = { "texture", "texture_atlas", "texture_3d", "texture_array", "cubemap_texture", "cubemap_array_texture", "wav", "oggvorbisstr", "mp3", "csv_translation", "font_data_dynamic", "font_data_image", "bitmap", "image", "skip", "keep", nullptr };
	auto in_list = [](const char *const *p_list, const String &p_value) {
		for (int i = 0; p_list[i]; i++) {
			if (p_value == p_list[i]) {
				return true;
			}
		}
		return false;
	};
	auto add_dependencies = [&](const String &p_path) {
		List<String> deps;
		ResourceLoader::get_dependencies(p_path, &deps);
		for (const String &dep : deps) {
			String path = dep.contains("::") ? dep.get_slice("::", dep.get_slice_count("::") - 1) : dep;
			if (path.begins_with("uid://")) {
				const ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(path);
				path = ResourceUID::get_singleton()->has_id(id) ? ResourceUID::get_singleton()->get_id_path(id) : String();
			}
			if (!path.is_empty()) {
				r_usage.other.insert(path);
			}
		}
	};

	for (const String &file : files) {
		const String ext = file.get_extension().to_lower();
		if (ext == "import") {
			const String text = FileAccess::get_file_as_string(file);
			const String importer = _attribute(" " + text.replace("\n", " \n "), "importer");
			if (!importer.is_empty() && !in_list(not_scanned_importers, importer)) {
				add_dependencies(file.trim_suffix(".import"));
			}
			continue;
		}
		if (in_list(text_resource_extensions, ext)) {
			const String text = FileAccess::get_file_as_string(file);
			if (text.begins_with("[gd_")) {
				scan_text_resource(text, r_usage);
			} else {
				add_dependencies(file);
			}
			continue;
		}
		if (ext == "scn" || ext == "res") {
			add_dependencies(file);
			continue;
		}
		if (in_list(loose_extensions, ext)) {
			Ref<FileAccess> f = FileAccess::open(file, FileAccess::READ);
			if (f.is_valid() && int64_t(f->get_length()) <= MAX_SCANNED_FILE) {
				r_usage.loose_text += f->get_as_text() + "\n";
			}
		}
	}
	for (const String &dir : dirs) {
		scan_project(dir, p_depth + 1, r_usage);
	}
}

static Vector<String> _split_patterns_grey(const String &p_text) {
	Vector<String> result;
	for (const String &part : p_text.replace("\n", ",").split(",", false)) {
		const String s = part.strip_edges();
		if (!s.is_empty()) {
			result.push_back(s);
		}
	}
	return result;
}

bool GodotNoaGreyTexturesPlugin::_is_excluded(const String &p_source_path) const {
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

void GodotNoaGreyTexturesPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	stats = Stats();
	usage = Usage();
	enabled = false;
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || !bool(preset->get(OPTION_ENABLE))) {
		return;
	}
	enabled = true;
	exclude = _split_patterns_grey(String(preset->get(OPTION_EXCLUDE)));
	scan_project("res://", 0, usage);
}

Vector<uint8_t> GodotNoaGreyTexturesPlugin::_convert_imported_file(const String &p_source_path, const String &p_imported_path, const Ref<ConfigFile> &p_import_config, const Vector<uint8_t> &p_data, const HashSet<String> &p_features) {
	if (!enabled || p_imported_path.get_extension() != "ctex") {
		return p_data;
	}
	GodotNoaTextureScalePlugin::CtexInfo info;
	if (!GodotNoaTextureScalePlugin::read_ctex_info(p_data, info) || (info.format != Image::FORMAT_RGB8 && info.format != Image::FORMAT_RGBA8)) {
		return p_data;
	}
	if (info.data_format != CompressedTexture2D::DATA_FORMAT_IMAGE && info.data_format != CompressedTexture2D::DATA_FORMAT_PNG && info.data_format != CompressedTexture2D::DATA_FORMAT_WEBP) {
		return p_data;
	}
	if (p_import_config.is_valid() && int(p_import_config->get_value("params", "compress/normal_map", 0)) == 1) {
		return p_data;
	}
	if (_is_excluded(p_source_path)) {
		stats.skipped["in the exclude list"]++;
		return p_data;
	}
	String held_back_reason;
	const UseKind kind = use_kind(usage, p_source_path, held_back_reason);
	if (kind == USE_COLOUR) {
		held_back_reason = "read as a colour (sRGB) by a material";
	} else if (kind == USE_NORMAL) {
		held_back_reason = "used as a normal map";
	}

	String reason;
	int64_t vram_before = 0;
	int64_t vram_after = 0;
	Vector<uint8_t> out = convert_ctex(p_data, reason, vram_before, vram_after);
	if (out.is_empty()) {
		// Not grey (or not readable): nothing to gain, nothing to report.
		stats.skipped[reason]++;
		return p_data;
	}
	if (kind != USE_LINEAR) {
		// It is grey, but not known to be read as linear data: leave it, and tell what it would have saved.
		Item held;
		held.path = p_source_path;
		held.width = info.width;
		held.height = info.height;
		held.file_before = held.file_after = p_data.size();
		held.vram_before = vram_before;
		held.vram_after = vram_after;
		stats.held_back[held_back_reason].push_back(held);
		return p_data;
	}
	Item item;
	item.path = p_source_path;
	item.width = info.width;
	item.height = info.height;
	item.file_before = p_data.size();
	item.file_after = out.size();
	item.vram_before = vram_before;
	item.vram_after = vram_after;
	stats.items.push_back(item);
	return out;
}

static String _format_size_grey(int64_t p_bytes) {
	if (p_bytes >= 1024 * 1024) {
		return vformat("%.2f MiB", p_bytes / (1024.0 * 1024.0));
	}
	return vformat("%.1f KiB", p_bytes / 1024.0);
}

void GodotNoaGreyTexturesPlugin::_export_end() {
	if (!enabled) {
		return;
	}
	enabled = false;

	String report;
	if (stats.items.is_empty()) {
		report = TTR("No grey texture was converted.");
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
		report = vformat(TTR("%d grey textures stored as one channel: graphics memory %s -> %s, file size %s -> %s. The picture on screen is identical (error 0)."), stats.items.size(), _format_size_grey(vram_before), _format_size_grey(vram_after), _format_size_grey(file_before), _format_size_grey(file_after));
		struct BiggestSaving {
			bool operator()(const Item &a, const Item &b) const { return (a.vram_before - a.vram_after) > (b.vram_before - b.vram_after); }
		};
		Vector<Item> items = stats.items;
		items.sort_custom<BiggestSaving>();
		for (int i = 0; i < MIN(MAX_REPORTED, items.size()); i++) {
			const Item &item = items[i];
			report += vformat("\n  %s (%dx%d): graphics memory %s -> %s, file %s -> %s, error 0", item.path, item.width, item.height, _format_size_grey(item.vram_before), _format_size_grey(item.vram_after), _format_size_grey(item.file_before), _format_size_grey(item.file_after));
		}
		if (items.size() > MAX_REPORTED) {
			report += "\n  " + vformat(TTR("... and %d more."), items.size() - MAX_REPORTED);
		}
	}
	if (!stats.held_back.is_empty()) {
		report += "\n" + TTR("Grey textures left as they were (they could be stored as one channel if the project read them as linear data):");
		for (const KeyValue<String, Vector<Item>> &kv : stats.held_back) {
			int64_t saved = 0;
			for (const Item &item : kv.value) {
				saved += item.vram_before - item.vram_after;
			}
			report += vformat("\n  %d x %s (%s of graphics memory)", kv.value.size(), kv.key, _format_size_grey(saved));
			for (int i = 0; i < MIN(5, kv.value.size()); i++) {
				report += "\n    " + kv.value[i].path;
			}
			if (kv.value.size() > 5) {
				report += "\n    " + vformat(TTR("... and %d more."), kv.value.size() - 5);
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
		platform->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Convert Grey Textures"), report);
	} else {
		print_line(report);
	}
}
