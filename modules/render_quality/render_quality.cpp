/**************************************************************************/
/*  render_quality.cpp                                                    */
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

#include "render_quality.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/version.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "servers/memory_budget.h"
#include "servers/rendering/frame_timing.h"
#include "servers/rendering/rendering_device.h"
#include "servers/rendering/rendering_server.h"

RenderQuality *RenderQuality::singleton = nullptr;

// HardwareTier returns the numbers of the levels without knowing this class.
static_assert(int(HardwareTier::LEVEL_LOW) == int(RenderQuality::LEVEL_LOW));
static_assert(int(HardwareTier::LEVEL_MEDIUM) == int(RenderQuality::LEVEL_MEDIUM));
static_assert(int(HardwareTier::LEVEL_HIGH) == int(RenderQuality::LEVEL_HIGH));
static_assert(int(HardwareTier::LEVEL_ULTRA) == int(RenderQuality::LEVEL_ULTRA));

// The environments are checked again this often (in frames), so that scenes that load later
// or swap their Environment still follow the current level.
static constexpr int SYNC_INTERVAL_FRAMES = 30;

// The BBLight global illumination ladder, from the cheapest rung (0) to the most detailed. A quality level may use
// the rungs up to its cap, and the time budget picks one of them. Every rung is a bundle of settings that can be
// changed without rebuilding SDFGI. (The convergence time cannot, so it is fixed by the level.)
// The values are a first guess and wait for measurements on real graphics cards.
struct GITierSettings {
	int ray_count; // RSE::EnvironmentSDFGIRayCount
	bool half_resolution;
	int frames_to_update_light; // RSE::EnvironmentSDFGIFramesToUpdateLight
	int bblight_quality; // rendering/global_illumination/bblight/quality
};

static const int GI_TIER_COUNT = 5;
static const GITierSettings GI_TIERS[GI_TIER_COUNT] = {
	{ RSE::ENV_SDFGI_RAY_COUNT_8, true, RSE::ENV_SDFGI_UPDATE_LIGHT_IN_16_FRAMES, 0 },
	{ RSE::ENV_SDFGI_RAY_COUNT_16, true, RSE::ENV_SDFGI_UPDATE_LIGHT_IN_8_FRAMES, 0 },
	{ RSE::ENV_SDFGI_RAY_COUNT_16, false, RSE::ENV_SDFGI_UPDATE_LIGHT_IN_4_FRAMES, 1 },
	{ RSE::ENV_SDFGI_RAY_COUNT_32, false, RSE::ENV_SDFGI_UPDATE_LIGHT_IN_2_FRAMES, 2 },
	{ RSE::ENV_SDFGI_RAY_COUNT_32, false, RSE::ENV_SDFGI_UPDATE_LIGHT_IN_2_FRAMES, 3 },
};

