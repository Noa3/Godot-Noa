/**************************************************************************/
/*  unity_lighting_converter.h                                            */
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
#include "unity_yaml.h"

#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/lightmap_gi.h"
#include "scene/3d/lightmap_probe.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/visual_instance_3d.h"

// Maps Unity's global illumination settings to Godot (docs/godot-noa/UNITY_QUALITY.md has the table):
//  - Light: mode (Realtime/Mixed/Baked) -> light_bake_mode (Mixed = BAKE_DYNAMIC, Baked = BAKE_STATIC), Indirect Multiplier -> light_indirect_energy.
//  - Renderer: Contribute GI (static flag), Receive GI and Scale In Lightmap -> gi_mode, lightmap_scale.
//  - LightingSettings / LightmapSettings: bounces, samples, resolution -> a LightmapGI node. The node is only
//    created when the scene uses baked lighting, and no bake is started.
//  - LightProbeGroup -> LightmapProbe nodes.
// Everything that has no counterpart is returned as a note for the import report.
class UnityLightingConverter {
public:
	enum ClassId {
		CLASS_LIGHTMAP_SETTINGS = 157,
		CLASS_LIGHT_PROBE_GROUP = 220,
		CLASS_LIGHTING_SETTINGS = 850595691,
	};

	enum LightMode { // Unity's LightmapBakeType values.
		MODE_MIXED = 1,
		MODE_BAKED = 2,
		MODE_REALTIME = 4,
	};

	enum StaticFlag {
		STATIC_CONTRIBUTE_GI = 1,
	};

	// Returns true when the light takes part in baking (Mixed or Baked).
	static bool apply_light(Light3D *p_light, const Dictionary &p_light_data, Vector<String> &r_notes);
	static void apply_renderer(GeometryInstance3D *p_instance, const Dictionary &p_game_object, const Dictionary &p_renderer, Vector<String> &r_notes);

	// p_settings: LightmapSettings document data of the scene, p_lighting: the LightingSettings asset (may be empty).
	// Returns nullptr when the scene does not use baked lighting. r_indirect_scale is Unity's Indirect Intensity.
	static LightmapGI *make_lightmap_gi(const Dictionary &p_settings, const Dictionary &p_lighting, bool p_has_baked_lights, Vector<String> &r_notes, float &r_indirect_scale);
	// Final pass over the converted scene. With a LightmapGI node: Unity's Indirect Intensity (no global Godot
	// counterpart) is multiplied into every light and Realtime lights become BAKE_DISABLED. Without one, Realtime
	// lights keep the default so SDFGI still sees them. Always removes the marker meta.
	static void finish_lights(Node *p_root, bool p_has_lightmap, float p_indirect_scale);

	static Node3D *make_probe_group(const Dictionary &p_group, const String &p_name);

private:
	static Variant _get(const Dictionary &p_primary, const Dictionary &p_fallback, const char *p_key);
};
