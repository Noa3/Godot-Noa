/**************************************************************************/
/*  translucency_hint_plugin.cpp                                          */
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

#include "translucency_hint_plugin.h"

#include "../material_types.h"

#include "core/config/project_settings.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/3d/light_3d.h"
#include "scene/gui/label.h"
#include "scene/scene_string_names.h"

static bool _material_uses_transmittance(Object *p_object) {
	if (Object::cast_to<SkinMaterial>(p_object) || Object::cast_to<TranslucentMaterial>(p_object)) {
		return true;
	}
	BaseMaterial3D *base = Object::cast_to<BaseMaterial3D>(p_object);
	return base && base->get_feature(BaseMaterial3D::FEATURE_SUBSURFACE_TRANSMITTANCE);
}

// True if a visible light with shadows is in the tree below p_node.
static bool _has_shadow_light(Node *p_node) {
	Light3D *light = Object::cast_to<Light3D>(p_node);
	if (light && light->has_shadow() && light->is_visible_in_tree()) {
		return true;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		if (_has_shadow_light(p_node->get_child(i))) {
			return true;
		}
	}
	return false;
}

bool EditorInspectorPluginTranslucencyHint::can_handle(Object *p_object) {
	return _material_uses_transmittance(p_object);
}

void EditorInspectorPluginTranslucencyHint::parse_begin(Object *p_object) {
	Node *scene = EditorNode::get_singleton() ? EditorNode::get_singleton()->get_edited_scene() : nullptr;

	Vector<String> hints;
	if (scene && !_has_shadow_light(scene)) {
		hints.push_back(TTR("Light shining through (transmittance) reads the shadow map of a light. No light with shadows is in the edited scene, so nothing shines through. Enable Shadow on a light."));
	}
	if (ProjectSettings::get_singleton()->has_setting("rendering/environment/subsurface_scattering/exact_thickness") &&
			!bool(GLOBAL_GET("rendering/environment/subsurface_scattering/exact_thickness"))) {
		hints.push_back(TTR("Project Settings > Rendering > Environment > Subsurface Scattering > Exact Thickness is off. Thin parts then read as about 5 cm thick and depths in the centimeter range do little. It is on in new projects."));
	}

	for (const String &hint : hints) {
		Label *label = memnew(Label);
		label->set_text(hint);
		label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		label->set_custom_minimum_size(Size2(0, 48) * EDSCALE);
		label->add_theme_color_override(SceneStringName(font_color), EditorNode::get_singleton()->get_editor_theme()->get_color(SNAME("warning_color"), EditorStringName(Editor)));
		add_custom_control(label);
	}
}
