/**************************************************************************/
/*  test_editor_background_tasks.cpp                                      */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_background_tasks)

#ifdef TOOLS_ENABLED

#include "core/object/class_db.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "editor/gui/editor_background_tasks.h"

namespace TestEditorBackgroundTasks {

static Mutex log_mutex;
static Vector<String> work_log;
static Vector<String> done_log;
static SafeFlag release_blocker;

static void _log_work(const String &p_text) {
	MutexLock lock(log_mutex);
	work_log.push_back(p_text);
}

static void _work_short(Ref<EditorBackgroundTask> p_task) {
	OS::get_singleton()->delay_usec(2000);
	_log_work(p_task->get_label());
}

static int _work_blocking(Ref<EditorBackgroundTask> p_task) {
	_log_work(p_task->get_label());
	while (!release_blocker.is_set() && !p_task->is_cancel_requested()) {
		OS::get_singleton()->delay_usec(500);
	}
	return p_task->is_cancel_requested() ? ERR_SKIP : OK;
}

static void _done(Ref<EditorBackgroundTask> p_task) {
	MutexLock lock(log_mutex);
	done_log.push_back(p_task->get_label() + (p_task->get_error() == OK ? "" : ":error"));
}

static void _ensure_registered() {
	if (!ClassDB::class_exists("EditorBackgroundTasks")) {
		ClassDB::register_internal_class<EditorBackgroundTask>();
		ClassDB::register_internal_class<EditorBackgroundTasks>();
	}
}

static int _done_count() {
	MutexLock lock(log_mutex);
	return done_log.size();
}

// Runs the main thread message queue until `p_count` done callbacks arrived, or gives up after a few seconds.
static bool _wait_for_done(int p_count) {
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	while (_done_count() < p_count) {
		MessageQueue::get_singleton()->flush();
		OS::get_singleton()->delay_usec(500);
		if (OS::get_singleton()->get_ticks_msec() - start > 5000) {
			return false;
		}
	}
	MessageQueue::get_singleton()->flush();
	return true;
}

// Waits until the work of `p_label` has started on a worker, or gives up after a few seconds. Under heavy load a worker
// can start late, and canceling a task that has not started yet is a different case than canceling a running one.
static bool _wait_for_work_started(const String &p_label) {
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	while (true) {
		{
			MutexLock lock(log_mutex);
			if (work_log.has(p_label)) {
				return true;
			}
		}
		OS::get_singleton()->delay_usec(500);
		if (OS::get_singleton()->get_ticks_msec() - start > 5000) {
			return false;
		}
	}
}

static void _reset() {
	MutexLock lock(log_mutex);
	work_log.clear();
	done_log.clear();
	release_blocker.clear();
}

TEST_CASE("[Editor][BackgroundTasks] Tasks of one lane run in order") {
	_ensure_registered();
	_reset();
	EditorBackgroundTasks tasks;
	tasks.set_max_parallel(4);

	for (int i = 0; i < 5; i++) {
		tasks.add_task(itos(i), callable_mp_static(&_work_short), callable_mp_static(&_done), "lane");
	}
	REQUIRE(_wait_for_done(5));

	CHECK(work_log == Vector<String>({ "0", "1", "2", "3", "4" }));
	CHECK(done_log == Vector<String>({ "0", "1", "2", "3", "4" }));
	CHECK(tasks.get_task_count() == 0);
}

TEST_CASE("[Editor][BackgroundTasks] Queued tasks wait for a free slot and can be canceled") {
	_ensure_registered();
	_reset();
	EditorBackgroundTasks tasks;
	tasks.set_max_parallel(1);

	Ref<EditorBackgroundTask> first = tasks.add_task("first", callable_mp_static(&_work_blocking), callable_mp_static(&_done));
	Ref<EditorBackgroundTask> second = tasks.add_task("second", callable_mp_static(&_work_short), callable_mp_static(&_done));
	REQUIRE(first.is_valid());
	REQUIRE(second.is_valid());
	CHECK(second->get_state() == EditorBackgroundTask::STATE_QUEUED);

	// Dropping the queued task must not run its work, but still reports back.
	tasks.cancel_task(second);
	CHECK(second->get_state() == EditorBackgroundTask::STATE_FINISHED);
	REQUIRE(_wait_for_done(1));
	CHECK(done_log[0] == "second:error");

	// Canceling the running one is cooperative. Wait until it really runs, so the test does not depend on how fast the
	// worker thread starts.
	REQUIRE(_wait_for_work_started("first"));
	tasks.cancel_task(first);
	CHECK(first->is_cancel_requested());
	REQUIRE(_wait_for_done(2));
	CHECK(done_log[1] == "first:error");
	CHECK(work_log == Vector<String>({ "first" }));
	CHECK(tasks.get_task_count() == 0);
}

TEST_CASE("[Editor][BackgroundTasks] Mirrored progress shows up and goes away") {
	_ensure_registered();
	EditorBackgroundTasks tasks;

	tasks.external_begin("scan", "Scanning", 10);
	REQUIRE(tasks.get_task_count() == 1);
	tasks.external_step("scan", 5);
	Ref<EditorBackgroundTask> task = tasks.get_tasks()[0];
	CHECK(task->is_external());
	CHECK(task->get_progress() == doctest::Approx(0.5f));
	CHECK_FALSE(task->is_cancelable());

	tasks.external_end("scan");
	CHECK(tasks.get_task_count() == 0);
	MessageQueue::get_singleton()->flush();
}

} // namespace TestEditorBackgroundTasks

#endif // TOOLS_ENABLED
