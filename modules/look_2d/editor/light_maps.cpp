/**************************************************************************/
/*  light_maps.cpp                                                        */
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

#include "light_maps.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/gui/editor_toaster.h"
#include "scene/2d/sprite_2d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/main/canvas_item.h"
#include "scene/resources/texture.h"

namespace {

enum Slot {
	SLOT_NORMAL,
	SLOT_SPECULAR,
	SLOT_MAX,
};

// File name endings that are tried, in order, for a map belonging to "name.ext".
const char *const NORMAL_SUFFIXES[] = { "_n", "_normal", "_normals", "_nrm", "_normalmap", "-n", "-normal", "_N", "_Normal", "_NORMAL", nullptr };
const char *const SPECULAR_SUFFIXES[] = { "_s", "_specular", "_spec", "_mask", "_m", "-s", "-specular", "_S", "_Specular", "_SPECULAR", nullptr };
const char *const EXTENSIONS[] = { "png", "webp", "jpg", "jpeg", "tga", "exr", "bmp", nullptr };

Ref<Texture2D> get_diffuse(const Ref<Texture2D> &p_texture) {
	Ref<CanvasTexture> canvas = p_texture;
	return canvas.is_valid() ? canvas->get_diffuse_texture() : p_texture;
}

Ref<Texture2D> get_map(const Ref<Texture2D> &p_texture, Slot p_slot) {
	Ref<CanvasTexture> canvas = p_texture;
	if (canvas.is_null()) {
		return Ref<Texture2D>();
	}
	return p_slot == SLOT_NORMAL ? canvas->get_normal_texture() : canvas->get_specular_texture();
}

// Returns the path of a map file next to the diffuse image, or an empty string.
String find_map_path(const String &p_diffuse_path, Slot p_slot) {
	if (p_diffuse_path.is_empty() || !p_diffuse_path.begins_with("res://")) {
		return String();
	}
	const String dir = p_diffuse_path.get_base_dir();
	const String base = p_diffuse_path.get_file().get_basename();
	const String own_ext = p_diffuse_path.get_extension();
	const char *const *suffixes = p_slot == SLOT_NORMAL ? NORMAL_SUFFIXES : SPECULAR_SUFFIXES;
	for (int i = 0; suffixes[i]; i++) {
		const String stem = dir.path_join(base + suffixes[i]);
		const String own = stem + "." + own_ext;
		if (ResourceLoader::exists(own, "Texture2D")) {
			return own;
		}
		for (int j = 0; EXTENSIONS[j]; j++) {
			const String candidate = stem + "." + EXTENSIONS[j];
			if (ResourceLoader::exists(candidate, "Texture2D")) {
				return candidate;
			}
		}
	}
	return String();
}

} // namespace

class LightMapsPanel : public VBoxContainer {
	GDCLASS(LightMapsPanel, VBoxContainer);

	ObjectID sprite_id;
	Label *status[SLOT_MAX] = {};
	Button *find_button[SLOT_MAX] = {};
	Button *choose_button[SLOT_MAX] = {};
	Button *clear_button[SLOT_MAX] = {};
	EditorFileDialog *dialog = nullptr;
	Slot dialog_slot = SLOT_NORMAL;

	Sprite2D *_get_sprite() const {
		return Object::cast_to<Sprite2D>(ObjectDB::get_instance(sprite_id));
	}

