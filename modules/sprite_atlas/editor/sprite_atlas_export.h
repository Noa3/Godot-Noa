/**************************************************************************/
/*  sprite_atlas_export.h                                                 */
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

#ifdef TOOLS_ENABLED

#include "core/io/image.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/plugins/editor_plugin.h"

// Packs suitable 2D textures into atlases while exporting, to save draw calls.
// Only the exported copy changes: the project files stay as they are. A texture is packed only if
// every place that uses it is known to work with an atlas region (Sprite2D, AnimatedSprite2D,
// TextureRect); anything used by a shader, a TileSet, a repeat mode, a script or a 3D material
// is left alone. A report lists what was packed and why the rest was not.
class SpriteAtlasExportPlugin : public EditorExportPlugin {
	GDCLASS(SpriteAtlasExportPlugin, EditorExportPlugin);

	struct Use {
		bool unsafe = false;
		String reason;
		HashSet<String> scenes;
	};

	struct Context {
		bool safe = true;
		String reason;
		String scene;
	};

	struct Placement {
		String page_path;
		Rect2i rect; // The texture's pixels inside the atlas page (without the padding).
	};

	struct Page {
		String path;
		Ref<Image> image;
		Vector<String> textures;
		Vector<Rect2i> rects;
	};

	bool active = false;
	String report_path;

	HashMap<String, Use> uses;
	HashSet<String> script_refs;
	HashMap<String, String> left_out; // texture path -> reason
	HashMap<String, Placement> placements;
	HashMap<String, Ref<Image>> images;
	Vector<Page> pages;
	HashSet<String> pages_added;
	Vector<String> notes;

	int max_texture_size = 512;
	int max_atlas_size = 2048;
	Vector<String> excludes;

	static constexpr int PADDING = 2;

	void _reset();
	void _scan_directory(const String &p_dir, Vector<String> &r_scenes, Vector<String> &r_resources, Vector<String> &r_texts);
	void _visit_scene(const String &p_path);
	void _visit_value(const Variant &p_value, const Context &p_context, HashSet<ObjectID> &r_seen, int p_depth);
	void _note_texture(const String &p_path, const Context &p_context);
	void _collect_script_refs(const String &p_text);
	bool _is_excluded(const String &p_path) const;
	String _load_candidate(const String &p_path, Ref<Image> &r_image) const;
	void _plan();
	void _pack_group(const String &p_name, const Vector<String> &p_textures);
	Vector<uint8_t> _page_to_ctex(const Ref<Image> &p_image) const;
	Vector<uint8_t> _atlas_texture_bytes(const Placement &p_placement) const;
	String _write_report() const;

public:
	static void register_settings();

	virtual String get_name() const override { return "GodotNoaSpriteAtlas"; }
	virtual void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	virtual void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
	virtual void _export_end() override;
};

class SpriteAtlasPlugin : public EditorPlugin {
	GDCLASS(SpriteAtlasPlugin, EditorPlugin);

	Ref<SpriteAtlasExportPlugin> export_plugin;

public:
	virtual String get_plugin_name() const override { return "GodotNoaSpriteAtlas"; }
	SpriteAtlasPlugin();
	~SpriteAtlasPlugin();
};

#endif // TOOLS_ENABLED
