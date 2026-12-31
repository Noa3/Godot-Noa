/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "bb_mesh_budget.h"
#include "bb_mesh_data.h"
#include "bb_mesh_gpu.h"
#include "bb_mesh_instance.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h"

void initialize_bb_mesh_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(BBMeshData);
	GDREGISTER_CLASS(BBMeshInstance);
	BBMeshBudget::create();
#ifdef RD_ENABLED
	GDREGISTER_CLASS(BBMeshGPU);
#endif

	// Project settings. Users can turn BBMesh off here.
	GLOBAL_DEF("rendering/bb_mesh/enabled", true);
	// Triangle budget for the whole view, shared by all BBMesh instances (0 = off).
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/bb_mesh/view_triangle_budget", PROPERTY_HINT_RANGE, "0,1000000000,10000,or_greater"), 0);
	// Upper limit of clusters tested per frame across all instances (spreads the CPU work).
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/bb_mesh/max_cluster_tests_per_frame", PROPERTY_HINT_RANGE, "1000,100000000,1000,or_greater"), 100000);
	// While ray tracing is active, meshes use a stable simplified version (camera independent) so the
	// acceleration structures are not rebuilt. Maximum geometric error as a fraction of the mesh radius.
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "rendering/bb_mesh/rt_error_fraction", PROPERTY_HINT_RANGE, "0.0,0.1,0.0001,or_greater"), 0.001);
	// Godot-Noa: cluster selection and culling in a compute shader, drawn with indirect draws (Forward+ only; the
	// CPU path stays the fallback). Off until measured on real GPUs. gpu_culling adds frustum and back face (normal
	// cone) culling of clusters; shadows are never culled with the camera's view.
	GLOBAL_DEF("rendering/bb_mesh/gpu", false);
	GLOBAL_DEF("rendering/bb_mesh/gpu_culling", true);
	// Two-pass occlusion culling on the GPU (needs rendering/bb_mesh/gpu, a depth pre-pass, no MSAA): what was
	// visible last frame is drawn first, the rest is tested against the depth pyramid of that. Off until measured.
	GLOBAL_DEF("rendering/bb_mesh/gpu_occlusion", false);
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "rendering/bb_mesh/gpu_occlusion_plain_only"), false); // Benchmark/debug: never build a pyramid, draw the plain set.
	// Automatic use for large static meshes: prepared, off until the GPU test passes.
	GLOBAL_DEF("rendering/bb_mesh/auto_apply", false);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "rendering/bb_mesh/min_triangles", PROPERTY_HINT_RANGE, "1000,10000000,1000,or_greater"), 20000);
}

void uninitialize_bb_mesh_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	BBMeshBudget::destroy();
}
