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
#include "servers/rendering/renderer_rd/storage_rd/light_storage.h"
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
	LocalExposure exposure;
	GodRays rays;

	if (p_profile.is_valid()) {
		Ref<PostProcessGodRays> god_rays = p_profile->get_override(SNAME("PostProcessGodRays"));
		if (god_rays.is_valid() && god_rays->get_intensity() > 0.0001f && god_rays->get_strength() > 0.0001f) {
			rays.enabled = true;
			rays.strength = god_rays->get_strength() * MIN(god_rays->get_intensity(), 1.0f);
			rays.tint = god_rays->get_tint();
			rays.spread_cos = Math::cos(Math::deg_to_rad(god_rays->get_spread()));
			rays.reach = god_rays->get_reach();
			rays.fade_distance = god_rays->get_fade_distance();
			rays.samples = god_rays->get_samples();
			rays.use_shadow_map = god_rays->get_use_shadow_map();
			rays.shadow_anisotropy = god_rays->get_shadow_anisotropy();
			rays.shadow_distance = god_rays->get_shadow_distance();
			rays.shadow_samples = god_rays->get_shadow_samples();
			rays.shadow_downscale = god_rays->get_shadow_downscale();

			// The quality level keeps weak devices cheap: Low switches the shafts off, Medium uses the cheap setting. The
			// levels are those of RenderQuality (1 = Low, 2 = Medium); Custom (0) and the high ones change nothing. Asked
			// through the engine's singletons, so the module works without the render_quality module too.
			Object *quality = Engine::get_singleton()->has_singleton("RenderQuality") ? Engine::get_singleton()->get_singleton_object("RenderQuality") : nullptr;
			if (quality) {
				const int level = quality->call("get_level");
				if (level == 1) {
					rays.enabled = false;
				} else if (level == 2) {
					rays.samples = MIN(rays.samples, 24);
					rays.shadow_samples = MIN(rays.shadow_samples, 12);
					rays.shadow_downscale = MAX(rays.shadow_downscale, 4);
				}
			}
		}

		Ref<PostProcessLocalExposure> local = p_profile->get_override(SNAME("PostProcessLocalExposure"));
		if (local.is_valid() && local->get_intensity() > 0.0001f && (local->get_shadows() > 0.0001f || local->get_highlights() > 0.0001f)) {
			exposure.enabled = true;
			exposure.shadows = local->get_shadows();
			exposure.highlights = local->get_highlights();
			exposure.max_stops = local->get_max_stops();
			exposure.intensity = MIN(local->get_intensity(), 1.0f);
			exposure.blur_radius = local->get_blur_radius();
			exposure.edge_preserve = local->get_edge_preserve();
		}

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
	local_exposure = exposure;
	// The sun is set separately, keep it.
	rays.sun_valid = god_rays.sun_valid;
	rays.sun_shadow = god_rays.sun_shadow;
	rays.sun_direction = god_rays.sun_direction;
	rays.sun_color = god_rays.sun_color;
	god_rays = rays;
	return p.flags != 0 || exposure.enabled || rays.enabled;
}

void PostProcessCompositorEffect::set_sun(bool p_valid, const Vector3 &p_direction, const Color &p_color, bool p_casts_shadow) {
	MutexLock lock(mutex);
	god_rays.sun_valid = p_valid;
	god_rays.sun_shadow = p_casts_shadow;
	god_rays.sun_direction = p_direction;
	god_rays.sun_color = p_color;
}

bool PostProcessCompositorEffect::set_custom_passes(const Vector<CustomPass> &p_passes) {
	MutexLock lock(mutex);
	custom_passes = p_passes;
	return !p_passes.is_empty();
}

