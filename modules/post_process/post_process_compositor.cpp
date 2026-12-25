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

#include "post_process_overrides.h"
#include "post_process_shader_state.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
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

void PostProcessCompositorEffect::_render(int p_effect_callback_type, const RenderData *p_render_data) {
	Params p;
	{
		MutexLock lock(mutex);
		p = params;
	}
	if (p.flags == 0) {
		return;
	}

	RenderDataRD *render_data = Object::cast_to<RenderDataRD>(const_cast<RenderData *>(p_render_data));
	ERR_FAIL_NULL(render_data);
	Ref<RenderSceneBuffersRD> rb = render_data->render_buffers;
	ERR_FAIL_COND(rb.is_null());

	if (!rb->get_can_be_storage()) {
		// The compute pass needs storage images, which some mobile GPUs lack.
		if (!warned_unsupported) {
			warned_unsupported = true;
			WARN_PRINT("Post-processing needs storage image support, which this GPU does not offer. The effects are skipped.");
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

	const Size2i size = rb->get_internal_size();
	const uint32_t view_count = rb->get_view_count();
	p.size[0] = size.x;
	p.size[1] = size.y;
	p.frame = uint32_t(Engine::get_singleton()->get_frames_drawn());

	// The effects read neighboring pixels, so the result goes into a second texture first and is copied back.
	rb->create_texture(SNAME("PostProcess"), SNAME("scratch"), rb->get_base_data_format(), RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, Size2i(), 0, 1, true, true);

	RID sampler = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RID effect_shader = state->get_shader(PostProcessShaderState::MODE_EFFECTS);
	RID copy_shader = state->get_shader(PostProcessShaderState::MODE_COPY);

	const uint32_t groups_x = (size.x + 7) / 8;
	const uint32_t groups_y = (size.y + 7) / 8;

	for (uint32_t view = 0; view < view_count; view++) {
		RID color = rb->get_internal_texture(view);
		RID scratch = rb->get_texture_slice(SNAME("PostProcess"), SNAME("scratch"), view, 0);

		RD::Uniform u_color_sampled(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, color }));
		RD::Uniform u_scratch_image(RD::UNIFORM_TYPE_IMAGE, 0, scratch);
		RD::Uniform u_scratch_sampled(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, scratch }));
		RD::Uniform u_color_image(RD::UNIFORM_TYPE_IMAGE, 0, color);

		RD::ComputeListID list = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(list, state->get_pipeline(PostProcessShaderState::MODE_EFFECTS));
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(effect_shader, 0, u_color_sampled), 0);
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(effect_shader, 1, u_scratch_image), 1);
		rd->compute_list_set_push_constant(list, &p, sizeof(Params));
		rd->compute_list_dispatch(list, groups_x, groups_y, 1);
		rd->compute_list_add_barrier(list);

		rd->compute_list_bind_compute_pipeline(list, state->get_pipeline(PostProcessShaderState::MODE_COPY));
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(copy_shader, 0, u_scratch_sampled), 0);
		rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(copy_shader, 1, u_color_image), 1);
		rd->compute_list_set_push_constant(list, &p, sizeof(Params));
		rd->compute_list_dispatch(list, groups_x, groups_y, 1);
		rd->compute_list_end();
	}
}

PostProcessCompositorEffect::PostProcessCompositorEffect() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs != nullptr && get_rid().is_valid()) {
		// Replaces the script callback of the base class with the native one.
		rs->compositor_effect_set_callback(get_rid(), RSE::COMPOSITOR_EFFECT_CALLBACK_TYPE_POST_TRANSPARENT, callable_mp(this, &PostProcessCompositorEffect::_render));
	}
}
