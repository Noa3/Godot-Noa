/**************************************************************************/
/*  unity_shortcut_preset.cpp                                             */
/**************************************************************************/

#include "unity_shortcut_preset.h"

#include "core/os/keyboard.h"
#include "editor/settings/editor_settings.h"

namespace UnityShortcutPreset {

static void _set(const char *p_path, int32_t p_key) {
	if (!EditorSettings::get_singleton()->has_shortcut(p_path)) {
		return;
	}
	PackedInt32Array keys;
	keys.push_back(p_key);
	// "editor" is true for every editor build, so the override is always applied.
	// Shortcuts customized by the user are left alone by this function.
	ED_SHORTCUT_OVERRIDE_ARRAY(p_path, "editor", keys);
}

void apply() {
	if (!EditorSettings::get_singleton() || int(EDITOR_GET("interface/keyboard_shortcuts/preset")) != 0) {
		return; // Godot's own shortcuts.
	}

	const int32_t C = (int32_t)KeyModifierMask::CMD_OR_CTRL;
	const int32_t S = (int32_t)KeyModifierMask::SHIFT;
	const int32_t A = (int32_t)KeyModifierMask::ALT;

	// Play, Pause, Step: Ctrl+P, Ctrl+Shift+P, Ctrl+Alt+P (Unity manual, "Hotkeys").
	_set("editor/run_project", C | (int32_t)Key::P);
	_set("editor/pause_running_project", C | S | (int32_t)Key::P);
	_set("editor/step_running_project", C | A | (int32_t)Key::P);

	// Shortcuts that collided with the above move out of the way.
	_set("editor/quick_open", S | A | (int32_t)Key::O);
	_set("editor/command_palette", C | S | A | (int32_t)Key::P);
	_set("editor/filter_files", C | S | A | (int32_t)Key::F);
	_set("spatial_editor/toggle_camera_preview", A | (int32_t)Key::P);

	// New GameObject: Ctrl+Shift+N.
	_set("scene_tree/add_child_node", C | S | (int32_t)Key::N);
	_set("editor/new_inherited_scene", C | S | A | (int32_t)Key::N);

	// Windows: Ctrl+1 Scene, Ctrl+2 Game, Ctrl+3 Inspector, Ctrl+4 Hierarchy, Ctrl+5 Project, Ctrl+Shift+C Console.
	_set("editor/editor_3d", C | (int32_t)Key::KEY_1);
	_set("editor/editor_game", C | (int32_t)Key::KEY_2);
	_set("docks/open_inspector", C | (int32_t)Key::KEY_3);
	_set("docks/open_scene", C | (int32_t)Key::KEY_4);
	_set("docks/open_filesystem", C | (int32_t)Key::KEY_5);
	_set("bottom_panels/toggle_output_bottom_panel", C | S | (int32_t)Key::C);
	_set("editor/editor_asset_store", C | (int32_t)Key::KEY_9);
}

} // namespace UnityShortcutPreset