// Runs the passes of the local exposure: p_source is read, the result goes to p_dest.
void PostProcessCompositorEffect::_run_exposure(PostProcessShaderState *p_state, UniformSetCacheRD *p_cache, RID p_sampler, RID p_source, RID p_dest, RID p_map_a, RID p_map_b, RID p_map_raw, RID p_reference, const Size2i &p_size, const LocalExposure &p_exposure, float p_luminance_multiplier, float p_dither, uint32_t p_frame) {
	RD *rd = RD::get_singleton();
	const Size2i map_size = rd->texture_size(p_map_a);
	// How closely the map follows the edges of the image when it is read per pixel (per stop of difference).
	const float range_weight = p_exposure.edge_preserve * 2.0f;

	// Run one pass; p_inputs are the sampled textures from binding 0 on, p_output the image that is written.
	auto run = [&](PostProcessShaderState::ExposureMode p_mode, const Vector<RID> &p_inputs, RID p_output, const Size2i &p_out_size, const Size2i &p_in_size, float p_a0, float p_a1, float p_a2, float p_a3) {
		RID shader = p_state->get_exposure_shader(p_mode);
		LocalVector<RD::Uniform> inputs;
		for (int i = 0; i < p_inputs.size(); i++) {
			inputs.push_back(RD::Uniform(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, i, Vector<RID>({ p_sampler, p_inputs[i] })));
		}
		RD::Uniform u_output(RD::UNIFORM_TYPE_IMAGE, 0, p_output);

		ExposureParams ep;
		ep.size[0] = p_out_size.x;
		ep.size[1] = p_out_size.y;
		ep.src_size[0] = p_in_size.x;
		ep.src_size[1] = p_in_size.y;
		ep.a[0] = p_a0;
		ep.a[1] = p_a1;
		ep.a[2] = p_a2;
		ep.a[3] = p_a3;
		ep.scale[0] = p_luminance_multiplier;
		ep.scale[1] = 1.0f / p_luminance_multiplier;
		ep.scale[2] = p_dither;
		ep.scale[3] = float(p_frame % 4096);
		ep.extra[0] = range_weight;

		RD::ComputeListID list = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(list, p_state->get_exposure_pipeline(p_mode));
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache_vec(shader, 0, inputs), 0);
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 1, u_output), 1);
		rd->compute_list_set_push_constant(list, &ep, sizeof(ExposureParams));
		rd->compute_list_dispatch(list, (p_out_size.x + 7) / 8, (p_out_size.y + 7) / 8, 1);
		rd->compute_list_end();
	};

	// The blur radius is a fraction of the image height; the nine taps reach four spreads to each side.
	const float spread = MAX(p_exposure.blur_radius * float(map_size.y) / 4.0f, 0.5f);
	const float edge = p_exposure.edge_preserve * 1.5f;

	run(PostProcessShaderState::EXPOSURE_DOWNSAMPLE, Vector<RID>({ p_source }), p_map_raw, map_size, p_size, 0, 0, 0, 0);
	run(PostProcessShaderState::EXPOSURE_BLUR, Vector<RID>({ p_map_raw }), p_map_b, map_size, map_size, 1.0f, 0.0f, spread, edge);
	run(PostProcessShaderState::EXPOSURE_BLUR, Vector<RID>({ p_map_b }), p_map_a, map_size, map_size, 0.0f, 1.0f, spread, edge);
	run(PostProcessShaderState::EXPOSURE_REFERENCE, Vector<RID>({ p_map_a }), p_reference, Size2i(1, 1), map_size, 0, 0, 0, 0);
	run(PostProcessShaderState::EXPOSURE_APPLY, Vector<RID>({ p_source, p_map_a, p_reference, p_map_raw }), p_dest, p_size, p_size, p_exposure.shadows, p_exposure.highlights, p_exposure.max_stops, p_exposure.intensity);
}

