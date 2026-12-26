/**************************************************************************/
/*  godot_noa_texture_streaming.h                                         */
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

#include "core/config/project_settings.h"
#include "core/templates/hash_set.h"
#include "editor/export/editor_export_plugin.h"

// Godot-Noa: export options that switch texture streaming (and its memory budget) for one export preset, so one
// project can stream on Android and not on a PC build. The values go into the exported project.binary only; the
// project's own settings stay untouched. See docs/godot-noa/TEXTURE_STREAMING.md.
class GodotNoaTextureStreamingPlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaTextureStreamingPlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_MODE = "godot_noa/texture_streaming/mode";
	static constexpr const char *OPTION_BUDGET = "godot_noa/texture_streaming/memory_budget_mb";
	static constexpr const char *OPTION_LOWEST = "godot_noa/texture_streaming/lowest_quality_mip";

	enum Mode {
		MODE_PROJECT_SETTINGS,
		MODE_ON,
		MODE_OFF,
	};

	// Puts the preset's choices into the settings that get written to project.binary. A feature override of the
	// project (for example "enabled.android") would win over the plain setting at run time, so the override keys
	// that apply to this export are replaced as well.
	static void apply_to_project_settings(const Ref<EditorExportPreset> &p_preset, const HashSet<String> &p_features, ProjectSettings::CustomMap &r_custom);

protected:
	String get_name() const override { return "GodotNoaTextureStreaming"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	String _get_export_option_warning(const Ref<EditorExportPlatform> &p_platform, const String &p_option) const override;
};
