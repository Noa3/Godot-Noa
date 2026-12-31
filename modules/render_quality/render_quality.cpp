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
#include "servers/display/display_server.h"
#include "servers/rendering/frame_timing.h"
#include "servers/rendering/rendering_device.h"
#include "servers/rendering/rendering_server.h"

#ifdef WINDOWS_ENABLED
#include <windows.h>
#endif

RenderQuality *RenderQuality::singleton = nullptr;

// HardwareTier returns the numbers of the levels without knowing this class.
static_assert(int(HardwareTier::LEVEL_LOW) == int(RenderQuality::LEVEL_LOW));
static_assert(int(HardwareTier::LEVEL_MEDIUM) == int(RenderQuality::LEVEL_MEDIUM));
static_assert(int(HardwareTier::LEVEL_HIGH) == int(RenderQuality::LEVEL_HIGH));
static_assert(int(HardwareTier::LEVEL_ULTRA) == int(RenderQuality::LEVEL_ULTRA));

// The environments are checked again this often (in frames), so that scenes that load later
// or swap their Environment still follow the current level.
static constexpr int SYNC_INTERVAL_FRAMES = 30;

// A change of the current scene opens this many frames (2 seconds at 60) in which a change that hitches may be made.
static constexpr int SCENE_CHANGE_WINDOW_FRAMES = 120;

// Whether the computer runs on its battery is read this often (in frames, 5 seconds at 60).
static constexpr int POWER_CHECK_INTERVAL_FRAMES = 300;

static const char *const HEADROOM_EFFECT_NAMES = "Shadow filtering,Screen-space AO and IL,Reflections and glow,Volumetric fog,Global illumination,Texture filtering,Mesh detail,Anti-aliasing,Render scale,Shadow map size";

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

