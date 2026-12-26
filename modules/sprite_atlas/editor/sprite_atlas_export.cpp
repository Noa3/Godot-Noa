/**************************************************************************/
/*  sprite_atlas_export.cpp                                               */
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

#ifdef TOOLS_ENABLED

#include "sprite_atlas_export.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "editor/import/resource_importer_texture.h"
#include "scene/resources/compressed_texture.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/sprite_frames.h"

static const char *SETTING_ENABLED = "rendering/2d/sprite_atlas/enabled";
static const char *SETTING_MAX_TEXTURE = "rendering/2d/sprite_atlas/max_texture_size";
static const char *SETTING_MAX_ATLAS = "rendering/2d/sprite_atlas/max_atlas_size";
static const char *SETTING_EXCLUDE = "rendering/2d/sprite_atlas/exclude";

static const char *TEMP_FILE = "user://.sprite_atlas_tmp";

void SpriteAtlasExportPlugin::register_settings() {
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, SETTING_ENABLED), false);
	GLOBAL_DEF(PropertyInfo(Variant::INT, SETTING_MAX_TEXTURE, PROPERTY_HINT_RANGE, "16,2048,1,suffix:px"), 512);
	GLOBAL_DEF(PropertyInfo(Variant::INT, SETTING_MAX_ATLAS, PROPERTY_HINT_RANGE, "256,8192,1,suffix:px"), 2048);
	GLOBAL_DEF(PropertyInfo(Variant::PACKED_STRING_ARRAY, SETTING_EXCLUDE), PackedStringArray());
}

void SpriteAtlasExportPlugin::_reset() {
	active = false;
	report_path = String();
	uses.clear();
	script_refs.clear();
	left_out.clear();
	placements.clear();
	images.clear();
	pages.clear();
	pages_added.clear();
	notes.clear();
	excludes.clear();
}

void SpriteAtlasExportPlugin::_scan_directory(const String &p_dir, Vector<String> &r_scenes, Vector<String> &r_resources, Vector<String> &r_texts) {
	Ref<DirAccess> dir = DirAccess::open(p_dir);
	if (dir.is_null()) {
		return;
	}
	dir->list_dir_begin();
	String name = dir->get_next();
	while (!name.is_empty()) {
		if (name != "." && name != "..") {
			const String path = p_dir.path_join(name);
			if (dir->current_is_dir()) {
				if (!name.begins_with(".") && !FileAccess::exists(path.path_join(".gdignore"))) {
					_scan_directory(path, r_scenes, r_resources, r_texts);
				}
			} else {
				const String ext = name.get_extension().to_lower();
				if (ext == "tscn" || ext == "scn") {
					r_scenes.push_back(path);
				} else if (ext == "tres" || ext == "res") {
					r_resources.push_back(path);
				} else if (ext == "gd" || ext == "cs" || ext == "gdshader" || ext == "gdshaderinc" || ext == "shader") {
					r_texts.push_back(path);
				}
			}
		}
		name = dir->get_next();
	}
	dir->list_dir_end();
}

void SpriteAtlasExportPlugin::_collect_script_refs(const String &p_text) {
	int from = 0;
	while (true) {
		const int start = p_text.find("res://", from);
		if (start < 0) {
			break;
		}
		int end = start + 6;
		while (end < p_text.length()) {
			const char32_t c = p_text[end];
			if (c == '"' || c == '\'' || c == ')' || c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == ',' || c == ';' || c == ']') {
				break;
			}
			end++;
		}
		script_refs.insert(p_text.substr(start, end - start));
		from = end;
	}
}

void SpriteAtlasExportPlugin::_note_texture(const String &p_path, const Context &p_context) {
	Use &use = uses[p_path];
	if (!p_context.safe) {
		use.unsafe = true;
		if (use.reason.is_empty()) {
			use.reason = p_context.reason + (p_context.scene.is_empty() ? String() : vformat(" (%s)", p_context.scene));
		}
		return;
	}
	use.scenes.insert(p_context.scene);
}