RenderQuality::Preset RenderQuality::_get_preset(Level p_level) {
	Preset p;
	switch (p_level) {
		case LEVEL_LOW: {
			// Weak GPUs and integrated graphics: render at 67 % and upscale, cheap shadows, no screen-space effects.
			p.msaa_3d = Viewport::MSAA_DISABLED;
			p.screen_space_aa = Viewport::SCREEN_SPACE_AA_FXAA;
			p.scaling_3d_mode = Viewport::SCALING_3D_MODE_FSR;
			p.scaling_3d_scale = 0.67;
			p.mesh_lod_threshold = 4.0;
			p.anisotropic_filtering = Viewport::ANISOTROPY_2X;
			p.positional_shadow_atlas_size = 2048;
			p.directional_shadow_size = 2048;
			// Measured on the AMD iGPU: 0.5 to 0.9 ms less at 100 m, no gain from fewer cascades or a smaller map.
			p.directional_shadow_max_distance = 100.0;
			p.directional_shadow_filter = RSE::SHADOW_QUALITY_HARD;
			p.positional_shadow_filter = RSE::SHADOW_QUALITY_HARD;
			p.ssao_quality = RSE::ENV_SSAO_QUALITY_VERY_LOW;
			p.ssil_quality = RSE::ENV_SSIL_QUALITY_VERY_LOW;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_DISABLED;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_8;
			p.volumetric_fog_size = 32;
			p.volumetric_fog_depth = 32;
			p.allow_ssao = false;
			p.allow_ssil = false;
			p.allow_ssr = false;
			p.allow_contact_shadows = false;
			p.allow_heightmap_self_shadow = false;
			// Measured on the AMD iGPU: +1.7 ms with one big moving object; the per object light stays.
			p.allow_probe_grids = false;
			p.allow_sdfgi = false;
			p.allow_glow = false;
			p.allow_volumetric_fog = false;
		} break;
		case LEVEL_MEDIUM: {
			p.msaa_3d = Viewport::MSAA_DISABLED;
			p.screen_space_aa = Viewport::SCREEN_SPACE_AA_SMAA;
			p.scaling_3d_mode = Viewport::SCALING_3D_MODE_BILINEAR;
			p.scaling_3d_scale = 1.0;
			p.mesh_lod_threshold = 2.0;
			p.anisotropic_filtering = Viewport::ANISOTROPY_4X;
			p.positional_shadow_atlas_size = 4096;
			p.directional_shadow_size = 4096;
			p.directional_shadow_filter = RSE::SHADOW_QUALITY_SOFT_LOW;
			p.positional_shadow_filter = RSE::SHADOW_QUALITY_SOFT_LOW;
			p.ssao_quality = RSE::ENV_SSAO_QUALITY_LOW;
			p.ssil_quality = RSE::ENV_SSIL_QUALITY_LOW;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_LOW;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_16;
			p.sdfgi_frames_to_converge = RSE::ENV_SDFGI_CONVERGE_IN_15_FRAMES;
			p.gi_tier_cap = 1; // SDFGI with half resolution GI and few rays, for modest graphics cards.
			p.volumetric_fog_size = 48;
			p.volumetric_fog_depth = 48;
			p.allow_ssil = false;
			p.allow_ssr = false;
			p.allow_volumetric_fog = false;
			p.allow_contact_shadows = false;
		} break;
		case LEVEL_HIGH: {
			p.msaa_3d = Viewport::MSAA_2X;
			p.screen_space_aa = Viewport::SCREEN_SPACE_AA_SMAA;
			p.scaling_3d_mode = Viewport::SCALING_3D_MODE_BILINEAR;
			p.scaling_3d_scale = 1.0;
			p.mesh_lod_threshold = 1.0;
			p.anisotropic_filtering = Viewport::ANISOTROPY_8X;
			p.positional_shadow_atlas_size = 4096;
			p.directional_shadow_size = 4096;
			p.directional_shadow_filter = RSE::SHADOW_QUALITY_SOFT_MEDIUM;
			p.positional_shadow_filter = RSE::SHADOW_QUALITY_SOFT_MEDIUM;
			p.ssao_quality = RSE::ENV_SSAO_QUALITY_MEDIUM;
			p.ssil_quality = RSE::ENV_SSIL_QUALITY_LOW;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_MEDIUM;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_16;
			p.sdfgi_frames_to_converge = RSE::ENV_SDFGI_CONVERGE_IN_10_FRAMES;
			p.gi_tier_cap = 3;
			p.volumetric_fog_size = 64;
			p.volumetric_fog_depth = 64;
		} break;
		case LEVEL_ULTRA: {
			p.msaa_3d = Viewport::MSAA_4X;
			p.screen_space_aa = Viewport::SCREEN_SPACE_AA_SMAA;
			p.scaling_3d_mode = Viewport::SCALING_3D_MODE_BILINEAR;
			p.scaling_3d_scale = 1.0;
			p.mesh_lod_threshold = 0.5;
			p.anisotropic_filtering = Viewport::ANISOTROPY_16X;
			p.positional_shadow_atlas_size = 8192;
			p.directional_shadow_size = 8192;
			p.directional_shadow_filter = RSE::SHADOW_QUALITY_SOFT_HIGH;
			p.positional_shadow_filter = RSE::SHADOW_QUALITY_SOFT_HIGH;
			p.ssao_quality = RSE::ENV_SSAO_QUALITY_HIGH;
			p.ssao_half_size = false;
			p.use_taa = true;
			p.ssil_quality = RSE::ENV_SSIL_QUALITY_HIGH;
			p.ssil_half_size = false;
			p.ssr_half_size = false;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_HIGH;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_64; // Without the GI ladder; with it, the rung decides.
			p.sdfgi_frames_to_converge = RSE::ENV_SDFGI_CONVERGE_IN_10_FRAMES;
			p.gi_tier_cap = 4;
			p.volumetric_fog_size = 96;
			p.volumetric_fog_depth = 96;
		} break;
		default: {
			// LEVEL_CUSTOM: not used for presets, see _get_project_preset().
		} break;
	}
	// Global illumination: unless the project asks for the ladder from this level up, a level behaves as it did before BBLight (SDFGI at Ultra
	// only, with the project's own settings for update speed and resolution, no change to BBLight).
	const int ladder_from = GLOBAL_GET("rendering/quality/gi_ladder_from_level");
	const bool use_ladder = p_level != LEVEL_CUSTOM && ladder_from > 0 && int(p_level) >= ladder_from;
	if (use_ladder) {
		p.allow_sdfgi = true;
		p.gi_tier_cap = MAX(p.gi_tier_cap, 0);
	} else {
		p.allow_sdfgi = p_level == LEVEL_ULTRA;
		p.gi_tier_cap = -1;
	}
	if (p_level != LEVEL_CUSTOM && p.gi_tier_cap < 0) {
		// No ladder at this level: the project settings stay in charge of these two.
		p.gi_half_resolution = GLOBAL_GET("rendering/global_illumination/gi/use_half_resolution");
		p.sdfgi_frames_to_update_light = GLOBAL_GET("rendering/global_illumination/sdfgi/frames_to_update_lights");
	}
	return p;
}

RenderQuality::Preset RenderQuality::_get_project_preset() {
	Preset p;
	p.msaa_3d = GLOBAL_GET("rendering/anti_aliasing/quality/msaa_3d");
	p.screen_space_aa = GLOBAL_GET("rendering/anti_aliasing/quality/screen_space_aa");
	p.use_taa = GLOBAL_GET("rendering/anti_aliasing/quality/use_taa");
	p.scaling_3d_mode = GLOBAL_GET("rendering/scaling_3d/mode");
	p.scaling_3d_scale = GLOBAL_GET("rendering/scaling_3d/scale");
	p.mesh_lod_threshold = GLOBAL_GET("rendering/mesh_lod/lod_change/threshold_pixels");
	p.anisotropic_filtering = GLOBAL_GET("rendering/textures/default_filters/anisotropic_filtering_level");
	p.positional_shadow_atlas_size = GLOBAL_GET("rendering/lights_and_shadows/positional_shadow/atlas_size");
	p.directional_shadow_size = GLOBAL_GET("rendering/lights_and_shadows/directional_shadow/size");
	p.directional_shadow_16_bits = GLOBAL_GET("rendering/lights_and_shadows/directional_shadow/16_bits");
	p.directional_shadow_filter = GLOBAL_GET("rendering/lights_and_shadows/directional_shadow/soft_shadow_filter_quality");
	p.positional_shadow_filter = GLOBAL_GET("rendering/lights_and_shadows/positional_shadow/soft_shadow_filter_quality");
	p.ssao_quality = GLOBAL_GET("rendering/environment/ssao/quality");
	p.ssao_half_size = GLOBAL_GET("rendering/environment/ssao/half_size");
	p.ssao_blur_passes = GLOBAL_GET("rendering/environment/ssao/blur_passes");
	p.ssil_quality = GLOBAL_GET("rendering/environment/ssil/quality");
	p.ssil_half_size = GLOBAL_GET("rendering/environment/ssil/half_size");
	p.ssil_blur_passes = GLOBAL_GET("rendering/environment/ssil/blur_passes");
	p.ssr_half_size = GLOBAL_GET("rendering/environment/screen_space_reflection/half_size");
	p.sss_quality = GLOBAL_GET("rendering/environment/subsurface_scattering/subsurface_scattering_quality");
	p.sdfgi_ray_count = GLOBAL_GET("rendering/global_illumination/sdfgi/probe_ray_count");
	p.sdfgi_frames_to_converge = GLOBAL_GET("rendering/global_illumination/sdfgi/frames_to_converge");
	p.sdfgi_frames_to_update_light = GLOBAL_GET("rendering/global_illumination/sdfgi/frames_to_update_lights");
	p.gi_half_resolution = GLOBAL_GET("rendering/global_illumination/gi/use_half_resolution");
	p.volumetric_fog_size = GLOBAL_GET("rendering/environment/volumetric_fog/volume_size");
	p.volumetric_fog_depth = GLOBAL_GET("rendering/environment/volumetric_fog/volume_depth");
	return p;
}

