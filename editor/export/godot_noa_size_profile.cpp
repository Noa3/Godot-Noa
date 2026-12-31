/**************************************************************************/
/*  godot_noa_size_profile.cpp                                            */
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

#include "godot_noa_size_profile.h"

#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/export/godot_noa_compress_files.h"
#include "editor/export/godot_noa_grey_textures.h"
#include "editor/export/godot_noa_slim_template.h"
#include "editor/export/godot_noa_strip_unused.h"
#include "editor/export/godot_noa_vram_compress.h"

void GodotNoaSizeProfilePlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	// update_visibility: changing the profile recomputes the overrides, so the hidden options follow at once.
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::INT, OPTION_PROFILE, PROPERTY_HINT_ENUM, "Custom,Small,Extra Small"), PROFILE_CUSTOM, true));
}

Dictionary GodotNoaSizeProfilePlugin::get_profile_values(Profile p_profile, const Ref<EditorExportPlatform> &p_platform, const Ref<EditorExportPreset> &p_preset) {
	Dictionary values;
	if (p_profile == PROFILE_CUSTOM) {
		return values;
	}

	// Small: nothing that changes a single pixel or sample. Smaller pack, smaller .NET part, smaller web download.
	values[GodotNoaStripUnusedPlugin::OPTION_FILES] = (int)GodotNoaStripUnusedPlugin::FILES_LEAVE_OUT;
	values[GodotNoaCompressFilesPlugin::OPTION_COMPRESS] = true;
	values[GodotNoaCompressFilesPlugin::OPTION_LEVEL] = 2; // Strong.
	if (EditorExportPlatform::texture_transform_encoder.encode) {
		values[GodotNoaCompressFilesPlugin::OPTION_TEXTURE_TRANSFORM] = true;
	}
	values[GodotNoaGreyTexturesPlugin::OPTION_ENABLE] = true; // Bit-identical result.
	values["dotnet/size_mode"] = 1; // Trimmed (see modules/mono Sdk/Desktop.props).
	values["godot_noa/compress_download"] = true; // Web.

	if (p_profile == PROFILE_EXTRA_SMALL) {
		// Slower to export, or lossy within a measured limit, and never silently: every lossy step has its own error
		// limit option (still visible and editable) and reports what it kept as it was.
		values[GodotNoaCompressFilesPlugin::OPTION_LEVEL] = 3; // Maximum: costs export time only.
		values[GodotNoaVramCompressPlugin::OPTION_ENABLE] = true; // Each texture is measured against its original.
		values["dotnet/include_debug_symbols"] = false; // C#: no .pdb (or .dbg for Native AOT); exception traces lose line numbers.
		// A slim template needs the engine source and a C++ toolchain on this computer, and the first export builds
		// it (10 to 40 minutes). Only asked for when it can work; the profile never fails an export for it.
		if (p_preset.is_valid() && p_preset->has(GodotNoaSlimTemplate::OPTION_NAME) && GodotNoaSlimTemplate::check_requirements().is_empty()) {
			values[GodotNoaSlimTemplate::OPTION_NAME] = true;
		}
	}
	return values;
}

Dictionary GodotNoaSizeProfilePlugin::_get_export_options_overrides(const Ref<EditorExportPlatform> &p_platform) const {
	if (get_export_preset().is_null()) {
		return Dictionary();
	}
	const Variant profile = get_option(OPTION_PROFILE);
	if (profile.get_type() != Variant::INT) {
		return Dictionary();
	}
	return get_profile_values((Profile)CLAMP(int(profile), 0, 2), p_platform, get_export_preset());
}

void GodotNoaSizeProfilePlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	const Ref<EditorExportPreset> preset = get_export_preset();
	if (preset.is_null() || !preset->has(OPTION_PROFILE)) {
		return;
	}
	const Profile profile = (Profile)CLAMP(int(preset->get(OPTION_PROFILE)), 0, 2);
	if (profile == PROFILE_CUSTOM) {
		return;
	}

	const Dictionary values = get_profile_values(profile, get_export_platform(), preset);
	String report = profile == PROFILE_SMALL ? TTR("Small. Nothing that changes a pixel or a sample. These options are set by the profile (set the profile to Custom to edit them):") : TTR("Extra Small. These options are set by the profile (set the profile to Custom to edit them):");
	Vector<String> keys;
	for (const Variant &key : values.keys()) {
		keys.push_back(key);
	}
	keys.sort();
	for (const String &key : keys) {
		if (preset->has(key)) { // Only options this platform has.
			report += vformat("\n  %s = %s", key, String(values[key]));
		}
	}
	if (int(preset->get(GodotNoaTextureScalePlugin::OPTION_SCALE)) == 0) {
		report += "\n" + TTR("Not set by any profile: Lower Texture Resolution (Godot Noa > Texture Scale). It loses detail on purpose and is the biggest remaining lever for texture-heavy games.");
	}
	get_export_platform()->add_message(EditorExportPlatform::EXPORT_MESSAGE_INFO, TTR("Size Profile"), report);
}
