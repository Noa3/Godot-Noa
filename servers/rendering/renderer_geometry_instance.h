/**************************************************************************/
/*  renderer_geometry_instance.h                                          */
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

#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/math/transform_3d.h"
#include "core/templates/rid.h"
#include "core/templates/safe_refcount.h"
#include "servers/rendering/rendering_server_enums.h"
#include "servers/rendering/storage/utilities.h"

// Shared state of the asynchronous shader compilation modes (see RSE::ShaderCompileMode).
namespace RenderShaderCompile {
// Master switch, the project setting rendering/shader_compiler/async_compile/enabled (off unless a project turns it on).
// While it is off every mode counts as Wait and shaders are compiled as the engine always did.
inline SafeFlag enabled{ false };
// Mode used by instances whose own mode is "default". Holds an RSE::ShaderCompileMode other than DEFAULT.
inline SafeNumeric<uint32_t> default_mode(RSE::SHADER_COMPILE_MODE_WAIT);
// Number of geometry instances that currently show a placeholder (or nothing) because a shader or pipeline is still compiling.
inline SafeNumeric<uint32_t> pending_instances;
// Number of live geometry instances that set their own mode to Hide or Placeholder.
inline SafeNumeric<uint32_t> explicit_async_instances;

// Number of loading screens (ShaderWarmup) that wait for shaders. While there is one, shaders compile with full priority.
inline SafeNumeric<uint32_t> urgent_requests;

// Safety net: how long an instance may wait for its shaders (rendered time, see advance_render_clock()) before it waits for them like mode Wait.
// The project setting rendering/shader_compiler/async_compile/timeout_seconds, 0 = off.
inline SafeNumeric<uint32_t> timeout_msec(10000);
// Print the pending instances to the console every few seconds (project setting rendering/shader_compiler/async_compile/log_pending).
inline SafeFlag log_pending{ false };
// Debug: surfaces in Hide and Placeholder mode never see their shader as ready, to test the safety net
// (project setting rendering/shader_compiler/async_compile/debug_stall_compile).
inline SafeFlag debug_stall_compile{ false };
// OS::get_ticks_msec() of the last frame in which the renderer looked at the waiting instances. Shaders only advance in frames
// that are drawn, so a value that stops growing means that nothing is being drawn.
inline SafeNumeric<uint64_t> last_update_msec;

// The safety net does not count the time in which nothing is drawn (window minimized, covered, no frame callbacks), because
// the shaders only advance in drawn frames. It counts "rendered time": the time between two renderer updates, but at most
// WATCHDOG_MAX_STEP_MSEC per update, so a long gap (or a single very long frame) adds only a little.
constexpr uint64_t WATCHDOG_MAX_STEP_MSEC = 500;

// The rendered clock after an update at p_now_tick_msec. p_last_tick_msec is 0 before the first update.
inline uint64_t advance_render_clock(uint64_t p_clock_msec, uint64_t p_last_tick_msec, uint64_t p_now_tick_msec) {
	if (p_last_tick_msec == 0 || p_now_tick_msec <= p_last_tick_msec) {
		return p_clock_msec;
	}
	return p_clock_msec + MIN(p_now_tick_msec - p_last_tick_msec, WATCHDOG_MAX_STEP_MSEC);
}

// Whether something that started waiting at p_since_msec (rendered clock) has waited for p_timeout_msec (0 disables the check).
inline bool timeout_expired(uint64_t p_since_msec, uint64_t p_now_msec, uint32_t p_timeout_msec) {
	return p_timeout_msec > 0 && p_now_msec >= p_since_msec && p_now_msec - p_since_msec >= p_timeout_msec;
}

// The mode an instance really uses: Wait while the master switch is off, else its own mode or the project-wide one.
inline RSE::ShaderCompileMode resolve_mode(RSE::ShaderCompileMode p_instance_mode) {
	if (!enabled.is_set()) {
		return RSE::SHADER_COMPILE_MODE_WAIT;
	}
	if (p_instance_mode == RSE::SHADER_COMPILE_MODE_DEFAULT) {
		return (RSE::ShaderCompileMode)default_mode.get();
	}
	return p_instance_mode;
}

// True when some instance may not want to wait for shaders, so shader dependent work has to be done non-blocking.
inline bool is_async_possible() {
	return enabled.is_set() && (default_mode.get() != RSE::SHADER_COMPILE_MODE_WAIT || explicit_async_instances.get() > 0);
}
} // namespace RenderShaderCompile

