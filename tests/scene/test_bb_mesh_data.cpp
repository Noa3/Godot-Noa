/**************************************************************************/
/*  test_bb_mesh_data.cpp                                                 */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_bb_mesh_data)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_BB_MESH_ENABLED

#include "modules/bb_mesh/bb_mesh_data.h"

namespace TestBBMeshData {

TEST_CASE("[BBMeshData] Ranges without matching bounds do not read out of bounds") {
	Ref<BBMeshData> data;
	data.instantiate();

	PackedInt32Array ranges;
	for (int i = 0; i < 8; i++) {
		ranges.push_back(i * 30);
		ranges.push_back(30);
	}
	data->set_ranges(ranges);

	// No bounds at all, then bounds for only some of the clusters.
	for (int bound_clusters : { 0, 1, 3 }) {
		PackedFloat32Array bounds;
		bounds.resize(bound_clusters * BBMeshData::BOUNDS_STRIDE);
		bounds.fill(1.0f);
		data->set_bounds(bounds);

		CHECK(data->get_cluster_count() == bound_clusters);
		data->find_threshold_for_budget(Vector3(1, 2, 3), 100.0f, 10);
		data->get_full_index_count();
	}
}

} // namespace TestBBMeshData

#endif // MODULE_BB_MESH_ENABLED
