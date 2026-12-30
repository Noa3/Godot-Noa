/**************************************************************************/
/*  project_template_test.cpp                                             */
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

#include "project_template_test.h"

#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/project_manager/project_template_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/main/scene_tree.h"
#include "scene/main/timer.h"

String ProjectTemplateTest::requested_id;
String ProjectTemplateTest::requested_path;

void ProjectTemplateTest::set_request(const String &p_id, const String &p_path) {
	requested_id = p_id;
	requested_path = p_path;
}

void ProjectTemplateTest::_notification(int p_what) {
	if (p_what == NOTIFICATION_ENTER_TREE) {
		// The HTTP request of the manager needs the node tree, so wait until it is set up.
		callable_mp(this, &ProjectTemplateTest::_start).call_deferred();
	}
}

void ProjectTemplateTest::_start() {
	all_templates = requested_id == "all";
	print_line(vformat("TEMPLATE-TEST: start, template '%s', destination '%s'", requested_id, requested_path));

	// Same timeout for the whole test, so a hanging connection cannot block a script forever.
	Timer *timer = memnew(Timer);
	timer->set_wait_time(300.0);
	timer->set_one_shot(true);
	add_child(timer);
	timer->connect("timeout", callable_mp(this, &ProjectTemplateTest::_timeout));
	timer->start();

	manager->connect("templates_changed", callable_mp(this, &ProjectTemplateTest::_index_ready));
	manager->connect("prepare_progress", callable_mp(this, &ProjectTemplateTest::_progress));
	manager->connect("prepare_finished", callable_mp(this, &ProjectTemplateTest::_prepare_finished));
	manager->refresh(true);
}

void ProjectTemplateTest::_index_ready() {
	if (index_done) {
		return;
	}
	index_done = true;

	if (manager->is_offline()) {
		print_line(vformat("TEMPLATE-TEST: index not loaded from the source (%s)", manager->get_index_error()));
	} else {
		print_line("TEMPLATE-TEST: index loaded from the source");
	}
	if (!manager->has_templates()) {
		_fail("no template list available");
		return;
	}
	for (const ProjectTemplateManager::Template &t : manager->get_templates()) {
		print_line(vformat("TEMPLATE-TEST: available '%s' (%d files, renderer %s)", t.id, t.files.size(), t.renderer));
		if (all_templates) {
			queue.push_back(t.id);
		}
	}
	if (!all_templates) {
		queue.push_back(requested_id);
	}
	_next();
}

String ProjectTemplateTest::_get_destination(const String &p_id) const {
	return all_templates ? requested_path.path_join(p_id) : requested_path;
}

void ProjectTemplateTest::_next() {
	if (queue.is_empty()) {
		_finish();
		return;
	}
	current_id = queue[0];
	queue.remove_at(0);

	if (!manager->find_template(current_id)) {
		_fail(vformat("unknown template '%s'", current_id));
		return;
	}
	print_line(vformat("TEMPLATE-TEST: '%s' %s", current_id, manager->is_cached(current_id) ? "is cached, nothing to download" : "needs a download"));
	manager->prepare(current_id);
}

void ProjectTemplateTest::_progress(int p_done, int p_total) {
	print_line(vformat("TEMPLATE-TEST: downloaded %d of %d files", p_done, p_total));
}

void ProjectTemplateTest::_prepare_finished(const String &p_id, const String &p_error) {
	if (!p_error.is_empty()) {
		_fail(vformat("download of '%s' failed: %s", p_id, p_error));
		return;
	}
	print_line(vformat("TEMPLATE-TEST: '%s' is ready, all checksums match", p_id));

	const ProjectTemplateManager::Template *t = manager->find_template(p_id);
	ERR_FAIL_NULL(t);
	const String destination = _get_destination(p_id);
	String error;
	if (manager->install(p_id, destination, error) != OK) {
		_fail(vformat("install of '%s' failed: %s", p_id, error));
		return;
	}

	// Check what is on disk now.
	for (const ProjectTemplateManager::FileEntry &e : t->files) {
		Ref<FileAccess> f = FileAccess::open(destination.path_join(e.path), FileAccess::READ);
		if (f.is_null()) {
			_fail(vformat("file %s is missing in the project", e.path));
			return;
		}
		if (int64_t(f->get_length()) != e.size) {
			_fail(vformat("file %s has the wrong size in the project", e.path));
			return;
		}
	}
	print_line(vformat("TEMPLATE-TEST: '%s' installed into '%s' (%d files, %d project settings, renderer %s)", p_id, destination, t->files.size(), t->settings.size(), t->renderer));
	_next();
}

void ProjectTemplateTest::_timeout() {
	_fail("timeout after 300 seconds");
}

void ProjectTemplateTest::_fail(const String &p_message) {
	if (failed) {
		return;
	}
	failed = true;
	print_line(vformat("TEMPLATE-TEST: FAILED: %s", p_message));
	_finish();
}

void ProjectTemplateTest::_finish() {
	if (!failed) {
		print_line("TEMPLATE-TEST: OK");
	}
	get_tree()->quit(failed ? 1 : 0);
}

void ProjectTemplateTest::_bind_methods() {
}

ProjectTemplateTest::ProjectTemplateTest() {
	// The editor settings are needed for the cache folder and the proxy.
	if (!EditorSettings::get_singleton()) {
		EditorSettings::create();
		owns_settings = true;
	}
	manager = memnew(ProjectTemplateManager);
	manager->set_force_online(true);
	add_child(manager);
}

ProjectTemplateTest::~ProjectTemplateTest() {
	if (owns_settings) {
		EditorSettings::destroy();
	}
}
