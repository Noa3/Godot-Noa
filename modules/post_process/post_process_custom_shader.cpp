/**************************************************************************/
/*  post_process_custom_shader.cpp                                        */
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

#include "post_process_custom_shader.h"

#include "core/object/callable_mp.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/rendering_server.h"

PostProcessCustomRD *PostProcessCustomRD::singleton = nullptr;
int PostProcessCustomRD::live_shaders = 0;
bool PostProcessCustomRD::release_pending = false;

using RendererRD::MaterialStorage;

void PostProcessCustomRD::ShaderData::set_code(const String &p_code) {
	PostProcessCustomRD *rd_data = PostProcessCustomRD::get_singleton();
	ERR_FAIL_NULL(rd_data);

	code = p_code;
	valid = false;
	ubo_size = 0;
	uniforms.clear();

	if (code.is_empty()) {
		return; // Just invalid, but no error.
	}

	ShaderCompiler::GeneratedCode gen_code;
	ShaderCompiler::IdentifierActions actions;
	actions.entry_point_stages["process"] = ShaderCompiler::STAGE_COMPUTE;
	actions.uniforms = &uniforms;

	Error err = rd_data->compiler.compile(RSE::SHADER_POST_PROCESS, code, &actions, path, gen_code);
	ERR_FAIL_COND_MSG(err != OK, "Shader compilation failed.");

	if (version.is_null()) {
		version = rd_data->shader.version_create();
	} else {
		pipeline.free();
	}

	rd_data->shader.version_set_compute_code(version, gen_code.code, gen_code.uniforms, gen_code.stage_globals[ShaderCompiler::STAGE_COMPUTE], gen_code.defines);
	ERR_FAIL_COND(!rd_data->shader.version_is_valid(version));

	ubo_size = gen_code.uniform_total_size;
	ubo_offsets = gen_code.uniform_offsets;
	texture_uniforms = gen_code.texture_uniforms;

	pipeline.create_compute_pipeline(rd_data->shader.version_get_shader(version, 0));

	valid = true;
}

RenderingServerTypes::ShaderNativeSourceCode PostProcessCustomRD::ShaderData::get_native_source_code() const {
	return singleton->shader.version_get_native_source_code(version);
}

Pair<ShaderRD *, RID> PostProcessCustomRD::ShaderData::get_native_shader_and_version() const {
	return { &singleton->shader, version };
}

PostProcessCustomRD::ShaderData::ShaderData() {
	live_shaders++;
}

PostProcessCustomRD::ShaderData::~ShaderData() {
	pipeline.free();
	if (version.is_valid() && singleton) {
		singleton->shader.version_free(version);
	}
	live_shaders--;
	if (live_shaders == 0 && release_pending && singleton) {
		memdelete(singleton);
		singleton = nullptr;
	}
}

bool PostProcessCustomRD::MaterialData::update_parameters(const HashMap<StringName, Variant> &p_parameters, bool p_uniform_dirty, bool p_textures_dirty) {
	return update_parameters_uniform_set(p_parameters, p_uniform_dirty, p_textures_dirty, shader_data->uniforms, shader_data->ubo_offsets.ptr(), shader_data->texture_uniforms, shader_data->default_texture_params, shader_data->ubo_size, uniform_set, singleton->shader.version_get_shader(shader_data->version, 0), 2, true, false);
}

PostProcessCustomRD::MaterialData::~MaterialData() {
	free_parameters_uniform_set(uniform_set);
}

MaterialStorage::ShaderData *PostProcessCustomRD::_create_shader_func() {
	return memnew(ShaderData);
}

MaterialStorage::MaterialData *PostProcessCustomRD::_create_material_func(MaterialStorage::ShaderData *p_shader) {
	MaterialData *material_data = memnew(MaterialData);
	material_data->shader_data = static_cast<ShaderData *>(p_shader);
	// The parameters are filled in when the material is queued for its update.
	return material_data;
}

PostProcessCustomRD::MaterialData *PostProcessCustomRD::get_material_data(RID p_material) {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	ERR_FAIL_NULL_V(material_storage, nullptr);
	return static_cast<MaterialData *>(material_storage->material_get_data(p_material, MaterialStorage::SHADER_TYPE_POST_PROCESS));
}

