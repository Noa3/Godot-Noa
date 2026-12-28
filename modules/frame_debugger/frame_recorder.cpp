/**************************************************************************/
/*  frame_recorder.cpp                                                    */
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

#include "frame_recorder.h"

#include "frame_debugger.h"
#include "frame_preview.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "servers/rendering/rendering_device.h"

String FrameRecorder::_get_label_path() const {
	String path;
	for (int i = 0; i < labels.size(); i++) {
		if (i > 0) {
			path += " / ";
		}
		path += labels[i];
	}
	return path;
}

int FrameRecorder::_get_shader_name(RenderingDevice *p_rd, RID p_shader) {
	HashMap<RID, int>::Iterator it = shader_names.find(p_shader);
	if (it) {
		return it->value;
	}
	String name = p_rd->get_shader_debug_name(p_shader);
	if (name.is_empty()) {
		name = vformat("Shader %d", (int64_t)p_shader.get_id());
	}
	const int index = capture.intern(name);
	shader_names[p_shader] = index;
	return index;
}

void FrameRecorder::_begin_step(FrameCapture::StepKind p_kind) {
	FrameCapture::Step step;
	step.kind = p_kind;
	const String path = _get_label_path();
	step.label = capture.intern(path.is_empty() ? String("(no label)") : path);
	capture.steps.push_back(step);
	current_step = capture.steps.size() - 1;
	previous = State();
	subpass = 0;
}

void FrameRecorder::request_image(int p_step, int p_draw_limit) {
	MutexLock lock(image_mutex);
	image_requested = true;
	requested_step = p_step;
	requested_limit = p_draw_limit;
}

bool FrameRecorder::frame_begin() {
	image_mode = false;
	if (!capture_requested.is_set()) {
		MutexLock lock(image_mutex);
		if (!image_requested) {
			return false;
		}
		image_requested = false;
		image_mode = true;
		image_done = false;
		target_step = requested_step;
		target_limit = requested_limit;
	} else {
		capture_requested.clear();
	}
	capture = FrameCapture();
	labels.clear();
	shader_names.clear();
	current_step = -1;
	previous = State();
	push_hash = 0;
	return true;
}

void FrameRecorder::frame_end(RenderingDevice *p_rd) {
	if (image_mode) {
		if (!image_done) {
			_deliver_image(Vector<uint8_t>(), "This frame has no such pass or draw call any more. Capture the frame again.");
		}
		image_mode = false;
		capture = FrameCapture();
		labels.clear();
		shader_names.clear();
		current_step = -1;
		return;
	}
	capture.renderer = vformat("%s, %s", p_rd->get_device_api_name(), p_rd->get_device_name());
	capture.frame_index = Engine::get_singleton()->get_frames_drawn();
	const Vector<uint8_t> packed = capture.to_packed_bytes();
	const int draw_calls = capture.get_draw_call_count();
	const int passes = capture.get_pass_count();
	capture = FrameCapture();
	labels.clear();
	shader_names.clear();
	current_step = -1;
	// Hand the result to the main thread.
	callable_mp(debugger, &FrameDebugger::_frame_captured).call_deferred(packed, draw_calls, passes);
}

void FrameRecorder::label_begin(const Span<char> &p_label) {
	labels.push_back(String::utf8(p_label.ptr(), p_label.size()));
}

void FrameRecorder::label_end() {
	if (!labels.is_empty()) {
		labels.remove_at(labels.size() - 1);
	}
}

