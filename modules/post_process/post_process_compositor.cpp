/**************************************************************************/
/*  post_process_compositor.cpp                                           */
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

#include "post_process_compositor.h"

#include "post_process_custom_shader.h"
#include "post_process_overrides.h"
#include "post_process_shader_state.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "servers/rendering/renderer_rd/effects/copy_effects.h"
#include "servers/rendering/renderer_rd/framebuffer_cache_rd.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/storage_rd/render_data_rd.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"
#include "servers/rendering/rendering_server.h"

void PostProcessCompositorEffect::_bind_methods() {
}

void PostProcessCompositorEffect::_validate_property(PropertyInfo &p_property) const {
	// The callback type is fixed (after transparent objects, before tone mapping).
	if (p_property.name == "effect_callback_type") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

bool PostProcessCompositorEffect::set_profile(const Ref<PostProcessProfile> &p_profile) {
	Params p;
	p.flags = 0;

	if (p_profile.is_valid()) {
		Ref<PostProcessVignette> vignette = p_profile->get_override(SNAME("PostProcessVignette"));
		if (vignette.is_valid() && vignette->get_intensity() > 0.0001f) {
			p.flags |= FLAG_VIGNETTE;
			p.vignette[0] = vignette->get_intensity();
			p.vignette[1] = vignette->get_smoothness();
			p.vignette[2] = vignette->get_roundness();
			const Color c = vignette->get_color();
			p.vignette_color[0] = c.r;
			p.vignette_color[1] = c.g;
			p.vignette_color[2] = c.b;
		}

		Ref<PostProcessChromaticAberration> aberration = p_profile->get_override(SNAME("PostProcessChromaticAberration"));
		if (aberration.is_valid() && aberration->get_intensity() > 0.0001f) {
			p.flags |= FLAG_CHROMATIC_ABERRATION;
			p.chromatic_aberration[0] = aberration->get_intensity();
		}

		Ref<PostProcessFilmGrain> grain = p_profile->get_override(SNAME("PostProcessFilmGrain"));
		if (grain.is_valid() && grain->get_intensity() > 0.0001f) {
			p.flags |= FLAG_FILM_GRAIN;
			p.film_grain[0] = grain->get_intensity();
			p.film_grain[1] = grain->get_size();
			p.film_grain[2] = grain->get_response();
		}
	}

	MutexLock lock(mutex);
	params = p;
	return p.flags != 0;
}

bool PostProcessCompositorEffect::set_custom_passes(const Vector<CustomPass> &p_passes) {
	MutexLock lock(mutex);
	custom_passes = p_passes;
	return !p_passes.is_empty();
}

void PostProcessCompositorEffect::_render(int p_effect_callback_type, const RenderData *p_render_data) {
	Params p;
	Vector<CustomPass> passes;
	{
		MutexLock lock(mutex);
		p = params;
		passes = custom_passes;
	}
	if (p.flags == 0 && passes.is_empty()) {
		return;
	}

	RenderDataRD *render_data = Object::cast_to<RenderDataRD>(const_cast<RenderData *>(p_render_data));
	ERR_FAIL_NULL(render_data);
	Ref<RenderSceneBuffersRD> rb = render_data->render_buffers;
	ERR_FAIL_COND(rb.is_null());

	// The Mobile renderer makes its colour buffer without storage support, so compute shaders cannot write into it.
	// There the passes work on two images of their own, and the result is drawn back into the colour buffer.
	const bool write_back = !rb->get_can_be_storage();
	RendererRD::CopyEffects *copy_effects = RendererRD::CopyEffects::get_singleton();
	if (write_back && copy_effects == nullptr) {
		if (!warned_unsupported) {
			warned_unsupported = true;
			WARN_PRINT("Post-processing cannot write into the colour buffer of this renderer. The effects are skipped.");
		}
		return;
	}

	RD *rd = RD::get_singleton();
	ERR_FAIL_NULL(rd);
	PostProcessShaderState *state = PostProcessShaderState::get_or_create();
	ERR_FAIL_NULL(state);
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL(uniform_set_cache);
	RendererRD::MaterialStorage *material_storage = RendererRD::MaterialStorage::get_singleton();
	ERR_FAIL_NULL(material_storage);
	PostProcessCustomRD *custom_rd = PostProcessCustomRD::get_singleton();

	const Size2i size = rb->get_internal_size();
	const uint32_t view_count = rb->get_view_count();
	// The Mobile renderer stores the colour buffer scaled down (it has no room for values above 1). The shaders work
	// on the real colour: they scale what they read up and what they write down. Forward+ has a multiplier of 1.
	const float luminance_multiplier = MAX(rb->get_luminance_multiplier(), 0.001f);
	p.scale[0] = luminance_multiplier;
	p.scale[1] = 1.0f / luminance_multiplier;
	p.size[0] = size.x;
	p.size[1] = size.y;
	p.frame = uint32_t(Engine::get_singleton()->get_frames_drawn());

	// The effects read neighboring pixels, so the result always goes into a second texture; the two take turns.
	rb->create_texture(SNAME("PostProcess"), SNAME("scratch"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, Size2i(), 0, 1, true, true);
	if (write_back) {
		rb->create_texture(SNAME("PostProcess"), SNAME("scratch2"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, Size2i(), 0, 1, true, true);
	}

	RID sampler = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID effect_shader = state->get_shader(PostProcessShaderState::MODE_EFFECTS);
	RID copy_shader = state->get_shader(PostProcessShaderState::MODE_COPY);

	const uint32_t groups_x = (size.x + 7) / 8;
	const uint32_t groups_y = (size.y + 7) / 8;

	// Only materials that really hold a post_process shader take part.
	struct ValidPass {
		PostProcessCustomRD::MaterialData *data;
		float intensity;
	};
	LocalVector<ValidPass> valid_passes;
	if (custom_rd) {
		material_storage->_update_queued_materials();
		for (const CustomPass &pass : passes) {
			PostProcessCustomRD::MaterialData *data = PostProcessCustomRD::get_material_data(pass.material);
			if (data && data->shader_data && data->shader_data->valid && data->shader_data->pipeline.get_rid().is_valid()) {
				valid_passes.push_back({ data, pass.intensity });
			}
		}
	}
	if (p.flags == 0 && valid_passes.is_empty()) {
		return;
	}

	RenderSceneData *scene_data = render_data->get_render_scene_data();
	const float time = float(Math::fmod(double(OS::get_singleton()->get_ticks_msec()) / 1000.0, 3600.0));

	// Uniform buffers for the passes, filled before any compute list starts.
	const uint32_t buffer_count = valid_passes.size() * view_count;
	while (pass_buffers.size() < buffer_count) {
		pass_buffers.push_back(rd->uniform_buffer_create(sizeof(PassData)));
	}
	for (uint32_t view = 0; view < view_count; view++) {
		Projection projection = scene_data->get_view_projection(view);
		Transform3D camera = scene_data->get_cam_transform();
		camera.origin += camera.basis.xform(scene_data->get_view_eye_offset(view));
		const Projection inv_projection = projection.inverse();
		const Projection inv_view = Projection(camera);
		for (uint32_t i = 0; i < valid_passes.size(); i++) {
			PassData d;
			for (int column = 0; column < 4; column++) {
				for (int row = 0; row < 4; row++) {
					d.inv_projection[column * 4 + row] = inv_projection.columns[column][row];
					d.inv_view[column * 4 + row] = inv_view.columns[column][row];
				}
			}
			d.size[0] = size.x;
			d.size[1] = size.y;
			d.pixel_size[0] = 1.0f / size.x;
			d.pixel_size[1] = 1.0f / size.y;
			d.time = time;
			d.intensity = valid_passes[i].intensity;
			d.source_scale = luminance_multiplier;
			d.dest_scale = 1.0f / luminance_multiplier;
			rd->buffer_update(pass_buffers[view * valid_passes.size() + i], 0, sizeof(PassData), &d);
		}
	}

	for (uint32_t view = 0; view < view_count; view++) {
		RID color = rb->get_internal_texture(view);
		RID scratch = rb->get_texture_slice(SNAME("PostProcess"), SNAME("scratch"), view, 0);
		RID scratch2 = write_back ? rb->get_texture_slice(SNAME("PostProcess"), SNAME("scratch2"), view, 0) : RID();
		RID depth = rb->get_depth_texture(view);
		RID current = color; // Where the image is right now.

		if (p.flags != 0) {
			RD::Uniform u_color_sampled(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, color }));
			RD::Uniform u_scratch_image(RD::UNIFORM_TYPE_IMAGE, 0, scratch);

			RD::ComputeListID list = rd->compute_list_begin();
			rd->compute_list_bind_compute_pipeline(list, state->get_pipeline(PostProcessShaderState::MODE_EFFECTS));
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(effect_shader, 0, u_color_sampled), 0);
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(effect_shader, 1, u_scratch_image), 1);
			rd->compute_list_set_push_constant(list, &p, sizeof(Params));
			rd->compute_list_dispatch(list, groups_x, groups_y, 1);
			rd->compute_list_end();
			current = scratch;
		}

		for (uint32_t i = 0; i < valid_passes.size(); i++) {
			PostProcessCustomRD::MaterialData *data = valid_passes[i].data;
			RID dest;
			if (write_back) {
				dest = (current == scratch) ? scratch2 : scratch;
			} else {
				dest = (current == color) ? scratch : color;
			}
			RID shader_rid = custom_rd->get_shader_rid(data->shader_data);

			LocalVector<RD::Uniform> base_uniforms;
			PostProcessCustomRD::get_base_uniforms(base_uniforms);

			RD::Uniform u_source(RD::UNIFORM_TYPE_TEXTURE, 0, current);
			RD::Uniform u_dest(RD::UNIFORM_TYPE_IMAGE, 1, dest);
			RD::Uniform u_depth(RD::UNIFORM_TYPE_TEXTURE, 2, depth);
			RD::Uniform u_pass(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 3, pass_buffers[view * valid_passes.size() + i]);

			RD::ComputeListID list = rd->compute_list_begin();
			rd->compute_list_bind_compute_pipeline(list, data->shader_data->pipeline.get_rid());
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache_vec(shader_rid, 0, base_uniforms), 0);
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(shader_rid, 1, u_source, u_dest, u_depth, u_pass), 1);
			if (data->uniform_set.is_valid() && rd->uniform_set_is_valid(data->uniform_set)) {
				rd->compute_list_bind_uniform_set(list, data->uniform_set, 2);
			}
			rd->compute_list_dispatch(list, groups_x, groups_y, 1);
			rd->compute_list_end();
			current = dest;
		}

		if (current != color && write_back) {
			copy_effects->copy_raster(current, FramebufferCacheRD::get_singleton()->get_cache(color));
		} else if (current != color) {
			RD::Uniform u_current_sampled(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, current }));
			RD::Uniform u_color_image(RD::UNIFORM_TYPE_IMAGE, 0, color);

			RD::ComputeListID list = rd->compute_list_begin();
			rd->compute_list_bind_compute_pipeline(list, state->get_pipeline(PostProcessShaderState::MODE_COPY));
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(copy_shader, 0, u_current_sampled), 0);
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(copy_shader, 1, u_color_image), 1);
			rd->compute_list_set_push_constant(list, &p, sizeof(Params));
			rd->compute_list_dispatch(list, groups_x, groups_y, 1);
			rd->compute_list_end();
		}
	}
}

void PostProcessCompositorEffect::_free_buffers(const Array &p_buffers) {
	RD *rd = RD::get_singleton();
	if (!rd) {
		return;
	}
	for (int i = 0; i < p_buffers.size(); i++) {
		rd->free_rid(p_buffers[i]);
	}
}

PostProcessCompositorEffect::~PostProcessCompositorEffect() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs && !pass_buffers.is_empty()) {
		Array buffers;
		for (const RID &buffer : pass_buffers) {
			buffers.push_back(buffer);
		}
		rs->call_on_render_thread(callable_mp_static(&PostProcessCompositorEffect::_free_buffers).bind(buffers));
	}
}

PostProcessCompositorEffect::PostProcessCompositorEffect() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs != nullptr && get_rid().is_valid()) {
		// Replaces the script callback of the base class with the native one.
		rs->compositor_effect_set_callback(get_rid(), RSE::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_TRANSPARENT, callable_mp(this, &PostProcessCompositorEffect::_render));
	}
}