// Adds light shafts that follow the shadow map of the sun to p_target, by blending (the image is not read). p_shafts and
// p_blurred are the two images of the reduced size.
bool PostProcessCompositorEffect::_run_god_rays_shadow(PostProcessShaderState *p_state, UniformSetCacheRD *p_cache, RID p_target, RID p_shafts, RID p_blurred, RID p_depth, const Size2i &p_size, const GodRays &p_rays, const RenderSceneData *p_scene_data, uint32_t p_view, uint32_t p_light_count, float p_luminance_multiplier, bool p_temporal, uint32_t p_frame) {
	RD *rd = RD::get_singleton();
	RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();
	const RID atlas = light_storage->directional_shadow_get_texture();
	const RID lights = light_storage->get_directional_light_buffer();
	ERR_FAIL_COND_V(!atlas.is_valid() || !lights.is_valid(), false);
	const Size2i shaft_size = rd->texture_size(p_shafts);

	// Where the sun is, as seen from this view: the same space the lights were uploaded in.
	const Transform3D camera = p_scene_data->get_cam_transform();
	const Vector3 sun_view = camera.basis.xform_inv(p_rays.sun_direction).normalized();
	const Projection projection = p_scene_data->get_view_projection(p_view);
	const Projection inv_projection = projection.inverse();
	if (projection.columns[0][0] == 0.0f || projection.columns[1][1] == 0.0f) {
		return false;
	}

	GodRaysShadowParams gp;
	gp.full_size[0] = p_size.x;
	gp.full_size[1] = p_size.y;
	gp.ray[0] = 1.0f / projection.columns[0][0];
	gp.ray[1] = projection.columns[2][0] / projection.columns[0][0];
	gp.ray[2] = 1.0f / projection.columns[1][1];
	gp.ray[3] = projection.columns[2][1] / projection.columns[1][1];
	gp.sun_view[0] = sun_view.x;
	gp.sun_view[1] = sun_view.y;
	gp.sun_view[2] = sun_view.z;
	gp.sun_view[3] = float(p_light_count);
	// The air scatters and absorbs: after the fade distance 63% of the light is gone (without it, over half the march).
	const float scale_length = p_rays.fade_distance > 0.0f ? p_rays.fade_distance : p_rays.shadow_distance * 0.5f;
	gp.shape[0] = float(p_rays.shadow_samples);
	gp.shape[1] = p_rays.strength;
	gp.shape[2] = 1.0f / MAX(scale_length, 0.01f);
	gp.shape[3] = p_rays.shadow_distance;
	gp.phase[0] = p_rays.shadow_anisotropy;
	gp.tint[0] = p_rays.tint.r * p_rays.sun_color.r;
	gp.tint[1] = p_rays.tint.g * p_rays.sun_color.g;
	gp.tint[2] = p_rays.tint.b * p_rays.sun_color.b;
	gp.depth[0] = inv_projection.columns[2][2];
	gp.depth[1] = inv_projection.columns[3][2];
	gp.depth[2] = inv_projection.columns[2][3];
	gp.depth[3] = inv_projection.columns[3][3];
	gp.scale[0] = p_luminance_multiplier;
	gp.scale[1] = 1.0f / p_luminance_multiplier;
	gp.phase[1] = float(p_rays.shadow_downscale); // Colour pixels per shaft pixel.
	gp.phase[2] = 0.25f; // Share of the light that scatters evenly, so that the shafts show with the sun off the screen too.
	gp.phase[3] = p_temporal ? Math::fmod(float(p_frame) * 0.61803398875f, 1.0f) : 0.0f;

	// Pass 1: the shafts, at reduced size.
	{
		rd->capture_timestamp("God rays: march");
		RID shader = p_state->get_god_rays_shadow_shader(PostProcessShaderState::GOD_RAYS_SHADOW_SHAFTS);
		RD::Uniform u_depth(RD::UNIFORM_TYPE_TEXTURE, 0, p_depth);
		RD::Uniform u_atlas(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 1, Vector<RID>({ p_state->get_shadow_sampler(), atlas }));
		RD::Uniform u_lights(RD::UNIFORM_TYPE_UNIFORM_BUFFER, 2, lights);
		RD::Uniform u_out(RD::UNIFORM_TYPE_IMAGE, 0, p_shafts);
		gp.size[0] = shaft_size.x;
		gp.size[1] = shaft_size.y;

		RD::ComputeListID list = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(list, p_state->get_god_rays_shadow_pipeline(PostProcessShaderState::GOD_RAYS_SHADOW_SHAFTS));
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 0, u_depth, u_atlas, u_lights), 0);
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 1, u_out), 1);
		rd->compute_list_set_push_constant(list, &gp, sizeof(GodRaysShadowParams));
		rd->compute_list_dispatch(list, (shaft_size.x + 7) / 8, (shaft_size.y + 7) / 8, 1);
		rd->compute_list_end();
	}

	// Pass 2: smooth them over the pattern of the noise, at the reduced size.
	{
		rd->capture_timestamp("God rays: smooth");
		RID shader = p_state->get_god_rays_shadow_shader(PostProcessShaderState::GOD_RAYS_SHADOW_BLUR);
		RD::Uniform u_in(RD::UNIFORM_TYPE_TEXTURE, 0, p_shafts);
		RD::Uniform u_out(RD::UNIFORM_TYPE_IMAGE, 0, p_blurred);
		gp.size[0] = shaft_size.x;
		gp.size[1] = shaft_size.y;

		RD::ComputeListID list = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(list, p_state->get_god_rays_shadow_pipeline(PostProcessShaderState::GOD_RAYS_SHADOW_BLUR));
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 0, u_in), 0);
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 1, u_out), 1);
		rd->compute_list_set_push_constant(list, &gp, sizeof(GodRaysShadowParams));
		rd->compute_list_dispatch(list, (shaft_size.x + 7) / 8, (shaft_size.y + 7) / 8, 1);
		rd->compute_list_end();
	}

	// Pass 3: add them to the image, by blending.
	{
		rd->capture_timestamp("God rays: blend");
		RID shader = p_state->get_god_rays_blend_shader(PostProcessShaderState::GOD_RAYS_BLEND_SHADOW);
		RD::Uniform u_shafts(RD::UNIFORM_TYPE_TEXTURE, 0, p_blurred);
		RD::Uniform u_depth(RD::UNIFORM_TYPE_TEXTURE, 1, p_depth);
		gp.size[0] = p_size.x;
		gp.size[1] = p_size.y;

		RID framebuffer = FramebufferCacheRD::get_singleton()->get_cache(p_target);
		RD::DrawListID draw = rd->draw_list_begin(framebuffer);
		rd->draw_list_bind_render_pipeline(draw, p_state->get_god_rays_blend_pipeline(PostProcessShaderState::GOD_RAYS_BLEND_SHADOW, rd->framebuffer_get_format(framebuffer)));
		rd->draw_list_bind_uniform_set(draw, p_cache->get_cache(shader, 0, u_shafts, u_depth), 0);
		rd->draw_list_set_push_constant(draw, &gp, sizeof(GodRaysShadowParams));
		rd->draw_list_draw(draw, false, 1u, 3u);
		rd->draw_list_end();
		rd->capture_timestamp("God rays: end");
	}
	return true;
}