void RenderQuality::_apply_viewport_and_server_settings(const Preset &p_preset, const Preset *p_previous) {
	SceneTree *tree = SceneTree::get_singleton();
	Window *root = tree->get_root();
	RenderingServer *rs = RenderingServer::get_singleton();

	const String method = rs->get_current_rendering_method();
	const bool is_compatibility = method == "gl_compatibility";

	// With a previous preset only what differs is written, so that a small step (headroom) does not overwrite what a
	// script or the player's menu has set since the level was applied.
	const Preset &old = p_previous ? *p_previous : p_preset;
	const bool all = p_previous == nullptr;

	if (all || old.msaa_3d != p_preset.msaa_3d) {
		root->set_msaa_3d(Viewport::MSAA(p_preset.msaa_3d));
	}
	if (all || old.screen_space_aa != p_preset.screen_space_aa) {
		root->set_screen_space_aa(Viewport::ScreenSpaceAA(p_preset.screen_space_aa));
	}
	if (all || old.use_taa != p_preset.use_taa) {
		// TAA exists in the Forward+ renderer only.
		root->set_use_taa(p_preset.use_taa && method == "forward_plus");
	}
	if (all || old.mesh_lod_threshold != p_preset.mesh_lod_threshold) {
		root->set_mesh_lod_threshold(p_preset.mesh_lod_threshold);
	}
	if (all || old.anisotropic_filtering != p_preset.anisotropic_filtering) {
		root->set_anisotropic_filtering_level(Viewport::AnisotropicFiltering(p_preset.anisotropic_filtering));
	}
	if (all || old.positional_shadow_atlas_size != p_preset.positional_shadow_atlas_size) {
		root->set_positional_shadow_atlas_size(p_preset.positional_shadow_atlas_size);
	}

	if (!is_compatibility && (all || old.scaling_3d_mode != p_preset.scaling_3d_mode || old.scaling_3d_scale != p_preset.scaling_3d_scale)) {
		// The Compatibility renderer can only scale with the bilinear filter and ignores the rest below.
		root->set_scaling_3d_mode(Viewport::Scaling3DMode(p_preset.scaling_3d_mode));
		root->set_scaling_3d_scale(p_preset.scaling_3d_scale);
	}

	if (all || old.directional_shadow_size != p_preset.directional_shadow_size || old.directional_shadow_16_bits != p_preset.directional_shadow_16_bits) {
		rs->directional_shadow_atlas_set_size(p_preset.directional_shadow_size, p_preset.directional_shadow_16_bits);
	}
	if (all || old.directional_shadow_max_distance != p_preset.directional_shadow_max_distance) {
		shadow_distance_cap = p_preset.directional_shadow_max_distance;
		rs->directional_shadow_set_max_distance_cap(shadow_distance_cap);
	}
	if (all || old.positional_shadow_filter != p_preset.positional_shadow_filter) {
		rs->positional_soft_shadow_filter_set_quality(RSE::ShadowQuality(p_preset.positional_shadow_filter));
	}
	if (all || old.directional_shadow_filter != p_preset.directional_shadow_filter) {
		rs->directional_soft_shadow_filter_set_quality(RSE::ShadowQuality(p_preset.directional_shadow_filter));
	}

	if (is_compatibility) {
		return;
	}

	if (all || old.ssao_quality != p_preset.ssao_quality || old.ssao_half_size != p_preset.ssao_half_size || old.ssao_blur_passes != p_preset.ssao_blur_passes) {
		const float ssao_adaptive_target = GLOBAL_GET("rendering/environment/ssao/adaptive_target");
		const float ssao_fadeout_from = GLOBAL_GET("rendering/environment/ssao/fadeout_from");
		const float ssao_fadeout_to = GLOBAL_GET("rendering/environment/ssao/fadeout_to");
		rs->environment_set_ssao_quality(RSE::EnvironmentSSAOQuality(p_preset.ssao_quality), p_preset.ssao_half_size, ssao_adaptive_target, p_preset.ssao_blur_passes, ssao_fadeout_from, ssao_fadeout_to);
	}

	if (all || old.ssil_quality != p_preset.ssil_quality || old.ssil_half_size != p_preset.ssil_half_size || old.ssil_blur_passes != p_preset.ssil_blur_passes) {
		const float ssil_adaptive_target = GLOBAL_GET("rendering/environment/ssil/adaptive_target");
		const float ssil_fadeout_from = GLOBAL_GET("rendering/environment/ssil/fadeout_from");
		const float ssil_fadeout_to = GLOBAL_GET("rendering/environment/ssil/fadeout_to");
		rs->environment_set_ssil_quality(RSE::EnvironmentSSILQuality(p_preset.ssil_quality), p_preset.ssil_half_size, ssil_adaptive_target, p_preset.ssil_blur_passes, ssil_fadeout_from, ssil_fadeout_to);
	}

	if (all || old.ssr_half_size != p_preset.ssr_half_size) {
		rs->environment_set_ssr_half_size(p_preset.ssr_half_size);
	}
	if (all || old.sss_quality != p_preset.sss_quality) {
		rs->sub_surface_scattering_set_quality(RSE::SubSurfaceScatteringQuality(p_preset.sss_quality));
	}
	if (all || old.sdfgi_ray_count != p_preset.sdfgi_ray_count) {
		rs->environment_set_sdfgi_ray_count(RSE::EnvironmentSDFGIRayCount(p_preset.sdfgi_ray_count));
	}
	if (all || old.sdfgi_frames_to_converge != p_preset.sdfgi_frames_to_converge) {
		rs->environment_set_sdfgi_frames_to_converge(RSE::EnvironmentSDFGIFramesToConverge(p_preset.sdfgi_frames_to_converge));
	}
	if (all || old.sdfgi_frames_to_update_light != p_preset.sdfgi_frames_to_update_light) {
		rs->environment_set_sdfgi_frames_to_update_light(RSE::EnvironmentSDFGIFramesToUpdateLight(p_preset.sdfgi_frames_to_update_light));
	}
	if (all || old.gi_half_resolution != p_preset.gi_half_resolution) {
		rs->gi_set_use_half_resolution(p_preset.gi_half_resolution);
	}
	if (all || old.volumetric_fog_size != p_preset.volumetric_fog_size || old.volumetric_fog_depth != p_preset.volumetric_fog_depth) {
		rs->environment_set_volumetric_fog_volume_size(p_preset.volumetric_fog_size, p_preset.volumetric_fog_depth);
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

// ---- Headroom: moving single effects between two levels while the machine has room or is short (see headroom.h).
//
// Every rung is one effect: its fields in a preset are copied from the upper preset when the rung is on. On a PC the
// lower preset is the chosen level and the upper one the next level (raising what is left over). On a phone or a laptop
// on battery the upper preset is the chosen level and the lower one the level below it, plus a render scale that goes
// down in steps: the game starts with every rung on and gives them back, the render scale first, when the frames miss
// the target.

struct RenderQuality::HeadroomRungDef {
	enum Use {
		USE_BOTH,
		USE_SPARE, // Only the PC mode (spending what is left).
		USE_EFFICIENT, // Only the battery mode.
	};
	const char *name;
	int effect; // HeadroomEffect
	HeadroomController::Resource resource;
	bool hitch; // Raised only at a scene change (shader compilation, buffers that are created again).
	bool also_needs_gpu_room;
	Use use;
	// Render scale steps of the battery mode: the share of the level's scale this rung brings back (0 = not one).
	float scale_share;
	// Copies this effect's values from p_src into p_dst.
	void (*copy)(Preset &p_dst, const Preset &p_src, float p_scale_share);
	// Does the effect differ between a lower and an upper preset (is the rung worth having)?
	bool (*differs)(const Preset &p_lower, const Preset &p_upper, float p_scale_share);
	// Video memory the step adds, in bytes (memory steps only).
	uint64_t (*vram_cost)(const Preset &p_lower, const Preset &p_upper);
};

// The lowest render scale of the battery mode, and what the first step down starts from (a share of the level's scale).
static constexpr float EFFICIENT_MIN_SCALE = 0.5f;
static constexpr float EFFICIENT_FLOOR_SHARE = 0.6f;

static void _set_scale(RenderQuality::Preset &p_dst, const RenderQuality::Preset &p_src, float p_share) {
	const float scale = p_src.scaling_3d_scale * p_share;
	p_dst.scaling_3d_scale = p_share < 1.0f ? MAX(scale, EFFICIENT_MIN_SCALE) : p_src.scaling_3d_scale;
	// A scale under 1 with the plain bilinear filter looks blurry; the upscaler of the next level down is better.
	p_dst.scaling_3d_mode = (p_dst.scaling_3d_scale < 0.999f && p_src.scaling_3d_mode == Viewport::SCALING_3D_MODE_BILINEAR) ? int(Viewport::SCALING_3D_MODE_FSR) : p_src.scaling_3d_mode;
}

static uint64_t _shadow_map_bytes(const RenderQuality::Preset &p) {
	const uint64_t directional = uint64_t(p.directional_shadow_size) * p.directional_shadow_size * (p.directional_shadow_16_bits ? 2 : 4);
	const uint64_t positional = uint64_t(p.positional_shadow_atlas_size) * p.positional_shadow_atlas_size * 2;
	return directional + positional;
}

using RungDef = RenderQuality::HeadroomRungDef;
static const RenderQuality::HeadroomRungDef HEADROOM_DEFS[] = {
	{ "shadow_filter", RenderQuality::HEADROOM_SHADOW_FILTER, HeadroomController::RESOURCE_GPU, false, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.directional_shadow_filter = s.directional_shadow_filter;
				d.positional_shadow_filter = s.positional_shadow_filter;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.directional_shadow_filter != u.directional_shadow_filter || l.positional_shadow_filter != u.positional_shadow_filter; },
			nullptr },
	{ "texture_filter", RenderQuality::HEADROOM_TEXTURE_FILTER, HeadroomController::RESOURCE_GPU, false, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) { d.anisotropic_filtering = s.anisotropic_filtering; },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.anisotropic_filtering != u.anisotropic_filtering; },
			nullptr },
	{ "mesh_detail", RenderQuality::HEADROOM_MESH_DETAIL, HeadroomController::RESOURCE_GPU, false, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) { d.mesh_lod_threshold = s.mesh_lod_threshold; },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.mesh_lod_threshold != u.mesh_lod_threshold; },
			nullptr },
	{ "screen_space_ao_il", RenderQuality::HEADROOM_SCREEN_SPACE, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.allow_ssao = s.allow_ssao;
				d.allow_ssil = s.allow_ssil;
				d.ssao_quality = s.ssao_quality;
				d.ssao_half_size = s.ssao_half_size;
				d.ssao_blur_passes = s.ssao_blur_passes;
				d.ssil_quality = s.ssil_quality;
				d.ssil_half_size = s.ssil_half_size;
				d.ssil_blur_passes = s.ssil_blur_passes;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.allow_ssao != u.allow_ssao || l.allow_ssil != u.allow_ssil || l.ssao_quality != u.ssao_quality || l.ssil_quality != u.ssil_quality; },
			nullptr },
	{ "reflections_and_glow", RenderQuality::HEADROOM_REFLECTIONS_AND_GLOW, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.allow_ssr = s.allow_ssr;
				d.allow_glow = s.allow_glow;
				d.ssr_half_size = s.ssr_half_size;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.allow_ssr != u.allow_ssr || l.allow_glow != u.allow_glow || l.ssr_half_size != u.ssr_half_size; },
			nullptr },
	{ "volumetric_fog", RenderQuality::HEADROOM_FOG, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.allow_volumetric_fog = s.allow_volumetric_fog;
				d.volumetric_fog_size = s.volumetric_fog_size;
				d.volumetric_fog_depth = s.volumetric_fog_depth;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.allow_volumetric_fog != u.allow_volumetric_fog || l.volumetric_fog_size != u.volumetric_fog_size || l.volumetric_fog_depth != u.volumetric_fog_depth; },
			nullptr },
	{ "global_illumination", RenderQuality::HEADROOM_GLOBAL_ILLUMINATION, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) { d.allow_sdfgi = s.allow_sdfgi; },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.allow_sdfgi != u.allow_sdfgi; },
			nullptr },
	{ "anti_aliasing", RenderQuality::HEADROOM_ANTI_ALIASING, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_BOTH, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.msaa_3d = s.msaa_3d;
				d.screen_space_aa = s.screen_space_aa;
				d.use_taa = s.use_taa;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return l.msaa_3d != u.msaa_3d || l.screen_space_aa != u.screen_space_aa || l.use_taa != u.use_taa; },
			nullptr },
	{ "render_scale", RenderQuality::HEADROOM_RENDER_SCALE, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_SPARE, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.scaling_3d_mode = s.scaling_3d_mode;
				d.scaling_3d_scale = s.scaling_3d_scale;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return u.scaling_3d_scale > l.scaling_3d_scale; },
			nullptr },
	{ "shadow_maps", RenderQuality::HEADROOM_SHADOW_MAPS, HeadroomController::RESOURCE_VRAM, true, true, RungDef::USE_SPARE, 0.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float) {
				d.directional_shadow_size = s.directional_shadow_size;
				d.directional_shadow_16_bits = s.directional_shadow_16_bits;
				d.positional_shadow_atlas_size = s.positional_shadow_atlas_size;
			},
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float) { return u.directional_shadow_size > l.directional_shadow_size || u.positional_shadow_atlas_size > l.positional_shadow_atlas_size; },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u) {
				const uint64_t before = _shadow_map_bytes(l);
				const uint64_t after = _shadow_map_bytes(u);
				return after > before ? after - before : uint64_t(0);
			} },
	// The render scale of the battery mode comes back in steps, and it is the last thing that is brought back (the first
	// that is given up).
	{ "render_scale_75", RenderQuality::HEADROOM_RENDER_SCALE, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_EFFICIENT, 0.75f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float share) { _set_scale(d, s, share); },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float share) { return MAX(u.scaling_3d_scale * EFFICIENT_FLOOR_SHARE, EFFICIENT_MIN_SCALE) + 0.02f < u.scaling_3d_scale * share; },
			nullptr },
	{ "render_scale_90", RenderQuality::HEADROOM_RENDER_SCALE, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_EFFICIENT, 0.9f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float share) { _set_scale(d, s, share); },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float share) { return MAX(u.scaling_3d_scale * EFFICIENT_FLOOR_SHARE, EFFICIENT_MIN_SCALE) + 0.02f < u.scaling_3d_scale * share; },
			nullptr },
	{ "render_scale_100", RenderQuality::HEADROOM_RENDER_SCALE, HeadroomController::RESOURCE_GPU, true, false, RungDef::USE_EFFICIENT, 1.0f,
			[](RenderQuality::Preset &d, const RenderQuality::Preset &s, float share) { _set_scale(d, s, share); },
			[](const RenderQuality::Preset &l, const RenderQuality::Preset &u, float share) { return MAX(u.scaling_3d_scale * EFFICIENT_FLOOR_SHARE, EFFICIENT_MIN_SCALE) + 0.02f < u.scaling_3d_scale * share; },
			nullptr },
};

