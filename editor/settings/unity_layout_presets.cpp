/**************************************************************************/
/*  unity_layout_presets.cpp                                              */
/**************************************************************************/

#include "unity_layout_presets.h"

#include "editor/docks/dock_tab_container.h"
#include "editor/docks/editor_dock.h"

namespace UnityLayoutPresets {

const char *get_preset_name(int p_preset) {
	switch (p_preset) {
		case PRESET_2_BY_3:
			return "Unity: 2 by 3";
		case PRESET_TALL:
			return "Unity: Tall";
		case PRESET_WIDE:
			return "Unity: Wide";
	}
	return "";
}

static void _set_slot(Ref<ConfigFile> &r_cfg, int p_slot, const Vector<String> &p_keys) {
	const String key = DockTabContainer::get_config_key(p_slot);
	r_cfg->set_value("docks", key, String(",").join(p_keys));
	r_cfg->set_value("docks", key + "_selected_tab_idx", 0);
}

Ref<ConfigFile> build(int p_preset, const Ref<ConfigFile> &p_default_layout, const DockKeys &p_keys) {
	Ref<ConfigFile> cfg;
	cfg.instantiate();

	// Copy everything from the default layout first (main screen, bottom panel, offsets).
	for (const String &section : p_default_layout->get_sections()) {
		for (const String &key : p_default_layout->get_section_keys(section)) {
			cfg->set_value(section, key, p_default_layout->get_value(section, key));
		}
	}

	// Clear all side and bottom-dock slots; the preset fills the ones it uses.
	const int side_slots[] = {
		EditorDock::DOCK_SLOT_LEFT_UL, EditorDock::DOCK_SLOT_LEFT_BL, EditorDock::DOCK_SLOT_LEFT_UR, EditorDock::DOCK_SLOT_LEFT_BR,
		EditorDock::DOCK_SLOT_RIGHT_UL, EditorDock::DOCK_SLOT_RIGHT_BL, EditorDock::DOCK_SLOT_RIGHT_UR, EditorDock::DOCK_SLOT_RIGHT_BR,
		EditorDock::DOCK_SLOT_BOTTOM_L, EditorDock::DOCK_SLOT_BOTTOM_R
	};
	for (int slot : side_slots) {
		const String key = DockTabContainer::get_config_key(slot);
		if (cfg->has_section_key("docks", key)) {
			cfg->erase_section_key("docks", key);
		}
		if (cfg->has_section_key("docks", key + "_selected_tab_idx")) {
			cfg->erase_section_key("docks", key + "_selected_tab_idx");
		}
	}

	Vector<String> inspector_tabs = { p_keys.inspector, p_keys.signals, p_keys.groups };
	Vector<String> project_tabs = { p_keys.project, p_keys.console, p_keys.history };
	int hsplits[4] = { 0, 0, 0, 0 }; // left_l, left_r, right_l, right_r.

	switch (p_preset) {
		case PRESET_2_BY_3: {
			// Hierarchy | Scene/Game | Project | Inspector.
			_set_slot(cfg, EditorDock::DOCK_SLOT_LEFT_UL, { p_keys.hierarchy, p_keys.import });
			_set_slot(cfg, EditorDock::DOCK_SLOT_RIGHT_UL, project_tabs);
			_set_slot(cfg, EditorDock::DOCK_SLOT_RIGHT_UR, inspector_tabs);
			hsplits[0] = 250;
			hsplits[2] = -620;
			hsplits[3] = -300;
		} break;
		case PRESET_TALL: {
			// Scene/Game wide on the left, Hierarchy above Project in the middle, Inspector on the right.
			_set_slot(cfg, EditorDock::DOCK_SLOT_RIGHT_UL, { p_keys.hierarchy, p_keys.import });
			_set_slot(cfg, EditorDock::DOCK_SLOT_RIGHT_BL, project_tabs);
			_set_slot(cfg, EditorDock::DOCK_SLOT_RIGHT_UR, inspector_tabs);
			hsplits[2] = -620;
			hsplits[3] = -300;
		} break;
		case PRESET_WIDE: {
			// Scene/Game wide on top; Hierarchy and Project side by side below; Inspector on the right.
			_set_slot(cfg, EditorDock::DOCK_SLOT_BOTTOM_L, { p_keys.hierarchy, p_keys.import });
			_set_slot(cfg, EditorDock::DOCK_SLOT_BOTTOM_R, project_tabs);
			_set_slot(cfg, EditorDock::DOCK_SLOT_RIGHT_UL, inspector_tabs);
			hsplits[2] = -400;
		} break;
	}

	for (int i = 0; i < 4; i++) {
		cfg->set_value("docks", "dock_hsplit_" + itos(i + 1), hsplits[i]);
	}
	return cfg;
}

} // namespace UnityLayoutPresets
