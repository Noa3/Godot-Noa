/**************************************************************************/
/*  render_quality.h                                                      */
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

#include "frame_target.h"
#include "gi_budget.h"
#include "hardware_tier.h"
#include "headroom.h"

#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "core/variant/binder_common.h"
#include "servers/rendering/gpu_time_fallback.h"

class Environment;

// Quality levels (Low to Ultra) for 3D rendering that a game can switch at runtime.
//
// The level is set in the project settings ("rendering/quality/level") and can be changed from a script
// with RenderQuality.set_level(). The level `LEVEL_CUSTOM` does nothing: the individual project settings
// stay in charge, so existing projects keep their look.
class RenderQuality : public Object {
	GDCLASS(RenderQuality, Object);

public:
	enum Level {
		LEVEL_CUSTOM,
		LEVEL_LOW,
		LEVEL_MEDIUM,
		LEVEL_HIGH,
		LEVEL_ULTRA,
		LEVEL_MAX,
	};

	// All values a level controls. Also used to read the project settings back for LEVEL_CUSTOM.
	struct Preset {
		int msaa_3d = 0; // Viewport::MSAA
		int screen_space_aa = 0; // Viewport::ScreenSpaceAA
		bool use_taa = false;
		int scaling_3d_mode = 0; // Viewport::Scaling3DMode
		float scaling_3d_scale = 1.0;
		float mesh_lod_threshold = 1.0;
		int anisotropic_filtering = 2; // Viewport::AnisotropicFiltering
		int positional_shadow_atlas_size = 4096;
		int directional_shadow_size = 4096;
		bool directional_shadow_16_bits = true;
		// Longest distance the sun's shadows are drawn to, in meters; 0 = the lights decide (no cap).
		float directional_shadow_max_distance = 0.0;
		int directional_shadow_filter = 2; // RSE::ShadowQuality
		int positional_shadow_filter = 2; // RSE::ShadowQuality
		int ssao_quality = 2; // RSE::EnvironmentSSAOQuality
		bool ssao_half_size = true;
		int ssao_blur_passes = 2;
		int ssil_quality = 2; // RSE::EnvironmentSSILQuality
		bool ssil_half_size = true;
		int ssil_blur_passes = 4;
		bool ssr_half_size = true;
		int sss_quality = 1; // RSE::SubSurfaceScatteringQuality
		int sdfgi_ray_count = 1; // RSE::EnvironmentSDFGIRayCount
		int sdfgi_frames_to_converge = 0; // RSE::EnvironmentSDFGIFramesToConverge
		int sdfgi_frames_to_update_light = 2; // RSE::EnvironmentSDFGIFramesToUpdateLight
		bool gi_half_resolution = false;
		// BBLight: the highest rung of the global illumination ladder this level may use (see GI_TIERS in
		// render_quality.cpp), or -1 for none. With a rung set, it decides the SDFGI ray count, half resolution
		// GI, light update speed and BBLight quality, and the time budget can move down the ladder from here.
		int gi_tier_cap = -1;
		int volumetric_fog_size = 64;
		int volumetric_fog_depth = 64;

		// Effects an Environment may use at this level. An effect is on when the Environment
		// asks for it and the level allows it.
		bool allow_ssao = true;
		bool allow_ssil = true;
		bool allow_ssr = true;
		bool allow_sdfgi = true;
		bool allow_glow = true;
		bool allow_volumetric_fog = true;
	};

	// What the headroom option optimises for. Automatic: a phone or a laptop on battery aims for a frame target with
	// as little heat and battery use as possible (the battery mode), everything else spends what is left over.
	enum PowerMode {
		POWER_MODE_AUTO,
		POWER_MODE_PERFORMANCE,
		POWER_MODE_EFFICIENT,
		POWER_MODE_MAX,
	};

