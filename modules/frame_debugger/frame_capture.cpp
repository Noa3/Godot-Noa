/**************************************************************************/
/*  frame_capture.cpp                                                     */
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

#include "frame_capture.h"

#include "core/io/marshalls.h"

int FrameCapture::intern(const String &p_string) {
	HashMap<String, int>::Iterator it = string_lookup.find(p_string);
	if (it) {
		return it->value;
	}
	const int index = strings.size();
	strings.push_back(p_string);
	string_lookup[p_string] = index;
	return index;
}

String FrameCapture::get_string(int p_index) const {
	if (p_index < 0 || p_index >= strings.size()) {
		return String();
	}
	return strings[p_index];
}

int FrameCapture::get_draw_call_count() const {
	int count = 0;
	for (const Step &step : steps) {
		count += step.draws.size();
	}
	return count;
}

uint64_t FrameCapture::get_primitive_count() const {
	uint64_t count = 0;
	for (const Step &step : steps) {
		for (const Draw &draw : step.draws) {
			count += draw.primitives;
		}
	}
	return count;
}

int FrameCapture::get_pass_count() const {
	int count = 0;
	for (const Step &step : steps) {
		if (step.kind == STEP_DRAW_LIST) {
			count++;
		}
	}
	return count;
}

int FrameCapture::get_dispatch_count() const {
	int count = 0;
	for (const Step &step : steps) {
		count += step.dispatches.size();
	}
	return count;
}

Dictionary FrameCapture::to_dictionary() const {
	Dictionary result;
	PackedStringArray strings_array;
	for (const String &s : strings) {
		strings_array.push_back(s);
	}
	result["strings"] = strings_array;
	result["renderer"] = renderer;
	result["frame_index"] = (int64_t)frame_index;

	Array steps_array;
	for (const Step &step : steps) {
		Dictionary s;
		s["kind"] = (int)step.kind;
		s["label"] = step.label;
		s["target"] = step.target;
		s["width"] = step.width;
		s["height"] = step.height;
		s["has_color"] = step.has_color;
		s["has_depth"] = step.has_depth;
		s["multisampled"] = step.multisampled;

		PackedInt64Array draws;
		draws.resize(step.draws.size() * DRAW_STRIDE);
		int64_t *w = draws.ptrw();
		for (int i = 0; i < step.draws.size(); i++) {
			const Draw &d = step.draws[i];
			w[i * DRAW_STRIDE + 0] = d.shader;
			w[i * DRAW_STRIDE + 1] = d.vertex_count;
			w[i * DRAW_STRIDE + 2] = d.index_count;
			w[i * DRAW_STRIDE + 3] = d.instances;
			w[i * DRAW_STRIDE + 4] = (int64_t)d.primitives;
			w[i * DRAW_STRIDE + 5] = d.break_flags;
			w[i * DRAW_STRIDE + 6] = d.set_mask;
			w[i * DRAW_STRIDE + 7] = d.indexed ? 1 : 0;
		}
		s["draws"] = draws;

		PackedInt64Array dispatches;
		dispatches.resize(step.dispatches.size() * DISPATCH_STRIDE);
		int64_t *dw = dispatches.ptrw();
		for (int i = 0; i < step.dispatches.size(); i++) {
			const Dispatch &d = step.dispatches[i];
			dw[i * DISPATCH_STRIDE + 0] = d.shader;
			dw[i * DISPATCH_STRIDE + 1] = d.groups[0];
			dw[i * DISPATCH_STRIDE + 2] = d.groups[1];
			dw[i * DISPATCH_STRIDE + 3] = d.groups[2];
		}
		s["dispatches"] = dispatches;
		steps_array.push_back(s);
	}
	result["steps"] = steps_array;
	return result;
}

