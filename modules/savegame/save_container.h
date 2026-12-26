/**************************************************************************/
/*  save_container.h                                                      */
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

#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"

// The data stored in front of the payload of a save file. It can be read without reading the payload, which is how the
// slot list shows names, times and pictures without loading whole saves.
struct SaveContainerHeader {
	String display_name;
	int64_t saved_at = 0; // Unix time in seconds.
	double play_time = 0.0;
	int64_t version = 1; // Version of the game's save data, used for migrations.
	int64_t sequence = 0; // Grows with every write of the slot. Decides which of several leftover files is the newest.
	Dictionary metadata;
	Vector<uint8_t> thumbnail; // PNG data, may be empty.
};

struct SaveContainerLayout {
	uint8_t flags = 0;
	uint32_t header_size = 0;
	uint32_t stored_size = 0;
	uint32_t raw_size = 0;
	int64_t total_size = 0;
};

// The file format of Godot-Noa save games:
//
//   "GNSV", u8 container version, u8 flags, u16 reserved, u32 header size, u32 stored payload size,
//   u32 payload size when unpacked, header, payload, SHA-256 of everything before it.
//
// The header and the payload are Godot Variants encoded without objects. Reading never creates an object or runs a
// script: objects are refused when writing and when reading, and the check sum has to match before anything is decoded.
class SaveContainer {
public:
	enum {
		FLAG_COMPRESSED = 1,
		FIXED_SIZE = 20,
		DIGEST_SIZE = 32,
		MAX_HEADER_SIZE = 1 << 20,
		MAX_THUMBNAIL_SIZE = 512 * 1024,
		HARD_MAX_PAYLOAD = 1 << 30,
		MAX_DEPTH = 256,
	};

	// Fails when the value contains something that cannot be saved safely (objects, callables, signals, RIDs) or is nested too deeply.
	static Error validate_variant(const Variant &p_value, String &r_problem);

	static Error encode_payload(const Dictionary &p_data, int64_t p_max_size, Vector<uint8_t> &r_raw, String &r_message);
	static Error decode_payload(const Vector<uint8_t> &p_raw, Dictionary &r_data, String &r_message);

	static Error build(const SaveContainerHeader &p_header, const Vector<uint8_t> &p_raw, bool p_compress, Vector<uint8_t> &r_file, String &r_message);

	static Error parse_layout(const uint8_t *p_fixed, int64_t p_available, SaveContainerLayout &r_layout, String &r_message);
	static Error parse_header(const uint8_t *p_data, uint32_t p_size, SaveContainerHeader &r_header, String &r_message);
	// Checks everything including the check sum and returns the unpacked payload. p_max_payload limits the memory a damaged or hostile file can claim.
	static Error parse_file(const Vector<uint8_t> &p_file, int64_t p_max_payload, SaveContainerHeader &r_header, Vector<uint8_t> &r_raw, String &r_message);
};
