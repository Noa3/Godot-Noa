/**************************************************************************/
/*  rt_scene_request.h                                                    */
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

#include "core/templates/rid.h"
#include "core/typedefs.h"

class BindlessBlock;

// A pass that wants to trace rays against the scene (GI probes, light baking) asks for the scene acceleration structure
// with an RTSceneRequest and later reads the result with RTSceneInfo. Nothing is built unless somebody asked in the last
// few frames; a request that is not renewed expires by itself. Only exists in builds with raytracing; with `raytracing=no`
// the renderer never answers (rt_scene_get_info() returns false) and the requester has to use its own path.
struct RTSceneRequest {
	uint32_t layer_mask = 0xFFFFF; // Only instances whose layer mask intersects this are in the structure.
	bool gi_only = true; // Skip instances whose GI mode is disabled.
	bool needs_materials = true; // Reserved: false will skip building hit shaders for custom materials. Treated as true for now.
	uint32_t max_dynamic_update_interval = 1; // Reserved: refit distant dynamic instances every Nth frame. Treated as 1 for now.
	RID viewport; // Invalid: any viewport.
};

// What a requester needs to build its own uniform sets (see RAYTRACING.md, "A TLAS for other passes").
struct RTSceneInfo {
	bool valid = false;
	RID tlas; // Top level acceleration structure (UNIFORM_TYPE_ACCELERATION_STRUCTURE).
	RID geometry_buffer; // GeometryData[] storage buffer, raytracing_hit_inc.glsl.
	RID material_buffer; // MaterialData[] storage buffer (RT_MaterialData), raytracing_data_inc.glsl.
	BindlessBlock *bindless_block = nullptr; // create_uniform_set(shader, set) gives the bindless_textures[] set.
	uint64_t frame = 0; // Frame the structure was built in.
};