void SpriteAtlasExportPlugin::_visit_value(const Variant &p_value, const Context &p_context, HashSet<ObjectID> &r_seen, int p_depth) {
	if (p_depth > 8) {
		return;
	}
	switch (p_value.get_type()) {
		case Variant::OBJECT: {
			Ref<Resource> res = p_value;
			if (res.is_null() || Object::cast_to<Script>(res.ptr())) {
				return;
			}
			const String path = res->get_path();
			const bool external = !path.is_empty() && !path.contains("::");
			Ref<CompressedTexture2D> plain = res;
			if (plain.is_valid() && external) {
				_note_texture(path, p_context);
				return;
			}
			if (r_seen.has(res->get_instance_id())) {
				return;
			}
			r_seen.insert(res->get_instance_id());

			Context inner = p_context;
			if (!(Object::cast_to<SpriteFrames>(res.ptr()) && p_context.safe)) {
				inner.safe = false;
				inner.reason = vformat("part of %s%s", res->get_class(), external ? " " + path : String());
			}
			List<PropertyInfo> props;
			res->get_property_list(&props);
			for (const PropertyInfo &pi : props) {
				if (!(pi.usage & PROPERTY_USAGE_STORAGE)) {
					continue;
				}
				if (pi.type == Variant::OBJECT || pi.type == Variant::ARRAY || pi.type == Variant::DICTIONARY || pi.type == Variant::NIL) {
					_visit_value(res->get(pi.name), inner, r_seen, p_depth + 1);
				}
			}
		} break;
		case Variant::ARRAY: {
			Array arr = p_value;
			for (int i = 0; i < arr.size(); i++) {
				_visit_value(arr[i], p_context, r_seen, p_depth + 1);
			}
		} break;
		case Variant::DICTIONARY: {
			Dictionary dict = p_value;
			for (const KeyValue<Variant, Variant> &kv : dict) {
				_visit_value(kv.key, p_context, r_seen, p_depth + 1);
				_visit_value(kv.value, p_context, r_seen, p_depth + 1);
			}
		} break;
		default:
			break;
	}
}

void SpriteAtlasExportPlugin::_visit_scene(const String &p_path) {
	Ref<PackedScene> scene = ResourceLoader::load(p_path);
	if (scene.is_null()) {
		return;
	}
	Ref<SceneState> state = scene->get_state();
	HashSet<ObjectID> seen;
	for (int i = 0; i < state->get_node_count(); i++) {
		const String type = state->get_node_type(i);
		const bool is_instance = state->get_node_instance(i).is_valid();

		HashMap<StringName, Variant> props;
		for (int j = 0; j < state->get_node_property_count(i); j++) {
			props[state->get_node_property_name(i, j)] = state->get_node_property_value(i, j);
		}

		// Things on the node itself that stop an atlas region from working.
		String node_blocker;
		if (props.has("material") && props["material"].get_type() == Variant::OBJECT && (Object *)props["material"] != nullptr) {
			node_blocker = "a material (shader) on the node";
		} else if (props.has("use_parent_material") && bool(props["use_parent_material"])) {
			node_blocker = "a parent's material";
		} else if (props.has("texture_repeat") && int(props["texture_repeat"]) > 1) {
			node_blocker = "texture repeat";
		} else if (type == "TextureRect" && props.has("stretch_mode") && int(props["stretch_mode"]) == 1) {
			node_blocker = "a tiled TextureRect";
		}

		for (const KeyValue<StringName, Variant> &kv : props) {
			Context ctx;
			ctx.scene = p_path;
			const bool known_property = (!is_instance && ((ClassDB::is_parent_class(type, "Sprite2D") && kv.key == "texture") || (ClassDB::is_parent_class(type, "TextureRect") && kv.key == "texture") || (ClassDB::is_parent_class(type, "AnimatedSprite2D") && kv.key == "sprite_frames")));
			if (known_property && node_blocker.is_empty()) {
				ctx.safe = true;
			} else {
				ctx.safe = false;
				if (is_instance) {
					ctx.reason = vformat("changed on an instanced scene (%s)", kv.key);
				} else if (known_property) {
					ctx.reason = vformat("%s with %s", type, node_blocker);
				} else {
					ctx.reason = vformat("used by %s.%s", type.is_empty() ? String("a node") : type, kv.key);
				}
			}
			_visit_value(kv.value, ctx, seen, 0);
		}
	}
}

