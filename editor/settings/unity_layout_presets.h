/**************************************************************************/
/*  unity_layout_presets.h                                                */
/**************************************************************************/

#pragma once

#include "core/io/config_file.h"

// Godot-Noa: dock arrangements that follow Unity's built-in layouts (2 by 3, Tall, Wide).
// Godot has only two side columns per side and one main screen, so these are close approximations.
namespace UnityLayoutPresets {

enum Preset {
	PRESET_2_BY_3,
	PRESET_TALL,
	PRESET_WIDE,
	PRESET_MAX,
};

struct DockKeys {
	String hierarchy;
	String project;
	String console;
	String history;
	String inspector;
	String import;
	String signals;
	String groups;
	String game;
};

const char *get_preset_name(int p_preset);

// Returns a layout (section "docks") based on the given default layout.
Ref<ConfigFile> build(int p_preset, const Ref<ConfigFile> &p_default_layout, const DockKeys &p_keys);

} // namespace UnityLayoutPresets
