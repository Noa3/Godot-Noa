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
	Array mips;
	int atlas_size = 0;
	float light_reference = 0.0;
	float exposure_normalization = 1.0;
	Compression compression = COMPRESSION_BPTC;
	int64_t settings_hash = 0;
	int64_t scene_hash = 0;

	static Error _compress_image(Ref<Image> p_image, Compression p_compression);

protected:
	static void _bind_methods();

public:
	void set_mips(const Array &p_mips);
	Array get_mips() const;
	void set_atlas_size(int p_size);
	int get_atlas_size() const;
	void set_light_reference(float p_reference);
	float get_light_reference() const;
	void set_exposure_normalization(float p_exposure);
	float get_exposure_normalization() const;
	void set_compression(Compression p_compression);
	Compression get_compression() const;
	void set_settings_hash(int64_t p_hash);
	int64_t get_settings_hash() const;
	void set_scene_hash(int64_t p_hash);
	int64_t get_scene_hash() const;

	// Builds the levels from the raw capture of RenderingServer.instance_reflection_probe_get_capture().
	Error set_capture(const Dictionary &p_capture, Compression p_compression);
	// Converts the stored levels to another compression (through RGBH, so converting an already compressed bake loses a little more).
	Error recompress(Compression p_compression);

	int get_mip_count() const;
	// Bytes of all levels in memory, which is about what the resource adds to the file.
	int64_t get_data_size() const;
	bool is_empty() const;

	ReflectionProbeData() {}
};

VARIANT_ENUM_CAST(ReflectionProbeData::Compression);