static const int HEADROOM_DEF_COUNT = sizeof(HEADROOM_DEFS) / sizeof(HEADROOM_DEFS[0]);

// The two presets a ladder moves between. The ladder holds the effects that the developer allows and that differ.
void RenderQuality::_get_headroom_bounds(Level p_level, bool p_efficient, int p_effects, Preset &r_lower, Preset &r_upper) {
	if (!p_efficient) {
		r_lower = _get_preset(p_level);
		r_upper = p_level >= LEVEL_LOW && p_level < LEVEL_ULTRA ? _get_preset(Level(p_level + 1)) : r_lower;
		return;
	}
	r_upper = _get_preset(p_level);
	r_lower = r_upper;
	if (p_level < LEVEL_LOW) {
		return;
	}
	const Preset below = p_level > LEVEL_LOW ? _get_preset(Level(p_level - 1)) : r_upper;
	bool scale_floor_set = false;
	for (int i = 0; i < HEADROOM_DEF_COUNT; i++) {
		const HeadroomRungDef &def = HEADROOM_DEFS[i];
		if (def.use == HeadroomRungDef::USE_SPARE || !(p_effects & def.effect)) {
			continue;
		}
		if (def.scale_share > 0.0f) {
			if (!scale_floor_set && def.differs(r_lower, r_upper, def.scale_share)) {
				_set_scale(r_lower, r_upper, EFFICIENT_FLOOR_SHARE);
				scale_floor_set = true;
			}
		} else if (def.differs(below, r_upper, 0.0f)) {
			def.copy(r_lower, below, 0.0f);
		}
	}
}