bool SpriteAtlasExportPlugin::_is_excluded(const String &p_path) const {
	for (const String &entry : excludes) {
		if (entry.is_empty()) {
			continue;
		}
		if (entry.ends_with("/")) {
			if (p_path.begins_with(entry)) {
				return true;
			}
		} else if (p_path == entry || p_path.match(entry)) {
			return true;
		}
	}
	return false;
}

// Reads the imported image of a texture. Returns an empty string on success, else the reason it can't be packed.
String SpriteAtlasExportPlugin::_load_candidate(const String &p_path, Ref<Image> &r_image) const {
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	if (cfg->load(p_path + ".import") != OK) {
		return "no import file";
	}
	if (String(cfg->get_value("remap", "importer", "")) != "texture") {
		return "not an imported texture";
	}
	Vector<String> keys = cfg->get_section_keys("remap");
	for (const String &key : keys) {
		if (key.begins_with("path.")) {
			return "compressed per platform (VRAM)";
		}
	}
	const int mode = cfg->get_value("params", "compress/mode", 0);
	if (mode != 0) {
		return "import mode is not Lossless (VRAM or lossy textures keep their format)";
	}
	if (bool(cfg->get_value("params", "mipmaps/generate", false))) {
		return "has mipmaps";
	}
	const String ctex = cfg->get_value("remap", "path", "");
	Ref<FileAccess> f = FileAccess::open(ctex, FileAccess::READ);
	if (f.is_null()) {
		return "imported file missing";
	}
	uint8_t head[4];
	f->get_buffer(head, 4);
	if (head[0] != 'G' || head[1] != 'S' || head[2] != 'T' || head[3] != '2') {
		return "unknown texture format";
	}
	f->get_32(); // Version.
	f->get_32(); // Width.
	f->get_32(); // Height.
	f->get_32(); // Flags.
	f->get_32(); // Mipmap limit.
	f->get_32();
	f->get_32();
	f->get_32();
	Ref<Image> image = CompressedTexture2D::load_image_from_file(f);
	if (image.is_null() || image->is_empty()) {
		return "could not read the image";
	}
	if (image->is_compressed() || image->has_mipmaps()) {
		return "compressed or has mipmaps";
	}
	if (image->get_width() > max_texture_size || image->get_height() > max_texture_size) {
		return vformat("larger than %d px", max_texture_size);
	}
	const Image::Format format = image->get_format();
	if (format != Image::FORMAT_RGBA8 && format != Image::FORMAT_RGB8 && format != Image::FORMAT_L8 && format != Image::FORMAT_LA8) {
		return "unusual pixel format";
	}
	if (format != Image::FORMAT_RGBA8) {
		image->convert(Image::FORMAT_RGBA8);
	}
	r_image = image;
	return String();
}

