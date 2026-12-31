/**************************************************************************/
/*  bb_mesh_gpu.h                                                         */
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

#include "bb_mesh_data.h"

#include "core/math/plane.h"
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

#ifdef RD_ENABLED

// GPU side of BBMesh: cluster table and index data live in GPU buffers, and a compute shader selects
// the clusters for a camera (same rule as BBMeshData::select_into) and writes one indexed indirect draw
// command per selected cluster plus the command count. The draw is then issued with
// RenderingDevice::draw_list_draw_indirect_count(), so the CPU never touches clusters.
class BBMeshGPU : public RefCounted {
	GDCLASS(BBMeshGPU, RefCounted);

public:
	struct SelectParams {
		Vector3 camera_local;
		float pixel_factor = 0.0f;
		float threshold_px = 1.0f;
		uint32_t instance_slot = 0;
		bool frustum_culling = false;
		bool cone_culling = false;
		Plane planes[6]; // Object space, normals pointing out of the frustum, unit length.
	};

private:
	RenderingDevice *rd = nullptr;
	bool local_device = false;
	Ref<BBMeshData> data;
	int cluster_count = 0;
	RID cluster_buffer; // Per cluster 12 floats/uints (48 bytes), see the shader.
	RID index_buffer; // All indices of all clusters, 32 bit.
	RID command_buffer; // cluster_count x DrawIndexedIndirectCommand (5 uints).
	RID count_buffer; // One uint.
	RID shadow_command_buffer; // Same, for the shadow passes: no frustum or back face culling.
	RID shadow_count_buffer;
	RID shader;
	RID pipeline;
	RID uniform_set;
	SelectParams last_params;
	bool has_last_params = false;

	struct PushConstant {
		float camera[3];
		float k;
		uint32_t cluster_count;
		uint32_t instance_slot;
		uint32_t flags;
		uint32_t pad;
		float planes[6][4];
	};
	static_assert(sizeof(PushConstant) == 128, "push constant size");
	void _fill_push_constant(const SelectParams &p_params, uint32_t p_flags, PushConstant &r_pc) const;
	static uint32_t _select_flags(const SelectParams &p_params);

	void _free();

protected:
	static void _bind_methods();

public:
	static constexpr uint32_t COMMAND_STRIDE = 20;
	static constexpr uint32_t CLUSTER_STRIDE = 64;

	// Uses a local device (tests, tools) instead of the main one. Call before create().
	void set_rendering_device(RenderingDevice *p_device);

	// Needs a RenderingDevice (Forward+ or Mobile). Returns false when the GPU path is unavailable.
	bool create(const Ref<BBMeshData> &p_data);
	bool is_ready() const { return pipeline.is_valid(); }

	// Runs the selection with culling. p_shadow writes the shadow command set (error selection only).
	void select_view(const SelectParams &p_params, bool p_shadow);

	// Runs the selection. p_instance_slot is written to firstInstance of every command.
	void select(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, uint32_t p_instance_slot = 0);

	RID get_command_buffer() const { return command_buffer; }
	RID get_count_buffer() const { return count_buffer; }
	RID get_shadow_command_buffer() const { return shadow_command_buffer; }
	RID get_shadow_count_buffer() const { return shadow_count_buffer; }
	RID get_index_buffer() const { return index_buffer; }
	int get_max_draw_count() const { return cluster_count; }

	// One selection of a batch: both command sets (color and shadow) of one instance.
	// True when p_params equal the ones of the last call that returned false: the outputs are still valid, skip it.
	bool is_unchanged(const SelectParams &p_params);

	struct BatchEntry {
		Ref<BBMeshGPU> gpu;
		SelectParams params;
	};
	// Render thread: runs all entries in two compute lists. run_batch_ptr takes (and frees) a heap Vector<BatchEntry>
	// so that it can be called through call_on_render_thread.
	static void run_batch(const Vector<BatchEntry> &p_entries);
	static void run_batch_ptr(uint64_t p_batch);

	// Scripting/test wrapper of select_view(): p_planes are the six frustum planes in object space (normals out).
	void select_culled(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, const TypedArray<Plane> &p_planes, bool p_frustum, bool p_cones, bool p_shadow);

	// Testing helpers (stall the GPU): number of commands and number of indices the last select() produced.
	int read_back_command_count(bool p_shadow = false) const;
	int read_back_index_count(bool p_shadow = false) const;

	~BBMeshGPU();
};

#endif // RD_ENABLED
