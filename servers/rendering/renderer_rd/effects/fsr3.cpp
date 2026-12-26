/**************************************************************************/
/*  fsr3.cpp                                                              */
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

#include "fsr3.h"

#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_accumulate_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_autogen_reactive_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_debug_view_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_luma_instability_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_luma_pyramid_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_prepare_inputs_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_prepare_reactivity_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_rcas_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_shading_change_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/fsr3/fsr3_shading_change_pyramid_pass.glsl.gen.h"
#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"

// This flag doesn't actually control anything GCC specific in FSR. It determines
// if symbols should be exported, which is not required for Godot.
#ifndef FFX_GCC
#define FFX_GCC
#endif

#include <FidelityFX/host/ffx_fsr3upscaler.h>

#include <cwchar>
#include <iterator>

using namespace RendererRD;

namespace {

// Number of uniform buffers that are cycled through while the jobs of one dispatch are recorded.
constexpr uint32_t UBO_RING_SIZE = 16;
// Size of every uniform buffer and of every constant buffer staging slot.
constexpr uint32_t CONSTANT_BUFFER_WORDS = 256;
constexpr uint32_t STAGING_SLOTS = 8;

// Since Godot currently lacks a shader reflection mechanism to persist the name of the bindings in the shader cache and
// there's also no mechanism to compile the shaders offline, the bindings are listed manually. They were obtained by looking
// at the FSR3UPSCALER_BIND_* macros every pass of FSR 3.1.4 defines (see thirdparty/amd-fsr3/FidelityFX/gpu) and mapping
// them to the names the FidelityFX component knows them by. Godot's shader reflection reports every resource the shader
// declares, even those it never reads, so all of them have to be bound.
//
// It is not guaranteed these will remain consistent between versions of FSR 3, so they must be reviewed whenever the library
// is updated. In such cases, it is very likely the validation layer will complain if the bindings do not match.

struct BindingInfo {
	uint32_t slot;
	const wchar_t *name;
};

struct PassBindings {
	FfxFsr3UpscalerPass pass;
	const BindingInfo *srv;
	uint32_t srv_count;
	const BindingInfo *uav;
	uint32_t uav_count;
	const BindingInfo *cb;
	uint32_t cb_count;
	// Image binding the shader declares but FidelityFX does not know (and the shader never uses), or -1.
	int32_t unused_image_slot;
};

const BindingInfo prepare_inputs_srv[] = {
	{ 0, L"r_input_motion_vectors" },
	{ 1, L"r_input_depth" },
	{ 2, L"r_input_color_jittered" },
};
const BindingInfo prepare_inputs_uav[] = {
	{ 3, L"rw_dilated_motion_vectors" },
	{ 4, L"rw_dilated_depth" },
	{ 5, L"rw_reconstructed_previous_nearest_depth" },
	{ 6, L"rw_farthest_depth" },
	{ 7, L"rw_current_luma" },
};
const BindingInfo prepare_inputs_cb[] = {
	{ 8, L"cbFSR3Upscaler" },
};

const BindingInfo luma_pyramid_srv[] = {
	{ 0, L"r_current_luma" },
	{ 1, L"r_farthest_depth" },
};
const BindingInfo luma_pyramid_uav[] = {
	{ 2, L"rw_spd_global_atomic" },
	{ 3, L"rw_frame_info" },
	{ 4, L"rw_spd_mip0" },
	{ 5, L"rw_spd_mip1" },
	{ 6, L"rw_spd_mip2" },
	{ 7, L"rw_spd_mip3" },
	{ 8, L"rw_spd_mip4" },
	{ 9, L"rw_spd_mip5" },
	{ 10, L"rw_farthest_depth_mip1" },
};
const BindingInfo luma_pyramid_cb[] = {
	{ 11, L"cbFSR3Upscaler" },
	{ 12, L"cbSPD" },
};

const BindingInfo shading_change_pyramid_srv[] = {
	{ 0, L"r_current_luma" },
	{ 1, L"r_previous_luma" },
	{ 2, L"r_dilated_motion_vectors" },
	{ 3, L"r_input_exposure" },
};
const BindingInfo shading_change_pyramid_uav[] = {
	{ 4, L"rw_spd_global_atomic" },
	{ 5, L"rw_spd_mip0" },
	{ 6, L"rw_spd_mip1" },
	{ 7, L"rw_spd_mip2" },
	{ 8, L"rw_spd_mip3" },
	{ 9, L"rw_spd_mip4" },
	{ 10, L"rw_spd_mip5" },
};
const BindingInfo shading_change_pyramid_cb[] = {
	{ 11, L"cbFSR3Upscaler" },
	{ 12, L"cbSPD" },
};

const BindingInfo shading_change_srv[] = {
	{ 0, L"r_spd_mips" },
};
const BindingInfo shading_change_uav[] = {
	{ 1, L"rw_shading_change" },
};
const BindingInfo shading_change_cb[] = {
	{ 2, L"cbFSR3Upscaler" },
};

const BindingInfo prepare_reactivity_srv[] = {
	{ 0, L"r_reconstructed_previous_nearest_depth" },
	{ 1, L"r_dilated_motion_vectors" },
	{ 2, L"r_dilated_depth" },
	{ 3, L"r_reactive_mask" },
	{ 4, L"r_transparency_and_composition_mask" },
	{ 5, L"r_accumulation" },
	{ 6, L"r_shading_change" },
	{ 7, L"r_current_luma" },
	{ 8, L"r_input_exposure" },
};
const BindingInfo prepare_reactivity_uav[] = {
	{ 9, L"rw_dilated_reactive_masks" },
	{ 10, L"rw_new_locks" },
	{ 11, L"rw_accumulation" },
};
const BindingInfo prepare_reactivity_cb[] = {
	{ 12, L"cbFSR3Upscaler" },
};

const BindingInfo luma_instability_srv[] = {
	{ 0, L"r_input_exposure" },
	{ 1, L"r_dilated_reactive_masks" },
	{ 2, L"r_dilated_motion_vectors" },
	{ 3, L"r_frame_info" },
	{ 4, L"r_luma_history" },
	{ 5, L"r_farthest_depth_mip1" },
	{ 6, L"r_current_luma" },
};
const BindingInfo luma_instability_uav[] = {
	{ 7, L"rw_luma_history" },
	{ 8, L"rw_luma_instability" },
};
const BindingInfo luma_instability_cb[] = {
	{ 9, L"cbFSR3Upscaler" },
};

const BindingInfo accumulate_srv[] = {
	{ 0, L"r_input_exposure" },
	{ 1, L"r_dilated_reactive_masks" },
	{ 2, L"r_dilated_motion_vectors" },
	{ 3, L"r_internal_upscaled_color" },
	{ 4, L"r_lanczos_lut" },
	{ 5, L"r_farthest_depth_mip1" },
	{ 6, L"r_current_luma" },
	{ 7, L"r_luma_instability" },
	{ 8, L"r_input_color_jittered" },
};
const BindingInfo accumulate_uav[] = {
	{ 9, L"rw_internal_upscaled_color" },
	{ 10, L"rw_upscaled_output" },
	{ 11, L"rw_new_locks" },
};
const BindingInfo accumulate_cb[] = {
	{ 12, L"cbFSR3Upscaler" },
};

const BindingInfo accumulate_sharpen_srv[] = {
	{ 0, L"r_input_exposure" },
	{ 1, L"r_dilated_reactive_masks" },
	{ 2, L"r_dilated_motion_vectors" },
	{ 3, L"r_internal_upscaled_color" },
	{ 4, L"r_lanczos_lut" },
	{ 5, L"r_farthest_depth_mip1" },
	{ 6, L"r_current_luma" },
	{ 7, L"r_luma_instability" },
	{ 8, L"r_input_color_jittered" },
};
const BindingInfo accumulate_sharpen_uav[] = {
	{ 9, L"rw_internal_upscaled_color" },
	{ 10, L"rw_upscaled_output" },
	{ 11, L"rw_new_locks" },
};
const BindingInfo accumulate_sharpen_cb[] = {
	{ 12, L"cbFSR3Upscaler" },
};

const BindingInfo rcas_srv[] = {
	{ 0, L"r_input_exposure" },
	{ 1, L"r_rcas_input" },
};
const BindingInfo rcas_uav[] = {
	{ 2, L"rw_upscaled_output" },
};
const BindingInfo rcas_cb[] = {
	{ 3, L"cbFSR3Upscaler" },
	{ 4, L"cbRCAS" },
};

const BindingInfo debug_view_srv[] = {
	{ 0, L"r_dilated_reactive_masks" },
	{ 1, L"r_dilated_motion_vectors" },
	{ 2, L"r_dilated_depth" },
	{ 3, L"r_internal_upscaled_color" },
	{ 4, L"r_input_exposure" },
};
const BindingInfo debug_view_uav[] = {
	{ 5, L"rw_upscaled_output" },
};
const BindingInfo debug_view_cb[] = {
	{ 6, L"cbFSR3Upscaler" },
};

const BindingInfo generate_reactive_srv[] = {
	{ 0, L"r_input_opaque_only" },
	{ 1, L"r_input_color_jittered" },
};
const BindingInfo generate_reactive_uav[] = {
	{ 2, L"rw_output_autoreactive" },
};
const BindingInfo generate_reactive_cb[] = {
	{ 4, L"cbFSR3Upscaler" },
	{ 5, L"cbGenerateReactive" },
};

const PassBindings pass_bindings[] = {
	{ FFX_FSR3UPSCALER_PASS_PREPARE_INPUTS, prepare_inputs_srv, std::size(prepare_inputs_srv), prepare_inputs_uav, std::size(prepare_inputs_uav), prepare_inputs_cb, std::size(prepare_inputs_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID, luma_pyramid_srv, std::size(luma_pyramid_srv), luma_pyramid_uav, std::size(luma_pyramid_uav), luma_pyramid_cb, std::size(luma_pyramid_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_SHADING_CHANGE_PYRAMID, shading_change_pyramid_srv, std::size(shading_change_pyramid_srv), shading_change_pyramid_uav, std::size(shading_change_pyramid_uav), shading_change_pyramid_cb, std::size(shading_change_pyramid_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_SHADING_CHANGE, shading_change_srv, std::size(shading_change_srv), shading_change_uav, std::size(shading_change_uav), shading_change_cb, std::size(shading_change_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_PREPARE_REACTIVITY, prepare_reactivity_srv, std::size(prepare_reactivity_srv), prepare_reactivity_uav, std::size(prepare_reactivity_uav), prepare_reactivity_cb, std::size(prepare_reactivity_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_LUMA_INSTABILITY, luma_instability_srv, std::size(luma_instability_srv), luma_instability_uav, std::size(luma_instability_uav), luma_instability_cb, std::size(luma_instability_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_ACCUMULATE, accumulate_srv, std::size(accumulate_srv), accumulate_uav, std::size(accumulate_uav), accumulate_cb, std::size(accumulate_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN, accumulate_sharpen_srv, std::size(accumulate_sharpen_srv), accumulate_sharpen_uav, std::size(accumulate_sharpen_uav), accumulate_sharpen_cb, std::size(accumulate_sharpen_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_RCAS, rcas_srv, std::size(rcas_srv), rcas_uav, std::size(rcas_uav), rcas_cb, std::size(rcas_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_DEBUG_VIEW, debug_view_srv, std::size(debug_view_srv), debug_view_uav, std::size(debug_view_uav), debug_view_cb, std::size(debug_view_cb), -1 },
	{ FFX_FSR3UPSCALER_PASS_GENERATE_REACTIVE, generate_reactive_srv, std::size(generate_reactive_srv), generate_reactive_uav, std::size(generate_reactive_uav), generate_reactive_cb, std::size(generate_reactive_cb), 3 },
};

RD::DataFormat ffx_surface_format_to_rd_format(FfxSurfaceFormat p_format) {
	switch (p_format) {
		case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT:
			return RD::DATA_FORMAT_R32G32B32A32_SFLOAT;
		case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT:
			return RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
		case FFX_SURFACE_FORMAT_R32G32_FLOAT:
			return RD::DATA_FORMAT_R32G32_SFLOAT;
		case FFX_SURFACE_FORMAT_R32_UINT:
			return RD::DATA_FORMAT_R32_UINT;
		case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM:
			return RD::DATA_FORMAT_R8G8B8A8_UNORM;
		case FFX_SURFACE_FORMAT_R16G16_FLOAT:
			return RD::DATA_FORMAT_R16G16_SFLOAT;
		case FFX_SURFACE_FORMAT_R16_FLOAT:
			return RD::DATA_FORMAT_R16_SFLOAT;
		case FFX_SURFACE_FORMAT_R16_SNORM:
			return RD::DATA_FORMAT_R16_SNORM;
		case FFX_SURFACE_FORMAT_R8_UNORM:
			return RD::DATA_FORMAT_R8_UNORM;
		case FFX_SURFACE_FORMAT_R32_FLOAT:
			return RD::DATA_FORMAT_R32_SFLOAT;
		default:
			return RD::DATA_FORMAT_MAX;
	}
}

FfxSurfaceFormat rd_format_to_ffx_surface_format(RD::DataFormat p_format) {
	switch (p_format) {
		case RD::DATA_FORMAT_R32G32B32A32_SFLOAT:
			return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
		case RD::DATA_FORMAT_R16G16B16A16_SFLOAT:
			return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
		case RD::DATA_FORMAT_R32G32_SFLOAT:
			return FFX_SURFACE_FORMAT_R32G32_FLOAT;
		case RD::DATA_FORMAT_R32_UINT:
			return FFX_SURFACE_FORMAT_R32_UINT;
		case RD::DATA_FORMAT_R8G8B8A8_UNORM:
			return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
		case RD::DATA_FORMAT_R16G16_SFLOAT:
			return FFX_SURFACE_FORMAT_R16G16_FLOAT;
		case RD::DATA_FORMAT_R16_SFLOAT:
			return FFX_SURFACE_FORMAT_R16_FLOAT;
		case RD::DATA_FORMAT_R16_SNORM:
			return FFX_SURFACE_FORMAT_R16_SNORM;
		case RD::DATA_FORMAT_R8_UNORM:
			return FFX_SURFACE_FORMAT_R8_UNORM;
		case RD::DATA_FORMAT_R32_SFLOAT:
			return FFX_SURFACE_FORMAT_R32_FLOAT;
		default:
			return FFX_SURFACE_FORMAT_UNKNOWN;
	}
}

BitField<RD::TextureUsageBits> ffx_usage_to_rd_usage_flags(uint32_t p_flags, RD::DataFormat p_format) {
	BitField<RD::TextureUsageBits> ret = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_UPDATE_BIT;

	if (p_flags & FFX_RESOURCE_USAGE_UAV) {
		ret.set_flag(RD::TEXTURE_USAGE_STORAGE_BIT);
		ret.set_flag(RD::TEXTURE_USAGE_CAN_COPY_FROM_BIT);
		ret.set_flag(RD::TEXTURE_USAGE_CAN_COPY_TO_BIT);

		// Some passes use atomic operations on 32-bit integer images.
		if (p_format == RD::DATA_FORMAT_R32_UINT) {
			BitField<RD::TextureUsageBits> atomic = ret;
			atomic.set_flag(RD::TEXTURE_USAGE_STORAGE_ATOMIC_BIT);
			if (RD::get_singleton()->texture_is_format_supported_for_usage(p_format, atomic)) {
				ret = atomic;
			}
		}
	}

	return ret;
}

FfxResource get_ffx_resource(const RID *p_rid, const wchar_t *p_name) {
	FfxResource res = {};
	if (p_rid == nullptr || p_rid->is_null()) {
		return res;
	}

	wcsncpy(res.name, p_name, FFX_RESOURCE_NAME_SIZE - 1);

	RD::TextureFormat texture_format = RD::get_singleton()->texture_get_format(*p_rid);
	res.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
	res.description.format = rd_format_to_ffx_surface_format(texture_format.format);
	res.description.width = texture_format.width;
	res.description.height = texture_format.height;
	res.description.depth = texture_format.depth;
	res.description.mipCount = texture_format.mipmaps;
	res.description.flags = FFX_RESOURCE_FLAGS_NONE;
	res.state = FFX_RESOURCE_STATE_COMPUTE_READ;
	// The pointer is only used while the dispatch that receives it is running.
	res.resource = const_cast<RID *>(p_rid);

	return res;
}

} // namespace

namespace RendererRD {

struct FSR3DeviceState {
	struct Pass {
		ShaderRD *shader = nullptr;
		RID shader_version;
		uint32_t variant = 0;
		RID shader_rid;
		RID pipeline_rid;
		const PassBindings *bindings = nullptr;
		bool lazy = false;
	};

	Pass passes[FFX_FSR3UPSCALER_PASS_COUNT];

	struct {
		Fsr3PrepareInputsPassShaderRD prepare_inputs;
		Fsr3LumaPyramidPassShaderRD luma_pyramid;
		Fsr3ShadingChangePyramidPassShaderRD shading_change_pyramid;
		Fsr3ShadingChangePassShaderRD shading_change;
		Fsr3PrepareReactivityPassShaderRD prepare_reactivity;
		Fsr3LumaInstabilityPassShaderRD luma_instability;
		Fsr3AccumulatePassShaderRD accumulate;
		Fsr3RcasPassShaderRD rcas;
		Fsr3DebugViewPassShaderRD debug_view;
		Fsr3AutogenReactivePassShaderRD autogen_reactive;
	} shaders;

	FfxDeviceCapabilities capabilities = {};
	RID point_sampler;
	RID linear_sampler;
	RID fallback_texture;
	RID unused_image;
	RID zero_ubo;
};

struct FSR3ContextState {
	struct Entry {
		RID rid;
		FfxResourceDescription description = {};
		LocalVector<RID> mip_slices;
		bool dynamic = false;
		bool alive = false;
	};

	FSR3DeviceState *device = nullptr;
	FfxFsr3UpscalerContext *ffx_context = nullptr;
	FfxFsr3UpscalerContextDescription ffx_description = {};
	Size2i internal_size;
	Size2i target_size;

	// Index 0 is reserved for the null resource.
	LocalVector<Entry> entries;
	LocalVector<uint32_t> free_dynamic;

	LocalVector<FfxGpuJobDescription> jobs;

	RID ubo_ring[UBO_RING_SIZE];
	uint32_t ubo_ring_index = 0;
	// Uniform buffer that holds the data of a staging slot while the jobs of a dispatch are executed, or -1.
	int32_t ubo_for_slot[STAGING_SLOTS] = {};
	uint32_t staging[STAGING_SLOTS][CONSTANT_BUFFER_WORDS] = {};
	uint32_t staging_index = 0;

	// Resources the application owns that FSR 3 needs to share between its passes.
	RID shared_rids[3];
	FfxResourceDescription shared_descriptions[3] = {};

	FSR3ContextState() {
		entries.resize(1);
	}

	uint32_t add_entry(RID p_rid, const FfxResourceDescription &p_description, bool p_dynamic) {
		uint32_t index;
		if (p_dynamic && !free_dynamic.is_empty()) {
			index = free_dynamic[free_dynamic.size() - 1];
			free_dynamic.resize(free_dynamic.size() - 1);
		} else {
			index = entries.size();
			entries.resize(index + 1);
		}

		Entry &entry = entries[index];
		entry.rid = p_rid;
		entry.description = p_description;
		entry.mip_slices.clear();
		entry.dynamic = p_dynamic;
		entry.alive = true;
		return index;
	}

	// Reserves an index that is never used for a resource. FidelityFX expects the resources that were created with
	// initial data to be followed by a second entry that holds the upload copy.
	void reserve_entry() {
		entries.resize(entries.size() + 1);
	}

	void free_entry_rids(uint32_t p_index) {
		Entry &entry = entries[p_index];
		for (RID &slice : entry.mip_slices) {
			if (slice.is_valid()) {
				RD::get_singleton()->free_rid(slice);
			}
		}
		entry.mip_slices.clear();
		if (entry.rid.is_valid() && !entry.dynamic) {
			RD::get_singleton()->free_rid(entry.rid);
		}
		entry.rid = RID();
		entry.alive = false;
	}
};

} // namespace RendererRD

namespace {

FSR3ContextState &context_state(FfxInterface *p_interface) {
	return *static_cast<FSR3ContextState *>(p_interface->scratchBuffer);
}

FfxVersionNumber get_sdk_version_rd(FfxInterface *p_interface) {
	return FFX_SDK_MAKE_VERSION(1, 1, 4);
}

FfxErrorCode get_effect_gpu_memory_usage_rd(FfxInterface *p_interface, FfxUInt32 p_effect_context_id, FfxEffectMemoryUsage *p_out_usage) {
	ERR_FAIL_NULL_V(p_out_usage, FFX_ERROR_INVALID_POINTER);
	*p_out_usage = {};
	return FFX_OK;
}

FfxErrorCode create_backend_context_rd(FfxInterface *p_interface, FfxEffect p_effect, FfxEffectBindlessConfig *p_bindless_config, FfxUInt32 *p_out_effect_context_id) {
	ERR_FAIL_COND_V(p_effect != FFX_EFFECT_FSR3UPSCALER, FFX_ERROR_INVALID_ARGUMENT);
	FSR3ContextState &state = context_state(p_interface);

	*p_out_effect_context_id = 0;

	// Create a ring buffer of uniform buffers.
	for (uint32_t i = 0; i < UBO_RING_SIZE; i++) {
		state.ubo_ring[i] = RD::get_singleton()->uniform_buffer_create(CONSTANT_BUFFER_WORDS * sizeof(uint32_t));
		ERR_FAIL_COND_V(state.ubo_ring[i].is_null(), FFX_ERROR_BACKEND_API_ERROR);
	}

	return FFX_OK;
}

FfxErrorCode get_device_capabilities_rd(FfxInterface *p_interface, FfxDeviceCapabilities *p_out_device_capabilities) {
	*p_out_device_capabilities = context_state(p_interface).device->capabilities;
	return FFX_OK;
}

FfxErrorCode destroy_backend_context_rd(FfxInterface *p_interface, FfxUInt32 p_effect_context_id) {
	FSR3ContextState &state = context_state(p_interface);

	for (uint32_t i = 0; i < UBO_RING_SIZE; i++) {
		if (state.ubo_ring[i].is_valid()) {
			RD::get_singleton()->free_rid(state.ubo_ring[i]);
			state.ubo_ring[i] = RID();
		}
	}

	return FFX_OK;
}

RID create_texture(const FfxCreateResourceDescription &p_description, FfxResourceDescription &r_description) {
	r_description = p_description.resourceDescription;
	ERR_FAIL_COND_V(r_description.type != FFX_RESOURCE_TYPE_TEXTURE2D, RID());

	if (r_description.mipCount == 0) {
		// Mipmap count must be derived from the resource's dimensions.
		r_description.mipCount = uint32_t(1 + Math::floor(Math::log2(static_cast<real_t>(MAX(r_description.width, r_description.height)))));
	}

	Vector<PackedByteArray> initial_data;
	const FfxResourceInitData &init = p_description.initData;
	if (init.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER || init.type == FFX_RESOURCE_INIT_DATA_TYPE_VALUE) {
		PackedByteArray bytes;
		bytes.resize(init.size);
		if (init.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER) {
			memcpy(bytes.ptrw(), init.buffer, init.size);
		} else {
			memset(bytes.ptrw(), init.value, init.size);
		}
		initial_data.push_back(bytes);
	}

	RD::TextureFormat texture_format;
	texture_format.texture_type = RD::TEXTURE_TYPE_2D;
	texture_format.format = ffx_surface_format_to_rd_format(r_description.format);
	ERR_FAIL_COND_V(texture_format.format == RD::DATA_FORMAT_MAX, RID());
	texture_format.usage_bits = ffx_usage_to_rd_usage_flags(r_description.usage, texture_format.format);
	texture_format.width = r_description.width;
	texture_format.height = r_description.height;
	texture_format.depth = 1;
	texture_format.mipmaps = r_description.mipCount;

	RID texture = RD::get_singleton()->texture_create(texture_format, RD::TextureView(), initial_data);
	ERR_FAIL_COND_V(texture.is_null(), RID());

	if (p_description.name != nullptr) {
		RD::get_singleton()->set_resource_name(texture, String(p_description.name));
	}

	return texture;
}

FfxErrorCode create_resource_rd(FfxInterface *p_interface, const FfxCreateResourceDescription *p_create_resource_description, FfxUInt32 p_effect_context_id, FfxResourceInternal *p_out_resource) {
	// FSR 3 never requests anything but default heap textures.
	ERR_FAIL_COND_V(p_create_resource_description->heapType != FFX_HEAP_TYPE_DEFAULT, FFX_ERROR_INVALID_ARGUMENT);

	FSR3ContextState &state = context_state(p_interface);

	FfxResourceDescription description;
	RID texture = create_texture(*p_create_resource_description, description);
	ERR_FAIL_COND_V(texture.is_null(), FFX_ERROR_BACKEND_API_ERROR);

	p_out_resource->internalIndex = int32_t(state.add_entry(texture, description, false));

	if (p_create_resource_description->initData.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER || p_create_resource_description->initData.type == FFX_RESOURCE_INIT_DATA_TYPE_VALUE) {
		state.reserve_entry();
	}

	return FFX_OK;
}

FfxErrorCode register_resource_rd(FfxInterface *p_interface, const FfxResource *p_in_resource, FfxUInt32 p_effect_context_id, FfxResourceInternal *p_out_resource) {
	if (p_in_resource->resource == nullptr) {
		// Null resource case.
		p_out_resource->internalIndex = 0;
		return FFX_OK;
	}

	FSR3ContextState &state = context_state(p_interface);
	const RID &rid = *static_cast<const RID *>(p_in_resource->resource);
	ERR_FAIL_COND_V(rid.is_null(), FFX_ERROR_INVALID_ARGUMENT);

	p_out_resource->internalIndex = int32_t(state.add_entry(rid, p_in_resource->description, true));

	return FFX_OK;
}

FfxErrorCode unregister_resources_rd(FfxInterface *p_interface, FfxCommandList p_command_list, FfxUInt32 p_effect_context_id) {
	FSR3ContextState &state = context_state(p_interface);

	for (uint32_t i = 1; i < state.entries.size(); i++) {
		FSR3ContextState::Entry &entry = state.entries[i];
		if (entry.alive && entry.dynamic) {
			state.free_entry_rids(i);
			state.free_dynamic.push_back(i);
		}
	}

	return FFX_OK;
}

FfxResourceDescription get_resource_description_rd(FfxInterface *p_interface, FfxResourceInternal p_resource) {
	FSR3ContextState &state = context_state(p_interface);
	if (p_resource.internalIndex > 0 && uint32_t(p_resource.internalIndex) < state.entries.size()) {
		return state.entries[p_resource.internalIndex].description;
	}
	return {};
}

FfxErrorCode destroy_resource_rd(FfxInterface *p_interface, FfxResourceInternal p_resource, FfxUInt32 p_effect_context_id) {
	FSR3ContextState &state = context_state(p_interface);
	if (p_resource.internalIndex > 0 && uint32_t(p_resource.internalIndex) < state.entries.size()) {
		FSR3ContextState::Entry &entry = state.entries[p_resource.internalIndex];
		if (entry.alive && !entry.dynamic) {
			state.free_entry_rids(p_resource.internalIndex);
		}
	}

	return FFX_OK;
}

FfxErrorCode stage_constant_buffer_data_rd(FfxInterface *p_interface, void *p_data, FfxUInt32 p_size, FfxConstantBuffer *p_constant_buffer) {
	FSR3ContextState &state = context_state(p_interface);
	ERR_FAIL_COND_V(p_size > CONSTANT_BUFFER_WORDS * sizeof(uint32_t), FFX_ERROR_OUT_OF_RANGE);

	uint32_t *slot = state.staging[state.staging_index];
	state.staging_index = (state.staging_index + 1) % STAGING_SLOTS;

	memcpy(slot, p_data, p_size);
	p_constant_buffer->num32BitEntries = p_size / sizeof(uint32_t);
	p_constant_buffer->data = slot;

	return FFX_OK;
}

FfxErrorCode ensure_pass_pipeline(FSR3DeviceState::Pass &p_pass) {
	if (p_pass.pipeline_rid.is_valid()) {
		return FFX_OK;
	}

	p_pass.shader_rid = p_pass.shader->version_get_shader(p_pass.shader_version, p_pass.variant);
	ERR_FAIL_COND_V(p_pass.shader_rid.is_null(), FFX_ERROR_BACKEND_API_ERROR);

	p_pass.pipeline_rid = RD::get_singleton()->compute_pipeline_create(p_pass.shader_rid);
	ERR_FAIL_COND_V(p_pass.pipeline_rid.is_null(), FFX_ERROR_BACKEND_API_ERROR);

	return FFX_OK;
}

FfxErrorCode create_pipeline_rd(FfxInterface *p_interface, FfxEffect p_effect, FfxPass p_pass, uint32_t p_permutation_options, const FfxPipelineDescription *p_pipeline_description, FfxUInt32 p_effect_context_id, FfxPipelineState *p_out_pipeline) {
	ERR_FAIL_COND_V(p_effect != FFX_EFFECT_FSR3UPSCALER, FFX_ERROR_INVALID_ARGUMENT);
	ERR_FAIL_COND_V(p_pass >= FFX_FSR3UPSCALER_PASS_COUNT, FFX_ERROR_INVALID_ARGUMENT);

	FSR3DeviceState &device = *context_state(p_interface).device;
	FSR3DeviceState::Pass &pass = device.passes[p_pass];
	ERR_FAIL_NULL_V(pass.bindings, FFX_ERROR_INVALID_ARGUMENT);
	const PassBindings &bindings = *pass.bindings;

	if (!pass.lazy) {
		FfxErrorCode error = ensure_pass_pipeline(pass);
		if (error != FFX_OK) {
			return error;
		}
	}

	ERR_FAIL_COND_V(bindings.srv_count > FFX_MAX_NUM_SRVS || bindings.uav_count > FFX_MAX_NUM_UAVS || bindings.cb_count > FFX_MAX_NUM_CONST_BUFFERS, FFX_ERROR_OUT_OF_RANGE);

	// The pipeline pointer is used to find the pass again when a job is executed.
	p_out_pipeline->pipeline = reinterpret_cast<FfxPipeline>(&pass);
	p_out_pipeline->rootSignature = nullptr;
	p_out_pipeline->passId = p_pass;

	p_out_pipeline->srvTextureCount = bindings.srv_count;
	for (uint32_t i = 0; i < bindings.srv_count; i++) {
		FfxResourceBinding &binding = p_out_pipeline->srvTextureBindings[i];
		binding.slotIndex = bindings.srv[i].slot;
		binding.arrayIndex = 0;
		binding.resourceIdentifier = 0;
		wcsncpy(binding.name, bindings.srv[i].name, FFX_RESOURCE_NAME_SIZE - 1);
	}

	p_out_pipeline->uavTextureCount = bindings.uav_count;
	for (uint32_t i = 0; i < bindings.uav_count; i++) {
		FfxResourceBinding &binding = p_out_pipeline->uavTextureBindings[i];
		binding.slotIndex = bindings.uav[i].slot;
		binding.arrayIndex = 0;
		binding.resourceIdentifier = 0;
		wcsncpy(binding.name, bindings.uav[i].name, FFX_RESOURCE_NAME_SIZE - 1);
	}

	p_out_pipeline->constCount = bindings.cb_count;
	for (uint32_t i = 0; i < bindings.cb_count; i++) {
		FfxResourceBinding &binding = p_out_pipeline->constantBufferBindings[i];
		binding.slotIndex = bindings.cb[i].slot;
		binding.arrayIndex = 0;
		binding.resourceIdentifier = 0;
		wcsncpy(binding.name, bindings.cb[i].name, FFX_RESOURCE_NAME_SIZE - 1);
	}

	wcsncpy(p_out_pipeline->name, p_pipeline_description->name, FFX_RESOURCE_NAME_SIZE - 1);

	return FFX_OK;
}

FfxErrorCode destroy_pipeline_rd(FfxInterface *p_interface, FfxPipelineState *p_pipeline, FfxUInt32 p_effect_context_id) {
	// The pipelines belong to the device and are shared by all contexts.
	return FFX_OK;
}

FfxErrorCode schedule_gpu_job_rd(FfxInterface *p_interface, const FfxGpuJobDescription *p_job) {
	ERR_FAIL_NULL_V(p_job, FFX_ERROR_INVALID_ARGUMENT);

	context_state(p_interface).jobs.push_back(*p_job);

	return FFX_OK;
}

FfxErrorCode execute_gpu_job_clear_float_rd(FSR3ContextState &p_state, const FfxClearFloatJobDescription &p_job) {
	ERR_FAIL_COND_V(p_job.target.internalIndex <= 0 || uint32_t(p_job.target.internalIndex) >= p_state.entries.size(), FFX_ERROR_INVALID_ARGUMENT);
	const FSR3ContextState::Entry &entry = p_state.entries[p_job.target.internalIndex];
	ERR_FAIL_COND_V(!entry.alive, FFX_ERROR_INVALID_ARGUMENT);

	Color color(p_job.color[0], p_job.color[1], p_job.color[2], p_job.color[3]);
	RD::get_singleton()->texture_clear(entry.rid, color, 0, entry.description.mipCount, 0, 1);

	return FFX_OK;
}

FfxErrorCode execute_gpu_job_copy_rd(FSR3ContextState &p_state, const FfxCopyJobDescription &p_job) {
	ERR_FAIL_COND_V(p_job.src.internalIndex <= 0 || uint32_t(p_job.src.internalIndex) >= p_state.entries.size(), FFX_ERROR_INVALID_ARGUMENT);
	ERR_FAIL_COND_V(p_job.dst.internalIndex <= 0 || uint32_t(p_job.dst.internalIndex) >= p_state.entries.size(), FFX_ERROR_INVALID_ARGUMENT);
	const FSR3ContextState::Entry &src = p_state.entries[p_job.src.internalIndex];
	const FSR3ContextState::Entry &dst = p_state.entries[p_job.dst.internalIndex];

	for (uint32_t mip_level = 0; mip_level < src.description.mipCount; mip_level++) {
		RD::get_singleton()->texture_copy(src.rid, dst.rid, Vector3(), Vector3(), Vector3(src.description.width, src.description.height, 1), mip_level, mip_level, 0, 0);
	}

	return FFX_OK;
}

FfxErrorCode execute_gpu_job_compute_rd(FSR3ContextState &p_state, const FfxComputeJobDescription &p_job) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL_V(uniform_set_cache, FFX_ERROR_BACKEND_API_ERROR);

	FSR3DeviceState &device = *p_state.device;
	FSR3DeviceState::Pass &pass = *reinterpret_cast<FSR3DeviceState::Pass *>(p_job.pipeline.pipeline);
	FfxErrorCode error = ensure_pass_pipeline(pass);
	if (error != FFX_OK) {
		return error;
	}

	thread_local LocalVector<RD::Uniform> compute_uniforms;
	compute_uniforms.clear();

	for (uint32_t i = 0; i < p_job.pipeline.srvTextureCount; i++) {
		const int32_t index = p_job.srvTextures[i].resource.internalIndex;
		RID texture_rid = device.fallback_texture;
		if (index > 0 && uint32_t(index) < p_state.entries.size() && p_state.entries[index].alive) {
			texture_rid = p_state.entries[index].rid;
		}
		compute_uniforms.push_back(RD::Uniform(RD::UNIFORM_TYPE_TEXTURE, p_job.pipeline.srvTextureBindings[i].slotIndex, texture_rid));
	}

	for (uint32_t i = 0; i < p_job.pipeline.uavTextureCount; i++) {
		const int32_t index = p_job.uavTextures[i].resource.internalIndex;
		ERR_FAIL_COND_V(index <= 0 || uint32_t(index) >= p_state.entries.size() || !p_state.entries[index].alive, FFX_ERROR_INVALID_ARGUMENT);
		FSR3ContextState::Entry &entry = p_state.entries[index];

		RD::Uniform storage_uniform;
		storage_uniform.uniform_type = RD::UNIFORM_TYPE_IMAGE;
		storage_uniform.binding = p_job.pipeline.uavTextureBindings[i].slotIndex;

		if (entry.description.mipCount > 1) {
			// A storage image binding must refer to a single mip level.
			const uint32_t mip = p_job.uavTextures[i].mip;
			ERR_FAIL_COND_V(mip >= entry.description.mipCount, FFX_ERROR_INVALID_ARGUMENT);
			if (entry.mip_slices.is_empty()) {
				entry.mip_slices.resize(entry.description.mipCount);
			}
			if (entry.mip_slices[mip].is_null()) {
				entry.mip_slices[mip] = RD::get_singleton()->texture_create_shared_from_slice(RD::TextureView(), entry.rid, 0, mip);
			}
			ERR_FAIL_COND_V(entry.mip_slices[mip].is_null(), FFX_ERROR_BACKEND_API_ERROR);
			storage_uniform.append_id(entry.mip_slices[mip]);
		} else {
			storage_uniform.append_id(entry.rid);
		}

		compute_uniforms.push_back(storage_uniform);
	}

	for (uint32_t i = 0; i < p_job.pipeline.constCount; i++) {
		const FfxConstantBuffer &constant_buffer = p_job.cbs[i];

		// The same staged constants are shared by several passes of a dispatch, so every staging slot is uploaded only once.
		uint32_t slot = 0;
		for (; slot < STAGING_SLOTS; slot++) {
			if (p_state.staging[slot] == constant_buffer.data) {
				break;
			}
		}

		RID buffer_rid;
		if (slot == STAGING_SLOTS) {
			// The pass declares a constant buffer that nothing was staged for (it never reads it).
			buffer_rid = device.zero_ubo;
		} else {
			if (p_state.ubo_for_slot[slot] < 0) {
				p_state.ubo_for_slot[slot] = int32_t(p_state.ubo_ring_index);
				p_state.ubo_ring_index = (p_state.ubo_ring_index + 1) % UBO_RING_SIZE;
				RD::get_singleton()->buffer_update(p_state.ubo_ring[p_state.ubo_for_slot[slot]], 0, CONSTANT_BUFFER_WORDS * sizeof(uint32_t), constant_buffer.data);
			}
			buffer_rid = p_state.ubo_ring[p_state.ubo_for_slot[slot]];
		}

		compute_uniforms.push_back(RD::Uniform(RD::UNIFORM_TYPE_UNIFORM_BUFFER, p_job.pipeline.constantBufferBindings[i].slotIndex, buffer_rid));
	}

	if (pass.bindings->unused_image_slot >= 0) {
		RD::Uniform unused_uniform;
		unused_uniform.uniform_type = RD::UNIFORM_TYPE_IMAGE;
		unused_uniform.binding = uint32_t(pass.bindings->unused_image_slot);
		unused_uniform.append_id(device.unused_image);
		compute_uniforms.push_back(unused_uniform);
	}

	RD::Uniform u_point_clamp_sampler(RD::UniformType::UNIFORM_TYPE_SAMPLER, 0, device.point_sampler);
	RD::Uniform u_linear_clamp_sampler(RD::UniformType::UNIFORM_TYPE_SAMPLER, 1, device.linear_sampler);

	RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
	RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pass.pipeline_rid);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(pass.shader_rid, 0, u_point_clamp_sampler, u_linear_clamp_sampler), 0);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache_vec(pass.shader_rid, 1, compute_uniforms), 1);
	RD::get_singleton()->compute_list_dispatch(compute_list, p_job.dimensions[0], p_job.dimensions[1], p_job.dimensions[2]);
	RD::get_singleton()->compute_list_end();

	return FFX_OK;
}

FfxErrorCode execute_gpu_jobs_rd(FfxInterface *p_interface, FfxCommandList p_command_list, FfxUInt32 p_effect_context_id) {
	FSR3ContextState &state = context_state(p_interface);

	FfxErrorCode error_code = FFX_OK;
	for (uint32_t i = 0; i < STAGING_SLOTS; i++) {
		state.ubo_for_slot[i] = -1;
	}

	for (const FfxGpuJobDescription &job : state.jobs) {
		switch (job.jobType) {
			case FFX_GPU_JOB_CLEAR_FLOAT: {
				error_code = execute_gpu_job_clear_float_rd(state, job.clearJobDescriptor);
			} break;
			case FFX_GPU_JOB_COPY: {
				error_code = execute_gpu_job_copy_rd(state, job.copyJobDescriptor);
			} break;
			case FFX_GPU_JOB_COMPUTE: {
				error_code = execute_gpu_job_compute_rd(state, job.computeJobDescriptor);
			} break;
			case FFX_GPU_JOB_DISCARD: {
				// Aliasing is not used, so there is nothing to discard.
			} break;
			default: {
				error_code = FFX_ERROR_INVALID_ARGUMENT;
			} break;
		}

		if (error_code != FFX_OK) {
			break;
		}
	}

	state.jobs.clear();

	return error_code;
}

} // namespace

FSR3Context::~FSR3Context() {
	if (state == nullptr) {
		return;
	}

	if (state->ffx_context != nullptr) {
		ffxFsr3UpscalerContextDestroy(state->ffx_context);
		memdelete(state->ffx_context);
		state->ffx_context = nullptr;
	}

	for (uint32_t i = 0; i < state->entries.size(); i++) {
		if (state->entries[i].alive) {
			state->free_entry_rids(i);
		}
	}

	for (RID &rid : state->shared_rids) {
		if (rid.is_valid()) {
			RD::get_singleton()->free_rid(rid);
			rid = RID();
		}
	}

	for (RID &rid : state->ubo_ring) {
		if (rid.is_valid()) {
			RD::get_singleton()->free_rid(rid);
			rid = RID();
		}
	}

	memdelete(state);
	state = nullptr;
}

FSR3Effect::FSR3Effect() {
	device = memnew(FSR3DeviceState);

	FfxDeviceCapabilities &capabilities = device->capabilities;
	capabilities.maximumSupportedShaderModel = FFX_SHADER_MODEL_5_1;
	// Report a fixed wave size so that the library never asks for the wave64 or lookup table permutations.
	capabilities.waveLaneCountMin = 32;
	capabilities.waveLaneCountMax = 32;
	// The half precision variants of the passes are not used.
	capabilities.fp16Supported = false;
	capabilities.raytracingSupported = false;

	String general_defines =
			"\n#define FFX_GPU 1\n"
			"\n#define FFX_GLSL 1\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF 0\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF 0\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF 1\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF 0\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE 2\n"
			// The Lanczos lookup table variant (1) is only meant for GPUs with wave sizes 32 and 64 and made the reprojected
			// history blurry here, so the reference implementation is used.
			"\n#define FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE 0\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT 1\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS 1\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS 0\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH 1\n"
			"\n#define FFX_FSR3UPSCALER_OPTION_GODOT_DERIVE_INVALID_MOTION_VECTORS 1\n";

	Vector<String> modes_single;
	modes_single.push_back("");

	Vector<String> accumulate_modes;
	accumulate_modes.push_back("\n#define FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING 0\n");
	accumulate_modes.push_back("\n#define FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING 1\n");

	struct PassSetup {
		FfxFsr3UpscalerPass pass;
		ShaderRD *shader;
		uint32_t variant;
		bool lazy;
	};

	const PassSetup setups[] = {
		{ FFX_FSR3UPSCALER_PASS_PREPARE_INPUTS, &device->shaders.prepare_inputs, 0, false },
		{ FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID, &device->shaders.luma_pyramid, 0, false },
		{ FFX_FSR3UPSCALER_PASS_SHADING_CHANGE_PYRAMID, &device->shaders.shading_change_pyramid, 0, false },
		{ FFX_FSR3UPSCALER_PASS_SHADING_CHANGE, &device->shaders.shading_change, 0, false },
		{ FFX_FSR3UPSCALER_PASS_PREPARE_REACTIVITY, &device->shaders.prepare_reactivity, 0, false },
		{ FFX_FSR3UPSCALER_PASS_LUMA_INSTABILITY, &device->shaders.luma_instability, 0, false },
		{ FFX_FSR3UPSCALER_PASS_ACCUMULATE, &device->shaders.accumulate, 0, false },
		{ FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN, &device->shaders.accumulate, 1, false },
		{ FFX_FSR3UPSCALER_PASS_RCAS, &device->shaders.rcas, 0, false },
		// Only needed for the debug view and for the optional automatic reactive mask, so they are compiled on first use.
		{ FFX_FSR3UPSCALER_PASS_DEBUG_VIEW, &device->shaders.debug_view, 0, true },
		{ FFX_FSR3UPSCALER_PASS_GENERATE_REACTIVE, &device->shaders.autogen_reactive, 0, true },
	};

	device->shaders.prepare_inputs.initialize(modes_single, general_defines);
	device->shaders.luma_pyramid.initialize(modes_single, general_defines);
	device->shaders.shading_change_pyramid.initialize(modes_single, general_defines);
	device->shaders.shading_change.initialize(modes_single, general_defines);
	device->shaders.prepare_reactivity.initialize(modes_single, general_defines);
	device->shaders.luma_instability.initialize(modes_single, general_defines);
	device->shaders.accumulate.initialize(accumulate_modes, general_defines);
	device->shaders.rcas.initialize(modes_single, general_defines);
	device->shaders.debug_view.initialize(modes_single, general_defines);
	device->shaders.autogen_reactive.initialize(modes_single, general_defines);

	RID accumulate_version;
	for (const PassSetup &setup : setups) {
		FSR3DeviceState::Pass &pass = device->passes[setup.pass];
		pass.shader = setup.shader;
		pass.variant = setup.variant;
		pass.lazy = setup.lazy;

		if (setup.pass == FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN) {
			// The sharpening pass is a variant of the accumulate shader.
			pass.shader_version = accumulate_version;
		} else {
			pass.shader_version = pass.shader->version_create();
			if (setup.pass == FFX_FSR3UPSCALER_PASS_ACCUMULATE) {
				accumulate_version = pass.shader_version;
			}
		}

		for (const PassBindings &bindings : pass_bindings) {
			if (bindings.pass == setup.pass) {
				pass.bindings = &bindings;
			}
		}
	}

	RD::SamplerState state;
	state.mag_filter = RD::SAMPLER_FILTER_LINEAR;
	state.min_filter = RD::SAMPLER_FILTER_LINEAR;
	state.repeat_u = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	state.repeat_v = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	state.repeat_w = RD::SAMPLER_REPEAT_MODE_CLAMP_TO_EDGE;
	state.min_lod = -1000.0f;
	state.max_lod = 1000.0f;
	state.anisotropy_max = 1.0;
	device->linear_sampler = RD::get_singleton()->sampler_create(state);
	ERR_FAIL_COND(device->linear_sampler.is_null());

	state.mag_filter = RD::SAMPLER_FILTER_NEAREST;
	state.min_filter = RD::SAMPLER_FILTER_NEAREST;
	device->point_sampler = RD::get_singleton()->sampler_create(state);
	ERR_FAIL_COND(device->point_sampler.is_null());

	// Bound in place of resources that are not available.
	RD::TextureFormat texture_format;
	texture_format.format = RD::DATA_FORMAT_R16G16B16A16_SFLOAT;
	texture_format.width = 1;
	texture_format.height = 1;
	texture_format.usage_bits = RD::TEXTURE_USAGE_SAMPLING_BIT | RD::TEXTURE_USAGE_CAN_UPDATE_BIT;
	Vector<PackedByteArray> black;
	PackedByteArray black_data;
	black_data.resize_initialized(8);
	black.push_back(black_data);
	device->fallback_texture = RD::get_singleton()->texture_create(texture_format, RD::TextureView(), black);
	ERR_FAIL_COND(device->fallback_texture.is_null());

	// Bound to an image that a pass declares but that FidelityFX does not know about.
	RD::TextureFormat image_format;
	image_format.format = RD::DATA_FORMAT_R32_SFLOAT;
	image_format.width = 1;
	image_format.height = 1;
	image_format.usage_bits = RD::TEXTURE_USAGE_STORAGE_BIT | RD::TEXTURE_USAGE_SAMPLING_BIT;
	device->unused_image = RD::get_singleton()->texture_create(image_format, RD::TextureView());
	ERR_FAIL_COND(device->unused_image.is_null());

	device->zero_ubo = RD::get_singleton()->uniform_buffer_create(CONSTANT_BUFFER_WORDS * sizeof(uint32_t));
	ERR_FAIL_COND(device->zero_ubo.is_null());
	Vector<uint8_t> zeros;
	zeros.resize_initialized(CONSTANT_BUFFER_WORDS * sizeof(uint32_t));
	RD::get_singleton()->buffer_update(device->zero_ubo, 0, zeros.size(), zeros.ptr());

	valid = true;
}

FSR3Effect::~FSR3Effect() {
	if (device == nullptr) {
		return;
	}

	for (uint32_t i = 0; i < FFX_FSR3UPSCALER_PASS_COUNT; i++) {
		FSR3DeviceState::Pass &pass = device->passes[i];
		// The sharpening pass shares its shader version with the accumulate pass.
		if (pass.shader != nullptr && i != FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN) {
			pass.shader->version_free(pass.shader_version);
		}
	}

	for (RID *rid : { &device->point_sampler, &device->linear_sampler, &device->fallback_texture, &device->unused_image, &device->zero_ubo }) {
		if (rid->is_valid()) {
			RD::get_singleton()->free_rid(*rid);
		}
	}

	memdelete(device);
	device = nullptr;
}

FSR3Context *FSR3Effect::create_context(Size2i p_internal_size, Size2i p_target_size) {
	ERR_FAIL_COND_V(!valid, nullptr);

	FSR3Context *context = memnew(FSR3Context);
	FSR3ContextState *state = memnew(FSR3ContextState);
	context->state = state;

	state->device = device;
	state->internal_size = p_internal_size;
	state->target_size = p_target_size;
	state->jobs.reserve(32);
	state->ffx_context = memnew(FfxFsr3UpscalerContext);

	FfxFsr3UpscalerContextDescription &description = state->ffx_description;
	description.flags = FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE | FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED;
	description.maxRenderSize.width = p_internal_size.x;
	description.maxRenderSize.height = p_internal_size.y;
	description.maxUpscaleSize.width = p_target_size.x;
	description.maxUpscaleSize.height = p_target_size.y;
	description.fpMessage = nullptr;

	FfxInterface &functions = description.backendInterface;
	functions.fpGetSDKVersion = get_sdk_version_rd;
	functions.fpGetEffectGpuMemoryUsage = get_effect_gpu_memory_usage_rd;
	functions.fpCreateBackendContext = create_backend_context_rd;
	functions.fpGetDeviceCapabilities = get_device_capabilities_rd;
	functions.fpDestroyBackendContext = destroy_backend_context_rd;
	functions.fpCreateResource = create_resource_rd;
	functions.fpRegisterResource = register_resource_rd;
	functions.fpUnregisterResources = unregister_resources_rd;
	functions.fpGetResourceDescription = get_resource_description_rd;
	functions.fpDestroyResource = destroy_resource_rd;
	functions.fpStageConstantBufferDataFunc = stage_constant_buffer_data_rd;
	functions.fpCreatePipeline = create_pipeline_rd;
	functions.fpDestroyPipeline = destroy_pipeline_rd;
	functions.fpScheduleGpuJob = schedule_gpu_job_rd;
	functions.fpExecuteGpuJobs = execute_gpu_jobs_rd;
	functions.scratchBuffer = state;
	functions.scratchBufferSize = sizeof(FSR3ContextState);
	functions.device = device;

	FfxErrorCode result = ffxFsr3UpscalerContextCreate(state->ffx_context, &description);
	if (result != FFX_OK) {
		ERR_PRINT(vformat("FSR 3.1 could not be initialized (error 0x%x).", uint32_t(result)));
		// The library did not take ownership of anything it could not create, so clean up like a regular destruction
		// but without telling it about a context that does not exist.
		memdelete(state->ffx_context);
		state->ffx_context = nullptr;
		memdelete(context);
		return nullptr;
	}

	// Resources that FSR 3 passes on to the later passes need to be allocated by the application.
	FfxFsr3UpscalerSharedResourceDescriptions shared_descriptions = {};
	result = ffxFsr3UpscalerGetSharedResourceDescriptions(state->ffx_context, &shared_descriptions);
	const FfxCreateResourceDescription *shared[3] = { &shared_descriptions.dilatedDepth, &shared_descriptions.dilatedMotionVectors, &shared_descriptions.reconstructedPrevNearestDepth };
	bool shared_ok = result == FFX_OK;
	for (uint32_t i = 0; i < 3 && shared_ok; i++) {
		state->shared_rids[i] = create_texture(*shared[i], state->shared_descriptions[i]);
		shared_ok = state->shared_rids[i].is_valid();
	}

	if (!shared_ok) {
		ERR_PRINT("FSR 3.1 could not allocate its shared textures.");
		memdelete(context);
		return nullptr;
	}

	return context;
}

void FSR3Effect::upscale(const Parameters &p_params) {
	ERR_FAIL_NULL(p_params.context);
	FSR3ContextState *state = p_params.context->state;
	ERR_FAIL_NULL(state);

	RID color = p_params.color;
	RID depth = p_params.depth;
	RID velocity = p_params.velocity;
	RID reactive = p_params.reactive;
	RID exposure = p_params.exposure;
	RID output = p_params.output;

	FfxFsr3UpscalerDispatchDescription dispatch_desc = {};
	dispatch_desc.commandList = nullptr;
	dispatch_desc.color = get_ffx_resource(&color, L"color");
	dispatch_desc.depth = get_ffx_resource(&depth, L"depth");
	dispatch_desc.motionVectors = get_ffx_resource(&velocity, L"velocity");
	dispatch_desc.exposure = get_ffx_resource(&exposure, L"exposure");
	dispatch_desc.reactive = get_ffx_resource(&reactive, L"reactive");
	// TODO: The transparency and composition mask is not implemented.
	dispatch_desc.transparencyAndComposition = {};
	dispatch_desc.dilatedDepth = get_ffx_resource(&state->shared_rids[0], L"dilated_depth");
	dispatch_desc.dilatedMotionVectors = get_ffx_resource(&state->shared_rids[1], L"dilated_motion_vectors");
	dispatch_desc.reconstructedPrevNearestDepth = get_ffx_resource(&state->shared_rids[2], L"reconstructed_previous_nearest_depth");
	dispatch_desc.output = get_ffx_resource(&output, L"output");
	dispatch_desc.jitterOffset.x = p_params.jitter.x;
	dispatch_desc.jitterOffset.y = p_params.jitter.y;
	dispatch_desc.motionVectorScale.x = float(p_params.internal_size.width);
	dispatch_desc.motionVectorScale.y = float(p_params.internal_size.height);
	dispatch_desc.renderSize.width = p_params.internal_size.width;
	dispatch_desc.renderSize.height = p_params.internal_size.height;
	dispatch_desc.upscaleSize.width = state->target_size.width;
	dispatch_desc.upscaleSize.height = state->target_size.height;
	dispatch_desc.enableSharpening = (p_params.sharpness > 1e-6f);
	dispatch_desc.sharpness = p_params.sharpness;
	// FSR 3 expects milliseconds.
	dispatch_desc.frameTimeDelta = p_params.delta_time * 1000.0f;
	dispatch_desc.preExposure = 1.0f;
	dispatch_desc.reset = p_params.reset_accumulation;
	dispatch_desc.cameraNear = p_params.z_near;
	dispatch_desc.cameraFar = p_params.z_far;
	dispatch_desc.cameraFovAngleVertical = p_params.fovy;
	dispatch_desc.viewSpaceToMetersFactor = 1.0f;
	dispatch_desc.flags = 0;
	RendererRD::MaterialStorage::store_camera(p_params.reprojection, dispatch_desc.reprojectionMatrix);

	FfxErrorCode result = ffxFsr3UpscalerContextDispatch(state->ffx_context, &dispatch_desc);
	ERR_FAIL_COND_MSG(result != FFX_OK, vformat("FSR 3.1 dispatch failed (error 0x%x).", uint32_t(result)));
}