bool RenderQuality::_can_apply() const {
	// The editor and the project manager have their own viewports and settings.
	return !Engine::get_singleton()->is_editor_hint() && SceneTree::get_singleton() && RenderingServer::get_singleton();
}

void RenderQuality::_apply_viewport_and_server_settings(const Preset &p_preset) {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();
	RenderingServer *rs = RenderingServer::get_singleton();

	const String method = rs->get_current_rendering_method();
	const bool is_compatibility = method == "gl_compatibility";

	root->set_msaa_3d(Viewport::MSAA(p_preset.msaa_3d));
	root->set_screen_space_aa(Viewport::ScreenSpaceAA(p_preset.screen_space_aa));
	// TAA exists in the Forward+ renderer only.
	root->set_use_taa(p_preset.use_taa && method == "forward_plus");
	root->set_mesh_lod_threshold(p_preset.mesh_lod_threshold);
	root->set_anisotropic_filtering_level(Viewport::AnisotropicFiltering(p_preset.anisotropic_filtering));
	root->set_positional_shadow_atlas_size(p_preset.positional_shadow_atlas_size);

	if (!is_compatibility) {
		// The Compatibility renderer can only scale with the bilinear filter and ignores the rest below.
		root->set_scaling_3d_mode(Viewport::Scaling3DMode(p_preset.scaling_3d_mode));
		root->set_scaling_3d_scale(p_preset.scaling_3d_scale);
	}

	rs->directional_shadow_atlas_set_size(p_preset.directional_shadow_size, p_preset.directional_shadow_16_bits);
	shadow_distance_cap = p_preset.directional_shadow_max_distance;
	rs->directional_shadow_set_max_distance_cap(shadow_distance_cap);
	rs->contact_shadows_set_allowed(p_preset.allow_contact_shadows);
	BaseMaterial3D::set_heightmap_self_shadow_allowed(p_preset.allow_heightmap_self_shadow);
	_set_probe_grids_allowed(p_preset.allow_probe_grids);
	rs->positional_soft_shadow_filter_set_quality(RSE::ShadowQuality(p_preset.positional_shadow_filter));
	rs->directional_soft_shadow_filter_set_quality(RSE::ShadowQuality(p_preset.directional_shadow_filter));

	if (is_compatibility) {
		return;
	}

	const float ssao_adaptive_target = GLOBAL_GET("rendering/environment/ssao/adaptive_target");
	const float ssao_fadeout_from = GLOBAL_GET("rendering/environment/ssao/fadeout_from");
	const float ssao_fadeout_to = GLOBAL_GET("rendering/environment/ssao/fadeout_to");
	rs->environment_set_ssao_quality(RSE::EnvironmentSSAOQuality(p_preset.ssao_quality), p_preset.ssao_half_size, ssao_adaptive_target, p_preset.ssao_blur_passes, ssao_fadeout_from, ssao_fadeout_to);

	const float ssil_adaptive_target = GLOBAL_GET("rendering/environment/ssil/adaptive_target");
	const float ssil_fadeout_from = GLOBAL_GET("rendering/environment/ssil/fadeout_from");
	const float ssil_fadeout_to = GLOBAL_GET("rendering/environment/ssil/fadeout_to");
	rs->environment_set_ssil_quality(RSE::EnvironmentSSILQuality(p_preset.ssil_quality), p_preset.ssil_half_size, ssil_adaptive_target, p_preset.ssil_blur_passes, ssil_fadeout_from, ssil_fadeout_to);

	rs->environment_set_ssr_half_size(p_preset.ssr_half_size);
	rs->sub_surface_scattering_set_quality(RSE::SubSurfaceScatteringQuality(p_preset.sss_quality));
	rs->environment_set_sdfgi_ray_count(RSE::EnvironmentSDFGIRayCount(p_preset.sdfgi_ray_count));
	rs->environment_set_sdfgi_frames_to_converge(RSE::EnvironmentSDFGIFramesToConverge(p_preset.sdfgi_frames_to_converge));
	rs->environment_set_sdfgi_frames_to_update_light(RSE::EnvironmentSDFGIFramesToUpdateLight(p_preset.sdfgi_frames_to_update_light));
	rs->gi_set_use_half_resolution(p_preset.gi_half_resolution);
	rs->environment_set_volumetric_fog_volume_size(p_preset.volumetric_fog_size, p_preset.volumetric_fog_depth);
}

