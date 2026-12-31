/**************************************************************************/
/*  godot_noa_size_profile.h                                              */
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

#include "editor/export/editor_export_plugin.h"

// Godot-Noa: export option "Size Profile". One choice for "make this export as small as it sensibly gets". The profile
// does not add a compressor of its own: it fixes the values of the options that already exist (Compress Files, Strip
// Unused Files, Convert Gray Textures, Compress Lossless Textures, .NET size mode, slim template, web download
// compression) through the preset's value overrides. An overridden option is hidden in the export dialog and
// reads as the profile's value; set the profile to Custom to see and edit every option again. Options that lose
// image quality on purpose (Lower Texture Resolution) are never set by a profile. The export log lists what the
// profile set. Project files are never changed. See docs/godot-noa/EXTRA_SMALL.md.
class GodotNoaSizeProfilePlugin : public EditorExportPlugin {
	GDSOFTCLASS(GodotNoaSizeProfilePlugin, EditorExportPlugin);

public:
	static constexpr const char *OPTION_PROFILE = "godot_noa/size_profile";

	enum Profile {
		PROFILE_CUSTOM,
		PROFILE_SMALL,
		PROFILE_EXTRA_SMALL,
	};

	// The option values a profile fixes for p_platform (empty for Custom). Only names of options that exist in some
	// platform; a name the platform does not have is harmless.
	static Dictionary get_profile_values(Profile p_profile, const Ref<EditorExportPlatform> &p_platform, const Ref<EditorExportPreset> &p_preset);

protected:
	String get_name() const override { return "GodotNoaSizeProfile"; }
	// Needed for the overrides: they are only asked of plugins that support the platform.
	bool supports_platform(const Ref<EditorExportPlatform> &p_export_platform) const override { return true; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	Dictionary _get_export_options_overrides(const Ref<EditorExportPlatform> &p_platform) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
};