// Adds light shafts to p_target, by blending (the image is not read).
bool PostProcessCompositorEffect::_run_god_rays(PostProcessShaderState *p_state, UniformSetCacheRD *p_cache, RID p_sampler, RID p_target, RID p_shafts, RID p_depth, const Size2i &p_size, const GodRays &p_rays, const RenderSceneData *p_scene_data, uint32_t p_view, float p_luminance_multiplier) {
	RD *rd = RD::get_singleton();
	const Size2i shaft_size = rd->texture_size(p_shafts);

	// Where the sun is, as seen from this view.
	const Transform3D camera = p_scene_data->get_cam_transform();
	const Vector3 sun_view = camera.basis.xform_inv(p_rays.sun_direction).normalized();
	const Projection projection = p_scene_data->get_view_projection(p_view);
	const Projection inv_projection = projection.inverse();

	// The sun must be in front of the camera; the shafts fade out as it turns to the side.
	const float facing = Math::smoothstep(0.0f, 0.25f, -sun_view.z);
	if (facing <= 0.0f || projection.columns[0][0] == 0.0f || projection.columns[1][1] == 0.0f) {
		return false;
	}
	const Vector4 clip = projection.xform(Vector4(sun_view.x, sun_view.y, sun_view.z, 0.0f));
	const float w = MAX(clip.w, 0.05f);
	const Vector2 sun_uv = Vector2(clip.x / w, clip.y / w) * 0.5f + Vector2(0.5f, 0.5f);

	GodRaysParams gp;
	gp.full_size[0] = p_size.x;
	gp.full_size[1] = p_size.y;
	gp.ray[0] = 1.0f / projection.columns[0][0];
	gp.ray[1] = projection.columns[2][0] / projection.columns[0][0];
	gp.ray[2] = 1.0f / projection.columns[1][1];
	gp.ray[3] = projection.columns[2][1] / projection.columns[1][1];
	gp.sun_view[0] = sun_view.x;
	gp.sun_view[1] = sun_view.y;
	gp.sun_view[2] = sun_view.z;
	gp.sun_view[3] = facing;
	gp.sun_uv[0] = sun_uv.x;
	gp.sun_uv[1] = sun_uv.y;
	gp.sun_uv[2] = p_rays.spread_cos;
	gp.sun_uv[3] = p_rays.reach;
	gp.shape[0] = float(p_rays.samples);
	gp.shape[1] = p_rays.strength;
	gp.shape[2] = p_rays.fade_distance;
	gp.tint[0] = p_rays.tint.r * p_rays.sun_color.r;
	gp.tint[1] = p_rays.tint.g * p_rays.sun_color.g;
	gp.tint[2] = p_rays.tint.b * p_rays.sun_color.b;
	gp.depth[0] = inv_projection.columns[2][2];
	gp.depth[1] = inv_projection.columns[3][2];
	gp.depth[2] = inv_projection.columns[2][3];
	gp.depth[3] = inv_projection.columns[3][3];
	gp.scale[0] = p_luminance_multiplier;
	gp.scale[1] = 1.0f / p_luminance_multiplier;

	// Pass 1: the shafts, at half size.
	{
		rd->capture_timestamp("God rays: march");
		RID shader = p_state->get_god_rays_shader(PostProcessShaderState::GOD_RAYS_SHAFTS);
		RD::Uniform u_depth(RD::UNIFORM_TYPE_TEXTURE, 0, p_depth);
		RD::Uniform u_out(RD::UNIFORM_TYPE_IMAGE, 0, p_shafts);
		gp.size[0] = shaft_size.x;
		gp.size[1] = shaft_size.y;

		RD::ComputeListID list = rd->compute_list_begin();
		rd->compute_list_bind_compute_pipeline(list, p_state->get_god_rays_pipeline(PostProcessShaderState::GOD_RAYS_SHAFTS));
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 0, u_depth), 0);
		rd->compute_list_bind_uniform_set(list, p_cache->get_cache(shader, 1, u_out), 1);
		rd->compute_list_set_push_constant(list, &gp, sizeof(GodRaysParams));
		rd->compute_list_dispatch(list, (shaft_size.x + 7) / 8, (shaft_size.y + 7) / 8, 1);
		rd->compute_list_end();
	}

	// Pass 2: add them to the image, by blending.
	{
		rd->capture_timestamp("God rays: blend");
		RID shader = p_state->get_god_rays_blend_shader(PostProcessShaderState::GOD_RAYS_BLEND_SCREEN);
		RD::Uniform u_shafts(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ p_sampler, p_shafts }));
		RD::Uniform u_depth(RD::UNIFORM_TYPE_TEXTURE, 1, p_depth);
		gp.size[0] = p_size.x;
		gp.size[1] = p_size.y;

		RID framebuffer = FramebufferCacheRD::get_singleton()->get_cache(p_target);
		RD::DrawListID draw = rd->draw_list_begin(framebuffer);
		rd->draw_list_bind_render_pipeline(draw, p_state->get_god_rays_blend_pipeline(PostProcessShaderState::GOD_RAYS_BLEND_SCREEN, rd->framebuffer_get_format(framebuffer)));
		rd->draw_list_bind_uniform_set(draw, p_cache->get_cache(shader, 0, u_shafts, u_depth), 0);
		rd->draw_list_set_push_constant(draw, &gp, sizeof(GodRaysParams));
		rd->draw_list_draw(draw, false, 1u, 3u);
		rd->draw_list_end();
		rd->capture_timestamp("God rays: end");
	}
	return true;
}