	// Effects the headroom option may raise (see below). Bits of the project setting rendering/quality/auto_headroom_effects.
	enum HeadroomEffect {
		HEADROOM_SHADOW_FILTER = 1 << 0,
		HEADROOM_SCREEN_SPACE = 1 << 1, // SSAO, SSIL
		HEADROOM_REFLECTIONS_AND_GLOW = 1 << 2, // SSR, glow
		HEADROOM_FOG = 1 << 3,
		HEADROOM_GLOBAL_ILLUMINATION = 1 << 4, // SDFGI switched on by the level
		HEADROOM_TEXTURE_FILTER = 1 << 5,
		HEADROOM_MESH_DETAIL = 1 << 6,
		HEADROOM_ANTI_ALIASING = 1 << 7,
		HEADROOM_RENDER_SCALE = 1 << 8,
		HEADROOM_SHADOW_MAPS = 1 << 9, // video memory, causes a hitch
		HEADROOM_ALL = (1 << 10) - 1,
	};
	struct HeadroomRungDef;

private:
	static RenderQuality *singleton;

	// An effect flag of an Environment: what the developer set, and what this class last wrote.
	struct EffectFlag {
		bool wanted = false;
		bool applied = false;
	};

	struct EnvironmentState {
		bool tracked = false;
		EffectFlag ssao;
		EffectFlag ssil;
		EffectFlag ssr;
		EffectFlag sdfgi;
		EffectFlag glow;
		EffectFlag volumetric_fog;
	};

	Level level = LEVEL_CUSTOM;
	bool started = false;

	// Automatic level (rendering/quality/auto_level): the level follows the hardware, and with step_down on it also
	// goes down when the frames stay too slow because of the GPU. A script that calls set_level() takes control and
	// ends both.
	bool auto_active = false;
	bool step_down_enabled = false;
	bool remember_level = true;
	float target_fps = 60.0f;
	QualityStepDown step_down;
	uint64_t step_down_last_ticks = 0;
	uint64_t step_down_last_compilations = 0;
	bool step_down_measuring = false;
	void _set_level(Level p_level);
	void _update_step_down();
	String _get_device_key() const;
	void _save_remembered_level(Level p_level);
	int _load_remembered_level() const;

	// BBLight time budget without GPU times: judged from the frame time (see GpuTimeFallback).
	GpuTimeFallback gi_budget_fallback;
	bool gi_budget_wall_time = false;
	int sync_countdown = 0;
	HashMap<ObjectID, EnvironmentState> environments;

	static HardwareTier::Info _get_hardware_info();
	static Preset _get_preset(Level p_level);
	static Preset _get_project_preset();

	// The cap on the sun's shadow distance in meters (0 = none). Every level sets it again.
	float shadow_distance_cap = 0.0;

	// BBLight time budget.
	GIBudgetController gi_budget;
	float gi_budget_ms = 0.0;
	int gi_tier = -1; // The rung in use, -1 when the ladder is not active.
	bool gi_budget_running = false;
	bool gi_budget_measuring = false;
	uint64_t gi_budget_last_ticks = 0;
	int gi_budget_missing_frames = 0;
	bool bblight_saved = false; // The project's BBLight settings, kept while a level overrides them.
	bool saved_bblight_enabled = false;
	int saved_bblight_quality = 1;
	void _restore_bblight_settings();

	void _apply_gi_tier(int p_tier);
	void _restart_gi_budget();
	void _update_gi_budget();

	// Spending what the machine has left (rendering/quality/auto_headroom, only with the automatic level): single
	// effects of the chosen level are raised to the values of the next level while the GPU, the video memory and the
	// frame have measured room (see headroom.h), and taken back in the opposite order when they do not.
	bool headroom_enabled = false;
	int headroom_effects = HEADROOM_ALL;
	int headroom_max_steps = -1;
	HeadroomController headroom;
	HeadroomController::Config headroom_config;
	bool headroom_efficient = false; // The ladder is the battery one.
	PowerMode power_mode = POWER_MODE_AUTO;
	bool on_battery = false;
	bool battery_set_by_script = false;
	float efficient_target_fps = 30.0f; // What the developer wants; the active one divides the refresh rate.
	float efficient_target_active = 0.0f;
	bool frame_limit_saved = false;
	int saved_max_fps = 0;
	int power_check_countdown = 1;
	LocalVector<const HeadroomRungDef *> headroom_defs; // The ladder, parallel to the controller's rungs.
	bool headroom_measuring = false;
	uint64_t headroom_last_ticks = 0;
	uint64_t headroom_last_compilations = 0;
	int headroom_scene_change_frames = 0;
	ObjectID headroom_last_scene;
	Preset _get_effective_preset(int p_toggle_rung = -1) const;
	static void _get_headroom_bounds(Level p_level, bool p_efficient, int p_effects, Preset &r_lower, Preset &r_upper);
	static void _build_headroom_ladder(Level p_level, bool p_efficient, int p_effects, LocalVector<const HeadroomRungDef *> &r_defs, LocalVector<HeadroomController::Rung> &r_rungs);
	void _rebuild_headroom();
	void _refresh_headroom_mode();
	void _update_power_state();
	void _update_frame_limit();
	bool _is_efficient() const;
	float _get_active_target_fps() const;
	void _update_headroom();
	void _get_vram_info(int64_t &r_free, int64_t &r_total) const;

