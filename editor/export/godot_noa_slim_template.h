/**************************************************************************/
/*  godot_noa_slim_template.h                                             */
/**************************************************************************/
/* Godot-Noa: builds an export template that only contains the engine     */
/* parts a project uses. See docs/godot-noa/SLIM_EXPORT.md.               */
/**************************************************************************/

#pragma once

#include "core/string/ustring.h"

class EditorExportPreset;
template <typename T>
class Ref;

class GodotNoaSlimTemplate {
public:
	static constexpr const char *OPTION_NAME = "godot_noa/slim_template";

	// Returns true when the preset asks for a slim template.
	static bool is_enabled(const Ref<EditorExportPreset> &p_preset);

	// Checks that everything needed to build is present. Returns an empty string when OK,
	// otherwise a human readable explanation of what is missing.
	static String check_requirements();

	// Scans the project, builds (or reuses a cached) slim template for the preset and returns its path.
	// On failure returns an empty string and puts the reason in r_error.
	static String get_template(const Ref<EditorExportPreset> &p_preset, bool p_debug, String &r_error);
};
