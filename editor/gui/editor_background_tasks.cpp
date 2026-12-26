/**************************************************************************/
/*  editor_background_tasks.cpp                                           */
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

#include "editor_background_tasks.h"

#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/templates/hash_set.h"

////////////////////////////////////////////////
// EditorBackgroundTask

String EditorBackgroundTask::get_label() const {
	MutexLock lock(mutex);
	return label;
}

String EditorBackgroundTask::get_status() const {
	MutexLock lock(mutex);
	return status;
}

int EditorBackgroundTask::get_steps() const {
	MutexLock lock(mutex);
	return steps;
}

int EditorBackgroundTask::get_step() const {
	MutexLock lock(mutex);
	return step;
}

float EditorBackgroundTask::get_progress() const {
	MutexLock lock(mutex);
	if (steps <= 0) {
		return -1.0f;
	}
	return CLAMP(float(step) / float(steps), 0.0f, 1.0f);
}

bool EditorBackgroundTask::is_cancelable() const {
	MutexLock lock(mutex);
	return can_cancel && state != STATE_FINISHED;
}

bool EditorBackgroundTask::is_external() const {
	MutexLock lock(mutex);
	return external;
}

bool EditorBackgroundTask::is_cancel_requested() const {
	MutexLock lock(mutex);
	return cancel_requested;
}

EditorBackgroundTask::State EditorBackgroundTask::get_state() const {
	MutexLock lock(mutex);
	return state;
}

Error EditorBackgroundTask::get_error() const {
	MutexLock lock(mutex);
	return error;
}

void EditorBackgroundTask::set_progress(int p_step, const String &p_status) {
	MutexLock lock(mutex);
	if (p_step >= 0) {
		step = p_step;
	}
	if (!p_status.is_empty()) {
		status = p_status;
	}
}

void EditorBackgroundTask::set_steps(int p_steps) {
	MutexLock lock(mutex);
	steps = MAX(p_steps, 0);
}

void EditorBackgroundTask::set_error(Error p_error) {
	MutexLock lock(mutex);
	error = p_error;
}

////////////////////////////////////////////////
// EditorBackgroundTasks

EditorBackgroundTasks *EditorBackgroundTasks::singleton = nullptr;

void EditorBackgroundTasks::_bind_methods() {
	ADD_SIGNAL(MethodInfo("tasks_changed"));
}

void EditorBackgroundTasks::_queue_changed_locked() {
	version++;
	if (change_queued) {
		return;
	}
	change_queued = true;
	callable_mp(this, &EditorBackgroundTasks::_emit_changed).call_deferred();
}

void EditorBackgroundTasks::_emit_changed() {
	{
		MutexLock lock(mutex);
		change_queued = false;
	}
	emit_signal(SNAME("tasks_changed"));
}

void EditorBackgroundTasks::_pump_locked() {
	if (shutting_down) {
		return;
	}

	int running = 0;
	HashSet<String> busy_lanes;
	for (const Ref<EditorBackgroundTask> &task : tasks) {
		if (task->external || task->state != EditorBackgroundTask::STATE_RUNNING) {
			continue;
		}
		running++;
		if (!task->lane.is_empty()) {
			busy_lanes.insert(task->lane);
		}
	}

	for (const Ref<EditorBackgroundTask> &task : tasks) {
		if (running >= max_parallel) {
			break;
		}
		if (task->external || task->state != EditorBackgroundTask::STATE_QUEUED) {
			continue;
		}
		if (!task->lane.is_empty()) {
			if (busy_lanes.has(task->lane)) {
				// An earlier task of the same lane has to finish first; later ones must not jump ahead of it.
				continue;
			}
			busy_lanes.insert(task->lane);
		}

		{
			MutexLock task_lock(task->mutex);
			task->state = EditorBackgroundTask::STATE_RUNNING;
		}
		running++;
		task->pool_task = WorkerThreadPool::get_singleton()->add_task(callable_mp(this, &EditorBackgroundTasks::_run_task).bind(task), false, task->label);
	}
}

void EditorBackgroundTasks::_run_task(Ref<EditorBackgroundTask> p_task) {
	if (p_task->work.is_valid() && !p_task->is_cancel_requested()) {
		Variant ret = p_task->work.call(p_task);
		if (ret.get_type() == Variant::INT) {
			p_task->set_error(Error(int(ret)));
		}
	}
	callable_mp(this, &EditorBackgroundTasks::_task_finished).call_deferred(p_task);
}

void EditorBackgroundTasks::_task_finished(Ref<EditorBackgroundTask> p_task) {
	WorkerThreadPool::TaskID pool_task = WorkerThreadPool::INVALID_TASK_ID;
	{
		MutexLock lock(mutex);
		{
			MutexLock task_lock(p_task->mutex);
			p_task->state = EditorBackgroundTask::STATE_FINISHED;
		}
		pool_task = p_task->pool_task;
		p_task->pool_task = WorkerThreadPool::INVALID_TASK_ID;
		tasks.erase(p_task);
		_pump_locked();
		_queue_changed_locked();
	}

	if (pool_task != WorkerThreadPool::INVALID_TASK_ID) {
		// Frees the pool's bookkeeping; the worker is done with the task function by now.
		WorkerThreadPool::get_singleton()->wait_for_task_completion(pool_task);
	}

	if (!shutting_down && p_task->done.is_valid()) {
		p_task->done.call(p_task);
	}
}