	// Sets (or with a null map removes) one map of the sprite's texture, as one undoable step.
	void _set_map(Slot p_slot, const Ref<Texture2D> &p_map) {
		Sprite2D *sprite = _get_sprite();
		if (!sprite) {
			return;
		}
		const char *property = p_slot == SLOT_NORMAL ? "normal_texture" : "specular_texture";
		Ref<Texture2D> current = sprite->get_texture();
		Ref<CanvasTexture> canvas = current;
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

		if (canvas.is_valid()) {
			Ref<Texture2D> other = get_map(canvas, p_slot == SLOT_NORMAL ? SLOT_SPECULAR : SLOT_NORMAL);
			const bool built_in = canvas->get_path().is_empty() || canvas->get_path().contains("::");
			if (p_map.is_null() && other.is_null() && built_in) {
				// Last map removed from a wrapper that only we made: hand back the plain image.
				undo_redo->create_action(TTR("Remove Light Map"), UndoRedo::MERGE_DISABLE, sprite);
				undo_redo->add_do_property(sprite, "texture", canvas->get_diffuse_texture());
				undo_redo->add_undo_property(sprite, "texture", canvas);
				undo_redo->commit_action();
				return;
			}
			undo_redo->create_action(p_map.is_null() ? TTR("Remove Light Map") : TTR("Set Light Map"), UndoRedo::MERGE_DISABLE, sprite);
			undo_redo->add_do_property(canvas.ptr(), property, p_map);
			undo_redo->add_undo_property(canvas.ptr(), property, canvas->get(property));
			undo_redo->commit_action();
			return;
		}

		if (p_map.is_null() || current.is_null()) {
			return;
		}
		Ref<CanvasTexture> wrapper;
		wrapper.instantiate();
		wrapper->set_diffuse_texture(current);
		wrapper->set(property, p_map);
		undo_redo->create_action(TTR("Set Light Map"), UndoRedo::MERGE_DISABLE, sprite);
		undo_redo->add_do_property(sprite, "texture", wrapper);
		undo_redo->add_undo_property(sprite, "texture", current);
		undo_redo->commit_action();
	}

	void _load_and_set(Slot p_slot, const String &p_path) {
		Ref<Texture2D> map = ResourceLoader::load(p_path);
		if (map.is_null()) {
			EditorToaster::get_singleton()->popup_str(vformat(TTR("Could not load %s as a texture."), p_path), EditorToaster::SEVERITY_WARNING);
			return;
		}
		_set_map(p_slot, map);
	}

	void _find_pressed(int p_slot) {
		Sprite2D *sprite = _get_sprite();
		if (!sprite) {
			return;
		}
		Ref<Texture2D> diffuse = get_diffuse(sprite->get_texture());
		const String found = diffuse.is_valid() ? find_map_path(diffuse->get_path(), Slot(p_slot)) : String();
		if (found.is_empty()) {
			EditorToaster::get_singleton()->popup_str(vformat(TTR("No map found next to %s. Looked for names like %s."), diffuse.is_valid() ? diffuse->get_path().get_file() : String(), p_slot == SLOT_NORMAL ? "name_n.png, name_normal.png" : "name_s.png, name_specular.png"), EditorToaster::SEVERITY_WARNING);
			return;
		}
		_load_and_set(Slot(p_slot), found);
	}

	void _choose_pressed(int p_slot) {
		dialog_slot = Slot(p_slot);
		dialog->set_title(p_slot == SLOT_NORMAL ? TTR("Choose Normal Map") : TTR("Choose Specular Map"));
		dialog->popup_file_dialog();
	}

	void _clear_pressed(int p_slot) {
		_set_map(Slot(p_slot), Ref<Texture2D>());
	}

	void _file_selected(const String &p_path) {
		_load_and_set(dialog_slot, p_path);
	}

	void _refresh() {
		Sprite2D *sprite = _get_sprite();
		if (!sprite) {
			return;
		}
		Ref<Texture2D> texture = sprite->get_texture();
		Ref<Texture2D> diffuse = get_diffuse(texture);
		for (int i = 0; i < SLOT_MAX; i++) {
			Ref<Texture2D> map = get_map(texture, Slot(i));
			if (map.is_valid()) {
				status[i]->set_text(map->get_path().is_empty() ? TTR("(built-in)") : map->get_path().get_file());
				status[i]->set_tooltip_text(map->get_path());
			} else {
				// A single dash always fits, even in a narrow inspector where "None" would be cut to "N".
				status[i]->set_text(String::utf8("\u2013"));
				status[i]->set_tooltip_text(TTR("No map set."));
			}
			find_button[i]->set_disabled(diffuse.is_null() || diffuse->get_path().is_empty());
			choose_button[i]->set_disabled(texture.is_null());
			clear_button[i]->set_disabled(map.is_null());
		}
	}

