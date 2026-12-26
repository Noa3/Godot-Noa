/**************************************************************************/
/*  post_process_custom_shader.h                                          */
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

#include "servers/rendering/renderer_rd/pipeline_deferred_rd.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/shader_compiler.h"

#include "modules/post_process/post_process_custom.glsl.gen.h"

// Support for the "post_process" shader type on the RenderingDevice renderers: compiles the user's shader into a
// compute shader and keeps what is needed to run it as one pass of the post-processing compositor effect.
class PostProcessCustomRD {
public:
	static constexpr int SAMPLERS_BINDING_FIRST_INDEX = 3;

	struct ShaderData : public RendererRD::MaterialStorage::ShaderData {
		bool valid = false;
		RID version;

		Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;
		Vector<uint32_t> ubo_offsets;
		uint32_t ubo_size = 0;

		String code;
		PipelineDeferredRD pipeline;

		virtual void set_code(const String &p_code) override;
		virtual bool is_animated() const override { return true; }
		virtual bool casts_shadows() const override { return false; }
		virtual RenderingServerTypes::ShaderNativeSourceCode get_native_source_code() const override;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const override;

		ShaderData();
		virtual ~ShaderData();
	};

	struct MaterialData : public RendererRD::MaterialStorage::MaterialData {
		ShaderData *shader_data = nullptr;
		RID uniform_set;

		virtual void set_render_priority(int p_priority) override {}
		virtual void set_next_pass(RID p_pass) override {}
		virtual bool update_parameters(const HashMap<StringName, Variant> &p_parameters, bool p_uniform_dirty, bool p_textures_dirty) override;
		virtual ~MaterialData();
	};

private:
	static PostProcessCustomRD *singleton;
	// The compiler and shader template must outlive every shader that was made with them.
	static int live_shaders;
	static bool release_pending;

	PostProcessCustomShaderRD shader;
	ShaderCompiler compiler;

	static RendererRD::MaterialStorage::ShaderData *_create_shader_func();
	static RendererRD::MaterialStorage::MaterialData *_create_material_func(RendererRD::MaterialStorage::ShaderData *p_shader);
	static void _free_on_render_thread();

public:
	// Main thread, after the renderer exists. Does nothing on renderers without a RenderingDevice.
	static void create();
	// Any thread. The release happens on the render thread.
	static void release();
	static PostProcessCustomRD *get_singleton() { return singleton; }

	// Render thread only. Materials of other shader types give nullptr.
	static MaterialData *get_material_data(RID p_material);

	RID get_shader_rid(const ShaderData *p_shader) { return shader.version_get_shader(p_shader->version, 0); }

	// Samplers and global shader uniforms (set 0), the same for every post-process shader.
	static void get_base_uniforms(LocalVector<RD::Uniform> &r_uniforms);

	PostProcessCustomRD();
	~PostProcessCustomRD();
};