	void _apply_viewport_and_server_settings(const Preset &p_preset, const Preset *p_previous = nullptr);
	void _sync_environment(Environment *p_environment, const Preset &p_preset);
	void _sync_environments(const Preset &p_preset);
	void _restore_environments();
	void _start();
	bool _can_apply() const;

protected:
	static void _bind_methods();

public:
	static RenderQuality *get_singleton() { return singleton; }
	static void idle_callback();

	void set_level(Level p_level);
	Level get_level() const;
	String get_level_name(Level p_level) const;

	void sync_environments();

	// The level that fits this device, from its graphics card, memory, renderer and platform. Only a recommendation:
	// nothing changes unless the project setting rendering/quality/auto_level is on or a script uses the value.
	Level get_recommended_level() const;
	Dictionary get_hardware_summary() const;

	// With auto_level on: lower the level when the frames stay below the target frame rate because of the GPU.
	void set_auto_step_down(bool p_enabled);
	bool get_auto_step_down() const;
	void set_target_fps(float p_fps);
	float get_target_fps() const;
	// Forgets the level that was saved after a step down and returns to the recommended one (if auto_level is on and
	// no script took control).
	void reset_remembered_level();
	bool is_auto_level_active() const { return auto_active; }

	void set_shadow_distance_cap(float p_distance);
	float get_shadow_distance_cap() const;

	void set_auto_headroom(bool p_enabled);
	bool get_auto_headroom() const;
	void set_headroom_effects(int p_effects);
	int get_headroom_effects() const;
	// The most headroom steps that may be on at once (-1 = no limit, 0 = none). For a quiet, cool PC, or a thermal or
	// battery limit.
	void set_headroom_max_steps(int p_steps);
	int get_headroom_max_steps() const;
	// The names of the steps that are on now, in the order they were raised.
	PackedStringArray get_headroom_steps() const;
	// The steps the headroom option can raise on top of a level, in ladder order, and the settings of the level with its
	// first p_count steps on (for tests and for showing the developer what the option can change).
	static PackedStringArray get_headroom_ladder(Level p_level, int p_effects = HEADROOM_ALL, bool p_efficient = false);
	static Preset get_preset_with_headroom_steps(Level p_level, int p_effects, int p_count, bool p_efficient = false);

	void set_power_mode(PowerMode p_mode);
	PowerMode get_power_mode() const;
	// Tells the battery mode that the computer runs on its battery (read by itself on Linux and Windows). A script
	// that calls this takes over from the automatic reading.
	void set_on_battery(bool p_on_battery);
	bool is_on_battery() const;
	// The frame rate the battery mode wants (30, 40 or 60), moved to one that divides the display's refresh rate.
	void set_efficient_target_fps(float p_fps);
	float get_efficient_target_fps() const;
	// The frame rate the battery mode really aims for (0 when it is not active).
	float get_frame_target() const;
	// Tells the controller that a good moment for changes that hitch has come (the game's own loading screen).
	// A change of the current scene counts by itself.
	void notify_scene_change();

	void set_gi_budget_ms(float p_budget_ms);
	float get_gi_budget_ms() const;
	int get_gi_tier() const;

	RenderQuality();
	~RenderQuality();
};

VARIANT_ENUM_CAST(RenderQuality::Level);
VARIANT_ENUM_CAST(RenderQuality::PowerMode);