void PostProcessCompositorEffect::_render(int p_effect_callback_type, const RenderData *p_render_data) {
	Params p;
	LocalExposure exposure;
	GodRays rays;
	Vector<CustomPass> passes;
	{
		MutexLock lock(mutex);
		p = params;
		exposure = local_exposure;
		rays = god_rays;
		passes = custom_passes;
	}
	rays.enabled = rays.enabled && rays.sun_valid;
	if (p.flags == 0 && !exposure.enabled && !rays.enabled && passes.is_empty()) {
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
	rb->create_texture(SNAME("PostProcess"), SNAME("scratch"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT, RD::TEXTURE_SAMPLES_1, Size2i(), 0, 1, true, true);
	if (write_back) {
		rb->create_texture(SNAME("PostProcess"), SNAME("scratch2"), RD::DATA_FORMAT_R16G16B16A16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_COLOR_ATTACHMENT_BIT, RD::TEXTURE_SAMPLES_1, Size2i(), 0, 1, true, true);
	}

	if (exposure.enabled) {
		// A map of the luminance with one texel for 8x8 pixels (two of them, for the blur), and one texel for the average.
		const Size2i map_size(MAX((size.x + 7) / 8, 1), MAX((size.y + 7) / 8, 1));
		const uint32_t usage = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT;
		rb->create_texture(SNAME("PostProcess"), SNAME("exposure_a"), RD::DATA_FORMAT_R16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, map_size, 0, 1, true, true);
		rb->create_texture(SNAME("PostProcess"), SNAME("exposure_raw"), RD::DATA_FORMAT_R16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, map_size, 0, 1, true, true);
		rb->create_texture(SNAME("PostProcess"), SNAME("exposure_b"), RD::DATA_FORMAT_R16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, map_size, 0, 1, true, true);
		rb->create_texture(SNAME("PostProcess"), SNAME("exposure_reference"), RD::DATA_FORMAT_R16_SFLOAT, usage, RD::TEXTURE_SAMPLES_1, Size2i(1, 1), 0, 1, true, true);
	}

	// The shadow map of the sun is used when it is asked for, the sun casts shadows, and the renderer made the shadow data for
	// this render. Otherwise the shafts come from what the screen shows.
	bool rays_from_shadow = false;
	if (rays.enabled && rays.use_shadow_map && rays.sun_shadow && view_count == 1 && render_data->directional_light_count > 0) {
		RendererRD::LightStorage *light_storage = RendererRD::LightStorage::get_singleton();
		rays_from_shadow = light_storage != nullptr && light_storage->directional_shadow_get_texture().is_valid();
	}

	if (rays.enabled && rays_from_shadow) {
		// One red value (the light) and one green value (the depth the ray ended at) for every block of pixels.
		const int block = CLAMP(rays.shadow_downscale, 1, 4);
		const Size2i shaft_size(MAX((size.x + block - 1) / block, 1), MAX((size.y + block - 1) / block, 1));
		rb->create_texture(SNAME("PostProcess"), SNAME("god_rays_shadow"), RD::DATA_FORMAT_R16G16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, shaft_size, 0, 1, true, true);
		rb->create_texture(SNAME("PostProcess"), SNAME("god_rays_shadow_b"), RD::DATA_FORMAT_R16G16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, shaft_size, 0, 1, true, true);
	} else if (rays.enabled) {
		// The shafts are drawn at half size: they are smooth anyway.
		const Size2i shaft_size(MAX((size.x + 1) / 2, 1), MAX((size.y + 1) / 2, 1));
		rb->create_texture(SNAME("PostProcess"), SNAME("god_rays"), RD::DATA_FORMAT_R16_SFLOAT, RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_STORAGE_BIT, RD::TEXTURE_SAMPLES_1, shaft_size, 0, 1, true, true);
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
	if (p.flags == 0 && !exposure.enabled && !rays.enabled && valid_passes.is_empty()) {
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
		// The image that comes next. Mobile cannot write into the colour buffer, so there the two own images take turns.
		auto next_image = [&]() {
			if (write_back) {
				return (current == scratch) ? scratch2 : scratch;
			}
			return (current == color) ? scratch : color;
		};

		if (exposure.enabled) {
			RID dest = next_image();
			RID lum_a = rb->get_texture_slice(SNAME("PostProcess"), SNAME("exposure_a"), view, 0);
			RID lum_b = rb->get_texture_slice(SNAME("PostProcess"), SNAME("exposure_b"), view, 0);
			RID lum_raw = rb->get_texture_slice(SNAME("PostProcess"), SNAME("exposure_raw"), view, 0);
			RID reference = rb->get_texture_slice(SNAME("PostProcess"), SNAME("exposure_reference"), view, 0);
			_run_exposure(state, uniform_set_cache, sampler, current, dest, lum_a, lum_b, lum_raw, reference, size, exposure, luminance_multiplier, write_back ? 0.5f / 1023.0f : 0.0f, p.frame);
			current = dest;
		}

		if (rays.enabled) {
			// The shafts are blended into the image where it is now, so the stage costs no copy of the image.
			if (rays_from_shadow) {
				RID shafts = rb->get_texture_slice(SNAME("PostProcess"), SNAME("god_rays_shadow"), view, 0);
				RID blurred = rb->get_texture_slice(SNAME("PostProcess"), SNAME("god_rays_shadow_b"), view, 0);
				_run_god_rays_shadow(state, uniform_set_cache, current, shafts, blurred, depth, size, rays, scene_data, view, render_data->directional_light_count, luminance_multiplier, rb->get_use_taa(), p.frame);
			} else {
				RID shafts = rb->get_texture_slice(SNAME("PostProcess"), SNAME("god_rays"), view, 0);
				// Nothing is drawn when the sun is behind the camera: the image stays as it was.
				_run_god_rays(state, uniform_set_cache, sampler, current, shafts, depth, size, rays, scene_data, view, luminance_multiplier);
			}
		}

		if (p.flags != 0) {
			RID dest = next_image();
			RD::Uniform u_color_sampled(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, Vector<RID>({ sampler, current }));
			RD::Uniform u_dest_image(RD::UNIFORM_TYPE_IMAGE, 0, dest);

			RD::ComputeListID list = rd->compute_list_begin();
			rd->compute_list_bind_compute_pipeline(list, state->get_pipeline(PostProcessShaderState::MODE_EFFECTS));
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(effect_shader, 0, u_color_sampled), 0);
			rd->compute_list_bind_uniform_set(list, uniform_set_cache->get_cache(effect_shader, 1, u_dest_image), 1);
			rd->compute_list_set_push_constant(list, &p, sizeof(Params));
			rd->compute_list_dispatch(list, groups_x, groups_y, 1);
			rd->compute_list_end();
			current = dest;
		}

		for (uint32_t i = 0; i < valid_passes.size(); i++) {
			PostProcessCustomRD::MaterialData *data = valid_passes[i].data;
			RID dest = next_image();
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