void FrameRecorder::draw_list_begin(RenderingDevice *p_rd, const DrawListInfo &p_info) {
	_begin_step(FrameCapture::STEP_DRAW_LIST);
	FrameCapture::Step &step = capture.steps.write[current_step];
	step.width = p_info.region.size.x;
	step.height = p_info.region.size.y;

	String color_format;
	String depth_format;
	for (const Attachment &attachment : p_info.attachments) {
		String format_name = attachment.format_name;
		format_name = format_name.trim_prefix("DATA_FORMAT_");
		if (attachment.is_color && color_format.is_empty()) {
			color_format = format_name;
			step.has_color = true;
			if (attachment.samples != RenderingDeviceCommons::TEXTURE_SAMPLES_1) {
				step.multisampled = true;
			}
		} else if (attachment.is_depth_stencil && depth_format.is_empty()) {
			depth_format = format_name;
			step.has_depth = true;
		}
	}
	String target = vformat("%dx%d", step.width, step.height);
	if (!color_format.is_empty()) {
		target += " " + color_format;
	} else if (p_info.attachments.is_empty()) {
		target += " " + String("Screen");
	}
	if (!depth_format.is_empty()) {
		target += " + " + depth_format;
	}
	if (step.multisampled) {
		target += " (MSAA)";
	}
	step.target = capture.intern(target);
	list_first_step = current_step;
	list_attachments = p_info.attachments;

	scissor = p_info.region;
	viewport = p_info.region;
	push_hash = 0;
}

void FrameRecorder::draw_list_next_subpass() {
	if (current_step < 0) {
		return;
	}
	const FrameCapture::Step source = capture.steps[current_step];
	subpass++;
	FrameCapture::Step step;
	step.kind = FrameCapture::STEP_DRAW_LIST;
	step.label = capture.intern(vformat("%s (subpass %d)", capture.get_string(source.label), subpass + 1));
	step.target = source.target;
	step.width = source.width;
	step.height = source.height;
	step.has_color = source.has_color;
	step.has_depth = source.has_depth;
	step.multisampled = source.multisampled;
	capture.steps.push_back(step);
	current_step = capture.steps.size() - 1;
	previous = State();
}

void FrameRecorder::draw_list_set_push_constant(const void *p_data, uint32_t p_size) {
	push_hash = hash_murmur3_buffer(p_data, p_size);
}

void FrameRecorder::draw_list_set_scissor(const Rect2i &p_rect) {
	scissor = p_rect;
}

void FrameRecorder::draw_list_set_viewport(const Rect2i &p_rect) {
	viewport = p_rect;
}

bool FrameRecorder::draw_list_draw(RenderingDevice *p_rd, const DrawInfo &p_info) {
	if (current_step < 0) {
		return true;
	}
	if (image_mode && !image_done && list_first_step >= 0 && list_first_step <= target_step) {
		// Leave out everything that comes after the requested step, so the picture shows the state right after it.
		if (current_step > target_step) {
			return false;
		}
		if (current_step == target_step && target_limit >= 0 && capture.steps[current_step].draws.size() >= target_limit) {
			return false;
		}
	}
	FrameCapture::Draw draw;
	draw.shader = _get_shader_name(p_rd, p_info.shader);
	draw.vertex_count = p_info.vertex_count;
	draw.index_count = p_info.index_count;
	draw.instances = p_info.instances;
	draw.indexed = p_info.indexed;
	const uint64_t elements = p_info.indexed ? p_info.index_count : p_info.vertex_count;
	draw.primitives = (elements / MAX(p_info.primitive_divisor, 1u)) * (uint64_t)p_info.instances;

	uint32_t flags = 0;
	uint32_t set_mask = 0;
	if (!previous.valid) {
		flags |= FrameCapture::BREAK_FIRST_IN_PASS;
	} else {
		if (p_info.shader != previous.shader) {
			flags |= FrameCapture::BREAK_SHADER;
		} else if (p_info.pipeline != previous.pipeline) {
			flags |= FrameCapture::BREAK_PIPELINE_STATE;
		}
		for (uint32_t i = 0; i < MAX_SETS; i++) {
			if (p_info.sets[i] != previous.sets[i]) {
				set_mask |= 1u << i;
			}
		}
		if (p_info.vertex_array != previous.vertex_array) {
			flags |= FrameCapture::BREAK_VERTEX_ARRAY;
		}
		if (p_info.index_array != previous.index_array) {
			flags |= FrameCapture::BREAK_INDEX_ARRAY;
		}
		if (push_hash != previous.push_hash) {
			flags |= FrameCapture::BREAK_PUSH_CONSTANT;
		}
		if (scissor != previous.scissor) {
			flags |= FrameCapture::BREAK_SCISSOR;
		}
		if (p_info.viewport != previous.viewport) {
			flags |= FrameCapture::BREAK_VIEWPORT;
		}
	}
	if (p_info.indirect) {
		flags |= FrameCapture::BREAK_INDIRECT;
	}
	draw.break_flags = flags;
	draw.set_mask = set_mask;
	capture.steps.write[current_step].draws.push_back(draw);

	previous.valid = true;
	previous.pipeline = p_info.pipeline;
	previous.shader = p_info.shader;
	previous.vertex_array = p_info.vertex_array;
	previous.index_array = p_info.index_array;
	for (uint32_t i = 0; i < MAX_SETS; i++) {
		previous.sets[i] = p_info.sets[i];
	}
	previous.push_hash = push_hash;
	previous.scissor = scissor;
	previous.viewport = p_info.viewport;
	return true;
}