void RenderQuality::_set_probe_grids_allowed(bool p_allowed) {
	// The renderer reads the project setting every frame, so the level changes it at runtime and gives it back afterwards.
	ProjectSettings *ps = ProjectSettings::get_singleton();
	const String name = "rendering/lightmapping/lightmap_gi/per_pixel_probes";
	if (!ps->has_setting(name)) {
		return;
	}
	if (!p_allowed) {
		if (!probe_grids_saved) {
			probe_grids_saved = true;
			saved_probe_grids = ps->get_setting(name);
		}
		ps->set_setting(name, false);
	} else if (probe_grids_saved) {
		probe_grids_saved = false;
		ps->set_setting(name, saved_probe_grids);
	}
}

void RenderQuality::_restore_bblight_settings() {
	if (!bblight_saved) {
		return;
	}
	bblight_saved = false;
	ProjectSettings *ps = ProjectSettings::get_singleton();
	if (ps->has_setting("rendering/global_illumination/bblight/enabled")) {
		ps->set_setting("rendering/global_illumination/bblight/enabled", saved_bblight_enabled);
		ps->set_setting("rendering/global_illumination/bblight/quality", saved_bblight_quality);
	}
}

void RenderQuality::_apply_gi_tier(int p_tier) {
	ERR_FAIL_INDEX(p_tier, GI_TIER_COUNT);
	RenderingServer *rs = RenderingServer::get_singleton();
	const GITierSettings &tier = GI_TIERS[p_tier];
	rs->environment_set_sdfgi_ray_count(RSE::EnvironmentSDFGIRayCount(tier.ray_count));
	rs->environment_set_sdfgi_frames_to_update_light(RSE::EnvironmentSDFGIFramesToUpdateLight(tier.frames_to_update_light));
	rs->gi_set_use_half_resolution(tier.half_resolution);

	if (level != LEVEL_CUSTOM) {
		// A level also switches on the BBLight probe visibility test. With the level "Custom" the project decides.
		ProjectSettings *ps = ProjectSettings::get_singleton();
		if (ps->has_setting("rendering/global_illumination/bblight/enabled")) {
			if (!bblight_saved) {
				bblight_saved = true;
				saved_bblight_enabled = ps->get_setting("rendering/global_illumination/bblight/enabled");
				saved_bblight_quality = ps->get_setting("rendering/global_illumination/bblight/quality");
			}
			ps->set_setting("rendering/global_illumination/bblight/enabled", true);
			ps->set_setting("rendering/global_illumination/bblight/quality", tier.bblight_quality);
		}
	}

	if (gi_tier != p_tier) {
		gi_tier = p_tier;
		emit_signal(SNAME("gi_tier_changed"), gi_tier);
	}
}

// Called whenever the level or the budget changes: picks the highest rung the level allows and (re)starts the
// controller that moves down from there when the frame takes too long.
void RenderQuality::_restart_gi_budget() {
	if (!_can_apply() || RenderingServer::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		return;
	}
	Window *root = SceneTree::get_singleton()->get_root();
	RenderingServer *rs = RenderingServer::get_singleton();

	int cap = -1;
	if (level == LEVEL_CUSTOM) {
		cap = gi_budget_ms > 0.0 ? GI_TIER_COUNT - 1 : -1;
	} else {
		cap = _get_preset(level).gi_tier_cap;
	}

	const bool was_active = gi_tier >= 0;
	if (cap >= 0) {
		gi_budget.reset(cap, cap, gi_budget_ms);
		gi_tier = -1; // Applies the rung and emits the signal, even if it is the same number as before.
		_apply_gi_tier(cap);
	} else {
		gi_tier = -1;
		if (was_active && level == LEVEL_CUSTOM) {
			// The budget was switched off at the level "Custom": back to the project's own values.
			_apply_viewport_and_server_settings(_get_project_preset());
		}
		if (level == LEVEL_CUSTOM) {
			_restore_bblight_settings();
		}
	}

	gi_budget_running = cap >= 0 && gi_budget_ms > 0.0;
	gi_budget_missing_frames = 0;
	gi_budget_last_ticks = OS::get_singleton()->get_ticks_usec();
	if (gi_budget_running != gi_budget_measuring) {
		rs->viewport_set_measure_render_time(root->get_viewport_rid(), gi_budget_running);
		gi_budget_measuring = gi_budget_running;
	}
}