// API definition for our RenderGeometryInstance class so we can expose this through GDExtension in the near future
class RenderGeometryInstance {
public:
	virtual ~RenderGeometryInstance() {}

	virtual void _mark_dirty() = 0;

	virtual void set_skeleton(RID p_skeleton) = 0;
	virtual void set_material_override(RID p_override) = 0;
	virtual void set_material_overlay(RID p_overlay) = 0;
	virtual void set_surface_materials(const Vector<RID> &p_materials) = 0;
	virtual void set_mesh_instance(RID p_mesh_instance) = 0;
	virtual void set_transform(const Transform3D &p_transform, const AABB &p_aabb, const AABB &p_transformed_aabb) = 0;
	virtual void set_pivot_data(float p_sorting_offset, bool p_use_aabb_center) = 0;
	virtual void set_lod_bias(float p_lod_bias) = 0;
	virtual void set_shader_compile_mode(RSE::ShaderCompileMode p_mode) = 0;
	virtual void set_layer_mask(uint32_t p_layer_mask) = 0;
	virtual void set_room_bits(uint32_t p_room_bits) {} // Godot-Noa: room isolation of reflection probes.
	virtual void set_fade_range(bool p_enable_near, float p_near_begin, float p_near_end, bool p_enable_far, float p_far_begin, float p_far_end) = 0;
	virtual void set_parent_fade_alpha(float p_alpha) = 0;
	virtual void set_transparency(float p_transparency) = 0;
	virtual void set_use_baked_light(bool p_enable) = 0;
	virtual void set_use_dynamic_gi(bool p_enable) = 0;
	virtual void set_use_lightmap(RID p_lightmap_instance, const Rect2 &p_lightmap_uv_scale, int p_lightmap_slice_index) = 0;
	virtual void set_lightmap_capture(const Color *p_sh9) = 0;
	virtual void set_instance_shader_uniforms_offset(int32_t p_offset) = 0;
	virtual void set_cast_double_sided_shadows(bool p_enable) = 0;

	virtual void reset_motion_vectors() = 0;

	virtual Transform3D get_transform() = 0;
	virtual AABB get_aabb() = 0;

	virtual void clear_light_instances() = 0;
	virtual void pair_light_instance(const RID p_light_instance, RSE::LightType light_type, uint32_t placement_idx) = 0;
	virtual void pair_reflection_probe_instances(const RID *p_reflection_probe_instances, uint32_t p_reflection_probe_instance_count) = 0;
	virtual void pair_decal_instances(const RID *p_decal_instances, uint32_t p_decal_instance_count) = 0;
	virtual void pair_voxel_gi_instances(const RID *p_voxel_gi_instances, uint32_t p_voxel_gi_instance_count) = 0;

	virtual void set_softshadow_projector_pairing(bool p_softshadow, bool p_projector) = 0;

	virtual void set_rt_procedural(bool p_procedural, const AABB &p_aabb) {}
	virtual void set_rt_procedural_bounds(const Vector<float> &p_aabb_data, bool p_expose_bounds) {}
	virtual void set_rt_shadow_caster(bool p_casts) {}
	virtual void set_rt_shadows_only(bool p_shadows_only) {}
	virtual void set_rt_self_shadowing(bool p_self_shadowing) {}
	virtual void set_rt_blas_update(RSE::RTBlasUpdate p_update) {}
};

