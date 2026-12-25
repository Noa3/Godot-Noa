/**************************************************************************/
/*  unity_shortcut_preset.cpp                                             */
/**************************************************************************/

#include "unity_shortcut_preset.h"

#include "core/os/keyboard.h"
#include "editor/settings/editor_settings.h"

namespace UnityShortcutPreset {

static void _set(const char *p_path, int32_t p_key, int32_t p_key2 = 0) {
	if (!EditorSettings::get_singleton()->has_shortcut(p_path)) {
		return;
	}
	PackedInt32Array keys;
	keys.push_back(p_key);
	if (p_key2 != 0) {
		keys.push_back(p_key2);
	}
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

	// Play, Pause, Step: Ctrl+P, Ctrl+Shift+P, Ctrl+Alt+P (Unity 6.5 default profile).
	_set("editor/run_project", C | (int32_t)Key::P);
	_set("editor/pause_running_project", C | S | (int32_t)Key::P);
	_set("editor/step_running_project", C | A | (int32_t)Key::P);

	// Shortcuts that collided with the above move out of the way.
	_set("editor/quick_open", S | A | (int32_t)Key::O);
	_set("editor/command_palette", C | S | A | (int32_t)Key::P);
	_set("editor/filter_files", C | S | A | (int32_t)Key::F);
	_set("spatial_editor/toggle_camera_preview", A | (int32_t)Key::P);

	// New GameObject: Ctrl+Shift+N (Create Empty), Alt+Shift+N (Create Empty Child).
	_set("scene_tree/add_child_node", C | S | (int32_t)Key::N, A | S | (int32_t)Key::N);
	_set("editor/new_inherited_scene", C | S | A | (int32_t)Key::N);

	// Scene Visibility: H hides/shows the selection in the editor only, Shift+H isolates it.
	// Godot's own H (toggle the "visible" property) moves to Ctrl+Alt+H.
	_set("editor/toggle_selected_nodes_visibility", C | A | (int32_t)Key::H);
	_set("editor/toggle_selected_nodes_editor_hidden", (int32_t)Key::H);
	_set("editor/isolate_selected_nodes", S | (int32_t)Key::H);

	// Pivot orientation: X toggles local/global in Unity.
	_set("spatial_editor/local_coords", (int32_t)Key::X);
	_set("canvas_item_editor/use_local_space", (int32_t)Key::X);

	// Windows (Unity 6.5 default profile): Ctrl+1 Scene, 2 Game, 3 Inspector, 4 Hierarchy, 5 Project, 6 Animation,
	// 7 Profiler, 8 Audio Mixer, Ctrl+Shift+C Console, Ctrl+U Undo History.
	_set("editor/editor_3d", C | (int32_t)Key::KEY_1);
	_set("editor/editor_game", C | (int32_t)Key::KEY_2);
	_set("docks/open_inspector", C | (int32_t)Key::KEY_3);
	_set("docks/open_scene", C | (int32_t)Key::KEY_4);
	_set("docks/open_filesystem", C | (int32_t)Key::KEY_5);
	_set("bottom_panels/toggle_output_bottom_panel", C | S | (int32_t)Key::C);
	_set("bottom_panels/toggle_animation_bottom_panel", C | (int32_t)Key::KEY_6); // Animation
	_set("bottom_panels/toggle_debugger_bottom_panel", C | (int32_t)Key::KEY_7); // Profiler lives in the debugger.
	_set("bottom_panels/toggle_audio_bottom_panel", C | (int32_t)Key::KEY_8); // Audio Mixer
	_set("docks/open_history", C | (int32_t)Key::U); // Undo History

	// Context: the same key creates a folder when the Project window has focus (Unity Project Browser).
	_set("filesystem_dock/new_folder", C | S | (int32_t)Key::N);
}

} // namespace UnityShortcutPreset