	void _update_icons() {
		for (int i = 0; i < SLOT_MAX; i++) {
			clear_button[i]->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
		}
	}

protected:
	void _notification(int p_what) {
		switch (p_what) {
			case NOTIFICATION_ENTER_TREE:
			case NOTIFICATION_THEME_CHANGED: {
				_update_icons();
			} break;
		}
	}

public:
	LightMapsPanel(Sprite2D *p_sprite) {
		sprite_id = p_sprite->get_instance_id();

		Label *header = memnew(Label);
		header->set_text(TTR("Light Maps"));
		header->set_tooltip_text(TTR("Normal and specular maps are used by 2D lights. They are stored as a CanvasTexture on the sprite."));
		add_child(header);

		const String names[SLOT_MAX] = { TTR("Normal Map"), TTR("Specular Map") };
		for (int i = 0; i < SLOT_MAX; i++) {
			HBoxContainer *row = memnew(HBoxContainer);
			add_child(row);

			Label *name = memnew(Label);
			name->set_text(names[i]);
			name->set_custom_minimum_size(Size2(90, 0));
			row->add_child(name);

			status[i] = memnew(Label);
			status[i]->set_h_size_flags(SIZE_EXPAND_FILL);
			status[i]->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
			status[i]->set_mouse_filter(MOUSE_FILTER_PASS);
			row->add_child(status[i]);

			find_button[i] = memnew(Button);
			find_button[i]->set_text(TTR("Find"));
			find_button[i]->set_tooltip_text(TTR("Look for a map next to the image, for example hero_n.png or hero_normal.png for hero.png."));
			find_button[i]->connect(SceneStringName(pressed), callable_mp(this, &LightMapsPanel::_find_pressed).bind(i));
			row->add_child(find_button[i]);

			choose_button[i] = memnew(Button);
			choose_button[i]->set_text(TTR("Choose..."));
			choose_button[i]->connect(SceneStringName(pressed), callable_mp(this, &LightMapsPanel::_choose_pressed).bind(i));
			row->add_child(choose_button[i]);

			clear_button[i] = memnew(Button);
			clear_button[i]->set_tooltip_text(TTR("Remove this map"));
			clear_button[i]->connect(SceneStringName(pressed), callable_mp(this, &LightMapsPanel::_clear_pressed).bind(i));
			row->add_child(clear_button[i]);
		}

		dialog = memnew(EditorFileDialog);
		dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
		dialog->set_access(EditorFileDialog::ACCESS_RESOURCES);
		List<String> extensions;
		ResourceLoader::get_recognized_extensions_for_type("Texture2D", &extensions);
		for (const String &extension : extensions) {
			dialog->add_filter("*." + extension, extension.to_upper());
		}
		dialog->connect("file_selected", callable_mp(this, &LightMapsPanel::_file_selected));
		add_child(dialog);

		p_sprite->connect(SceneStringName(texture_changed), callable_mp(this, &LightMapsPanel::_refresh));
		_refresh();
	}
};

void LightMapsPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(LightMapsPanel);
}

bool LightMapsInspectorPlugin::can_handle(Object *p_object) {
	return Object::cast_to<Sprite2D>(p_object) != nullptr;
}

bool LightMapsInspectorPlugin::parse_property(Object *p_object, const Variant::Type p_type, const String &p_path, const PropertyHint p_hint, const String &p_hint_text, const BitField<PropertyUsageFlags> p_usage, const bool p_wide) {
	// Placed right below the texture, before the "Offset" group starts. A control added
	// for "texture" normally lands above the property, so it is marked "add to end",
	// which puts it after the texture editor. (Putting it before "centered" would hide
	// it inside the collapsed "Offset" group.)
	if (p_path == "texture") {
		Sprite2D *sprite = Object::cast_to<Sprite2D>(p_object);
		if (sprite) {
			add_property_editor(p_path, memnew(LightMapsPanel(sprite)), true);
		}
	}
	return false;
}

LightMapsPlugin::LightMapsPlugin() {
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);
}

LightMapsPlugin::~LightMapsPlugin() {
	remove_inspector_plugin(inspector_plugin);
}

#endif // TOOLS_ENABLED
