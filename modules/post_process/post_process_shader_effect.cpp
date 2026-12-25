/**************************************************************************/
/*  post_process_shader_effect.cpp                                        */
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

#include "post_process_shader_effect.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"

#include "modules/modules_enabled.gen.h" // For visual_shader.

#ifdef MODULE_VISUAL_SHADER_ENABLED
#include "modules/visual_shader/visual_shader.h"
#include "modules/visual_shader/vs_nodes/visual_shader_nodes.h"
#endif

void PostProcessShaderEffect::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_material", "material"), &PostProcessShaderEffect::set_material);
	ClassDB::bind_method(D_METHOD("get_material"), &PostProcessShaderEffect::get_material);
	ClassDB::bind_static_method("PostProcessShaderEffect", D_METHOD("create_template_shader"), &PostProcessShaderEffect::create_template_shader);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial"), "set_material", "get_material");
}

void PostProcessShaderEffect::set_material(const Ref<ShaderMaterial> &p_material) {
	if (material.is_valid()) {
		material->disconnect_changed(callable_mp((Resource *)this, &Resource::emit_changed));
	}
	material = p_material;
	if (material.is_valid()) {
		material->connect_changed(callable_mp((Resource *)this, &Resource::emit_changed));
	}
	emit_changed();
}

Ref<ShaderMaterial> PostProcessShaderEffect::get_material() const {
	return material;
}

#ifdef MODULE_VISUAL_SHADER_ENABLED

static int _find_port(const Ref<VisualShaderNode> &p_node, const String &p_name, bool p_input) {
	const int count = p_input ? p_node->get_input_port_count() : p_node->get_output_port_count();
	for (int i = 0; i < count; i++) {
		if ((p_input ? p_node->get_input_port_name(i) : p_node->get_output_port_name(i)) == p_name) {
			return i;
		}
	}
	return -1;
}

Ref<Shader> PostProcessShaderEffect::create_template_shader() {
	Ref<VisualShader> shader;
	shader.instantiate();
	shader->set_mode(Shader::MODE_SPATIAL);
	shader->set("flags/unshaded", true);
	shader->set("flags/depth_test_disabled", true);
	shader->set("flags/fog_disabled", true);
	shader->set("modes/cull", 2); // Disabled: the quad is seen from either side.

	// Vertex: identity matrices put the quad straight into clip space, so it covers the whole screen.
	Ref<VisualShaderNode> vertex_output = shader->get_node(VisualShader::TYPE_VERTEX, VisualShader::NODE_ID_OUTPUT);
	const int modelview_port = _find_port(vertex_output, "Model View Matrix", true);
	const int projection_port = _find_port(vertex_output, "Projection Matrix", true);
	ERR_FAIL_COND_V(modelview_port < 0 || projection_port < 0, shader);

	Ref<VisualShaderNodeTransformConstant> modelview;
	modelview.instantiate();
	shader->add_node(VisualShader::TYPE_VERTEX, modelview, Vector2(-300, 0), 2);
	shader->connect_nodes(VisualShader::TYPE_VERTEX, 2, 0, VisualShader::NODE_ID_OUTPUT, modelview_port);

	Ref<VisualShaderNodeTransformConstant> projection;
	projection.instantiate();
	shader->add_node(VisualShader::TYPE_VERTEX, projection, Vector2(-300, 200), 3);
	shader->connect_nodes(VisualShader::TYPE_VERTEX, 3, 0, VisualShader::NODE_ID_OUTPUT, projection_port);

	// Fragment: screen colour to albedo, faded by the "intensity" parameter.
	Ref<VisualShaderNode> fragment_output = shader->get_node(VisualShader::TYPE_FRAGMENT, VisualShader::NODE_ID_OUTPUT);
	const int albedo_port = _find_port(fragment_output, "Albedo", true);
	const int alpha_port = _find_port(fragment_output, "Alpha", true);
	ERR_FAIL_COND_V(albedo_port < 0 || alpha_port < 0, shader);

	Ref<VisualShaderNodeTexture> screen;
	screen.instantiate();
	screen->set_source(VisualShaderNodeTexture::SOURCE_SCREEN);
	shader->add_node(VisualShader::TYPE_FRAGMENT, screen, Vector2(-600, 0), 2);
	shader->connect_nodes(VisualShader::TYPE_FRAGMENT, 2, 0, VisualShader::NODE_ID_OUTPUT, albedo_port);

	Ref<VisualShaderNodeFloatParameter> intensity;
	intensity.instantiate();
	intensity->set_parameter_name("intensity");
	intensity->set_default_value_enabled(true);
	intensity->set_default_value(1.0f);
	shader->add_node(VisualShader::TYPE_FRAGMENT, intensity, Vector2(-600, 300), 3);
	shader->connect_nodes(VisualShader::TYPE_FRAGMENT, 3, 0, VisualShader::NODE_ID_OUTPUT, alpha_port);

	return shader;
}

#else

Ref<Shader> PostProcessShaderEffect::create_template_shader() {
	return Ref<Shader>();
}

#endif // MODULE_VISUAL_SHADER_ENABLED

PostProcessShaderEffect::PostProcessShaderEffect() {
	set_intensity(1.0f);
	if (Engine::get_singleton()->is_editor_hint()) {
		// A new effect made in the editor starts with a working graph to build on.
		Ref<Shader> shader = create_template_shader();
		if (shader.is_valid()) {
			Ref<ShaderMaterial> new_material;
			new_material.instantiate();
			new_material->set_shader(shader);
			new_material->set_render_priority(Material::RENDER_PRIORITY_MAX);
			set_material(new_material);
		}
	}
}