RenderQuality::Preset RenderQuality::_get_effective_preset(int p_toggle_rung) const {
	if (headroom_defs.is_empty()) {
		return _get_preset(level);
	}
	Preset lower;
	Preset upper;
	_get_headroom_bounds(level, headroom_efficient, headroom_effects, lower, upper);
	Preset p = lower;
	for (uint32_t i = 0; i < headroom_defs.size(); i++) {
		const bool on = headroom.is_applied(i) != (int(i) == p_toggle_rung);
		if (on) {
			headroom_defs[i]->copy(p, upper, headroom_defs[i]->scale_share);
		}
	}
	return p;
}

void RenderQuality::_build_headroom_ladder(Level p_level, bool p_efficient, int p_effects, LocalVector<const HeadroomRungDef *> &r_defs, LocalVector<HeadroomController::Rung> &r_rungs) {
	r_defs.clear();
	r_rungs.clear();
	if (p_level < LEVEL_LOW || (!p_efficient && p_level >= LEVEL_ULTRA)) {
		return;
	}
	Preset lower;
	Preset upper;
	_get_headroom_bounds(p_level, p_efficient, p_effects, lower, upper);
	const Preset below = p_efficient && p_level > LEVEL_LOW ? _get_preset(Level(p_level - 1)) : lower;
	for (int i = 0; i < HEADROOM_DEF_COUNT; i++) {
		const HeadroomRungDef &def = HEADROOM_DEFS[i];
		if (!(p_effects & def.effect)) {
			continue;
		}
		if ((def.use == HeadroomRungDef::USE_SPARE && p_efficient) || (def.use == HeadroomRungDef::USE_EFFICIENT && !p_efficient)) {
			continue;
		}
		// In the battery mode the effect is in the ladder when the level below it differs from the level itself.
		const bool worth = def.scale_share > 0.0f ? def.differs(lower, upper, def.scale_share) : (p_efficient ? def.differs(below, upper, 0.0f) : def.differs(lower, upper, 0.0f));
		if (!worth) {
			continue;
		}
		HeadroomController::Rung rung;
		rung.resource = def.resource;
		rung.needs_scene_change = def.hitch;
		rung.also_needs_gpu_room = def.also_needs_gpu_room;
		rung.vram_cost_bytes = def.vram_cost ? def.vram_cost(lower, upper) : 0;
		r_rungs.push_back(rung);
		r_defs.push_back(&def);
	}
}

