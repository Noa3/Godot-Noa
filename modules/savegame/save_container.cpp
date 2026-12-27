/**************************************************************************/
/*  save_container.cpp                                                    */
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

#include "save_container.h"

#include "core/crypto/crypto_core.h"
#include "core/io/compression.h"
#include "core/io/marshalls.h"
#include "core/variant/array.h"

static const uint8_t MAGIC[4] = { 'G', 'N', 'S', 'V' };
static const uint8_t CONTAINER_VERSION = 1;

static bool _validate(const Variant &p_value, int p_depth, String &r_problem, String &r_path) {
	if (p_depth > SaveContainer::MAX_DEPTH) {
		r_problem = "nested too deeply (or contains itself)";
		return false;
	}
	switch (p_value.get_type()) {
		case Variant::OBJECT: {
			r_problem = "an Object (objects are never saved)";
			return false;
		}
		case Variant::CALLABLE: {
			r_problem = "a Callable";
			return false;
		}
		case Variant::SIGNAL: {
			r_problem = "a Signal";
			return false;
		}
		case Variant::RID: {
			r_problem = "a RID (it is only valid in the running game)";
			return false;
		}
		case Variant::DICTIONARY: {
			const Dictionary d = p_value;
			if ((d.is_typed_key() && d.get_typed_key_builtin() == Variant::OBJECT) || (d.is_typed_value() && d.get_typed_value_builtin() == Variant::OBJECT)) {
				r_problem = "a Dictionary typed with Objects";
				return false;
			}
			const Array keys = d.keys();
			for (int i = 0; i < keys.size(); i++) {
				if (!_validate(keys[i], p_depth + 1, r_problem, r_path)) {
					r_path = "[key " + String(keys[i]) + "]" + r_path;
					return false;
				}
				if (!_validate(d[keys[i]], p_depth + 1, r_problem, r_path)) {
					r_path = "[" + String(keys[i]) + "]" + r_path;
					return false;
				}
			}
			return true;
		}
		case Variant::ARRAY: {
			const Array a = p_value;
			if (a.is_typed() && a.get_typed_builtin() == Variant::OBJECT) {
				r_problem = "an Array typed with Objects";
				return false;
			}
			for (int i = 0; i < a.size(); i++) {
				if (!_validate(a[i], p_depth + 1, r_problem, r_path)) {
					r_path = "[" + itos(i) + "]" + r_path;
					return false;
				}
			}
			return true;
		}
		default:
			return true;
	}
}

Error SaveContainer::validate_variant(const Variant &p_value, String &r_problem) {
	String problem;
	String path;
	if (_validate(p_value, 0, problem, path)) {
		return OK;
	}
	r_problem = "The save data contains " + problem + (path.is_empty() ? String() : " at " + path) + ".";
	return ERR_INVALID_DATA;
}

Error SaveContainer::encode_payload(const Dictionary &p_data, int64_t p_max_size, Vector<uint8_t> &r_raw, String &r_message) {
	const Variant value = p_data;
	Error err = validate_variant(value, r_message);
	if (err != OK) {
		return err;
	}
	int len = 0;
	err = encode_variant(value, nullptr, len, false);
	if (err != OK || len <= 0) {
		r_message = "The save data could not be encoded.";
		return err != OK ? err : ERR_INVALID_DATA;
	}
	if (len > p_max_size || len > HARD_MAX_PAYLOAD) {
		r_message = vformat("The save data is %d bytes, more than the allowed %d bytes on this platform.", len, p_max_size);
		return ERR_OUT_OF_MEMORY;
	}
	r_raw.resize(len);
	err = encode_variant(value, r_raw.ptrw(), len, false);
	if (err != OK) {
		r_message = "The save data could not be encoded.";
		return err;
	}
	return OK;
}

Error SaveContainer::decode_payload(const Vector<uint8_t> &p_raw, Dictionary &r_data, String &r_message) {
	Variant value;
	int used = 0;
	// Objects are never allowed. A forged "object by id" entry still decodes, to an inert placeholder, so the result is checked too.
	Error err = decode_variant(value, p_raw.ptr(), p_raw.size(), &used, false);
	if (err != OK || used != p_raw.size() || value.get_type() != Variant::DICTIONARY) {
		r_message = "The save data inside the file is damaged.";
		return ERR_FILE_CORRUPT;
	}
	String problem;
	if (validate_variant(value, problem) != OK) {
		r_message = "The save file is refused: " + problem;
		return ERR_FILE_CORRUPT;
	}
	r_data = value;
	return OK;
}

