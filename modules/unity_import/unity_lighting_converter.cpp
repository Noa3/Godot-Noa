/**************************************************************************/
/*  unity_lighting_converter.cpp                                          */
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
#include "unity_lighting_converter.h"

Variant UnityLightingConverter::_get(const Dictionary &p_primary, const Dictionary &p_fallback, const char *p_key) {
	if (p_primary.has(p_key)) {
		return p_primary[p_key];
	}
	if (p_fallback.has(p_key)) {
		return p_fallback[p_key];
	}
	return Variant();
}

bool UnityLightingConverter::apply_light(Light3D *p_light, const Dictionary &p_light_data, Vector<String> &r_notes) {
	const int mode = (int)UnityYAML::to_int(p_light_data.get("m_Lightmapping", MODE_REALTIME), MODE_REALTIME);
	bool baked = false;
	switch (mode) {
		case MODE_BAKED: {
			// Godot has no light that is baked only: a static light still lights dynamic objects directly.
			p_light->set_bake_mode(Light3D::BAKE_STATIC);
			baked = true;
			r_notes.push_back("Baked light mode: the light also lights objects in real time in Godot (Unity bakes its direct light too).");
		} break;
		case MODE_MIXED: {
			// Mixed (Baked Indirect): indirect light is baked, direct light and shadows stay real-time, which is what
			// BAKE_DYNAMIC does with a LightmapGI node.
			p_light->set_bake_mode(Light3D::BAKE_DYNAMIC);
			baked = true;
		} break;
		default: {
			// Realtime: stays BAKE_DYNAMIC (the default, so SDFGI keeps using it). finish_lights() turns it into
			// BAKE_DISABLED only when the scene gets a LightmapGI node.
			p_light->set_bake_mode(Light3D::BAKE_DYNAMIC);
			p_light->set_meta("_unity_realtime_light", true);
		} break;
	}
	p_light->set_param(Light3D::PARAM_INDIRECT_ENERGY, (float)UnityYAML::to_float(p_light_data.get("m_BounceIntensity", 1.0), 1.0));
	return baked;
}

void UnityLightingConverter::apply_renderer(GeometryInstance3D *p_instance, const Dictionary &p_game_object, const Dictionary &p_renderer, Vector<String> &r_notes) {
	const int flags = (int)UnityYAML::to_int(p_game_object.get("m_StaticEditorFlags", 0), 0);
	const int receive_gi = (int)UnityYAML::to_int(p_renderer.get("m_ReceiveGI", 1), 1); // 1 = lightmaps, 2 = light probes.
	const double scale = UnityYAML::to_float(p_renderer.get("m_ScaleInLightmap", 1.0), 1.0);

	if (!(flags & STATIC_CONTRIBUTE_GI)) {
		// Not static for GI: lit by probes / SDFGI, does not appear in the lightmap.
		p_instance->set_gi_mode(GeometryInstance3D::GI_MODE_DYNAMIC);
		return;
	}
	if (receive_gi == 2) {
		r_notes.push_back("Receive Global Illumination = Light Probes on a static object: it is baked into the lightmap in Godot.");
	}
	if (scale <= 0.0) {
		p_instance->set_gi_mode(GeometryInstance3D::GI_MODE_DYNAMIC);
		r_notes.push_back("Scale In Lightmap 0 (excluded from the lightmap): the object receives dynamic GI instead.");
		return;
	}
	p_instance->set_gi_mode(GeometryInstance3D::GI_MODE_STATIC);
	if (scale < 0.75) {
		r_notes.push_back("Scale In Lightmap below 1: Godot cannot lower the texel density of a single object, 1x was used.");
	}
	GeometryInstance3D::LightmapScale ls = GeometryInstance3D::LIGHTMAP_SCALE_1X;
	if (scale >= 6.0) {
		ls = GeometryInstance3D::LIGHTMAP_SCALE_8X;
	} else if (scale >= 3.0) {
		ls = GeometryInstance3D::LIGHTMAP_SCALE_4X;
	} else if (scale >= 1.5) {
		ls = GeometryInstance3D::LIGHTMAP_SCALE_2X;
	}
	p_instance->set_lightmap_scale(ls);
}