PackedStringArray RenderQuality::get_headroom_ladder(Level p_level, int p_effects, bool p_efficient) {
	LocalVector<const HeadroomRungDef *> defs;
	LocalVector<HeadroomController::Rung> rungs;
	_build_headroom_ladder(p_level, p_efficient, p_effects, defs, rungs);
	PackedStringArray names;
	for (const HeadroomRungDef *def : defs) {
		names.push_back(def->name);
	}
	return names;
}

RenderQuality::Preset RenderQuality::get_preset_with_headroom_steps(Level p_level, int p_effects, int p_count, bool p_efficient) {
	LocalVector<const HeadroomRungDef *> defs;
	LocalVector<HeadroomController::Rung> rungs;
	_build_headroom_ladder(p_level, p_efficient, p_effects, defs, rungs);
	Preset lower;
	Preset upper;
	_get_headroom_bounds(p_level, p_efficient, p_effects, lower, upper);
	for (int i = 0; i < p_count && i < int(defs.size()); i++) {
		defs[i]->copy(lower, upper, defs[i]->scale_share);
	}
	return lower;
}

// The battery mode: a phone, a laptop on battery, or the developer's or player's choice (power_mode).
bool RenderQuality::_is_efficient() const {
	switch (power_mode) {
		case POWER_MODE_PERFORMANCE:
			return false;
		case POWER_MODE_EFFICIENT:
			return true;
		default:
			return OS::get_singleton()->has_feature("mobile") || on_battery;
	}
}

float RenderQuality::_get_active_target_fps() const {
	return headroom_efficient && efficient_target_active > 0.0f ? efficient_target_active : target_fps;
}

void RenderQuality::_rebuild_headroom() {
	headroom_defs.clear();
	LocalVector<HeadroomController::Rung> rungs;
	RenderingServer *rs = RenderingServer::get_singleton();
	headroom_efficient = false;
	if (headroom_enabled && auto_active && _can_apply() && rs->get_current_rendering_method() != "gl_compatibility") {
		headroom_efficient = _is_efficient();
		_build_headroom_ladder(level, headroom_efficient, headroom_effects, headroom_defs, rungs);
	}
	headroom_config = HeadroomController::Config();
	if (headroom_efficient) {
		// Quality only as high as the frame target allows with a reserve; slow, long delays so the device stays cool.
		headroom_config.reserve = 0.3f;
		headroom_config.up_delay = 20.0f;
		headroom_config.max_up_delay = 300.0f;
		headroom_config.probation = 8.0f;
		headroom_config.settle = 4.0f;
		headroom_config.down_delay = 2.0f;
		headroom_config.trial_when_gpu_time_unknown = true;
	}
	headroom.set_config(headroom_config);
	headroom.set_rungs(rungs);
	if (headroom_efficient) {
		headroom.apply_all();
	}
	headroom.set_ceiling(headroom_max_steps);
	headroom_last_ticks = OS::get_singleton()->get_ticks_usec();
	if (!headroom_defs.is_empty() && _can_apply()) {
		rs->viewport_set_measure_render_time(SceneTree::get_singleton()->get_root()->get_viewport_rid(), true);
		headroom_measuring = true;
	}
	_update_frame_limit();
}

// The battery mode holds the game at its frame target, so the GPU rests between frames (less heat, longer battery).
// The game's own frame limit is kept when it is lower, and given back when the mode ends.
void RenderQuality::_update_frame_limit() {
	Engine *engine = Engine::get_singleton();
	if (headroom_efficient && !headroom_defs.is_empty()) {
		DisplayServer *display = DisplayServer::get_singleton();
		const float refresh = display ? display->screen_get_refresh_rate() : -1.0f;
		efficient_target_active = FrameTarget::resolve(efficient_target_fps, refresh);
		if (!frame_limit_saved) {
			frame_limit_saved = true;
			saved_max_fps = engine->get_max_fps();
		}
		const int wanted = int(Math::round(efficient_target_active));
		engine->set_max_fps(saved_max_fps > 0 ? MIN(saved_max_fps, wanted) : wanted);
	} else {
		efficient_target_active = 0.0f;
		if (frame_limit_saved) {
			frame_limit_saved = false;
			engine->set_max_fps(saved_max_fps);
		}
	}
}