Error SaveContainer::build(const SaveContainerHeader &p_header, const Vector<uint8_t> &p_raw, bool p_compress, Vector<uint8_t> &r_file, String &r_message) {
	if (p_header.thumbnail.size() > MAX_THUMBNAIL_SIZE) {
		r_message = "The thumbnail is too large.";
		return ERR_PARAMETER_RANGE_ERROR;
	}

	Dictionary h;
	h["name"] = p_header.display_name;
	h["time"] = p_header.saved_at;
	h["play"] = p_header.play_time;
	h["ver"] = p_header.version;
	h["seq"] = p_header.sequence;
	h["meta"] = p_header.metadata;
	h["thumb"] = p_header.thumbnail;

	String problem;
	if (validate_variant(h, problem) != OK) {
		r_message = "The slot information is refused: " + problem;
		return ERR_INVALID_DATA;
	}
	int header_len = 0;
	Error err = encode_variant(Variant(h), nullptr, header_len, false);
	if (err != OK || header_len <= 0 || header_len > MAX_HEADER_SIZE) {
		r_message = "The slot information (name, metadata, thumbnail) is too large.";
		return ERR_PARAMETER_RANGE_ERROR;
	}
	Vector<uint8_t> header_bytes;
	header_bytes.resize(header_len);
	err = encode_variant(Variant(h), header_bytes.ptrw(), header_len, false);
	if (err != OK) {
		r_message = "The slot information could not be encoded.";
		return err;
	}

	const uint8_t *stored_ptr = p_raw.ptr();
	int64_t stored_size = p_raw.size();
	uint8_t flags = 0;
	Vector<uint8_t> packed;
	if (p_compress && p_raw.size() >= 256) {
		packed.resize(Compression::get_max_compressed_buffer_size(p_raw.size(), Compression::MODE_ZSTD));
		const int64_t n = Compression::compress_zstd(packed.ptrw(), p_raw.ptr(), p_raw.size(), 3);
		if (n > 0 && n < p_raw.size()) {
			packed.resize(n);
			stored_ptr = packed.ptr();
			stored_size = n;
			flags |= FLAG_COMPRESSED;
		}
	}

	const int64_t total = FIXED_SIZE + (int64_t)header_len + stored_size + DIGEST_SIZE;
	r_file.resize(total);
	uint8_t *w = r_file.ptrw();
	memcpy(w, MAGIC, 4);
	w[4] = CONTAINER_VERSION;
	w[5] = flags;
	w[6] = 0;
	w[7] = 0;
	encode_uint32((uint32_t)header_len, w + 8);
	encode_uint32((uint32_t)stored_size, w + 12);
	encode_uint32((uint32_t)p_raw.size(), w + 16);
	memcpy(w + FIXED_SIZE, header_bytes.ptr(), header_len);
	if (stored_size > 0) {
		memcpy(w + FIXED_SIZE + header_len, stored_ptr, stored_size);
	}
	const int64_t digest_at = total - DIGEST_SIZE;
	CryptoCore::sha256(w, digest_at, w + digest_at);
	return OK;
}

Error SaveContainer::parse_layout(const uint8_t *p_fixed, int64_t p_available, SaveContainerLayout &r_layout, String &r_message) {
	if (p_available < FIXED_SIZE + DIGEST_SIZE) {
		r_message = "The file is too short to be a save file.";
		return ERR_FILE_CORRUPT;
	}
	if (memcmp(p_fixed, MAGIC, 4) != 0) {
		r_message = "The file is not a save file of this kind.";
		return ERR_FILE_UNRECOGNIZED;
	}
	if (p_fixed[4] != CONTAINER_VERSION) {
		r_message = "The file was written by a newer version of the save system.";
		return ERR_FILE_UNRECOGNIZED;
	}
	r_layout.flags = p_fixed[5];
	r_layout.header_size = decode_uint32(p_fixed + 8);
	r_layout.stored_size = decode_uint32(p_fixed + 12);
	r_layout.raw_size = decode_uint32(p_fixed + 16);
	if ((r_layout.flags & ~FLAG_COMPRESSED) != 0 || r_layout.header_size == 0 || r_layout.header_size > MAX_HEADER_SIZE || r_layout.raw_size > HARD_MAX_PAYLOAD) {
		r_message = "The save file header is damaged.";
		return ERR_FILE_CORRUPT;
	}
	if (!(r_layout.flags & FLAG_COMPRESSED) && r_layout.stored_size != r_layout.raw_size) {
		r_message = "The save file header is damaged.";
		return ERR_FILE_CORRUPT;
	}
	r_layout.total_size = FIXED_SIZE + (int64_t)r_layout.header_size + (int64_t)r_layout.stored_size + DIGEST_SIZE;
	return OK;
}

