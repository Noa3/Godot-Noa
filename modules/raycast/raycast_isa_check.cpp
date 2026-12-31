/**************************************************************************/
/*  raycast_isa_check.cpp                                                 */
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

#include "raycast_isa_check.h"

#include "core/math/random_number_generator.h"
#include "core/templates/vector.h"

#include <embree4/rtcore.h>

namespace {

struct SceneData {
	Vector<float> vertices;
	Vector<uint32_t> indices;
};

SceneData make_boxes(int p_count) {
	RandomNumberGenerator rng;
	rng.set_seed(4242);
	SceneData data;
	static const uint32_t tri[36] = { 0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3 };
	for (int b = 0; b < p_count; b++) {
		const float cx = rng.randf_range(-100, 100);
		const float cy = rng.randf_range(-30, 30);
		const float cz = rng.randf_range(-200, -5);
		const float sx = rng.randf_range(0.5, 6);
		const float sy = rng.randf_range(0.5, 10);
		const float sz = rng.randf_range(0.5, 6);
		const uint32_t base = data.vertices.size() / 3;
		for (int i = 0; i < 8; i++) {
			data.vertices.push_back(cx + ((i & 1) ? sx : -sx));
			data.vertices.push_back(cy + ((i & 2) ? sy : -sy));
			data.vertices.push_back(cz + ((i & 4) ? sz : -sz));
		}
		for (int i = 0; i < 36; i++) {
			data.indices.push_back(base + tri[i]);
		}
	}
	// Embree reads one float past the last vertex.
	data.vertices.push_back(0);
	data.vertices.push_back(0);
	data.vertices.push_back(0);
	return data;
}

// Traces 16 rays per packet from the origin and returns hit flag and distance for each.
void trace(const char *p_config, const SceneData &p_data, int p_rays, Vector<float> &r_distance) {
	RTCDevice device = rtcNewDevice(p_config);
	ERR_FAIL_NULL(device);
	RTCScene scene = rtcNewScene(device);
	rtcSetSceneBuildQuality(scene, RTC_BUILD_QUALITY_LOW);
	RTCGeometry geom = rtcNewGeometry(device, RTC_GEOMETRY_TYPE_TRIANGLE);
	rtcSetSharedGeometryBuffer(geom, RTC_BUFFER_TYPE_VERTEX, 0, RTC_FORMAT_FLOAT3, p_data.vertices.ptr(), 0, sizeof(float) * 3, p_data.vertices.size() / 3 - 1);
	rtcSetSharedGeometryBuffer(geom, RTC_BUFFER_TYPE_INDEX, 0, RTC_FORMAT_UINT3, p_data.indices.ptr(), 0, sizeof(uint32_t) * 3, p_data.indices.size() / 3);
	rtcCommitGeometry(geom);
	rtcAttachGeometry(scene, geom);
	rtcReleaseGeometry(geom);
	rtcCommitScene(scene);

	RandomNumberGenerator rng;
	rng.set_seed(7);
	r_distance.resize(p_rays);
	for (int first = 0; first < p_rays; first += 16) {
		RTCRayHit16 rh;
		int valid[16];
		for (int i = 0; i < 16; i++) {
			Vector3 d = Vector3(rng.randf_range(-0.8, 0.8), rng.randf_range(-0.5, 0.5), -1).normalized();
			rh.ray.org_x[i] = 0;
			rh.ray.org_y[i] = 0;
			rh.ray.org_z[i] = 0;
			rh.ray.dir_x[i] = d.x;
			rh.ray.dir_y[i] = d.y;
			rh.ray.dir_z[i] = d.z;
			rh.ray.tnear[i] = 0;
			rh.ray.tfar[i] = 1e30f;
			rh.ray.time[i] = 0;
			rh.ray.mask[i] = 0xFFFFFFFF;
			rh.ray.id[i] = i;
			rh.ray.flags[i] = 0;
			rh.hit.geomID[i] = RTC_INVALID_GEOMETRY_ID;
			rh.hit.primID[i] = RTC_INVALID_GEOMETRY_ID;
			rh.hit.instID[0][i] = RTC_INVALID_GEOMETRY_ID;
			valid[i] = -1;
		}
		RTCRayQueryContext context;
		rtcInitRayQueryContext(&context);
		RTCIntersectArguments args;
		rtcInitIntersectArguments(&args);
		args.context = &context;
		rtcIntersect16(valid, scene, &rh, &args);
		for (int i = 0; i < 16 && first + i < p_rays; i++) {
			r_distance.write[first + i] = rh.hit.geomID[i] == RTC_INVALID_GEOMETRY_ID ? -1.0f : rh.ray.tfar[i];
		}
	}
	rtcReleaseScene(scene);
	rtcReleaseDevice(device);
}

} // namespace

RaycastISACheck::Result RaycastISACheck::compare_sse2_with_best(int p_boxes, int p_rays) {
	const SceneData data = make_boxes(p_boxes);
	Vector<float> sse, best;
	trace("threads=1,isa=sse2", data, p_rays, sse);
	trace("threads=1", data, p_rays, best);

	Result result;
	result.rays = p_rays;
	for (int i = 0; i < p_rays; i++) {
		const bool a = sse[i] >= 0.0f;
		const bool b = best[i] >= 0.0f;
		result.hits += a ? 1 : 0;
		if (a != b) {
			result.hit_mismatches++;
		} else if (a) {
			result.worst_relative_distance_error = MAX(result.worst_relative_distance_error, Math::abs(sse[i] - best[i]) / MAX(sse[i], 1.0f));
		}
	}
	return result;
}