// Linux and Windows can tell whether the computer runs on its battery. Elsewhere it stays unknown (false) and a script
// can tell it with set_on_battery().
static bool _read_on_battery() {
#if defined(LINUXBSD_ENABLED)
	Ref<DirAccess> dir = DirAccess::open("/sys/class/power_supply");
	if (dir.is_null()) {
		return false;
	}
	bool has_battery = false;
	bool mains_online = false;
	for (const String &name : dir->get_directories()) {
		const String base = "/sys/class/power_supply/" + name + "/";
		const String type = FileAccess::get_file_as_string(base + "type").strip_edges();
		if (type == "Battery") {
			has_battery = true;
		} else if (type == "Mains" || type == "USB") {
			if (FileAccess::get_file_as_string(base + "online").strip_edges() == "1") {
				mains_online = true;
			}
		}
	}
	return has_battery && !mains_online;
#elif defined(WINDOWS_ENABLED)
	SYSTEM_POWER_STATUS status;
	if (!GetSystemPowerStatus(&status)) {
		return false;
	}
	// ACLineStatus 0 is offline; BatteryFlag 128 means the computer has no battery at all.
	return status.ACLineStatus == 0 && (status.BatteryFlag & 128) == 0 && status.BatteryFlag != 255;
#else
	return false;
#endif
}

void RenderQuality::_update_power_state() {
	if (--power_check_countdown > 0) {
		return;
	}
	power_check_countdown = POWER_CHECK_INTERVAL_FRAMES;
	if (power_mode != POWER_MODE_AUTO || battery_set_by_script) {
		return;
	}
	const bool now = _read_on_battery();
	if (now != on_battery) {
		on_battery = now;
		_refresh_headroom_mode();
	}
}

// The mode may have changed (battery, the player's choice): build the other ladder and apply the difference.
void RenderQuality::_refresh_headroom_mode() {
	if (!headroom_enabled || !auto_active || !_can_apply() || level == LEVEL_CUSTOM) {
		return;
	}
	const Preset before = _get_effective_preset();
	_rebuild_headroom();
	const Preset after = _get_effective_preset();
	_apply_viewport_and_server_settings(after, &before);
	_sync_environments(after);
}

void RenderQuality::set_power_mode(PowerMode p_mode) {
	ERR_FAIL_INDEX(p_mode, POWER_MODE_MAX);
	power_mode = p_mode;
	_refresh_headroom_mode();
}

RenderQuality::PowerMode RenderQuality::get_power_mode() const {
	return power_mode;
}

void RenderQuality::set_on_battery(bool p_on_battery) {
	battery_set_by_script = true;
	if (on_battery != p_on_battery) {
		on_battery = p_on_battery;
		_refresh_headroom_mode();
	}
}

bool RenderQuality::is_on_battery() const {
	return on_battery;
}

void RenderQuality::set_efficient_target_fps(float p_fps) {
	efficient_target_fps = CLAMP(p_fps, 30.0f, 240.0f);
	if (headroom_efficient) {
		_update_frame_limit();
	}
}

float RenderQuality::get_efficient_target_fps() const {
	return efficient_target_fps;
}

float RenderQuality::get_frame_target() const {
	return headroom_efficient ? efficient_target_active : 0.0f;
}

void RenderQuality::_get_vram_info(int64_t &r_free, int64_t &r_total) const {
	r_free = -1;
	r_total = -1;
#ifdef RD_ENABLED
	RenderingServer *rs = RenderingServer::get_singleton();
	// Only a card with its own memory: on integrated graphics the "video memory" is the system memory that every
	// other program uses as well, and nothing tells how much of it is free.
	if (rs->get_video_adapter_type() != RenderingDeviceEnums::DEVICE_TYPE_DISCRETE_GPU) {
		return;
	}
	RenderingDevice *rd = rs->get_rendering_device();
	if (!rd) {
		return;
	}
	const uint64_t size = rd->get_device_memory_size();
	if (size == 0) {
		return;
	}
	// This is what this game uses. Memory that other programs hold is not seen here, which is why a generous part
	// always stays free (see HeadroomController::Config).
	const uint64_t used = rd->get_memory_usage(RenderingDevice::MEMORY_TOTAL);
	r_total = int64_t(size);
	r_free = used < size ? int64_t(size - used) : 0;
#endif
}