bool FrameCapture::from_dictionary(const Dictionary &p_dict, FrameCapture &r_capture) {
	r_capture = FrameCapture();
	if (!p_dict.has("strings") || !p_dict.has("steps")) {
		return false;
	}
	const PackedStringArray strings_array = p_dict["strings"];
	for (const String &s : strings_array) {
		r_capture.strings.push_back(s);
	}
	r_capture.renderer = p_dict.get("renderer", String());
	r_capture.frame_index = (int64_t)p_dict.get("frame_index", 0);

	const Array steps_array = p_dict["steps"];
	for (int i = 0; i < steps_array.size(); i++) {
		const Dictionary s = steps_array[i];
		Step step;
		step.kind = (StepKind)(int)s.get("kind", 0);
		step.label = s.get("label", -1);
		step.target = s.get("target", -1);
		step.width = s.get("width", 0);
		step.height = s.get("height", 0);
		step.has_color = s.get("has_color", false);
		step.has_depth = s.get("has_depth", false);
		step.multisampled = s.get("multisampled", false);

		const PackedInt64Array draws = s.get("draws", PackedInt64Array());
		ERR_FAIL_COND_V(draws.size() % DRAW_STRIDE != 0, false);
		step.draws.resize(draws.size() / DRAW_STRIDE);
		for (int j = 0; j < step.draws.size(); j++) {
			Draw &d = step.draws.write[j];
			const int64_t *r = draws.ptr() + j * DRAW_STRIDE;
			d.shader = (int)r[0];
			d.vertex_count = (uint32_t)r[1];
			d.index_count = (uint32_t)r[2];
			d.instances = (uint32_t)r[3];
			d.primitives = (uint64_t)r[4];
			d.break_flags = (uint32_t)r[5];
			d.set_mask = (uint32_t)r[6];
			d.indexed = r[7] != 0;
		}

		const PackedInt64Array dispatches = s.get("dispatches", PackedInt64Array());
		ERR_FAIL_COND_V(dispatches.size() % DISPATCH_STRIDE != 0, false);
		step.dispatches.resize(dispatches.size() / DISPATCH_STRIDE);
		for (int j = 0; j < step.dispatches.size(); j++) {
			Dispatch &d = step.dispatches.write[j];
			const int64_t *r = dispatches.ptr() + j * DISPATCH_STRIDE;
			d.shader = (int)r[0];
			d.groups[0] = (uint32_t)r[1];
			d.groups[1] = (uint32_t)r[2];
			d.groups[2] = (uint32_t)r[3];
		}
		r_capture.steps.push_back(step);
	}
	return true;
}

Vector<uint8_t> FrameCapture::to_packed_bytes() const {
	const Dictionary dict = to_dictionary();
	int len = 0;
	Error err = encode_variant(dict, nullptr, len, false);
	ERR_FAIL_COND_V(err != OK, Vector<uint8_t>());
	Vector<uint8_t> raw;
	raw.resize(len);
	err = encode_variant(dict, raw.ptrw(), len, false);
	ERR_FAIL_COND_V(err != OK, Vector<uint8_t>());

	// The first four bytes hold the size of the raw data, so the editor knows how much room to make.
	Vector<uint8_t> packed;
	packed.resize(4 + Compression::get_max_compressed_buffer_size(len, Compression::MODE_DEFLATE));
	uint8_t *w = packed.ptrw();
	encode_uint32((uint32_t)len, w);
	const int compressed = Compression::compress(w + 4, raw.ptr(), len, Compression::MODE_DEFLATE);
	ERR_FAIL_COND_V(compressed < 0, Vector<uint8_t>());
	packed.resize(4 + compressed);
	return packed;
}

bool FrameCapture::from_packed_bytes(const Vector<uint8_t> &p_bytes, FrameCapture &r_capture) {
	ERR_FAIL_COND_V(p_bytes.size() < 4, false);
	const uint32_t raw_size = decode_uint32(p_bytes.ptr());
	ERR_FAIL_COND_V(raw_size == 0 || raw_size > (256u << 20), false);
	Vector<uint8_t> raw;
	raw.resize(raw_size);
	const int got = Compression::decompress(raw.ptrw(), raw_size, p_bytes.ptr() + 4, p_bytes.size() - 4, Compression::MODE_DEFLATE);
	ERR_FAIL_COND_V(got != (int)raw_size, false);
	Variant v;
	const Error err = decode_variant(v, raw.ptr(), raw_size, nullptr, false);
	ERR_FAIL_COND_V(err != OK || v.get_type() != Variant::DICTIONARY, false);
	return from_dictionary(v, r_capture);
}
