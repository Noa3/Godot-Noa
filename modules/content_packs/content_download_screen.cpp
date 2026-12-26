/**************************************************************************/
/*  content_download_screen.cpp                                           */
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

#include "content_download_screen.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_server.h"
#include "scene/gui/box_container.h"
#include "scene/gui/label.h"
#include "scene/gui/progress_bar.h"

void ContentDownloadScreen::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_anchors_and_offsets_preset(PRESET_FULL_RECT);
			VBoxContainer *box = memnew(VBoxContainer);
			box->set_anchors_and_offsets_preset(PRESET_CENTER);
			box->set_alignment(BoxContainer::ALIGNMENT_CENTER);
			box->set_custom_minimum_size(Size2(420, 0));
			add_child(box, false, INTERNAL_MODE_FRONT);
			label = memnew(Label);
			label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
			box->add_child(label);
			bar = memnew(ProgressBar);
			bar->set_max(1.0);
			bar->set_step(0.001);
			box->add_child(bar);
			if (auto_start && !Engine::get_singleton()->is_editor_hint()) {
				start();
			}
		} break;
		case NOTIFICATION_PROCESS: {
			_refresh_text();
		} break;
	}
}

void ContentDownloadScreen::_refresh_text() {
	if (!label || !bar) {
		return;
	}
	if (op.is_valid() && !op->is_done()) {
		bar->set_value(op->get_progress());
		switch (step) {
			case STEP_CHECK:
				label->set_text(RTR("Looking for new content..."));
				break;
			case STEP_UPDATE:
				label->set_text(vformat(RTR("Downloading new content (%s)..."), String::humanize_size(int64_t(op->get_info().get("download_bytes", 0)))));
				break;
			default:
				label->set_text(RTR("Downloading content..."));
				break;
		}
	}
}

void ContentDownloadScreen::start() {
	ERR_FAIL_NULL(ContentPacks::get_singleton());
	if (is_running()) {
		return;
	}
	set_process(true);
	key_index = 0;
	step = STEP_CHECK;
	op = ContentPacks::get_singleton()->check_catalog_update();
	op->connect(SNAME("completed"), callable_mp(this, &ContentDownloadScreen::_on_check));
	if (bar) {
		bar->set_value(0);
	}
	_refresh_text();
}

void ContentDownloadScreen::_on_check(const Ref<ContentOperation> &p_op) {
	// Not reachable (offline, no address): the game goes on with what it has.
	if (p_op->succeeded() && apply_updates && bool(Dictionary(p_op->get_result()).get("available", false))) {
		step = STEP_UPDATE;
		op = ContentPacks::get_singleton()->prepare_update(keys, true);
		op->connect(SNAME("completed"), callable_mp(this, &ContentDownloadScreen::_on_update));
		return;
	}
	_begin_download_step();
}

void ContentDownloadScreen::_on_update(const Ref<ContentOperation> &p_op) {
	if (!p_op->succeeded()) {
		_finish(false, p_op->get_error_message());
		return;
	}
	_begin_download_step();
}

void ContentDownloadScreen::_begin_download_step() {
	step = STEP_DOWNLOAD;
	while (key_index < keys.size() && ContentPacks::get_singleton()->is_available(keys[key_index])) {
		key_index++;
	}
	if (key_index >= keys.size()) {
		_finish(true, String());
		return;
	}
	op = ContentPacks::get_singleton()->download(keys[key_index]);
	op->connect(SNAME("completed"), callable_mp(this, &ContentDownloadScreen::_on_download));
}

void ContentDownloadScreen::_on_download(const Ref<ContentOperation> &p_op) {
	if (!p_op->succeeded()) {
		_finish(false, p_op->get_error_message());
		return;
	}
	key_index++;
	_begin_download_step();
}

void ContentDownloadScreen::_finish(bool p_success, const String &p_message) {
	step = STEP_DONE;
	set_process(false);
	if (bar) {
		bar->set_value(p_success ? 1.0 : bar->get_value());
	}
	if (label) {
		label->set_text(p_success ? RTR("Ready.") : p_message);
	}
	emit_signal(SNAME("finished"), p_success, p_message);
}

void ContentDownloadScreen::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_keys", "keys"), &ContentDownloadScreen::set_keys);
	ClassDB::bind_method(D_METHOD("get_keys"), &ContentDownloadScreen::get_keys);
	ClassDB::bind_method(D_METHOD("set_auto_start", "enabled"), &ContentDownloadScreen::set_auto_start);
	ClassDB::bind_method(D_METHOD("is_auto_start"), &ContentDownloadScreen::is_auto_start);
	ClassDB::bind_method(D_METHOD("set_apply_updates", "enabled"), &ContentDownloadScreen::set_apply_updates);
	ClassDB::bind_method(D_METHOD("is_apply_updates"), &ContentDownloadScreen::is_apply_updates);
	ClassDB::bind_method(D_METHOD("start"), &ContentDownloadScreen::start);
	ClassDB::bind_method(D_METHOD("is_running"), &ContentDownloadScreen::is_running);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "keys"), "set_keys", "get_keys");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_start"), "set_auto_start", "is_auto_start");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "apply_updates"), "set_apply_updates", "is_apply_updates");

	ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::BOOL, "success"), PropertyInfo(Variant::STRING, "message")));

	BIND_ENUM_CONSTANT(STEP_IDLE);
	BIND_ENUM_CONSTANT(STEP_CHECK);
	BIND_ENUM_CONSTANT(STEP_UPDATE);
	BIND_ENUM_CONSTANT(STEP_DOWNLOAD);
	BIND_ENUM_CONSTANT(STEP_DONE);
}