void PostProcessCustomRD::get_base_uniforms(LocalVector<RD::Uniform> &r_uniforms) {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	ERR_FAIL_NULL(material_storage);

	RD::Uniform u;
	u.uniform_type = RD::UNIFORM_TYPE_STORAGE_BUFFER;
	u.binding = 2;
	u.append_id(material_storage->global_shader_uniforms_get_storage_buffer());
	r_uniforms.push_back(u);

	material_storage->samplers_rd_get_default().append_uniforms(r_uniforms, SAMPLERS_BINDING_FIRST_INDEX);
}

void PostProcessCustomRD::create() {
	if (singleton) {
		return;
	}
	release_pending = false;
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs || !rs->get_rendering_device() || !MaterialStorage::get_singleton()) {
		return;
	}
	singleton = memnew(PostProcessCustomRD);
}

void PostProcessCustomRD::_free_on_render_thread() {
	// Shaders that are still alive (resources are freed after the modules) free it when the last one goes.
	release_pending = true;
	if (singleton && live_shaders == 0) {
		memdelete(singleton);
		singleton = nullptr;
	}
}

void PostProcessCustomRD::release() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (singleton && rs) {
		rs->call_on_render_thread(callable_mp_static(&PostProcessCustomRD::_free_on_render_thread));
	}
}

PostProcessCustomRD::PostProcessCustomRD() {
	singleton = this;
	MaterialStorage *material_storage = MaterialStorage::get_singleton();

	Vector<String> modes;
	modes.push_back("");
	shader.initialize(modes, "#define SAMPLERS_BINDING_FIRST_INDEX " + itos(SAMPLERS_BINDING_FIRST_INDEX) + "\n");

	material_storage->shader_set_data_request_function(MaterialStorage::SHADER_TYPE_POST_PROCESS, _create_shader_func);
	material_storage->material_set_data_request_function(MaterialStorage::SHADER_TYPE_POST_PROCESS, _create_material_func);

	ShaderCompiler::DefaultIdentifierActions actions;
	actions.renames["COLOR"] = "color";
	actions.renames["UV"] = "uv";
	actions.renames["PIXEL"] = "pixel";
	actions.renames["SIZE"] = "pass_data.size";
	actions.renames["PIXEL_SIZE"] = "pass_data.pixel_size";
	actions.renames["DEPTH"] = "depth";
	actions.renames["LINEAR_DEPTH"] = "linear_depth";
	actions.renames["VIEW_POSITION"] = "view_position";
	actions.renames["INV_PROJECTION_MATRIX"] = "pass_data.inv_projection";
	actions.renames["INV_VIEW_MATRIX"] = "pass_data.inv_view";
	actions.renames["COLOR_TEXTURE"] = "color_texture";
	actions.renames["DEPTH_TEXTURE"] = "depth_texture";
	actions.renames["TIME"] = "pass_data.time";
	actions.renames["PI"] = String::num(Math::PI);
	actions.renames["TAU"] = String::num(Math::TAU);
	actions.renames["E"] = String::num(Math::E);

	actions.custom_samplers["COLOR_TEXTURE"] = "SAMPLER_LINEAR_CLAMP";
	actions.custom_samplers["DEPTH_TEXTURE"] = "SAMPLER_NEAREST_CLAMP";

	actions.base_texture_binding_index = 1;
	actions.texture_layout_set = 2;
	actions.base_uniform_string = "material.";
	actions.default_filter = ShaderLanguage::FILTER_LINEAR_MIPMAP;
	actions.default_repeat = ShaderLanguage::REPEAT_ENABLE;
	actions.global_buffer_array_variable = "global_shader_uniforms.data";

	compiler.initialize(actions);
}

PostProcessCustomRD::~PostProcessCustomRD() {
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	if (material_storage) {
		material_storage->shader_set_data_request_function(MaterialStorage::SHADER_TYPE_POST_PROCESS, nullptr);
		material_storage->material_set_data_request_function(MaterialStorage::SHADER_TYPE_POST_PROCESS, nullptr);
	}
	singleton = nullptr;
}