// Base implementation of RenderGeometryInstance shared by internal renderers.
class RenderGeometryInstanceBase : public RenderGeometryInstance {
public:
	virtual ~RenderGeometryInstanceBase();

	// setup
	uint32_t base_flags = 0;
	uint32_t flags_cache = 0;

	// used during rendering
	float depth = 0;

	RID mesh_instance;

	Transform3D transform;
	bool mirror = false;
	AABB transformed_aabb;
	bool non_uniform_scale = false;
	float lod_model_scale = 1.0;
	float lod_bias = 0.0;
	RSE::ShaderCompileMode shader_compile_mode = RSE::SHADER_COMPILE_MODE_DEFAULT;
	float sorting_offset = 0.0;
	bool use_aabb_center = true;

	uint32_t layer_mask = 1;
	uint32_t room_bits = 0;
	bool rt_shadow_caster = true; // RendererSceneCull::is_shadow_cast_by(..., SHADOW_RENDERER_PATH_TRACER).
	bool rt_shadows_only = false; // cast_shadows == SHADOW_CASTING_SETTING_SHADOWS_ONLY.
	bool rt_self_shadowing = false; // cast_shadows == SHADOW_CASTING_SETTING_SELF_SHADOWING.
	RSE::RTBlasUpdate rt_blas_update = RSE::RT_BLAS_UPDATE_AUTO; // AUTO follows the shader's rt_blas render mode.

	bool fade_near = false;
	float fade_near_begin = 0;
	float fade_near_end = 0;
	bool fade_far = false;
	float fade_far_begin = 0;
	float fade_far_end = 0;

	float parent_fade_alpha = 1.0;
	float force_alpha = 1.0;

	int32_t shader_uniforms_offset = -1;

	struct Data {
		//data used less often goes into regular heap
		RID base;
		RSE::InstanceType base_type;

		RID skeleton;
		Vector<RID> surface_materials;
		RID material_override;
		RID material_overlay;
		AABB aabb;

		bool use_baked_light = false;
		bool use_dynamic_gi = false;
		bool cast_double_sided_shadows = false;
		bool dirty_dependencies = false;

		DependencyTracker dependency_tracker;
	};

	Data *data = nullptr;

	virtual void set_skeleton(RID p_skeleton) override;
	virtual void set_material_override(RID p_override) override;
	virtual void set_material_overlay(RID p_overlay) override;
	virtual void set_surface_materials(const Vector<RID> &p_materials) override;
	virtual void set_mesh_instance(RID p_mesh_instance) override;
	virtual void set_transform(const Transform3D &p_transform, const AABB &p_aabb, const AABB &p_transformed_aabb) override;
	virtual void set_pivot_data(float p_sorting_offset, bool p_use_aabb_center) override;
	virtual void set_lod_bias(float p_lod_bias) override;
	virtual void set_shader_compile_mode(RSE::ShaderCompileMode p_mode) override;
	virtual void set_layer_mask(uint32_t p_layer_mask) override;
	virtual void set_room_bits(uint32_t p_room_bits) override;
	virtual void set_fade_range(bool p_enable_near, float p_near_begin, float p_near_end, bool p_enable_far, float p_far_begin, float p_far_end) override;
	virtual void set_parent_fade_alpha(float p_alpha) override;
	virtual void set_transparency(float p_transparency) override;
	virtual void set_use_baked_light(bool p_enable) override;
	virtual void set_use_dynamic_gi(bool p_enable) override;
	virtual void set_instance_shader_uniforms_offset(int32_t p_offset) override;
	virtual void set_cast_double_sided_shadows(bool p_enable) override;
	virtual void set_rt_shadow_caster(bool p_casts) override;
	virtual void set_rt_shadows_only(bool p_shadows_only) override;
	virtual void set_rt_self_shadowing(bool p_self_shadowing) override;
	virtual void set_rt_blas_update(RSE::RTBlasUpdate p_update) override;

	virtual void reset_motion_vectors() override;

	virtual Transform3D get_transform() override;
	virtual AABB get_aabb() override;
};
