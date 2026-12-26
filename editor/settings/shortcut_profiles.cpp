/**************************************************************************/
/*  shortcut_profiles.cpp                                                 */
/**************************************************************************/

#include "shortcut_profiles.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "scene/gui/button.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/main/node.h"

String ShortcutProfileBar::_get_profile_dir() {
	return EditorPaths::get_singleton()->get_config_dir().path_join("shortcut_profiles");
}

String ShortcutProfileBar::_get_profile_path(const String &p_name) {
	return _get_profile_dir().path_join(p_name.validate_filename() + ".cfg");
}

Vector<String> ShortcutProfileBar::_list_profiles() {
	Vector<String> names;
	Ref<DirAccess> da = DirAccess::open(_get_profile_dir());
	if (da.is_null()) {
		return names;
	}
	for (const String &f : da->get_files()) {
		if (f.get_extension() == "cfg") {
			names.push_back(f.get_basename());
		}
	}
	names.sort();
	return names;
}

void ShortcutProfileBar::_refresh(const String &p_select) {
	profile_button->clear();
	profile_button->add_item(TTRC("Default"));
	int select = 0;
	const Vector<String> names = _list_profiles();
	for (int i = 0; i < names.size(); i++) {
		profile_button->add_item(names[i]);
		profile_button->set_item_auto_translate_mode(profile_button->get_item_count() - 1, AUTO_TRANSLATE_MODE_DISABLED);
		if (names[i] == p_select) {
			select = i + 1;
		}
	}
	profile_button->select(select);
	const bool is_user_profile = select > 0;
	save_button->set_disabled(!is_user_profile);
	delete_button->set_disabled(!is_user_profile);
}

void ShortcutProfileBar::_apply_profile(const String &p_name) {
	EditorSettings *es = EditorSettings::get_singleton();
	List<String> paths;
	es->get_shortcut_list(&paths);

	Ref<ConfigFile> cf;
	if (!p_name.is_empty()) {
		cf.instantiate();
		if (cf->load(_get_profile_path(p_name)) != OK) {
			cf.unref();
		}
	}

	for (const String &path : paths) {
		Ref<Shortcut> sc = es->get_shortcut(path);
		if (sc.is_null()) {
			continue;
		}
		Array events = sc->get_meta("original", Array());
		if (cf.is_valid() && cf->has_section_key("shortcuts", path)) {
			events = cf->get_value("shortcuts", path);
		}
		sc->set_events(events.duplicate(true));
	}
	es->mark_setting_changed("shortcuts");
	emit_signal(SNAME("profile_applied"));
}

void ShortcutProfileBar::_profile_selected(int p_index) {
	_refresh(p_index > 0 ? profile_button->get_item_text(p_index) : String());
	_apply_profile(p_index > 0 ? profile_button->get_item_text(p_index) : String());
}

void ShortcutProfileBar::_save_current(const String &p_name) {
	if (p_name.strip_edges().is_empty()) {
		return;
	}
	EditorSettings *es = EditorSettings::get_singleton();
	List<String> paths;
	es->get_shortcut_list(&paths);

	Ref<ConfigFile> cf;
	cf.instantiate();
	for (const String &path : paths) {
		Ref<Shortcut> sc = es->get_shortcut(path);
		if (sc.is_null()) {
			continue;
		}
		// Only store what differs from the defaults.
		if (!Shortcut::is_event_array_equal(sc->get_events(), sc->get_meta("original", Array()))) {
			cf->set_value("shortcuts", path, sc->get_events());
		}
	}
	DirAccess::make_dir_recursive_absolute(_get_profile_dir());
	cf->save(_get_profile_path(p_name));
	_refresh(p_name);
}

void ShortcutProfileBar::_save_pressed() {
	if (profile_button->get_selected() > 0) {
		_save_current(profile_button->get_item_text(profile_button->get_selected()));
	}
}

void ShortcutProfileBar::_save_as_pressed() {
	name_edit->clear();
	name_dialog->popup_centered(Size2(300, 90));
	name_edit->grab_focus();
}

void ShortcutProfileBar::_name_confirmed() {
	_save_current(name_edit->get_text());
}

void ShortcutProfileBar::_delete_pressed() {
	const int idx = profile_button->get_selected();
	if (idx <= 0) {
		return;
	}
	DirAccess::remove_absolute(_get_profile_path(profile_button->get_item_text(idx)));
	_refresh();
	_apply_profile(String());
}

void ShortcutProfileBar::_bind_methods() {
	ADD_SIGNAL(MethodInfo("profile_applied"));
}

ShortcutProfileBar::ShortcutProfileBar() {
	Label *label = memnew(Label(TTRC("Profile:")));
	add_child(label);

	profile_button = memnew(OptionButton);
	profile_button->set_custom_minimum_size(Size2(160, 0));
	profile_button->set_tooltip_text(TTRC("The Default profile cannot be edited. Use Save As to keep your changes in a new profile."));
	profile_button->connect(SceneStringName(item_selected), callable_mp(this, &ShortcutProfileBar::_profile_selected));
	add_child(profile_button);

	save_button = memnew(Button(TTRC("Save")));
	save_button->connect(SceneStringName(pressed), callable_mp(this, &ShortcutProfileBar::_save_pressed));
	add_child(save_button);

	save_as_button = memnew(Button(TTRC("Save As...")));
	save_as_button->connect(SceneStringName(pressed), callable_mp(this, &ShortcutProfileBar::_save_as_pressed));
	add_child(save_as_button);

	delete_button = memnew(Button(TTRC("Delete")));
	delete_button->connect(SceneStringName(pressed), callable_mp(this, &ShortcutProfileBar::_delete_pressed));
	add_child(delete_button);

	name_dialog = memnew(ConfirmationDialog);
	name_dialog->set_title(TTRC("Save Shortcut Profile"));
	name_edit = memnew(LineEdit);
	name_edit->set_placeholder(TTRC("Profile name"));
	name_dialog->add_child(name_edit);
	name_dialog->register_text_enter(name_edit);
	name_dialog->connect(SceneStringName(confirmed), callable_mp(this, &ShortcutProfileBar::_name_confirmed));
	add_child(name_dialog);

	_refresh();
}