void RenderQuality::_update_gi_budget() {
	if (!gi_budget_running) {
		return;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const float delta = float(now - gi_budget_last_ticks) / 1000000.0f;
	gi_budget_last_ticks = now;

	float gpu_ms = rs->viewport_get_measured_render_time_gpu(SceneTree::get_singleton()->get_root()->get_viewport_rid());
	// Testing aid for machines without GPU timing (software Vulkan): GODOT_NOA_FAKE_GPU_MS=<ms> pretends the frame
	// takes that long plus 3 ms for every rung of the ladder.
	static const String fake_gpu_ms = OS::get_singleton()->get_environment("GODOT_NOA_FAKE_GPU_MS");
	if (!fake_gpu_ms.is_empty()) {
		gpu_ms = fake_gpu_ms.to_float() + 3.0f * MAX(gi_tier, 0);
	}
	if (gpu_ms <= 0.0f) {
		// The graphics driver gives no GPU timing. Judge from the frame time instead: the ladder goes down only when
		// the frames miss the target frame rate and the CPU does not explain it, and it holds otherwise.
		if (++gi_budget_missing_frames < 300) {
			return;
		}
		if (!gi_budget_wall_time) {
			gi_budget_wall_time = true;
			print_verbose("BBLight time budget: the graphics driver reports no GPU render time, judging from the frame time.");
		}
		const RID vp = SceneTree::get_singleton()->get_root()->get_viewport_rid();
		const float wall_ms = delta * 1000.0f;
		if (!FrameTiming::is_window_active() || wall_ms > 250.0f) {
			return;
		}
		const GpuTimeFallback::State state = gi_budget_fallback.update(wall_ms, FrameTiming::get_cpu_ms(vp), FrameTiming::get_target_ms(target_fps));
		if (state == GpuTimeFallback::STATE_CPU_LIMITED) {
			return; // Lowering the lighting would not help.
		}
		// Fine: pretend the frame sits just under the budget, so the rung holds. Slow because of the GPU: the whole
		// frame time (the budget covers the whole frame).
		gpu_ms = state == GpuTimeFallback::STATE_FINE ? gi_budget_ms * 0.8f : gi_budget_fallback.get_wall_ms();
	} else {
		gi_budget_missing_frames = 0;
		gi_budget_wall_time = false;
	}

	const int tier = gi_budget.update(gpu_ms, delta);
	if (tier != gi_tier) {
		_apply_gi_tier(tier);
	}
}

void RenderQuality::set_shadow_distance_cap(float p_distance) {
	shadow_distance_cap = MAX(p_distance, 0.0f);
	if (RenderingServer::get_singleton()) {
		RenderingServer::get_singleton()->directional_shadow_set_max_distance_cap(shadow_distance_cap);
	}
}

float RenderQuality::get_shadow_distance_cap() const {
	return shadow_distance_cap;
}

void RenderQuality::set_gi_budget_ms(float p_budget_ms) {
	gi_budget_ms = MAX(p_budget_ms, 0.0f);
	_restart_gi_budget();
}

float RenderQuality::get_gi_budget_ms() const {
	return gi_budget_ms;
}

int RenderQuality::get_gi_tier() const {
	return gi_tier;
}

// Follows the developer's choice for one effect: on when the Environment asks for it and the level allows it.
// A change made by a script since the last sync counts as a new choice of the developer.
template <typename Getter, typename Setter>
static void _sync_effect(bool p_allowed, bool p_restore, Getter p_get, Setter p_set, bool &r_wanted, bool &r_applied, bool p_first_time) {
	const bool current = p_get();
	if (p_first_time || current != r_applied) {
		r_wanted = current;
	}
	const bool target = r_wanted && (p_allowed || p_restore);
	if (current != target) {
		p_set(target);
	}
	r_applied = target;
}

void RenderQuality::_sync_environment(Environment *p_environment, const Preset &p_preset) {
	const ObjectID id = p_environment->get_instance_id();
	EnvironmentState &state = environments[id];
	const bool first = !state.tracked;
	state.tracked = true;
	const bool restore = level == LEVEL_CUSTOM;

	_sync_effect(
			p_preset.allow_ssao, restore, [&] { return p_environment->is_ssao_enabled(); }, [&](bool p_on) { p_environment->set_ssao_enabled(p_on); }, state.ssao.wanted, state.ssao.applied, first);
	_sync_effect(
			p_preset.allow_ssil, restore, [&] { return p_environment->is_ssil_enabled(); }, [&](bool p_on) { p_environment->set_ssil_enabled(p_on); }, state.ssil.wanted, state.ssil.applied, first);
	_sync_effect(
			p_preset.allow_ssr, restore, [&] { return p_environment->is_ssr_enabled(); }, [&](bool p_on) { p_environment->set_ssr_enabled(p_on); }, state.ssr.wanted, state.ssr.applied, first);
	_sync_effect(
			p_preset.allow_sdfgi, restore, [&] { return p_environment->is_sdfgi_enabled(); }, [&](bool p_on) { p_environment->set_sdfgi_enabled(p_on); }, state.sdfgi.wanted, state.sdfgi.applied, first);
	_sync_effect(
			p_preset.allow_glow, restore, [&] { return p_environment->is_glow_enabled(); }, [&](bool p_on) { p_environment->set_glow_enabled(p_on); }, state.glow.wanted, state.glow.applied, first);
	_sync_effect(
			p_preset.allow_volumetric_fog, restore, [&] { return p_environment->is_volumetric_fog_enabled(); }, [&](bool p_on) { p_environment->set_volumetric_fog_enabled(p_on); }, state.volumetric_fog.wanted, state.volumetric_fog.applied, first);
}

void RenderQuality::_sync_environments(const Preset &p_preset) {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();

	// Forget Environments that no longer exist.
	Vector<ObjectID> gone;
	for (const KeyValue<ObjectID, EnvironmentState> &kv : environments) {
		if (!ObjectDB::get_instance(kv.key)) {
			gone.push_back(kv.key);
		}
	}
	for (const ObjectID &id : gone) {
		environments.erase(id);
	}

	Ref<World3D> world = root->find_world_3d();
	if (world.is_valid()) {
		Ref<Environment> env = world->get_environment();
		if (env.is_valid()) {
			_sync_environment(env.ptr(), p_preset);
		}
		Ref<Environment> fallback = world->get_fallback_environment();
		if (fallback.is_valid()) {
			_sync_environment(fallback.ptr(), p_preset);
		}
	}

	Camera3D *camera = root->get_camera_3d();
	if (camera) {
		Ref<Environment> env = camera->get_environment();
		if (env.is_valid()) {
			_sync_environment(env.ptr(), p_preset);
		}
	}
}

void RenderQuality::_restore_environments() {
	_sync_environments(Preset());
}

void RenderQuality::sync_environments() {
	if (!_can_apply() || level == LEVEL_CUSTOM) {
		return;
	}
	_sync_environments(_get_preset(level));
}

HardwareTier::Info RenderQuality::_get_hardware_info() {
	HardwareTier::Info info;
	RenderingServer *rs = RenderingServer::get_singleton();
	OS *os = OS::get_singleton();

	const String method = rs->get_current_rendering_method();
	if (method == "mobile") {
		info.method = HardwareTier::METHOD_MOBILE;
	} else if (method == "gl_compatibility") {
		info.method = HardwareTier::METHOD_COMPATIBILITY;
	}

	switch (rs->get_video_adapter_type()) {
		case RenderingDeviceEnums::DEVICE_TYPE_INTEGRATED_GPU:
			info.device = HardwareTier::DEVICE_INTEGRATED;
			break;
		case RenderingDeviceEnums::DEVICE_TYPE_DISCRETE_GPU:
			info.device = HardwareTier::DEVICE_DISCRETE;
			break;
		case RenderingDeviceEnums::DEVICE_TYPE_VIRTUAL_GPU:
		case RenderingDeviceEnums::DEVICE_TYPE_CPU:
			info.device = HardwareTier::DEVICE_SOFTWARE;
			break;
		default:
			break;
	}

	// The Compatibility renderer does not report a device type. The names of software rasterizers and of Intel's
	// integrated graphics are well known, so they are told apart by name.
	const String adapter = rs->get_video_adapter_name().to_lower();
	if (info.device == HardwareTier::DEVICE_UNKNOWN) {
		if (adapter.contains("llvmpipe") || adapter.contains("softpipe") || adapter.contains("swiftshader") || adapter.contains("software")) {
			info.device = HardwareTier::DEVICE_SOFTWARE;
		} else if (adapter.contains("intel") && !adapter.contains("arc")) {
			info.device = HardwareTier::DEVICE_INTEGRATED;
		}
	}

#ifdef RD_ENABLED
	// The RenderingDevice only exists in builds with the Vulkan/Metal/D3D12 renderers (not in the web export).
	RenderingDevice *rd = rs->get_rendering_device();
	if (rd) {
		info.video_memory_mb = int64_t(rd->get_device_memory_size() / (1024 * 1024));
	}
#endif

	const Dictionary memory = os->get_memory_info();
	const int64_t physical = memory.get("physical", -1);
	if (physical > 0) {
		info.ram_mb = physical / (1024 * 1024);
	}
	info.cores = os->get_processor_count();
	info.mobile_os = os->has_feature("mobile");
	info.web = os->has_feature("web");
	return info;
}

RenderQuality::Level RenderQuality::get_recommended_level() const {
	if (!RenderingServer::get_singleton()) {
		return LEVEL_MEDIUM;
	}
	return Level(HardwareTier::recommend(_get_hardware_info()));
}

Dictionary RenderQuality::get_memory_budget() const {
	Dictionary d;
	uint64_t driver_budget = 0;
	uint64_t device_allocated = 0;
#ifdef RD_ENABLED
	const RenderingDevice *rd = RenderingDevice::get_singleton();
	if (rd != nullptr) {
		driver_budget = rd->get_device_memory_budget();
		device_allocated = rd->get_memory_usage(RenderingDevice::MEMORY_TOTAL);
	}
#endif
	d["vram_from_driver_setting"] = bool(GLOBAL_GET("godot_noa/memory/budget/vram_from_driver"));
	d["driver_budget_bytes"] = driver_budget;
	d["driver_budget_share_bytes"] = MemoryBudget::get_vram_budget_from_driver(driver_budget);
	d["vram_budget_bytes"] = MemoryBudget::get_budget_bytes(MemoryBudget::POOL_VRAM);
	d["vram_used_bytes"] = MemoryBudget::get_used_bytes(MemoryBudget::POOL_VRAM);
	d["device_allocated_bytes"] = device_allocated;
	return d;
}

Dictionary RenderQuality::get_hardware_summary() const {
	Dictionary d;
	if (!RenderingServer::get_singleton()) {
		return d;
	}
	const HardwareTier::Info info = _get_hardware_info();
	String reason;
	const int level = HardwareTier::recommend(info, &reason);
	static const char *const methods[] = { "forward_plus", "mobile", "gl_compatibility" };
	static const char *const devices[] = { "unknown", "integrated", "discrete", "software" };
	d["adapter_name"] = RenderingServer::get_singleton()->get_video_adapter_name();
	d["rendering_method"] = methods[info.method];
	d["device_type"] = devices[info.device];
	d["video_memory_mb"] = info.video_memory_mb;
	d["ram_mb"] = info.ram_mb;
	d["cores"] = info.cores;
	d["recommended_level"] = level;
	d["reason"] = reason;
#ifdef RD_ENABLED
	// What the device and driver offer beyond the level: for a log, a settings screen or a bug report. Nothing here changes the level.
	RenderingDevice *rd = RenderingServer::get_singleton()->get_rendering_device();
	if (rd) {
		d["device_api"] = rd->get_device_api_name() + " " + rd->get_device_api_version();
		// Memory the CPU can write directly that sits in video memory: Resizable BAR (Smart Access Memory) on a desktop card,
		// or the one shared pool of an integrated GPU. The engine then writes buffers with initial data and dynamic buffers
		// straight into it and saves a copy. Without it (BAR window of 256 MB) uploads go through a staging buffer.
		const bool host_visible_video_memory = rd->has_feature(RenderingDevice::SUPPORTS_GPU_MAPPABLE_BUFFER);
		d["host_visible_video_memory"] = host_visible_video_memory;
		// Only a discrete card with such memory is Resizable BAR; on an integrated GPU it is just the shared memory.
		d["resizable_bar"] = host_visible_video_memory && info.device == HardwareTier::DEVICE_DISCRETE;
		String bar_reason;
		if (info.device == HardwareTier::DEVICE_DISCRETE) {
			if (host_visible_video_memory) {
				bar_reason = "The driver offers video memory the CPU can write to directly, larger than the 256 MiB window of a card without Resizable BAR.";
			} else {
				bar_reason = "The driver offers no video memory the CPU can write to beyond the 256 MiB window, or none at all. Resizable BAR (Smart Access Memory) is off or not supported: check 'Above 4G Decoding' and 'Resizable BAR' in the BIOS, and that the driver and the operating system support it.";
			}
		} else if (info.device == HardwareTier::DEVICE_INTEGRATED) {
			bar_reason = "Integrated GPU: it uses the shared system memory, so Resizable BAR does not apply.";
		} else {
			bar_reason = "Not a discrete card, so Resizable BAR does not apply.";
		}
		d["resizable_bar_reason"] = bar_reason;
		d["shader_float16"] = rd->has_feature(RenderingDevice::SUPPORTS_HALF_FLOAT);
		d["attachment_vrs"] = rd->has_feature(RenderingDevice::SUPPORTS_ATTACHMENT_VRS);
		d["ray_query"] = rd->has_feature(RenderingDevice::SUPPORTS_RAY_QUERY);
		d["ray_tracing_pipeline"] = rd->has_feature(RenderingDevice::SUPPORTS_RAYTRACING_PIPELINE);
		d["ray_reorder"] = rd->has_feature(RenderingDevice::SUPPORTS_RAYTRACING_INVOCATION_REORDER);
		d["subgroup_size"] = int64_t(rd->limit_get(RenderingDevice::LIMIT_SUBGROUP_SIZE));
	}
#endif
	return d;
}

String RenderQuality::_get_device_key() const {
	RenderingServer *rs = RenderingServer::get_singleton();
	// The adapter, its driver and the engine decide: a new driver or engine version measures again.
	return vformat("%s|%s|%s|%s", rs->get_video_adapter_name(), rs->get_video_adapter_api_version(), rs->get_current_rendering_method(), GODOT_VERSION_FULL_BUILD);
}

static const char *AUTO_LEVEL_FILE = "user://godot_noa_auto_quality.cfg";

int RenderQuality::_load_remembered_level() const {
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	if (cfg->load(AUTO_LEVEL_FILE) != OK) {
		return -1;
	}
	if (String(cfg->get_value("auto_level", "device", "")) != _get_device_key()) {
		return -1;
	}
	return int(cfg->get_value("auto_level", "level", -1));
}

void RenderQuality::_save_remembered_level(Level p_level) {
	Ref<ConfigFile> cfg;
	cfg.instantiate();
	cfg->set_value("auto_level", "device", _get_device_key());
	cfg->set_value("auto_level", "level", int(p_level));
	cfg->save(AUTO_LEVEL_FILE);
}

void RenderQuality::reset_remembered_level() {
	if (DirAccess::exists("user://") && FileAccess::exists(AUTO_LEVEL_FILE)) {
		Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_USERDATA);
		if (dir.is_valid()) {
			dir->remove(AUTO_LEVEL_FILE);
		}
	}
	if (auto_active && _can_apply()) {
		_set_level(get_recommended_level());
		step_down.reset();
	}
}

