/**************************************************************************/
/*  reflection_probe_data.cpp                                             */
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

#include "reflection_probe_data.h"

#include "core/object/class_db.h"

Error ReflectionProbeData::_compress_image(Ref<Image> p_image, Compression p_compression) {
	if (p_compression == COMPRESSION_NONE) {
		return OK;
	}
	if (p_compression == COMPRESSION_BPTC) {
		return p_image->compress(Image::COMPRESS_BPTC, Image::COMPRESS_SOURCE_GENERIC);
	}
	// ASTC 6x6 HDR. The encoder would resize a level that does not fit the block grid (every level of a 128 atlas, for example), so such a level uses BC6H instead.
	if (p_image->get_width() % 6 != 0 || p_image->get_height() % 6 != 0) {
		return p_image->compress(Image::COMPRESS_BPTC, Image::COMPRESS_SOURCE_GENERIC);
	}
	return p_image->compress(Image::COMPRESS_ASTC, Image::COMPRESS_SOURCE_GENERIC, Image::COMPRESS_PROFILE_COMPRESSED);
}

Error ReflectionProbeData::add_capture(const Dictionary &p_capture, Compression p_compression) {
	ERR_FAIL_COND_V(!p_capture.has("data") || !p_capture.has("texture_size") || !p_capture.has("mipmaps") || !p_capture.has("format") || !p_capture.has("atlas_size"), ERR_INVALID_PARAMETER);
	const int texture_size = p_capture["texture_size"];
	const int mipmaps = p_capture["mipmaps"];
	const bool packed = int(p_capture["format"]) == 1;
	const Vector<uint8_t> data = p_capture["data"];
	const int bytes_per_pixel = packed ? 4 : 8;

	int64_t expected = 0;
	for (int i = 0; i < mipmaps; i++) {
		const int64_t size = MAX(1, texture_size >> i);
		expected += size * size * bytes_per_pixel;
	}
	ERR_FAIL_COND_V_MSG(data.size() != expected, ERR_INVALID_DATA, "The captured reflection probe data does not have the expected size.");

	Array new_mips;
	int64_t offset = 0;
	for (int i = 0; i < mipmaps; i++) {
		const int size = MAX(1, texture_size >> i);
		const int pixels = size * size;
		Vector<uint8_t> rgbh;
		rgbh.resize(int64_t(pixels) * 6);
		uint16_t *out = reinterpret_cast<uint16_t *>(rgbh.ptrw());
		if (packed) {
			const uint32_t *in = reinterpret_cast<const uint32_t *>(data.ptr() + offset);
			for (int p = 0; p < pixels; p++) {
				out[p * 3 + 0] = Math::make_half_float(float(in[p] & 1023u) / 1023.0f);
				out[p * 3 + 1] = Math::make_half_float(float((in[p] >> 10) & 1023u) / 1023.0f);
				out[p * 3 + 2] = Math::make_half_float(float((in[p] >> 20) & 1023u) / 1023.0f);
			}
		} else {
			const uint16_t *in = reinterpret_cast<const uint16_t *>(data.ptr() + offset);
			for (int p = 0; p < pixels; p++) {
				out[p * 3 + 0] = in[p * 4 + 0];
				out[p * 3 + 1] = in[p * 4 + 1];
				out[p * 3 + 2] = in[p * 4 + 2];
			}
		}
		offset += int64_t(pixels) * bytes_per_pixel;
		Ref<Image> image = Image::create_from_data(size, size, false, Image::FORMAT_RGBH, rgbh);
		const Error err = _compress_image(image, p_compression);
		ERR_FAIL_COND_V_MSG(err != OK, err, "Could not compress a level of the baked reflection probe.");
		new_mips.push_back(image);
	}

	Dictionary variant;
	variant["atlas_size"] = int(p_capture["atlas_size"]);
	variant["mips"] = new_mips;
	variant["light_reference"] = p_capture.get("light_reference", 0.0);
	variant["exposure"] = p_capture.get("exposure", 1.0);
	// A variant of the same atlas size is replaced.
	for (int i = 0; i < variants.size(); i++) {
		if (int(Dictionary(variants[i]).get("atlas_size", 0)) == int(variant["atlas_size"])) {
			variants.remove_at(i);
			break;
		}
	}
	variants.push_back(variant);
	compression = p_compression;
	emit_changed();
	return OK;
}

Error ReflectionProbeData::recompress(Compression p_compression) {
	Array new_variants;
	for (int v = 0; v < variants.size(); v++) {
		Dictionary variant = Dictionary(variants[v]).duplicate();
		Array mips = variant.get("mips", Array());
		Array new_mips;
		for (int i = 0; i < mips.size(); i++) {
			Ref<Image> image = mips[i];
			ERR_FAIL_COND_V(image.is_null(), ERR_INVALID_DATA);
			image = image->duplicate();
			if (image->is_compressed()) {
				ERR_FAIL_COND_V(image->decompress() != OK, ERR_INVALID_DATA);
			}
			if (image->get_format() != Image::FORMAT_RGBH) {
				image->convert(Image::FORMAT_RGBH);
			}
			const Error err = _compress_image(image, p_compression);
			ERR_FAIL_COND_V(err != OK, err);
			new_mips.push_back(image);
		}
		variant["mips"] = new_mips;
		new_variants.push_back(variant);
	}
	variants = new_variants;
	compression = p_compression;
	emit_changed();
	return OK;
}