void RenderQuality::_update_headroom() {
	if (headroom_defs.is_empty() || !auto_active || !_can_apply()) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	RenderingServer *rs = RenderingServer::get_singleton();
	const RID vp = tree->get_root()->get_viewport_rid();
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const float delta = float(now - headroom_last_ticks) / 1000000.0f;
	headroom_last_ticks = now;
	const uint64_t compilations = FrameTiming::get_pipeline_compilations();
	const bool compiling = compilations != headroom_last_compilations;
	headroom_last_compilations = compilations;

	Node *scene = tree->get_current_scene();
	const ObjectID scene_id = scene ? scene->get_instance_id() : ObjectID();
	if (scene_id != headroom_last_scene) {
		headroom_last_scene = scene_id;
		headroom_scene_change_frames = SCENE_CHANGE_WINDOW_FRAMES;
	}

	HeadroomController::Sample sample;
	sample.delta = delta;
	sample.wall_ms = delta * 1000.0f;
	sample.cpu_ms = FrameTiming::get_cpu_ms(vp);
	sample.gpu_ms = float(rs->viewport_get_measured_render_time_gpu(vp));
	_get_vram_info(sample.vram_free, sample.vram_total);
	sample.scene_change = headroom_scene_change_frames > 0;
	sample.judged = FrameTiming::is_window_active() && !compiling;
	// Testing aid for machines without a real GPU time (software Vulkan): GODOT_NOA_FAKE_HEADROOM="<gpu base ms>,
	// <ms per step>,<cpu ms>" makes the frame take the base time plus the cost of every step that is on.
	static const String fake_name = "GODOT_NOA_FAKE_HEADROOM";
	const String fake = OS::get_singleton()->get_environment(fake_name);
	if (!fake.is_empty()) {
		const PackedStringArray parts = fake.split(",");
		const float base = parts.size() > 0 ? parts[0].to_float() : 8.0f;
		const float cost = parts.size() > 1 ? parts[1].to_float() : 2.0f;
		const float cpu = parts.size() > 2 ? parts[2].to_float() : 3.0f;
		sample.gpu_ms = base + cost * headroom.get_applied_count();
		sample.cpu_ms = cpu;
		sample.wall_ms = MAX(sample.gpu_ms, cpu);
		sample.judged = true;
	}
	if (headroom_scene_change_frames > 0) {
		headroom_scene_change_frames--;
	}
	const float target_ms = FrameTiming::get_target_ms(_get_active_target_fps());
	if (Math::abs(target_ms - headroom_config.target_ms) > 0.01f) {
		headroom_config.target_ms = target_ms;
		headroom.set_config(headroom_config);
	}

	HeadroomController::Change change;
	if (!headroom.update(sample, change)) {
		return;
	}
	const Preset before = _get_effective_preset(change.rung);
	const Preset after = _get_effective_preset();
	_apply_viewport_and_server_settings(after, &before);
	_sync_environments(after);
	print_verbose(vformat("RenderQuality: headroom step \"%s\" %s (%d of %d on).", headroom_defs[change.rung]->name, change.raised ? "raised" : "taken back", headroom.get_applied_count(), headroom.get_rung_count()));
	emit_signal(SNAME("headroom_changed"), String(headroom_defs[change.rung]->name), change.raised);
}

void RenderQuality::set_auto_headroom(bool p_enabled) {
	headroom_enabled = p_enabled;
	_rebuild_headroom();
}

bool RenderQuality::get_auto_headroom() const {
	return headroom_enabled;
}

void RenderQuality::set_headroom_effects(int p_effects) {
	headroom_effects = p_effects & HEADROOM_ALL;
	// Steps that are on and no longer allowed go back with the new ladder.
	const bool had_steps = headroom.get_applied_count() > 0;
	_rebuild_headroom();
	if (had_steps && _can_apply() && level != LEVEL_CUSTOM) {
		const Preset base = _get_preset(level);
		_sync_environments(base);
	}
}

int RenderQuality::get_headroom_effects() const {
	return headroom_effects;
}

void RenderQuality::set_headroom_max_steps(int p_steps) {
	headroom_max_steps = p_steps;
	headroom.set_ceiling(headroom_max_steps);
}

int RenderQuality::get_headroom_max_steps() const {
	return headroom_max_steps;
}

PackedStringArray RenderQuality::get_headroom_steps() const {
	PackedStringArray steps;
	for (uint32_t i = 0; i < headroom_defs.size(); i++) {
		if (headroom.is_applied(i)) {
			steps.push_back(headroom_defs[i]->name);
		}
	}
	return steps;
}

