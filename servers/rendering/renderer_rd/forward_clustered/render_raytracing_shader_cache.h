/**************************************************************************/
/*  render_raytracing_shader_cache.h                                   */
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

// On-disk cache for the path tracer's shaders (base stages and custom hit groups). ShaderRD caches raster and
// compute shaders, but these are compiled from GLSL by RT code, so before this every start ran glslang and the
// driver's shader compile again. Two levels:
//   SPIR-V from source: key = SHA-256 of the fully expanded source (includes resolved) + stage + engine build.
//   Driver shader binary from SPIR-V: key = SHA-256 of the stage SPIR-V + name + engine build + device cache uuid.
// Entries carry a size and a checksum; a missing, truncated or damaged file is ignored and rebuilt. Files are written
// to a temporary name and renamed. Honours rendering/shader_compiler/shader_cache/enabled (through ShaderRD's cache
// folder: no folder, no caching). Thread safe.

#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "servers/rendering/rendering_device.h"

class RTShaderDiskCache {
public:
	// Same as RD::shader_compile_spirv_from_source(), but served from the cache when possible.
	static Vector<uint8_t> compile_spirv(RD::ShaderStage p_stage, const String &p_source, String *r_error);
	// Same as RD::shader_compile_binary_from_spirv(). r_from_cache tells the caller that a failing
	// shader_create_from_bytecode() should be retried with p_use_cache = false.
	static Vector<uint8_t> compile_binary(const Vector<RD::ShaderStageSPIRVData> &p_stages, const String &p_name, bool p_use_cache, bool &r_from_cache);
	// Removes the entry again (used when a cached binary was rejected by the driver).
	static void forget_binary(const Vector<RD::ShaderStageSPIRVData> &p_stages, const String &p_name);

	// Test and diagnostics: number of cache hits and misses since start.
	static void get_stats(uint32_t &r_spirv_hits, uint32_t &r_spirv_misses, uint32_t &r_binary_hits, uint32_t &r_binary_misses);
};