LightmapGI *UnityLightingConverter::make_lightmap_gi(const Dictionary &p_settings, const Dictionary &p_lighting, bool p_has_baked_lights, Vector<String> &r_notes, float &r_indirect_scale) {
	r_indirect_scale = 1.0f;
	// Settings from the LightingSettings asset win over the scene's own LightmapSettings (older Unity versions
	// keep everything in the scene: m_GISettings and m_LightmapEditorSettings).
	Dictionary gi = p_settings.get("m_GISettings", Dictionary());
	Dictionary editor = p_settings.get("m_LightmapEditorSettings", Dictionary());
	Dictionary a = p_lighting;
	Dictionary b = editor;
	Dictionary c = gi;

	const Variant enabled = _get(a, c, "m_EnableBakedLightmaps");
	const bool baked_enabled = enabled.get_type() == Variant::NIL || UnityYAML::to_int(enabled, 1) != 0;
	bool has_data = false;
	if (p_settings.get("m_LightingDataAsset", Variant()).get_type() == Variant::DICTIONARY) {
		has_data = UnityYAML::to_int(Dictionary(p_settings["m_LightingDataAsset"]).get("fileID", 0), 0) != 0;
	}
	if (!baked_enabled || (!p_has_baked_lights && !has_data)) {
		return nullptr;
	}

	LightmapGI *gi_node = memnew(LightmapGI);
	gi_node->set_name("LightmapGI");

	Variant v = _get(a, b, "m_PVRBounces");
	if (v.get_type() != Variant::NIL) {
		gi_node->set_bounces(CLAMP((int)UnityYAML::to_int(v, 2), 0, 6));
	}
	v = _get(a, c, "m_BounceScale");
	if (v.get_type() != Variant::NIL) {
		gi_node->set_bounce_indirect_energy(CLAMP((float)UnityYAML::to_float(v, 1.0), 0.0f, 2.0f));
	}
	v = _get(a, c, "m_IndirectOutputScale");
	if (v.get_type() != Variant::NIL) {
		r_indirect_scale = (float)UnityYAML::to_float(v, 1.0);
	}
	v = _get(a, b, "m_PVRSampleCount");
	if (v.get_type() != Variant::NIL) {
		const int64_t samples = UnityYAML::to_int(v, 512);
		LightmapGI::BakeQuality q = LightmapGI::BAKE_QUALITY_HIGH;
		if (samples <= 64) {
			q = LightmapGI::BAKE_QUALITY_LOW;
		} else if (samples <= 256) {
			q = LightmapGI::BAKE_QUALITY_MEDIUM;
		} else if (samples > 1024) {
			q = LightmapGI::BAKE_QUALITY_ULTRA;
		}
		gi_node->set_bake_quality(q);
	}
	v = _get(a, b, "m_BakeResolution");
	if (v.get_type() != Variant::NIL) {
		// Unity: texels per unit (default 40). Godot: texel density multiplier (default 1).
		gi_node->set_texel_scale(CLAMP((float)UnityYAML::to_float(v, 40.0) / 40.0f, 0.01f, 100.0f));
	}
	v = _get(a, b, "m_LightmapMaxSize");
	if (v.get_type() == Variant::NIL) {
		v = _get(a, b, "m_AtlasSize");
	}
	if (v.get_type() != Variant::NIL) {
		gi_node->set_max_texture_size(CLAMP((int)UnityYAML::to_int(v, 2048), 2048, 16384));
	}

	// Notes for settings that are not mapped. Only reported when they differ from a plain setup.
	if (_get(a, b, "m_PVRDirectSampleCount").get_type() != Variant::NIL || _get(a, b, "m_PVREnvironmentSampleCount").get_type() != Variant::NIL) {
		r_notes.push_back("Direct and environment sample counts have no counterpart; the total sample count selects the bake quality.");
	}
	if (UnityYAML::to_int(_get(a, b, "m_AO"), 0) != 0) {
		r_notes.push_back("Baked ambient occlusion (Lightmapping Settings) is not mapped.");
	}
	if (UnityYAML::to_int(_get(a, b, "m_FinalGather"), 0) != 0) {
		r_notes.push_back("Final Gather is not mapped.");
	}
	if (UnityYAML::to_int(_get(a, c, "m_EnableRealtimeLightmaps"), 0) != 0) {
		r_notes.push_back("Realtime Global Illumination (Enlighten) is not mapped; use SDFGI for dynamic GI.");
	}
	if (UnityYAML::to_int(_get(a, b, "m_MixedBakeMode"), 0) != 0) {
		r_notes.push_back("Mixed lighting mode Shadowmask or Subtractive is not mapped: Mixed lights behave as Baked Indirect (indirect baked, direct light and shadows real-time), and the shadowmask mode of the LightmapGI node was left off.");
	}
	r_notes.push_back("A LightmapGI node was added from the lighting settings but no bake was started; bake it in the editor.");
	return gi_node;
}

static void _finish_lights(Node *p_node, bool p_has_lightmap, float p_scale) {
	if (Light3D *l = Object::cast_to<Light3D>(p_node)) {
		if (p_has_lightmap) {
			l->set_param(Light3D::PARAM_INDIRECT_ENERGY, l->get_param(Light3D::PARAM_INDIRECT_ENERGY) * p_scale);
			if (l->has_meta("_unity_realtime_light")) {
				// Unity realtime lights are not part of a lightmap bake.
				l->set_bake_mode(Light3D::BAKE_DISABLED);
			}
		}
		l->remove_meta("_unity_realtime_light");
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_finish_lights(p_node->get_child(i), p_has_lightmap, p_scale);
	}
}

void UnityLightingConverter::finish_lights(Node *p_root, bool p_has_lightmap, float p_indirect_scale) {
	if (p_root) {
		_finish_lights(p_root, p_has_lightmap, p_indirect_scale);
	}
}

Node3D *UnityLightingConverter::make_probe_group(const Dictionary &p_group, const String &p_name) {
	Variant list = p_group.get("m_SourcePositions", Array());
	if (list.get_type() != Variant::ARRAY) {
		return nullptr;
	}
	Array positions = list;
	if (positions.is_empty()) {
		return nullptr;
	}
	Node3D *holder = memnew(Node3D);
	holder->set_name(p_name + " Probes");
	for (int i = 0; i < positions.size(); i++) {
		Vector3 p = UnityYAML::to_vector3(positions[i]);
		LightmapProbe *probe = memnew(LightmapProbe);
		probe->set_name("Probe" + itos(i));
		probe->set_position(Vector3(p.x, p.y, -p.z));
		holder->add_child(probe, true);
	}
	return holder;
}
