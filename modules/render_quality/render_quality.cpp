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
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/environment.h"
#include "servers/rendering/rendering_server.h"

RenderQuality *RenderQuality::singleton = nullptr;

// The environments are checked again this often (in frames), so that scenes that load later
// or swap their Environment still follow the current level.
static constexpr int SYNC_INTERVAL_FRAMES = 30;

RenderQuality::Preset RenderQuality::_get_preset(Level p_level) {
	Preset p;
	switch (p_level) {
		case LEVEL_LOW: {
			// Weak GPUs and integrated graphics: render at 77 % and upscale, cheap shadows, no screen-space effects.
			p.msaa_3d = Viewport::MSAA_DISABLED;
			p.screen_space_aa = Viewport::SCREEN_SPACE_AA_FXAA;
			p.scaling_3d_mode = Viewport::SCALING_3D_MODE_FSR;
			p.scaling_3d_scale = 0.77;
			p.mesh_lod_threshold = 4.0;
			p.anisotropic_filtering = Viewport::ANISOTROPY_2X;
			p.positional_shadow_atlas_size = 2048;
			p.directional_shadow_size = 2048;
			p.directional_shadow_filter = RSE::SHADOW_QUALITY_HARD;
			p.positional_shadow_filter = RSE::SHADOW_QUALITY_HARD;
			p.ssao_quality = RSE::ENV_SSAO_QUALITY_VERY_LOW;
			p.ssil_quality = RSE::ENV_SSIL_QUALITY_VERY_LOW;
			p.ssr_roughness_quality = RSE::ENV_SSR_ROUGHNESS_QUALITY_DISABLED;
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
			p.ssr_roughness_quality = RSE::ENV_SSR_ROUGHNESS_QUALITY_LOW;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_LOW;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_16;
			p.volumetric_fog_size = 48;
			p.volumetric_fog_depth = 48;
			p.allow_ssil = false;
			p.allow_ssr = false;
			p.allow_sdfgi = false;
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
			p.ssr_roughness_quality = RSE::ENV_SSR_ROUGHNESS_QUALITY_MEDIUM;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_MEDIUM;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_16;
			p.volumetric_fog_size = 64;
			p.volumetric_fog_depth = 64;
			p.allow_sdfgi = false; // Global illumination is the expensive step: Ultra only.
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
			p.ssil_quality = RSE::ENV_SSIL_QUALITY_MEDIUM;
			p.ssr_roughness_quality = RSE::ENV_SSR_ROUGHNESS_QUALITY_HIGH;
			p.ssr_half_size = false;
			p.sss_quality = RSE::SUB_SURFACE_SCATTERING_QUALITY_HIGH;
			p.sdfgi_ray_count = RSE::ENV_SDFGI_RAY_COUNT_32;
			p.sdfgi_frames_to_converge = RSE::ENV_SDFGI_CONVERGE_IN_10_FRAMES;
			p.volumetric_fog_size = 128;
			p.volumetric_fog_depth = 128;
		} break;
		default: {
			// LEVEL_CUSTOM: not used for presets, see _get_project_preset().
		} break;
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
	root->set_use_taa(p_preset.use_taa);
	root->set_mesh_lod_threshold(p_preset.mesh_lod_threshold);
	root->set_anisotropic_filtering_level(Viewport::AnisotropicFiltering(p_preset.anisotropic_filtering));
	root->set_positional_shadow_atlas_size(p_preset.positional_shadow_atlas_size);

	if (!is_compatibility) {
		// The Compatibility renderer can only scale with the bilinear filter and ignores the rest below.
		root->set_scaling_3d_mode(Viewport::Scaling3DMode(p_preset.scaling_3d_mode));
		root->set_scaling_3d_scale(p_preset.scaling_3d_scale);
	}

	rs->directional_shadow_atlas_set_size(p_preset.directional_shadow_size, p_preset.directional_shadow_16_bits);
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
	if (p_preset.ssr_roughness_quality >= 0) {
		rs->environment_set_ssr_roughness_quality(RSE::EnvironmentSSRRoughnessQuality(p_preset.ssr_roughness_quality));
	}
	rs->sub_surface_scattering_set_quality(RSE::SubSurfaceScatteringQuality(p_preset.sss_quality));
	rs->environment_set_sdfgi_ray_count(RSE::EnvironmentSDFGIRayCount(p_preset.sdfgi_ray_count));
	rs->environment_set_sdfgi_frames_to_converge(RSE::EnvironmentSDFGIFramesToConverge(p_preset.sdfgi_frames_to_converge));
	rs->environment_set_volumetric_fog_volume_size(p_preset.volumetric_fog_size, p_preset.volumetric_fog_depth);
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

void RenderQuality::_start() {
	started = true;
	if (!_can_apply()) {
		return;
	}
	const int project_level = GLOBAL_GET("rendering/quality/level");
	set_level(Level(CLAMP(project_level, 0, LEVEL_MAX - 1)));
}

void RenderQuality::idle_callback() {
	if (!singleton) {
		return;
	}
	if (!singleton->started) {
		singleton->_start();
		return;
	}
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

	ADD_PROPERTY(PropertyInfo(Variant::INT, "level", PROPERTY_HINT_ENUM, "Custom,Low,Medium,High,Ultra"), "set_level", "get_level");

	ADD_SIGNAL(MethodInfo("level_changed", PropertyInfo(Variant::INT, "level")));

	BIND_ENUM_CONSTANT(LEVEL_CUSTOM);
	BIND_ENUM_CONSTANT(LEVEL_LOW);
	BIND_ENUM_CONSTANT(LEVEL_MEDIUM);
	BIND_ENUM_CONSTANT(LEVEL_HIGH);
	BIND_ENUM_CONSTANT(LEVEL_ULTRA);
}

RenderQuality::RenderQuality() {
	singleton = this;

	GLOBAL_DEF_BASIC(PropertyInfo(Variant::INT, "rendering/quality/level", PROPERTY_HINT_ENUM, "Custom (Project Settings),Low,Medium,High,Ultra"), LEVEL_CUSTOM);
}

RenderQuality::~RenderQuality() {
	singleton = nullptr;
}