Error SaveContainer::parse_header(const uint8_t *p_data, uint32_t p_size, SaveContainerHeader &r_header, String &r_message) {
	Variant value;
	int used = 0;
	Error err = decode_variant(value, p_data, (int)p_size, &used, false);
	String problem;
	if (err != OK || value.get_type() != Variant::DICTIONARY || validate_variant(value, problem) != OK) {
		r_message = "The slot information of the save file is damaged.";
		return ERR_FILE_CORRUPT;
	}
	const Dictionary h = value;
	const Variant name = h.get("name", String());
	const Variant time = h.get("time", 0);
	const Variant play = h.get("play", 0.0);
	const Variant ver = h.get("ver", 1);
	const Variant seq = h.get("seq", 0);
	const Variant meta = h.get("meta", Dictionary());
	const Variant thumb = h.get("thumb", Vector<uint8_t>());
	if (name.get_type() != Variant::STRING || time.get_type() != Variant::INT || (play.get_type() != Variant::FLOAT && play.get_type() != Variant::INT) ||
			ver.get_type() != Variant::INT || seq.get_type() != Variant::INT || meta.get_type() != Variant::DICTIONARY || thumb.get_type() != Variant::PACKED_BYTE_ARRAY) {
		r_message = "The slot information of the save file is damaged.";
		return ERR_FILE_CORRUPT;
	}
	r_header.display_name = name;
	r_header.saved_at = time;
	r_header.play_time = play;
	r_header.version = ver;
	r_header.sequence = seq;
	r_header.metadata = meta;
	r_header.thumbnail = thumb;
	if (r_header.thumbnail.size() > MAX_THUMBNAIL_SIZE || r_header.version < 0 || r_header.sequence < 0) {
		r_message = "The slot information of the save file is damaged.";
		return ERR_FILE_CORRUPT;
	}
	return OK;
}

Error SaveContainer::parse_file(const Vector<uint8_t> &p_file, int64_t p_max_payload, SaveContainerHeader &r_header, Vector<uint8_t> &r_raw, String &r_message) {
	SaveContainerLayout layout;
	Error err = parse_layout(p_file.ptr(), p_file.size(), layout, r_message);
	if (err != OK) {
		return err;
	}
	if (p_file.size() != layout.total_size) {
		r_message = p_file.size() < layout.total_size ? "The save file is cut off (it was not written completely)." : "The save file has unexpected data at its end.";
		return ERR_FILE_CORRUPT;
	}
	if ((int64_t)layout.raw_size > p_max_payload) {
		r_message = "The save data is larger than the allowed size on this platform.";
		return ERR_OUT_OF_MEMORY;
	}
	const uint8_t *r = p_file.ptr();
	const int64_t digest_at = layout.total_size - DIGEST_SIZE;
	uint8_t digest[DIGEST_SIZE];
	CryptoCore::sha256(r, digest_at, digest);
	if (memcmp(digest, r + digest_at, DIGEST_SIZE) != 0) {
		r_message = "The save file is damaged (the check sum does not match).";
		return ERR_FILE_CORRUPT;
	}
	err = parse_header(r + FIXED_SIZE, layout.header_size, r_header, r_message);
	if (err != OK) {
		return err;
	}
	const uint8_t *payload = r + FIXED_SIZE + layout.header_size;
	if (layout.flags & FLAG_COMPRESSED) {
		r_raw.resize(layout.raw_size);
		const int64_t n = Compression::decompress(r_raw.ptrw(), layout.raw_size, payload, layout.stored_size, Compression::MODE_ZSTD);
		if (n != (int64_t)layout.raw_size) {
			r_message = "The save data could not be unpacked.";
			return ERR_FILE_CORRUPT;
		}
	} else {
		r_raw.resize(layout.raw_size);
		if (layout.raw_size > 0) {
			memcpy(r_raw.ptrw(), payload, layout.raw_size);
		}
	}
	return OK;
}