Ref<EditorBackgroundTask> EditorBackgroundTasks::add_task(const String &p_label, const Callable &p_work, const Callable &p_done, const String &p_lane, int p_steps, bool p_can_cancel) {
	Ref<EditorBackgroundTask> task;
	task.instantiate();
	task->label = p_label;
	task->work = p_work;
	task->done = p_done;
	task->lane = p_lane;
	task->steps = MAX(p_steps, 0);
	task->can_cancel = p_can_cancel;

	MutexLock lock(mutex);
	ERR_FAIL_COND_V(shutting_down, Ref<EditorBackgroundTask>());
	tasks.push_back(task);
	_pump_locked();
	_queue_changed_locked();
	return task;
}

void EditorBackgroundTasks::cancel_task(const Ref<EditorBackgroundTask> &p_task) {
	ERR_FAIL_COND(p_task.is_null());
	bool run_done = false;
	{
		MutexLock lock(mutex);
		MutexLock task_lock(p_task->mutex);
		if (p_task->external || p_task->state == EditorBackgroundTask::STATE_FINISHED || !p_task->can_cancel) {
			return;
		}
		p_task->cancel_requested = true;
		if (p_task->state == EditorBackgroundTask::STATE_QUEUED) {
			// It never started: drop it right away, so it can not be started in between.
			p_task->state = EditorBackgroundTask::STATE_FINISHED;
			p_task->error = ERR_SKIP;
			tasks.erase(p_task);
			run_done = true;
			_queue_changed_locked();
		}
	}
	if (run_done) {
		// Finishes on the main thread like every other task, but without a worker.
		callable_mp(this, &EditorBackgroundTasks::_task_finished).call_deferred(p_task);
	}
}

void EditorBackgroundTasks::cancel_all() {
	Vector<Ref<EditorBackgroundTask>> snapshot = get_tasks();
	for (const Ref<EditorBackgroundTask> &task : snapshot) {
		cancel_task(task);
	}
}

Vector<Ref<EditorBackgroundTask>> EditorBackgroundTasks::get_tasks() const {
	MutexLock lock(mutex);
	Vector<Ref<EditorBackgroundTask>> ret;
	for (const Ref<EditorBackgroundTask> &task : tasks) {
		ret.push_back(task);
	}
	return ret;
}

int EditorBackgroundTasks::get_task_count() const {
	MutexLock lock(mutex);
	return tasks.size();
}

uint32_t EditorBackgroundTasks::get_version() const {
	MutexLock lock(mutex);
	return version;
}

void EditorBackgroundTasks::set_max_parallel(int p_max_parallel) {
	MutexLock lock(mutex);
	max_parallel = MAX(p_max_parallel, 1);
	_pump_locked();
}

void EditorBackgroundTasks::external_begin(const String &p_id, const String &p_label, int p_steps) {
	MutexLock lock(mutex);
	ERR_FAIL_COND_MSG(externals.has(p_id), vformat("Background task '%s' already exists.", p_id));
	Ref<EditorBackgroundTask> task;
	task.instantiate();
	task->label = p_label;
	task->steps = MAX(p_steps, 0);
	task->can_cancel = false;
	task->external = true;
	task->state = EditorBackgroundTask::STATE_RUNNING;
	externals[p_id] = task;
	tasks.push_back(task);
	_queue_changed_locked();
}

void EditorBackgroundTasks::external_step(const String &p_id, int p_step) {
	Ref<EditorBackgroundTask> task;
	{
		MutexLock lock(mutex);
		HashMap<String, Ref<EditorBackgroundTask>>::Iterator E = externals.find(p_id);
		if (!E) {
			return;
		}
		task = E->value;
	}
	if (p_step < 0) {
		task->set_progress(task->get_step() + 1);
	} else {
		task->set_progress(p_step);
	}
}

void EditorBackgroundTasks::external_end(const String &p_id) {
	MutexLock lock(mutex);
	HashMap<String, Ref<EditorBackgroundTask>>::Iterator E = externals.find(p_id);
	if (!E) {
		return;
	}
	{
		MutexLock task_lock(E->value->mutex);
		E->value->state = EditorBackgroundTask::STATE_FINISHED;
	}
	tasks.erase(E->value);
	externals.remove(E);
	_queue_changed_locked();
}

EditorBackgroundTasks::EditorBackgroundTasks() {
	singleton = this;
	max_parallel = MAX(1, OS::get_singleton()->get_processor_count() / 2);
}

EditorBackgroundTasks::~EditorBackgroundTasks() {
	// From here on, threads that still report progress find no registry and skip it.
	singleton = nullptr;

	Vector<WorkerThreadPool::TaskID> to_wait;
	{
		MutexLock lock(mutex);
		shutting_down = true;
	}

	// Ask running work to stop, drop everything that did not start yet.
	cancel_all();
	{
		MutexLock lock(mutex);
		for (const Ref<EditorBackgroundTask> &task : tasks) {
			if (task->pool_task != WorkerThreadPool::INVALID_TASK_ID) {
				to_wait.push_back(task->pool_task);
				task->pool_task = WorkerThreadPool::INVALID_TASK_ID;
			}
		}
	}
	for (WorkerThreadPool::TaskID id : to_wait) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(id);
	}
}