void FrameRecorder::draw_list_end(RenderingDevice *p_rd) {
	if (image_mode && !image_done && list_first_step >= 0 && list_first_step <= target_step && target_step <= current_step) {
		_read_image(p_rd);
		image_done = true;
	}
	current_step = -1;
	list_first_step = -1;
}

void FrameRecorder::_read_image(RenderingDevice *p_rd) {
	const Attachment *chosen = nullptr;
	for (const Attachment &attachment : list_attachments) {
		if (attachment.is_color) {
			chosen = &attachment;
			break;
		}
	}
	if (chosen == nullptr) {
		for (const Attachment &attachment : list_attachments) {
			if (attachment.is_depth_stencil) {
				chosen = &attachment;
				break;
			}
		}
	}
	if (chosen == nullptr) {
		_deliver_image(Vector<uint8_t>(), "This pass draws to the window itself. Its picture is the last one you can see in the game.");
		return;
	}
	if (chosen->samples != RenderingDeviceCommons::TEXTURE_SAMPLES_1) {
		_deliver_image(Vector<uint8_t>(), "This pass renders into a multisampled target (MSAA), which cannot be read back. Turn MSAA off to see it.");
		return;
	}
	const Vector<uint8_t> data = p_rd->texture_get_data(chosen->texture, 0);
	if (data.is_empty()) {
		_deliver_image(Vector<uint8_t>(), "The render target could not be read back.");
		return;
	}
	String error;
	Ref<Image> image = FramePreview::create(chosen->format, chosen->width, chosen->height, data, chosen->format_name, error);
	if (image.is_null()) {
		_deliver_image(Vector<uint8_t>(), error);
		return;
	}
	const int max_width = 960;
	if (image->get_width() > max_width) {
		image->resize(max_width, image->get_height() * max_width / image->get_width(), Image::INTERPOLATE_BILINEAR);
	}
	const String kind = chosen->is_depth_stencil ? "Depth" : "Color";
	_deliver_image(image->save_png_to_buffer(), vformat("%s target %s, %dx%d", kind, String(chosen->format_name), chosen->width, chosen->height));
}

void FrameRecorder::_deliver_image(const Vector<uint8_t> &p_png, const String &p_note) {
	callable_mp(debugger, &FrameDebugger::_image_captured).call_deferred(target_step, target_limit, p_png, p_note);
}

void FrameRecorder::compute_list_begin() {
	_begin_step(FrameCapture::STEP_COMPUTE);
}

void FrameRecorder::compute_list_dispatch(RenderingDevice *p_rd, const ComputeInfo &p_info) {
	if (current_step < 0) {
		return;
	}
	FrameCapture::Dispatch dispatch;
	dispatch.shader = _get_shader_name(p_rd, p_info.shader);
	dispatch.groups[0] = p_info.groups[0];
	dispatch.groups[1] = p_info.groups[1];
	dispatch.groups[2] = p_info.groups[2];
	capture.steps.write[current_step].dispatches.push_back(dispatch);
}

void FrameRecorder::compute_list_end() {
	current_step = -1;
}
