/**************************************************************************/
/*  frame_debugger.cpp                                                    */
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

#include "frame_debugger.h"

#include "culling_view.h"
#include "frame_recorder.h"

#include "core/config/engine.h"
#include "core/debugger/engine_debugger.h"
#include "core/io/image.h"
#include "core/object/class_db.h"
#include "servers/rendering/rendering_device.h"

void FrameDebugger::initialize() {
	ERR_FAIL_COND(singleton != nullptr);
	memnew(FrameDebugger);
	Engine::get_singleton()->add_singleton(Engine::Singleton("FrameDebugger", singleton));
	EngineDebugger::register_message_capture("frame_debugger", EngineDebugger::Capture(nullptr, FrameDebugger::_parse_message));
}

void FrameDebugger::deinitialize() {
	if (singleton == nullptr) {
		return;
	}
	EngineDebugger::unregister_message_capture("frame_debugger");
	Engine::get_singleton()->remove_singleton("FrameDebugger");
	memdelete(singleton);
}

FrameDebugger::FrameDebugger() {
	singleton = this;
	recorder = memnew(FrameRecorder(this));
	RenderingDevice::set_observer(recorder);
}

FrameDebugger::~FrameDebugger() {
	RenderingDevice::set_observer(nullptr);
	memdelete(recorder);
	singleton = nullptr;
}

bool FrameDebugger::is_available() const {
	// Only the renderers that go through RenderingDevice (Forward+ and Mobile) can be recorded.
	return RenderingDevice::get_singleton() != nullptr;
}

bool FrameDebugger::is_capture_pending() const {
	return recorder->is_capture_requested();
}

void FrameDebugger::request_capture() {
	ERR_FAIL_COND_MSG(!is_available(), "The Frame Debugger needs the Forward+ or Mobile renderer. The Compatibility renderer is not supported yet.");
	recorder->request_capture();
}

void FrameDebugger::request_step_image(int p_step, int p_draw_limit) {
	ERR_FAIL_COND_MSG(!is_available(), "The Frame Debugger needs the Forward+ or Mobile renderer.");
	ERR_FAIL_COND(p_step < 0);
	recorder->request_image(p_step, p_draw_limit);
}

void FrameDebugger::_image_captured(int p_step, int p_draw_limit, const Vector<uint8_t> &p_png, const String &p_note) {
	if (image_requested_by_editor && EngineDebugger::is_active()) {
		image_requested_by_editor = false;
		Array message;
		message.push_back(p_step);
		message.push_back(p_draw_limit);
		message.push_back(p_png);
		message.push_back(p_note);
		EngineDebugger::get_singleton()->send_message("frame_debugger:image", message);
	}
	Ref<Image> image;
	if (!p_png.is_empty()) {
		image.instantiate();
		if (image->load_png_from_buffer(p_png) != OK) {
			image.unref();
		}
	}
	emit_signal(SNAME("step_image_ready"), p_step, p_draw_limit, image, p_note);
}

void FrameDebugger::_frame_captured(const Vector<uint8_t> &p_packed, int p_draw_calls, int p_passes) {
	if (requested_by_editor && EngineDebugger::is_active()) {
		requested_by_editor = false;
		Array message;
		message.push_back(p_packed);
		EngineDebugger::get_singleton()->send_message("frame_debugger:frame", message);
	}
	FrameCapture capture;
	if (FrameCapture::from_packed_bytes(p_packed, capture)) {
		emit_signal(SNAME("frame_captured"), capture.to_dictionary());
	}
}

Error FrameDebugger::_parse_message(void *p_user, const String &p_msg, const Array &p_args, bool &r_captured) {
	r_captured = true;
	FrameDebugger *self = singleton;
	ERR_FAIL_NULL_V(self, ERR_UNCONFIGURED);
	if (p_msg == "capture") {
		if (!self->is_available()) {
			Array message;
			message.push_back(String("The Frame Debugger needs the Forward+ or Mobile renderer."));
			EngineDebugger::get_singleton()->send_message("frame_debugger:unavailable", message);
			return OK;
		}
		self->requested_by_editor = true;
		self->recorder->request_capture();
		return OK;
	}
	if (p_msg == "image") {
		ERR_FAIL_COND_V(p_args.size() < 2, ERR_INVALID_PARAMETER);
		if (!self->is_available()) {
			return OK;
		}
		self->image_requested_by_editor = true;
		self->recorder->request_image(p_args[0], p_args[1]);
		return OK;
	}
	if (p_msg == "culling_set") {
		// Works with every renderer: the culling happens on the CPU before the renderer comes in.
		ERR_FAIL_COND_V(p_args.is_empty(), ERR_INVALID_PARAMETER);
		CullingView *view = CullingView::get_singleton();
		ERR_FAIL_NULL_V(view, ERR_UNCONFIGURED);
		view->apply_editor_config(p_args[0]);
		return OK;
	}
	r_captured = false;
	return ERR_SKIP;
}

void FrameDebugger::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_available"), &FrameDebugger::is_available);
	ClassDB::bind_method(D_METHOD("is_capture_pending"), &FrameDebugger::is_capture_pending);
	ClassDB::bind_method(D_METHOD("request_capture"), &FrameDebugger::request_capture);
	ClassDB::bind_method(D_METHOD("request_step_image", "step", "draw_limit"), &FrameDebugger::request_step_image, DEFVAL(-1));

	ADD_SIGNAL(MethodInfo("frame_captured", PropertyInfo(Variant::DICTIONARY, "frame")));
	ADD_SIGNAL(MethodInfo("step_image_ready", PropertyInfo(Variant::INT, "step"), PropertyInfo(Variant::INT, "draw_limit"), PropertyInfo(Variant::OBJECT, "image", PROPERTY_HINT_RESOURCE_TYPE, "Image"), PropertyInfo(Variant::STRING, "note")));
}
