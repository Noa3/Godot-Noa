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

	// The editor makes a ShaderMaterial for this property when an effect is created in the inspector or in a dialog
	// (it must not be the default value of the property). set_material() gives such a new, empty material the template shader.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_material", "get_material");
}

void PostProcessShaderEffect::set_material(const Ref<ShaderMaterial> &p_material) {
	if (material.is_valid()) {
		material->disconnect_changed(callable_mp((Resource *)this, &Resource::emit_changed));
	}
	material = p_material;
	if (material.is_valid() && Engine::get_singleton()->is_editor_hint() && material->get_shader().is_null() && material->get_path().is_empty()) {
		// A new material made in the editor starts with a working graph to build on.
		material->set_shader(create_template_shader());
	}
	if (material.is_valid()) {
		material->connect_changed(callable_mp((Resource *)this, &Resource::emit_changed));
	}
	emit_changed();
}

Ref<ShaderMaterial> PostProcessShaderEffect::get_material() const {
	return material;
}

#ifdef MODULE_VISUAL_SHADER_ENABLED

Ref<Shader> PostProcessShaderEffect::create_template_shader() {
	Ref<VisualShader> shader;
	shader.instantiate();
	shader->set_mode(Shader::MODE_POST_PROCESS);

	// The image so far goes straight through; the user builds the effect between the two nodes.
	Ref<VisualShaderNodeInput> color;
	color.instantiate();
	color->set_input_name("color");
	shader->add_node(VisualShader::TYPE_POST_PROCESS, color, Vector2(-400, 0), 2);
	shader->connect_nodes(VisualShader::TYPE_POST_PROCESS, 2, 0, VisualShader::NODE_ID_OUTPUT, 0);

	return shader;
}

#else

Ref<Shader> PostProcessShaderEffect::create_template_shader() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(R"(shader_type post_process;

void process() {
	// COLOR holds the image so far; change it to build the effect.
}
)");
	return shader;
}

#endif // MODULE_VISUAL_SHADER_ENABLED

void PostProcessShaderEffect::_make_template_material() {
	// Only for an effect that was just made in the editor: one that was loaded has a path, and keeps its material
	// (or the lack of one).
	if (material.is_valid() || !get_path().is_empty()) {
		return;
	}
	Ref<Shader> shader = create_template_shader();
	if (shader.is_null()) {
		return;
	}
	Ref<ShaderMaterial> new_material;
	new_material.instantiate();
	new_material->set_shader(shader);
	set_material(new_material);
}

PostProcessShaderEffect::PostProcessShaderEffect() {
	set_intensity(1.0f);
	if (Engine::get_singleton()->is_editor_hint()) {
		// A new effect made in the editor starts with a working graph to build on. This waits until the object is
		// really in use, so the editor's probe for default property values does not see a material as the default.
		callable_mp(this, &PostProcessShaderEffect::_make_template_material).call_deferred();
	}
}
