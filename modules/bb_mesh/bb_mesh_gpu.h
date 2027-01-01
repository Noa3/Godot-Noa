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
#include "core/math/transform_3d.h"
#include "core/object/ref_counted.h"
#include "servers/rendering/rendering_device.h"

#ifdef RD_ENABLED

#include "servers/rendering/renderer_rd/storage_rd/mesh_storage.h"

// GPU side of BBMesh: cluster table in GPU buffers, and a compute shader that selects the clusters for a camera
// (same rule as BBMeshData::select_into), culls them (frustum, normal cones) and writes one indexed indirect draw
// command per cluster plus the command count. The draw is issued by the clustered renderer with
// RenderingDevice::draw_list_draw_indirect_count(), so the CPU never touches clusters.
//
// Command sets: A (what the color and depth passes draw; with occlusion culling only the clusters that were visible
// in the last frame), B (clusters that turned visible, written by resolve_cluster_draws() after the renderer drew A
// into the depth buffer and built the depth pyramid from it) and the shadow set (error selection only).
class BBMeshGPU : public RefCounted, public RendererRD::MeshStorage::ClusterDrawProvider {
	GDCLASS(BBMeshGPU, RefCounted);

public:
	struct SelectParams {
		Vector3 camera_local;
		Vector3 camera_world;
		Transform3D model; // Object to world.
		float pixel_factor = 0.0f;
		float threshold_px = 1.0f;
		uint32_t instance_slot = 0;
		bool frustum_culling = false;
		bool cone_culling = false;
		bool force_plain = false; // Benchmark switch: no frame gets a pyramid, the plain set is drawn.
		bool occlusion_culling = false; // Two-pass Hi-Z: A holds what was visible last frame, resolve fills B.
		Plane planes[6]; // Object space, normals pointing out of the frustum, unit length.
	};

	enum CommandSet {
		SET_A,
		SET_SHADOW,
		SET_B,
		SET_PLAIN, // All candidates with view culling (what set A is without occlusion culling); only written with it.
	};

private:
	RenderingDevice *rd = nullptr;
	bool local_device = false;
	bool registered = false;
	Ref<BBMeshData> data;
	int cluster_count = 0;
	RID cluster_buffer; // Per cluster 16 floats/uints (64 bytes), see the shader.
	RID command_buffer[4]; // cluster_count x DrawIndexedIndirectCommand (5 uints), see CommandSet.
	RID count_buffer[4]; // One uint each.
	RID visible_buffer; // One uint per cluster: 1 when it was drawn in the last frame (occlusion culling).
	RID params_buffer;
	RID default_pyramid;
	RID pyramid_sampler;
	RID pyramid_set_default; // Set 1 with the 1x1 default pyramid (selection passes).
	RID uniform_set_main; // Writes set A and B.
	RID uniform_set_shadow; // Writes the shadow set.
	RID shader;
	RID pipeline;
	SelectParams render_params; // Render thread copy of the parameters of the last batch.
	SelectParams last_params; // Main thread: what the last batch was built for (is_unchanged()).
	bool has_last_params = false;
	float params_cpu[52] = {};
	bool select_done = false;
	uint32_t last_flags = 0;

	void _free();
	void _write_params(const SelectParams &p_params, uint32_t p_flags);
	void _dispatch_mode(RenderingDevice::ComputeListID p_list, uint32_t p_mode, uint32_t p_clear_commands, RID p_uniform_set, RID p_pyramid_set, bool p_full);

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

	RID get_command_buffer(CommandSet p_set = SET_A) const { return command_buffer[p_set]; }
	RID get_count_buffer(CommandSet p_set = SET_A) const { return count_buffer[p_set]; }
	int get_max_draw_count() const { return cluster_count; }

	// One selection of a batch: both command sets (color and shadow) of one instance.
	struct BatchEntry {
		Ref<BBMeshGPU> gpu;
		SelectParams params;
	};
	// Render thread: runs all entries in two compute lists. run_batch_ptr takes (and frees) a heap Vector<BatchEntry>
	// so that it can be called through call_on_render_thread.
	static void run_batch(const Vector<BatchEntry> &p_entries);
	static void run_batch_ptr(uint64_t p_batch);
	// Main thread: true when p_params equal the ones of the previous call (the outputs are still valid, skip it).
	bool is_unchanged(const SelectParams &p_params);

	// ClusterDrawProvider (called by the clustered renderer).
	virtual Vector3 get_cluster_camera_position() const override { return render_params.camera_world; }
	virtual bool wants_cluster_occlusion() const override { return render_params.occlusion_culling && select_done; }
	virtual bool forces_cluster_plain() const override { return render_params.force_plain; }
	virtual void resolve_cluster_draws(RID p_pyramid, const Projection &p_clip_from_world, const Size2i &p_pyramid_size, int p_mip_count) override;
	virtual void resolve_cluster_draws_batch(const Vector<RendererRD::MeshStorage::ClusterDrawProvider *> &p_providers, RID p_pyramid, const Projection &p_clip_from_world, const Size2i &p_pyramid_size, int p_mip_count) override;

	// Scripting/test wrapper of select_view(): p_planes are the six frustum planes in object space (normals out).
	void select_culled(const Vector3 &p_camera_local, float p_pixel_factor, float p_threshold_px, const TypedArray<Plane> &p_planes, bool p_frustum, bool p_cones, bool p_shadow);

	// Testing helpers (stall the GPU): number of commands and number of indices of a command set.
	int read_back_command_count(int p_set = 0) const;
	int read_back_index_count(int p_set = 0) const;

	BBMeshGPU() {}
	~BBMeshGPU();
};

#endif // RD_ENABLED
