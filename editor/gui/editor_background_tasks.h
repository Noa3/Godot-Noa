/**************************************************************************/
/*  editor_background_tasks.h                                             */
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

#include "core/object/callable_mp.h"
#include "core/object/ref_counted.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/mutex.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"

// Background tasks of the editor (Godot-Noa).
//
// A task is a piece of work that runs on a worker thread while the editor stays usable. Tasks show up in the
// "Background Tasks" window (Window menu, or the button in the title bar) with progress and a cancel button.
//
// Rules for the work function: it must not touch the scene tree or editor UI. Only the "done" callable runs on the
// main thread, so apply results there. Check `is_cancel_requested()` regularly and return early when it is set.

class EditorBackgroundTask : public RefCounted {
	GDCLASS(EditorBackgroundTask, RefCounted);

	friend class EditorBackgroundTasks;

public:
	enum State {
		STATE_QUEUED,
		STATE_RUNNING,
		STATE_FINISHED,
	};

private:
	mutable Mutex mutex;
	String label;
	String status;
	String lane;
	int steps = 0; // 0 means unknown progress.
	int step = 0;
	bool can_cancel = true;
	bool external = false; // Mirrors a progress task of EditorProgress that has its own worker.
	bool cancel_requested = false;
	State state = STATE_QUEUED;
	Error error = OK;
	Callable work;
	Callable done;
	WorkerThreadPool::TaskID pool_task = WorkerThreadPool::INVALID_TASK_ID;

public:
	// Safe to call from any thread.
	String get_label() const;
	String get_status() const;
	int get_steps() const;
	int get_step() const;
	float get_progress() const; // 0..1, or -1 when unknown.
	bool is_cancelable() const;
	bool is_external() const;
	bool is_cancel_requested() const;
	State get_state() const;
	Error get_error() const;

	// For the worker. Passing -1 as step keeps the current one.
	void set_progress(int p_step, const String &p_status = String());
	void set_steps(int p_steps);
	void set_error(Error p_error);
};

class EditorBackgroundTasks : public Object {
	GDCLASS(EditorBackgroundTasks, Object);

	static EditorBackgroundTasks *singleton;

	mutable Mutex mutex;
	LocalVector<Ref<EditorBackgroundTask>> tasks;
	HashMap<String, Ref<EditorBackgroundTask>> externals;
	uint32_t version = 0;
	bool change_queued = false;
	bool shutting_down = false;
	int max_parallel = 1;

	void _pump_locked();
	void _run_task(Ref<EditorBackgroundTask> p_task);
	void _task_finished(Ref<EditorBackgroundTask> p_task);
	void _queue_changed_locked();
	void _emit_changed();

protected:
	static void _bind_methods();

public:
	static EditorBackgroundTasks *get_singleton() { return singleton; }

	// Queues `p_work` (called as `p_work(task)` on a worker thread). `p_done` is called as `p_done(task)` on the
	// main thread when the work ended or the task was canceled before it started.
	// Tasks that share a non-empty `p_lane` run one after the other in the order they were added; everything else
	// runs in parallel, but never on more than half of the processor cores so the editor keeps its share.
	Ref<EditorBackgroundTask> add_task(const String &p_label, const Callable &p_work, const Callable &p_done = Callable(), const String &p_lane = String(), int p_steps = 0, bool p_can_cancel = true);

	void cancel_task(const Ref<EditorBackgroundTask> &p_task);
	void cancel_all();

	// Snapshot of queued, running and mirrored tasks, in the order they were added.
	Vector<Ref<EditorBackgroundTask>> get_tasks() const;
	int get_task_count() const;
	uint32_t get_version() const;
	int get_max_parallel() const { return max_parallel; }
	void set_max_parallel(int p_max_parallel);

	// Mirrors for progress that already runs on its own worker thread (EditorProgress from a thread, scans, ...).
	void external_begin(const String &p_id, const String &p_label, int p_steps);
	void external_step(const String &p_id, int p_step);
	void external_end(const String &p_id);

	EditorBackgroundTasks();
	~EditorBackgroundTasks();
};
