/**************************************************************************/
/*  unity_volume_converter.cpp                                            */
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

#include "unity_volume_converter.h"

#include "unity_import_report.h"
#include "unity_package_scripts.h"
#include "unity_yaml.h"

namespace {

// A VolumeParameter is saved as {m_OverrideState, m_Value}; only an overridden parameter changes anything.
bool _param(const Dictionary &p_data, const char *p_name, Variant &r_value) {
	Variant v = p_data.get(p_name, Variant());
	if (v.get_type() != Variant::DICTIONARY) {
		return false;
	}
	Dictionary d = v;
	if (UnityYAML::to_int(d.get("m_OverrideState", 0), 0) == 0) {
		return false;
	}
	r_value = d.get("m_Value", Variant());
	return true;
}

} // namespace

int UnityVolumeConverter::apply_profile(const String &p_profile_path, const Ref<Environment> &p_env) {
	Vector<UnityYAML::Document> docs;
	if (p_env.is_null() || UnityYAML::parse_file(p_profile_path, docs) != OK) {
		return 0;
	}
	int applied = 0;
	for (const UnityYAML::Document &d : docs) {
		if (d.class_id != 114) {
			continue;
		}
		Variant script = d.data.get("m_Script", Variant());
		if (script.get_type() != Variant::DICTIONARY) {
			continue;
		}
		const UnityPackageScripts::Entry *known = UnityPackageScripts::find(String(Dictionary(script).get("guid", "")));
		if (!known) {
			continue;
		}
		const String name = known->name;
		Variant v;
		if (name == "Bloom") {
			if (_param(d.data, "intensity", v) && UnityYAML::to_float(v, 0.0) > 0.0) {
				p_env->set_glow_enabled(true);
				p_env->set_glow_intensity(UnityYAML::to_float(v, 0.8));
				p_env->set_glow_blend_mode(Environment::GLOW_BLEND_MODE_ADDITIVE);
				if (_param(d.data, "threshold", v)) {
					p_env->set_glow_hdr_bleed_threshold(UnityYAML::to_float(v, 0.9));
				}
				UnityImportReport::count("converted:Volume Bloom -> Environment glow");
				applied++;
			}
		} else if (name == "Tonemapping") {
			if (_param(d.data, "mode", v)) {
				const int mode = (int)UnityYAML::to_int(v, 0); // 0 None, 1 Neutral, 2 ACES.
				p_env->set_tonemapper(mode == 2 ? Environment::TONE_MAPPER_ACES : (mode == 1 ? Environment::TONE_MAPPER_NEUTRAL : Environment::TONE_MAPPER_LINEAR));
				UnityImportReport::count("converted:Volume Tonemapping -> Environment tone mapper");
				applied++;
			}
		} else if (name == "ColorAdjustments") {
			bool any = false;
			if (_param(d.data, "postExposure", v)) {
				p_env->set_tonemap_exposure(Math::pow(2.0, UnityYAML::to_float(v, 0.0)));
				any = true;
			}
			if (_param(d.data, "contrast", v)) {
				p_env->set_adjustment_enabled(true);
				p_env->set_adjustment_contrast(1.0 + UnityYAML::to_float(v, 0.0) / 100.0);
				any = true;
			}
			if (_param(d.data, "saturation", v)) {
				p_env->set_adjustment_enabled(true);
				p_env->set_adjustment_saturation(1.0 + UnityYAML::to_float(v, 0.0) / 100.0);
				any = true;
			}
			if (_param(d.data, "colorFilter", v) || _param(d.data, "hueShift", v)) {
				UnityImportReport::count("component:Volume effect Color Adjustments color filter and hue shift (no Godot counterpart, not applied)");
			}
			if (any) {
				UnityImportReport::count("converted:Volume Color Adjustments -> Environment adjustments");
				applied++;
			}
		} else if (name == "Vignette" || name == "DepthOfField" || name == "ChromaticAberration" || name == "MotionBlur" || name == "LensDistortion" || name == "FilmGrain" || name == "PaniniProjection" || name == "WhiteBalance" || name == "LiftGammaGain" || name == "ChannelMixer" || name == "ColorCurves" || name == "SplitToning" || name == "ShadowsMidtonesHighlights" || name == "ColorLookup" || name == "ScreenSpaceLensFlare") {
			UnityImportReport::count("component:Volume effect " + name + " (no Godot counterpart, not applied)");
		}
	}
	return applied;
}