void SpriteAtlasExportPlugin::_plan() {
	// 1. Which textures can be packed at all.
	Vector<String> candidates;
	for (const KeyValue<String, Use> &kv : uses) {
		const String &path = kv.key;
		if (kv.value.unsafe) {
			left_out[path] = kv.value.reason;
			continue;
		}
		if (kv.value.scenes.is_empty()) {
			continue;
		}
		if (script_refs.has(path)) {
			left_out[path] = "named in a script or in the project settings";
			continue;
		}
		if (_is_excluded(path)) {
			left_out[path] = "on the exclude list";
			continue;
		}
		Ref<Image> image;
		const String why = _load_candidate(path, image);
		if (!why.is_empty()) {
			left_out[path] = why;
			continue;
		}
		images[path] = image;
		candidates.push_back(path);
	}
	candidates.sort();

	// 2. Textures that are drawn in the same scene go into the same atlas where possible:
	// the scene with the most candidates claims its textures first.
	HashMap<String, int> scene_counts;
	for (const String &path : candidates) {
		for (const String &scene : uses[path].scenes) {
			scene_counts[scene]++;
		}
	}
	Vector<String> scene_order;
	for (const KeyValue<String, int> &kv : scene_counts) {
		scene_order.push_back(kv.key);
	}
	struct CountCompare {
		const HashMap<String, int> *counts;
		bool operator()(const String &a, const String &b) const {
			const int ca = counts->get(a);
			const int cb = counts->get(b);
			return ca == cb ? a < b : ca > cb;
		}
	};
	CountCompare compare;
	compare.counts = &scene_counts;
	scene_order.sort_custom<CountCompare>(compare);
	HashSet<String> assigned;
	HashMap<String, Vector<String>> groups;
	for (const String &scene : scene_order) {
		for (const String &path : candidates) {
			if (!assigned.has(path) && uses[path].scenes.has(scene)) {
				groups[scene].push_back(path);
				assigned.insert(path);
			}
		}
	}
	// 3. A scene with a single texture has nothing to pack it with: those share one pool.
	Vector<String> pool;
	for (const String &scene : scene_order) {
		if (!groups.has(scene)) {
			continue;
		}
		if (groups[scene].size() < 2) {
			for (const String &path : groups[scene]) {
				pool.push_back(path);
			}
		} else {
			_pack_group(scene.get_file().get_basename(), groups[scene]);
		}
	}
	if (pool.size() >= 2) {
		_pack_group("shared", pool);
	} else {
		for (const String &path : pool) {
			left_out[path] = "no other texture to share an atlas with";
		}
	}
}

struct AtlasItem {
	String path;
	Ref<Image> image;
	int w = 0;
	int h = 0;
};

struct AtlasItemHeightCompare {
	bool operator()(const AtlasItem &a, const AtlasItem &b) const {
		return a.h == b.h ? a.path < b.path : a.h > b.h;
	}
};

void SpriteAtlasExportPlugin::_pack_group(const String &p_name, const Vector<String> &p_textures) {
	Vector<AtlasItem> items;
	int64_t total_area = 0;
	int widest = 0;
	for (const String &path : p_textures) {
		AtlasItem item;
		item.path = path;
		item.image = images[path];
		item.w = item.image->get_width() + PADDING * 2;
		item.h = item.image->get_height() + PADDING * 2;
		total_area += int64_t(item.w) * item.h;
		widest = MAX(widest, item.w);
		items.push_back(item);
	}
	items.sort_custom<AtlasItemHeightCompare>();

	// Page width: close to a square, never above the limit, at least as wide as the widest item.
	int width = 64;
	const int wanted = MAX(widest, int(Math::ceil(Math::sqrt(double(total_area) * 1.15))));
	while (width < wanted && width < max_atlas_size) {
		width *= 2;
	}
	width = MIN(width, max_atlas_size);
	width = MAX(width, widest);

	String safe_name = p_name.validate_filename().replace(" ", "_");
	if (safe_name.is_empty()) {
		safe_name = "group";
	}

	struct PageBuild {
		Vector<AtlasItem> items;
		Vector<Point2i> positions;
		int height = 0;
	};
	Vector<PageBuild> builds;
	int x = 0;
	int y = 0;
	int row_h = 0;
	PageBuild current;
	for (const AtlasItem &item : items) {
		if (x + item.w > width) {
			x = 0;
			y += row_h;
			row_h = 0;
		}
		if (y + item.h > max_atlas_size && !current.items.is_empty()) {
			current.height = y + row_h;
			builds.push_back(current);
			current = PageBuild();
			x = 0;
			y = 0;
			row_h = 0;
		}
		current.items.push_back(item);
		current.positions.push_back(Point2i(x, y));
		x += item.w;
		row_h = MAX(row_h, item.h);
	}
	if (!current.items.is_empty()) {
		current.height = y + row_h;
		builds.push_back(current);
	}

	int page_index = 0;
	for (const PageBuild &build : builds) {
		if (build.items.size() < 2) {
			for (const AtlasItem &item : build.items) {
				left_out[item.path] = "alone on its atlas page";
			}
			continue;
		}
		Page page;
		page.path = vformat("res://.godot/exported/sprite_atlas/%s_%d.ctex", safe_name, page_index++);
		page.image = Image::create_empty(width, build.height, false, Image::FORMAT_RGBA8);
		page.image->fill(Color(0, 0, 0, 0));
		for (int i = 0; i < build.items.size(); i++) {
			const AtlasItem &item = build.items[i];
			const Point2i origin = build.positions[i] + Point2i(PADDING, PADDING);
			const int iw = item.image->get_width();
			const int ih = item.image->get_height();
			page.image->blit_rect(item.image, Rect2i(0, 0, iw, ih), origin);
			// Repeat the outermost pixels into the padding so filtering never picks up a neighbor.
			for (int py = -PADDING; py < ih + PADDING; py++) {
				for (int px = -PADDING; px < iw + PADDING; px++) {
					if (px >= 0 && px < iw && py >= 0 && py < ih) {
						continue;
					}
					page.image->set_pixel(origin.x + px, origin.y + py, item.image->get_pixel(CLAMP(px, 0, iw - 1), CLAMP(py, 0, ih - 1)));
				}
			}
			page.textures.push_back(item.path);
			page.rects.push_back(Rect2i(origin, Size2i(iw, ih)));
			Placement placement;
			placement.page_path = page.path;
			placement.rect = Rect2i(origin, Size2i(iw, ih));
			placements[item.path] = placement;
		}
		pages.push_back(page);
	}
}

