/**************************************************************************/
/*  godot_noa_texture_streaming.cpp                                       */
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

#include "godot_noa_texture_streaming.h"

#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"

static const char *SETTING_ENABLED = "rendering/textures/streaming/enabled";
static const char *SETTING_BUDGET_ENABLED = "rendering/textures/streaming/memory_budget_enabled";
static const char *SETTING_BUDGET_MB = "rendering/textures/streaming/memory_budget_mb";
static const char *SETTING_MAX_LOD = "rendering/textures/streaming/max_lod";

void GodotNoaTextureStreamingPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_MODE, PROPERTY_HINT_ENUM, "Use Project Settings,On,Off"), MODE_PROJECT_SETTINGS));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_BUDGET, PROPERTY_HINT_RANGE, "0,65536,1,or_greater,suffix:MB"), 0));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_LOWEST, PROPERTY_HINT_RANGE, "-1,13,1"), -1));
}

String GodotNoaTextureStreamingPlugin::_get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const {
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null()) {
		return String();
	}
	if (p_option == OPTION_MODE) {
		const int mode = preset->get(OPTION_MODE);
		if (mode == MODE_ON) {
			const String renderer = GLOBAL_GET("rendering/renderer/rendering_method");
			if (p_platform.is_valid() && p_platform->get_os_name() == "Web") {
				return TTR("The Web export only runs the Compatibility renderer, which has no texture streaming. Textures are loaded in full.");
			}
			if (renderer == "gl_compatibility") {
				return TTR("The project uses the Compatibility renderer, which has no texture streaming. Textures are loaded in full.");
			}
		}
	} else if (p_option == OPTION_BUDGET) {
		if (int(preset->get(OPTION_BUDGET)) > 0 && int(preset->get(OPTION_MODE)) == MODE_OFF) {
			return TTR("The memory budget has no effect while texture streaming is off for this export.");
		}
	}
	return String();
}

void GodotNoaTextureStreamingPlugin::apply_to_project_settings(const Ref<EditorExportPreset> &p_preset, const HashSet<String> &p_features, ProjectSettings::CustomMap &r_custom) {
	ERR_FAIL_COND(p_preset.is_null());

	auto set_value = [&](const String &p_key, const Variant &p_value) {
		r_custom[p_key] = p_value;
		for (const String &feature : p_features) {
			const String override_key = p_key + "." + feature;
			if (ProjectSettings::get_singleton()->has_setting(override_key)) {
				r_custom[override_key] = p_value;
			}
		}
	};

	const int mode = p_preset->get(OPTION_MODE);
	const int budget = p_preset->get(OPTION_BUDGET);
	const int lowest = p_preset->get(OPTION_LOWEST);

	if (mode == MODE_ON) {
		set_value(SETTING_ENABLED, true);
	} else if (mode == MODE_OFF) {
		set_value(SETTING_ENABLED, false);
		return; // The rest has no effect without streaming.
	}
	if (budget > 0) {
		set_value(SETTING_BUDGET_ENABLED, true);
		set_value(SETTING_BUDGET_MB, budget);
	}
	if (lowest >= 0) {
		set_value(SETTING_MAX_LOD, CLAMP(lowest, 0, 13));
	}
}
