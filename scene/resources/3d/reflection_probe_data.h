/**************************************************************************/
/*  reflection_probe_data.h                                               */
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

#include "core/io/image.h"
#include "core/io/resource.h"
#include "core/variant/typed_array.h"

// Godot-Noa: the result of baking a ReflectionProbe in the editor. It holds the levels of the reflection atlas layer after the
// roughness filter (one Image per level, so nothing is filtered when the scene loads), in a compressed HDR format if wanted.
class ReflectionProbeData : public Resource {
	GDCLASS(ReflectionProbeData, Resource);

public:
	enum Compression {
		COMPRESSION_NONE, // RGBH, 6 bytes per pixel.
		COMPRESSION_BPTC, // BC6H, 1 byte per pixel.
		COMPRESSION_ASTC, // ASTC HDR 6x6, about 0.45 byte per pixel (levels that are not a multiple of 6 stay uncompressed).
	};

private:
	// One entry per reflection atlas size the probe was baked for (desktop and phones use different sizes): a Dictionary with
	// atlas_size, mips (one Image per level), light_reference and exposure.
	Array variants;
	Compression compression = COMPRESSION_BPTC;
	int64_t settings_hash = 0;
	int64_t scene_hash = 0;

	static Error _compress_image(Ref<Image> p_image, Compression p_compression);

protected:
	static void _bind_methods();

public:
	void set_variants(const Array &p_variants);
	Array get_variants() const;
	void set_compression(Compression p_compression);
	Compression get_compression() const;
	void set_settings_hash(int64_t p_hash);
	int64_t get_settings_hash() const;
	void set_scene_hash(int64_t p_hash);
	int64_t get_scene_hash() const;

	void clear();
	// Adds the raw capture of RenderingServer.instance_reflection_probe_get_capture() as a variant (replaces the variant of the same atlas size).
	Error add_capture(const Dictionary &p_capture, Compression p_compression);
	// Converts the stored levels to another compression (through RGBH, so converting an already compressed bake loses a little more).
	Error recompress(Compression p_compression);

	PackedInt32Array get_atlas_sizes() const;
	bool has_atlas_size(int p_size) const;
	// The light reference of the variant of this atlas size (the first one for 0), see ProjectSettings rendering/reflections/reflection_probe/match_local_light.
	float get_light_reference(int p_atlas_size = 0) const;
	float get_exposure_normalization(int p_atlas_size = 0) const;
	// Levels of a variant (the first one for 0).
	Array get_mips(int p_atlas_size = 0) const;
	int get_mip_count(int p_atlas_size = 0) const;
	// Bytes of all levels of all variants in memory, which is about what the resource adds to the file.
	int64_t get_data_size() const;
	bool is_empty() const;

	ReflectionProbeData() {}
};

VARIANT_ENUM_CAST(ReflectionProbeData::Compression);