void RenderQuality::notify_scene_change() {
	headroom_scene_change_frames = SCENE_CHANGE_WINDOW_FRAMES;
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
	_sync_environments(_get_effective_preset());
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
	headroom_enabled = GLOBAL_GET("rendering/quality/auto_headroom");
	headroom_effects = int(GLOBAL_GET("rendering/quality/auto_headroom_effects")) & HEADROOM_ALL;
	headroom_max_steps = GLOBAL_GET("rendering/quality/auto_headroom_max_steps");
	power_mode = PowerMode(CLAMP(int(GLOBAL_GET("rendering/quality/power_mode")), 0, POWER_MODE_MAX - 1));
	efficient_target_fps = GLOBAL_GET("rendering/quality/efficient_target_fps");
	on_battery = power_mode == POWER_MODE_AUTO && _read_on_battery();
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
		_refresh_headroom_mode();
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
	singleton->_update_power_state();
	singleton->_update_headroom();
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
	if (step_down.update(wall_ms / 1000.0f, wall_ms, FrameTiming::get_cpu_ms(vp), FrameTiming::get_target_ms(_get_active_target_fps()), judged, gpu_ms)) {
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
			_rebuild_headroom();
			const Preset preset = _get_effective_preset();
			_apply_viewport_and_server_settings(preset);
			_sync_environments(preset);
			sync_countdown = SYNC_INTERVAL_FRAMES;
		}
		if (level == LEVEL_CUSTOM) {
			_rebuild_headroom();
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
	ClassDB::bind_method(D_METHOD("set_auto_headroom", "enabled"), &RenderQuality::set_auto_headroom);
	ClassDB::bind_method(D_METHOD("get_auto_headroom"), &RenderQuality::get_auto_headroom);
	ClassDB::bind_method(D_METHOD("set_headroom_effects", "effects"), &RenderQuality::set_headroom_effects);
	ClassDB::bind_method(D_METHOD("get_headroom_effects"), &RenderQuality::get_headroom_effects);
	ClassDB::bind_method(D_METHOD("set_headroom_max_steps", "steps"), &RenderQuality::set_headroom_max_steps);
	ClassDB::bind_method(D_METHOD("get_headroom_max_steps"), &RenderQuality::get_headroom_max_steps);
	ClassDB::bind_method(D_METHOD("get_headroom_steps"), &RenderQuality::get_headroom_steps);
	ClassDB::bind_method(D_METHOD("notify_scene_change"), &RenderQuality::notify_scene_change);
	ClassDB::bind_static_method("RenderQuality", D_METHOD("get_headroom_ladder", "level", "effects", "efficient"), &RenderQuality::get_headroom_ladder, DEFVAL(int(HEADROOM_ALL)), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("set_power_mode", "mode"), &RenderQuality::set_power_mode);
	ClassDB::bind_method(D_METHOD("get_power_mode"), &RenderQuality::get_power_mode);
	ClassDB::bind_method(D_METHOD("set_on_battery", "on_battery"), &RenderQuality::set_on_battery);
	ClassDB::bind_method(D_METHOD("is_on_battery"), &RenderQuality::is_on_battery);
	ClassDB::bind_method(D_METHOD("set_efficient_target_fps", "fps"), &RenderQuality::set_efficient_target_fps);
	ClassDB::bind_method(D_METHOD("get_efficient_target_fps"), &RenderQuality::get_efficient_target_fps);
	ClassDB::bind_method(D_METHOD("get_frame_target"), &RenderQuality::get_frame_target);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "level", PROPERTY_HINT_ENUM, "Custom,Low,Medium,High,Ultra"), "set_level", "get_level");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_step_down"), "set_auto_step_down", "get_auto_step_down");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_headroom"), "set_auto_headroom", "get_auto_headroom");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "headroom_effects", PROPERTY_HINT_FLAGS, HEADROOM_EFFECT_NAMES), "set_headroom_effects", "get_headroom_effects");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "power_mode", PROPERTY_HINT_ENUM, "Automatic,Performance,Efficient"), "set_power_mode", "get_power_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "efficient_target_fps", PROPERTY_HINT_RANGE, "30,240,1"), "set_efficient_target_fps", "get_efficient_target_fps");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "headroom_max_steps", PROPERTY_HINT_RANGE, "-1,32,1"), "set_headroom_max_steps", "get_headroom_max_steps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "target_fps", PROPERTY_HINT_RANGE, "10,1000,0.1,or_greater"), "set_target_fps", "get_target_fps");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shadow_distance_cap", PROPERTY_HINT_RANGE, "0,10000,0.1,or_greater,suffix:m"), "set_shadow_distance_cap", "get_shadow_distance_cap");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "gi_budget_ms", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:ms"), "set_gi_budget_ms", "get_gi_budget_ms");

	ADD_SIGNAL(MethodInfo("level_changed", PropertyInfo(Variant::INT, "level")));
	ADD_SIGNAL(MethodInfo("gi_tier_changed", PropertyInfo(Variant::INT, "tier")));
	ADD_SIGNAL(MethodInfo("headroom_changed", PropertyInfo(Variant::STRING, "step"), PropertyInfo(Variant::BOOL, "raised")));

	BIND_ENUM_CONSTANT(LEVEL_CUSTOM);
	BIND_ENUM_CONSTANT(LEVEL_LOW);
	BIND_ENUM_CONSTANT(LEVEL_MEDIUM);
	BIND_ENUM_CONSTANT(LEVEL_HIGH);
	BIND_ENUM_CONSTANT(LEVEL_ULTRA);
	BIND_ENUM_CONSTANT(POWER_MODE_AUTO);
	BIND_ENUM_CONSTANT(POWER_MODE_PERFORMANCE);
	BIND_ENUM_CONSTANT(POWER_MODE_EFFICIENT);
}

RenderQuality::RenderQuality() {
	singleton = this;

	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/global_illumination/bblight/time_budget_ms", PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:ms"), 0.0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/quality/gi_ladder_from_level", PROPERTY_HINT_ENUM, "Off (as before),Low,Medium,High,Ultra"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_level"), false);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_level_step_down"), false);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_level_remember"), true);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/quality/auto_headroom"), false);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/quality/auto_headroom_effects", PROPERTY_HINT_FLAGS, HEADROOM_EFFECT_NAMES), int(HEADROOM_ALL));
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/quality/power_mode", PROPERTY_HINT_ENUM, "Automatic,Performance,Efficient"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/quality/efficient_target_fps", PROPERTY_HINT_RANGE, "30,240,1"), 30.0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/quality/auto_headroom_max_steps", PROPERTY_HINT_RANGE, "-1,32,1"), -1);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/quality/target_fps", PROPERTY_HINT_RANGE, "10,1000,0.1,or_greater"), 60.0);
	GLOBAL_DEF_BASIC(PropertyInfo(Variant::INT, "rendering/quality/level", PROPERTY_HINT_ENUM, "Custom (Project Settings),Low,Medium,High,Ultra"), LEVEL_CUSTOM);
}

RenderQuality::~RenderQuality() {
	singleton = nullptr;
}