void RenderQuality::_start() {
	started = true;
	if (!_can_apply()) {
		return;
	}
	gi_budget_ms = GLOBAL_GET("rendering/global_illumination/bblight/time_budget_ms");
	target_fps = GLOBAL_GET("rendering/quality/target_fps");
	step_down_enabled = GLOBAL_GET("rendering/quality/auto_level_step_down");
	remember_level = GLOBAL_GET("rendering/quality/auto_level_remember");
	if (GLOBAL_GET("rendering/quality/auto_level")) {
		// The developer asked for the level to follow the hardware. A script that calls set_level() before the first
		// frame wins, because that sets `started`.
		String reason;
		Level chosen = Level(HardwareTier::recommend(_get_hardware_info(), &reason));
		if (step_down_enabled && remember_level) {
			const int remembered = _load_remembered_level();
			if (remembered >= LEVEL_LOW && remembered < chosen) {
				chosen = Level(remembered);
				reason = "lowered in an earlier run on this device";
			}
		}
		print_verbose(vformat("RenderQuality: automatic level %s (%s).", get_level_name(chosen), reason));
		_set_level(chosen);
		auto_active = true;
		step_down.reset();
		return;
	}
	const int project_level = GLOBAL_GET("rendering/quality/level");
	_set_level(Level(CLAMP(project_level, 0, LEVEL_MAX - 1)));
}

