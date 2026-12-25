/**************************************************************************/
/*  shortcut_profiles.h                                                   */
/**************************************************************************/

#pragma once

#include "scene/gui/box_container.h"

class Button;
class ConfirmationDialog;
class LineEdit;
class OptionButton;

// Godot-Noa: named shortcut profiles (like Unity's Shortcuts Manager). The "Default" profile is read-only;
// saving always creates or overwrites a user profile stored in the editor config folder.
class ShortcutProfileBar : public HBoxContainer {
	GDCLASS(ShortcutProfileBar, HBoxContainer);

	OptionButton *profile_button = nullptr;
	Button *save_button = nullptr;
	Button *save_as_button = nullptr;
	Button *delete_button = nullptr;
	ConfirmationDialog *name_dialog = nullptr;
	LineEdit *name_edit = nullptr;

	static String _get_profile_dir();
	static String _get_profile_path(const String &p_name);
	static Vector<String> _list_profiles();

	void _refresh(const String &p_select = String());
	void _profile_selected(int p_index);
	void _save_current(const String &p_name);
	void _save_pressed();
	void _save_as_pressed();
	void _name_confirmed();
	void _delete_pressed();
	void _apply_profile(const String &p_name);

protected:
	static void _bind_methods();

public:
	ShortcutProfileBar();
};