Vector<uint8_t> SpriteAtlasExportPlugin::_page_to_ctex(const Ref<Image> &p_image) const {
	{
		Ref<FileAccess> f = FileAccess::open(TEMP_FILE, FileAccess::WRITE);
		ERR_FAIL_COND_V(f.is_null(), Vector<uint8_t>());
		f->store_8('G');
		f->store_8('S');
		f->store_8('T');
		f->store_8('2');
		f->store_32(CompressedTexture2D::FORMAT_VERSION);
		f->store_32(p_image->get_width());
		f->store_32(p_image->get_height());
		f->store_32(0); // Flags: no mipmaps, nothing to detect.
		f->store_32(0); // Mipmap limit.
		f->store_32(0);
		f->store_32(0);
		f->store_32(0);
		ResourceImporterTexture::save_to_ctex_format(f, p_image, ResourceImporterTexture::COMPRESS_LOSSLESS, Image::USED_CHANNELS_RGBA, Image::COMPRESS_S3TC, Image::COMPRESS_PROFILE_AUTOMATIC, 0.7, Image::BasisUniversalPackerParams(), Image::BPTC_DETECT);
	}
	return FileAccess::get_file_as_bytes(TEMP_FILE);
}

Vector<uint8_t> SpriteAtlasExportPlugin::_atlas_texture_bytes(const Placement &p_placement) const {
	// Written as text on purpose: the atlas page has to be recorded as a CompressedTexture2D,
	// which the binary saver would turn into the base type Texture2D that cannot load a .ctex file.
	String text = "[gd_resource type=\"AtlasTexture\" load_steps=2 format=3]\n\n";
	text += vformat("[ext_resource type=\"CompressedTexture2D\" path=\"%s\" id=\"1\"]\n\n", p_placement.page_path.c_escape());
	text += "[resource]\natlas = ExtResource(\"1\")\n";
	text += vformat("region = Rect2(%d, %d, %d, %d)\n", p_placement.rect.position.x, p_placement.rect.position.y, p_placement.rect.size.x, p_placement.rect.size.y);
	text += "filter_clip = true\n";
	const CharString utf8 = text.utf8();
	Vector<uint8_t> bytes;
	bytes.resize(utf8.length());
	memcpy(bytes.ptrw(), utf8.get_data(), utf8.length());
	return bytes;
}

void SpriteAtlasExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	_reset();
	if (!bool(GLOBAL_GET(SETTING_ENABLED))) {
		return;
	}
	if (int(GLOBAL_GET("rendering/textures/canvas_textures/default_texture_repeat")) != 0) {
		print_line("[Sprite Atlas] Skipped: the project's default 2D texture repeat is on, which does not work with atlases.");
		return;
	}
	active = true;
	max_texture_size = GLOBAL_GET(SETTING_MAX_TEXTURE);
	max_atlas_size = GLOBAL_GET(SETTING_MAX_ATLAS);
	PackedStringArray exclude_setting = GLOBAL_GET(SETTING_EXCLUDE);
	for (const String &entry : exclude_setting) {
		excludes.push_back(entry.strip_edges());
	}
	report_path = p_path.get_basename() + ".sprite-atlas-report.txt";

	Vector<String> scenes;
	Vector<String> resources;
	Vector<String> texts;
	_scan_directory("res://", scenes, resources, texts);

	for (const String &path : texts) {
		_collect_script_refs(FileAccess::get_file_as_string(path));
	}
	_collect_script_refs(FileAccess::get_file_as_string("res://project.godot"));

	for (const String &path : scenes) {
		_visit_scene(path);
	}
	// Other resource files (themes, materials, tile sets, ...) never allow packing what they hold.
	// A SpriteFrames file is covered through the scenes that use it.
	for (const String &path : resources) {
		Ref<Resource> res = ResourceLoader::load(path);
		if (res.is_null() || Object::cast_to<SpriteFrames>(res.ptr()) || Object::cast_to<Script>(res.ptr())) {
			continue;
		}
		Context ctx;
		ctx.safe = false;
		ctx.reason = vformat("held by the resource %s", path);
		HashSet<ObjectID> seen;
		_visit_value(res, ctx, seen, 0);
	}

	_plan();
}

void SpriteAtlasExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if (!active || !placements.has(p_path)) {
		return;
	}
	const Placement &placement = placements[p_path];
	if (!pages_added.has(placement.page_path)) {
		for (const Page &page : pages) {
			if (page.path == placement.page_path) {
				add_file(page.path, _page_to_ctex(page.image), false);
				break;
			}
		}
		pages_added.insert(placement.page_path);
	}
	const String remap_path = vformat("res://.godot/exported/sprite_atlas/tex_%s.tres", p_path.md5_text());
	add_file(remap_path, _atlas_texture_bytes(placement), true);
}

String SpriteAtlasExportPlugin::_write_report() const {
	String text = "Sprite Atlas report\n===================\n\n";
	int packed = 0;
	for (const Page &page : pages) {
		packed += page.textures.size();
	}
	text += vformat("Packed %d textures into %d atlas pages.\n\n", packed, pages.size());
	for (const Page &page : pages) {
		text += vformat("%s (%d x %d, %d textures)\n", page.path.get_file(), page.image->get_width(), page.image->get_height(), page.textures.size());
		for (const String &texture : page.textures) {
			text += "  + " + texture + "\n";
		}
	}
	if (!left_out.is_empty()) {
		text += "\nLeft out:\n";
		Vector<String> lines;
		for (const KeyValue<String, String> &kv : left_out) {
			lines.push_back(vformat("  - %s: %s", kv.key, kv.value));
		}
		lines.sort();
		for (const String &line : lines) {
			text += line + "\n";
		}
	}
	return text;
}

void SpriteAtlasExportPlugin::_export_end() {
	if (!active) {
		return;
	}
	const String report = _write_report();
	int packed = 0;
	for (const Page &page : pages) {
		packed += page.textures.size();
	}
	print_line(vformat("[Sprite Atlas] Packed %d textures into %d atlas pages, left out %d. Report: %s", packed, pages.size(), left_out.size(), report_path));
	Ref<FileAccess> f = FileAccess::open(report_path, FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(report);
	}
	DirAccess::remove_absolute(TEMP_FILE);
	_reset();
}

SpriteAtlasPlugin::SpriteAtlasPlugin() {
	export_plugin.instantiate();
	add_export_plugin(export_plugin);
}

SpriteAtlasPlugin::~SpriteAtlasPlugin() {
	remove_export_plugin(export_plugin);
}

#endif // TOOLS_ENABLED
