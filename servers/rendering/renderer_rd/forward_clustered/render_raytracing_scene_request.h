/**************************************************************************/
/*  render_raytracing_scene_request.h                                     */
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

#pragma once

#include "core/templates/hash_map.h"
#include "servers/rendering/renderer_rd/shaders/raytracing/scene_request_test.glsl.gen.h"
#include "servers/rendering/rendering_device.h"
#include "servers/rendering/rt_scene_request.h"

namespace RendererSceneRenderImplementation {

// Bookkeeping of the scene requests of other passes. A request lives for EXPIRY_FRAMES frames after its last renewal.
class RTSceneRequests {
public:
	static constexpr uint64_t EXPIRY_FRAMES = 4;

	void request(uint64_t p_owner, const RTSceneRequest &p_request, uint64_t p_frame);
	// Whether an unexpired request applies to p_viewport (an invalid viewport matches every request).
	bool is_requested(RID p_viewport, uint64_t p_frame) const;
	// Union of the unexpired requests that apply to p_viewport: layers or-ed, gi_only only if all want it, the shortest interval.
	RTSceneRequest merged(RID p_viewport, uint64_t p_frame) const;
	void expire(uint64_t p_frame);
	bool is_empty() const { return entries.is_empty(); }

	void set_info(const RTSceneInfo &p_info) { info = p_info; }
	void clear_info() { info = RTSceneInfo(); }
	bool get_info(RTSceneInfo &r_info) const;

private:
	struct Entry {
		RTSceneRequest request;
		uint64_t frame = 0;
	};
	HashMap<uint64_t, Entry> entries;
	RTSceneInfo info;
};

// Debug pass that traces a grid of rays straight down against a requested scene and logs how many hit, so the request
// interface can be checked without a real requester. Enabled by rendering/pathtracing/debug/scene_request_test.
class RTSceneRequestTest {
public:
	RTSceneRequestTest();
	~RTSceneRequestTest();

	void run(const RTSceneInfo &p_info, const Vector3 &p_origin, uint64_t p_frame);

private:
	SceneRequestTestShaderRD shader;
	RID shader_version;
	RID shader_rid;
	RID pipeline;
	RID result_buffer;
};

} // namespace RendererSceneRenderImplementation
