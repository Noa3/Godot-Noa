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

#include "core/object/class_db.h"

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

// Adds an override of the post_process module to the profile, created through ClassDB so that the module stays optional.
Ref<Resource> _add_override(Ref<Resource> &r_profile, const StringName &p_class) {
	if (!ClassDB::class_exists("PostProcessProfile") || !ClassDB::class_exists(p_class)) {
		return Ref<Resource>();
	}
	if (r_profile.is_null()) {
		r_profile = Ref<Resource>(Object::cast_to<Resource>(ClassDB::instantiate("PostProcessProfile")));
	}
	Ref<Resource> ov = Ref<Resource>(Object::cast_to<Resource>(ClassDB::instantiate(p_class)));
	if (ov.is_valid() && r_profile.is_valid()) {
		r_profile->call("add_override", ov);
	}
	return ov;
}

} // namespace

int UnityVolumeConverter::apply_profile(const String &p_profile_path, const Ref<Environment> &p_env, Ref<CameraAttributesPractical> &r_attributes, Ref<Resource> &r_post_profile) {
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
		} else if (name == "Vignette") {
			if (_param(d.data, "intensity", v) && UnityYAML::to_float(v, 0.0) > 0.0) {
				Ref<Resource> ov = _add_override(r_post_profile, "PostProcessVignette");
				if (ov.is_valid()) {
					ov->set("intensity", UnityYAML::to_float(v, 0.0));
					if (_param(d.data, "smoothness", v)) {
						ov->set("smoothness", UnityYAML::to_float(v, 0.2));
					} else {
						ov->set("smoothness", 0.2); // Unity's default differs from the module's.
					}
					ov->set("roundness", _param(d.data, "rounded", v) && UnityYAML::to_int(v, 0) != 0 ? 1.0 : 0.0);
					if (_param(d.data, "color", v) && v.get_type() == Variant::DICTIONARY) {
						Dictionary c = v;
						ov->set("color", Color(UnityYAML::to_float(c.get("r", 0), 0), UnityYAML::to_float(c.get("g", 0), 0), UnityYAML::to_float(c.get("b", 0), 0), 1));
					}
					UnityImportReport::count("converted:Volume Vignette -> PostProcessVignette (center is not converted)");
					applied++;
					continue;
				}
				UnityImportReport::count("component:Volume effect Vignette (post_process module not built in, not applied)");
			}
		} else if (name == "ChromaticAberration") {
			if (_param(d.data, "intensity", v) && UnityYAML::to_float(v, 0.0) > 0.0) {
				Ref<Resource> ov = _add_override(r_post_profile, "PostProcessChromaticAberration");
				if (ov.is_valid()) {
					ov->set("intensity", UnityYAML::to_float(v, 0.0));
					UnityImportReport::count("converted:Volume Chromatic Aberration -> PostProcessChromaticAberration");
					applied++;
					continue;
				}
				UnityImportReport::count("component:Volume effect ChromaticAberration (post_process module not built in, not applied)");
			}
		} else if (name == "FilmGrain") {
			if (_param(d.data, "intensity", v) && UnityYAML::to_float(v, 0.0) > 0.0) {
				Ref<Resource> ov = _add_override(r_post_profile, "PostProcessFilmGrain");
				if (ov.is_valid()) {
					ov->set("intensity", UnityYAML::to_float(v, 0.0));
					if (_param(d.data, "response", v)) {
						ov->set("response", UnityYAML::to_float(v, 0.8));
					}
					// The grain presets (Thin1/2, Medium1-6, Large1/2) become a grain size of 1, 2 and 3 pixels; a custom texture is ignored.
					if (_param(d.data, "type", v)) {
						const int t = (int)UnityYAML::to_int(v, 0);
						ov->set("size", t <= 1 ? 1.0 : (t <= 7 ? 2.0 : 3.0));
					}
					UnityImportReport::count("converted:Volume Film Grain -> PostProcessFilmGrain (grain texture presets become a size)");
					applied++;
					continue;
				}
				UnityImportReport::count("component:Volume effect FilmGrain (post_process module not built in, not applied)");
			}
		} else if (name == "DepthOfField") {
			if (_param(d.data, "mode", v) && UnityYAML::to_int(v, 0) != 0) {
				const bool bokeh = UnityYAML::to_int(v, 0) == 2;
				// With the post_process module the effect stays a volume override (Unity's Volume can change it, so can ours).
				Ref<Resource> ov = _add_override(r_post_profile, "PostProcessDepthOfField");
				if (ov.is_valid()) {
					if (bokeh) {
						// Bokeh is a real lens: focus distance (m), focal length (mm) and aperture (f-stop).
						ov->set("mode", 0);
						ov->set("focus_distance", _param(d.data, "focusDistance", v) ? MAX(UnityYAML::to_float(v, 10.0), 0.05) : 10.0);
						ov->set("focal_length", _param(d.data, "focalLength", v) ? MAX(UnityYAML::to_float(v, 50.0), 1.0) : 50.0);
						ov->set("aperture", _param(d.data, "aperture", v) ? MAX(UnityYAML::to_float(v, 5.6), 0.1) : 5.6);
						UnityImportReport::count("converted:Volume Depth Of Field (Bokeh) -> PostProcessDepthOfField (physical lens; blade count, curvature and rotation are not applied)");
					} else {
						// Gaussian blurs everything behind "start", fully at "end".
						double start = _param(d.data, "gaussianStart", v) ? UnityYAML::to_float(v, 10.0) : 10.0;
						double end = _param(d.data, "gaussianEnd", v) ? UnityYAML::to_float(v, 30.0) : 30.0;
						double radius = _param(d.data, "gaussianMaxRadius", v) ? UnityYAML::to_float(v, 1.0) : 1.0;
						ov->set("mode", 1);
						ov->set("far_enabled", true);
						ov->set("near_enabled", false);
						ov->set("far_distance", MAX(start, 0.0));
						ov->set("far_transition", MAX(end - start, 0.1));
						ov->set("blur_amount", CLAMP(0.1 * radius, 0.01, 0.5));
						UnityImportReport::count("converted:Volume Depth Of Field (Gaussian) -> PostProcessDepthOfField (range mode, far blur only)");
					}
					applied++;
					continue;
				}
				if (r_attributes.is_null()) {
					r_attributes.instantiate();
				}
				double start = 10.0, end = 30.0, radius = 1.0;
				if (bokeh) {
					// Bokeh keeps the focus distance sharp: far blur begins there and grows over the same distance again.
					start = 10.0;
					if (_param(d.data, "focusDistance", v)) {
						start = UnityYAML::to_float(v, 10.0);
					}
					end = start * 2.0;
					radius = 1.0;
				} else {
					if (_param(d.data, "gaussianStart", v)) {
						start = UnityYAML::to_float(v, 10.0);
					}
					if (_param(d.data, "gaussianEnd", v)) {
						end = UnityYAML::to_float(v, 30.0);
					}
					if (_param(d.data, "gaussianMaxRadius", v)) {
						radius = UnityYAML::to_float(v, 1.0);
					}
				}
				r_attributes->set_dof_blur_far_enabled(true);
				r_attributes->set_dof_blur_far_distance(start);
				r_attributes->set_dof_blur_far_transition(MAX(end - start, 0.1));
				r_attributes->set_dof_blur_amount(CLAMP(0.1 * radius, 0.01, 0.5));
				UnityImportReport::count(bokeh ? "converted:Volume Depth Of Field (Bokeh) -> far blur of the camera attributes (approximation)" : "converted:Volume Depth Of Field (Gaussian) -> far blur of the camera attributes");
				applied++;
			}
		} else if (name == "MotionBlur") {
			if (_param(d.data, "intensity", v) && UnityYAML::to_float(v, 0.0) > 0.0) {
				Ref<Resource> ov = _add_override(r_post_profile, "PostProcessMotionBlur");
				if (ov.is_valid()) {
					// Unity scales the whole velocity by the intensity, so the shutter is fully open here and the intensity does the rest.
					ov->set("intensity", CLAMP(UnityYAML::to_float(v, 0.0), 0.0, 1.0));
					ov->set("shutter_angle", 360.0);
					// Mode 0 is "Camera Only" (the default), 1 "Camera And Objects".
					ov->set("object_motion", _param(d.data, "mode", v) && UnityYAML::to_int(v, 0) == 1);
					// Quality 0, 1, 2 (Low, Medium, High; Low is the default) are the qualities 1, 2, 3 here.
					ov->set("quality", _param(d.data, "quality", v) ? CLAMP((int)UnityYAML::to_int(v, 0), 0, 2) + 1 : 1);
					if (_param(d.data, "clamp", v)) {
						ov->set("max_blur_length", CLAMP(UnityYAML::to_float(v, 0.05), 0.005, 0.2));
					}
					UnityImportReport::count("converted:Volume Motion Blur -> PostProcessMotionBlur (the blur strength is an approximation of Unity's)");
					applied++;
					continue;
				}
				UnityImportReport::count("component:Volume effect MotionBlur (post_process module not built in, not applied)");
			}
		} else if (name == "LensDistortion" || name == "PaniniProjection" || name == "WhiteBalance" || name == "LiftGammaGain" || name == "ChannelMixer" || name == "ColorCurves" || name == "SplitToning" || name == "ShadowsMidtonesHighlights" || name == "ColorLookup" || name == "ScreenSpaceLensFlare") {
			UnityImportReport::count("component:Volume effect " + name + " (no Godot counterpart, not applied)");
		}
	}
	return applied;
}