void RenderQuality::idle_callback() {
	if (!singleton) {
		return;
	}
	if (!singleton->started) {
		singleton->_start();
		return;
	}
	singleton->_update_gi_budget();
	singleton->_update_step_down();
	if (singleton->level == LEVEL_CUSTOM) {
		return;
	}
	if (--singleton->sync_countdown <= 0) {
		singleton->sync_countdown = SYNC_INTERVAL_FRAMES;
		singleton->sync_environments();
	}
}

void RenderQuality::set_level(Level p_level) {
	ERR_FAIL_INDEX(p_level, LEVEL_MAX);
	// A script or the player's menu decides from here on: the hardware level and the step down end.
	auto_active = false;
	_set_level(p_level);
}

void RenderQuality::_update_step_down() {
	if (!auto_active || !step_down_enabled || level <= LEVEL_LOW || !_can_apply()) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	RenderingServer *rs = RenderingServer::get_singleton();
	const RID vp = tree->get_root()->get_viewport_rid();
	if (!step_down_measuring) {
		rs->viewport_set_measure_render_time(vp, true);
		step_down_measuring = true;
		step_down_last_ticks = OS::get_singleton()->get_ticks_usec();
		step_down_last_compilations = FrameTiming::get_pipeline_compilations();
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const float wall_ms = float(now - step_down_last_ticks) / 1000.0f;
	step_down_last_ticks = now;
	const uint64_t compilations = FrameTiming::get_pipeline_compilations();
	const bool compiling = compilations != step_down_last_compilations;
	step_down_last_compilations = compilations;

	const bool judged = FrameTiming::is_window_active() && !compiling;
	const float gpu_ms = float(rs->viewport_get_measured_render_time_gpu(vp));
	if (step_down.update(wall_ms / 1000.0f, wall_ms, FrameTiming::get_cpu_ms(vp), FrameTiming::get_target_ms(target_fps), judged, gpu_ms)) {
		const Level lower = Level(level - 1);
		print_verbose(vformat("RenderQuality: frames too slow because of the GPU, level lowered from %s to %s.", get_level_name(level), get_level_name(lower)));
		_set_level(lower);
		if (remember_level) {
			_save_remembered_level(lower);
		}
	}
}

void RenderQuality::set_auto_step_down(bool p_enabled) {
	step_down_enabled = p_enabled;
	step_down.reset();
}

bool RenderQuality::get_auto_step_down() const {
	return step_down_enabled;
}

void RenderQuality::set_target_fps(float p_fps) {
	target_fps = CLAMP(p_fps, 10.0f, 1000.0f);
}

float RenderQuality::get_target_fps() const {
	return target_fps;
}

void RenderQuality::_set_level(Level p_level) {
	ERR_FAIL_INDEX(p_level, LEVEL_MAX);
	started = true;
	const Level previous = level;
	level = p_level;

	if (_can_apply()) {
		if (level == LEVEL_CUSTOM) {
			if (previous != LEVEL_CUSTOM) {
				_apply_viewport_and_server_settings(_get_project_preset());
				_restore_environments();
				environments.clear();
			}
		} else {
			const Preset preset = _get_preset(level);
			_apply_viewport_and_server_settings(preset);
			_sync_environments(preset);
			sync_countdown = SYNC_INTERVAL_FRAMES;
		}
		_restart_gi_budget();
	}

	if (previous != level) {
		emit_signal(SNAME("level_changed"), int(level));
	}
}

RenderQuality::Level RenderQuality::get_level() const {
	return level;
}

String RenderQuality::get_level_name(Level p_level) const {
	switch (p_level) {
		case LEVEL_CUSTOM:
			return "Custom";
		case LEVEL_LOW:
			return "Low";
		case LEVEL_MEDIUM:
			return "Medium";
		case LEVEL_HIGH:
			return "High";
		case LEVEL_ULTRA:
			return "Ultra";
		default:
			return String();
	}
}

void RenderQuality::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_level", "level"), &RenderQuality::set_level);
	ClassDB::bind_method(D_METHOD("get_level"), &RenderQuality::get_level);
	ClassDB::bind_method(D_METHOD("get_level_name", "level"), &RenderQuality::get_level_name);
	ClassDB::bind_method(D_METHOD("sync_environments"), &RenderQuality::sync_environments);
	ClassDB::bind_method(D_METHOD("get_recommended_level"), &RenderQuality::get_recommended_level);
	ClassDB::bind_method(D_METHOD("get_hardware_summary"), &RenderQuality::get_hardware_summary);
	ClassDB::bind_method(D_METHOD("get_memory_budget"), &RenderQuality::get_memory_budget);
	ClassDB::bind_method(D_METHOD("set_auto_step_down", "enabled"), &RenderQuality::set_auto_step_down);
	ClassDB::bind_method(D_METHOD("get_auto_step_down"), &RenderQuality::get_auto_step_down);
	ClassDB::bind_method(D_METHOD("set_target_fps", "fps"), &RenderQuality::set_target_fps);
	ClassDB::bind_method(D_METHOD("get_target_fps"), &RenderQuality::get_target_fps);
	ClassDB::bind_method(D_METHOD("reset_remembered_level"), &RenderQuality::reset_remembered_level);
	ClassDB::bind_method(D_METHOD("is_auto_level_active"), &RenderQuality::is_auto_level_active);
	ClassDB::bind_method(D_METHOD("set_shadow_distance_cap", "distance"), &RenderQuality::set_shadow_distance_cap);
	ClassDB::bind_method(D_METHOD("get_shadow_distance_cap"), &RenderQuality::get_shadow_distance_cap);
	ClassDB::bind_method(D_METHOD("set_gi_budget_ms", "budget_ms"), &RenderQuality::set_gi_budget_ms);
	ClassDB::bind_method(D_METHOD("get_gi_budget_ms"), &RenderQuality::get_gi_budget_ms);
	ClassDB::bind_method(D_METHOD("get_gi_tier"), &RenderQuality::get_gi_tier);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "level", PROPERTY_HINT_ENUM, "Custom,Low,Medium,High,Ultra"), "set_level", "get_level");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_step_down"), "set_auto_step_down", "get_auto_step_down");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "target_fps", PROPERTY_HINT_RANGE, "10,1000,0.1,or_greater"), "set_target_fps", "get_target_fps");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shadow_distance_cap", PROPERTY_HINT_RANGE, "0,10000,0.1,or_greater,suffix:m"), "set_shadow_distance_cap", "get_shadow_distance_cap");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gi_budget_ms", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:ms"), "set_gi_budget_ms", "get_gi_budget_ms");

	ADD_SIGNAL(MethodInfo("level_changed", PropertyInfo(Variant::INT, "level")));
	ADD_SIGNAL(MethodInfo("gi_tier_changed", PropertyInfo(Variant::INT, "tier")));

	BIND_ENUM_CONSTANT(LEVEL_CUSTOM);
	BIND_ENUM_CONSTANT(LEVEL_LOW);
	BIND_ENUM_CONSTANT(LEVEL_MEDIUM);
	BIND_ENUM_CONSTANT(LEVEL_HIGH);
	BIND_ENUM_CONSTANT(LEVEL_ULTRA);
}

RenderQuality::RenderQuality() {
	singleton = this;

	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/global_illumination/bblight/time_budget_ms", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:ms"), 0.0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/quality/gi_ladder_from_level", PROPERTY_HINT_ENUM, "Off (as before),Low,Medium,High,Ultra"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_level"), false);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_level_step_down"), false);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_level_remember"), true);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/quality/target_fps", PROPERTY_HINT_RANGE, "10,1000,0.1,or_greater"), 60.0);
	GLOBAL_DEF_BASIC(PropertyInfo(Variant::INT, "rendering/quality/level", PROPERTY_HINT_ENUM, "Custom (Project Settings),Low,Medium,High,Ultra"), LEVEL_CUSTOM);
}

RenderQuality::~RenderQuality() {
	singleton = nullptr;
}