void ReflectionProbeData::clear() {
	variants.clear();
	emit_changed();
}

PackedInt32Array ReflectionProbeData::get_atlas_sizes() const {
	PackedInt32Array sizes;
	for (int i = 0; i < variants.size(); i++) {
		sizes.push_back(Dictionary(variants[i]).get("atlas_size", 0));
	}
	return sizes;
}

bool ReflectionProbeData::has_atlas_size(int p_size) const {
	return get_atlas_sizes().has(p_size);
}

static Dictionary _find_variant(const Array &p_variants, int p_atlas_size) {
	for (int i = 0; i < p_variants.size(); i++) {
		Dictionary variant = p_variants[i];
		if (p_atlas_size == 0 || int(variant.get("atlas_size", 0)) == p_atlas_size) {
			return variant;
		}
	}
	return Dictionary();
}

float ReflectionProbeData::get_light_reference(int p_atlas_size) const {
	return _find_variant(variants, p_atlas_size).get("light_reference", 0.0);
}

float ReflectionProbeData::get_exposure_normalization(int p_atlas_size) const {
	return _find_variant(variants, p_atlas_size).get("exposure", 1.0);
}

Array ReflectionProbeData::get_mips(int p_atlas_size) const {
	return _find_variant(variants, p_atlas_size).get("mips", Array());
}

int ReflectionProbeData::get_mip_count(int p_atlas_size) const {
	return get_mips(p_atlas_size).size();
}

int64_t ReflectionProbeData::get_data_size() const {
	int64_t size = 0;
	for (int v = 0; v < variants.size(); v++) {
		Array mips = Dictionary(variants[v]).get("mips", Array());
		for (int i = 0; i < mips.size(); i++) {
			Ref<Image> image = mips[i];
			if (image.is_valid()) {
				size += image->get_data().size();
			}
		}
	}
	return size;
}

bool ReflectionProbeData::is_empty() const {
	return variants.is_empty();
}

void ReflectionProbeData::set_variants(const Array &p_variants) {
	variants = p_variants;
	emit_changed();
}

Array ReflectionProbeData::get_variants() const {
	return variants;
}

void ReflectionProbeData::set_compression(Compression p_compression) {
	compression = p_compression;
}

ReflectionProbeData::Compression ReflectionProbeData::get_compression() const {
	return compression;
}

void ReflectionProbeData::set_settings_hash(int64_t p_hash) {
	settings_hash = p_hash;
}

int64_t ReflectionProbeData::get_settings_hash() const {
	return settings_hash;
}

void ReflectionProbeData::set_scene_hash(int64_t p_hash) {
	scene_hash = p_hash;
}

int64_t ReflectionProbeData::get_scene_hash() const {
	return scene_hash;
}

void ReflectionProbeData::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_variants", "variants"), &ReflectionProbeData::set_variants);
	ClassDB::bind_method(D_METHOD("get_variants"), &ReflectionProbeData::get_variants);
	ClassDB::bind_method(D_METHOD("set_compression", "compression"), &ReflectionProbeData::set_compression);
	ClassDB::bind_method(D_METHOD("get_compression"), &ReflectionProbeData::get_compression);
	ClassDB::bind_method(D_METHOD("set_settings_hash", "hash"), &ReflectionProbeData::set_settings_hash);
	ClassDB::bind_method(D_METHOD("get_settings_hash"), &ReflectionProbeData::get_settings_hash);
	ClassDB::bind_method(D_METHOD("set_scene_hash", "hash"), &ReflectionProbeData::set_scene_hash);
	ClassDB::bind_method(D_METHOD("get_scene_hash"), &ReflectionProbeData::get_scene_hash);
	ClassDB::bind_method(D_METHOD("add_capture", "capture", "compression"), &ReflectionProbeData::add_capture);
	ClassDB::bind_method(D_METHOD("recompress", "compression"), &ReflectionProbeData::recompress);
	ClassDB::bind_method(D_METHOD("clear"), &ReflectionProbeData::clear);
	ClassDB::bind_method(D_METHOD("get_atlas_sizes"), &ReflectionProbeData::get_atlas_sizes);
	ClassDB::bind_method(D_METHOD("has_atlas_size", "atlas_size"), &ReflectionProbeData::has_atlas_size);
	ClassDB::bind_method(D_METHOD("get_light_reference", "atlas_size"), &ReflectionProbeData::get_light_reference, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_exposure_normalization", "atlas_size"), &ReflectionProbeData::get_exposure_normalization, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_mips", "atlas_size"), &ReflectionProbeData::get_mips, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_mip_count", "atlas_size"), &ReflectionProbeData::get_mip_count, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("get_data_size"), &ReflectionProbeData::get_data_size);
	ClassDB::bind_method(D_METHOD("is_empty"), &ReflectionProbeData::is_empty);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "variants", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_variants", "get_variants");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "compression", PROPERTY_HINT_ENUM, "None,BC6H,ASTC HDR 6x6", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY), "set_compression", "get_compression");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "settings_hash", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_settings_hash", "get_settings_hash");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scene_hash", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_scene_hash", "get_scene_hash");

	BIND_ENUM_CONSTANT(COMPRESSION_NONE);
	BIND_ENUM_CONSTANT(COMPRESSION_BPTC);
	BIND_ENUM_CONSTANT(COMPRESSION_ASTC);
}
