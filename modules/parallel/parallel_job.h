/**************************************************************************/
/*  parallel_job.h                                                        */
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

#include "core/object/ref_counted.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/mutex.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"
#include "core/variant/callable.h"

class Parallel;

// One piece of work that runs on the worker threads. Made by the Parallel singleton.
class ParallelJob : public RefCounted {
	GDCLASS(ParallelJob, RefCounted);
	friend class Parallel;

public:
	enum Mode {
		MODE_TASK, // One call, in the background.
		MODE_EACH, // One call per index.
		MODE_RANGE, // One call per batch of indices.
		MODE_COLLECT, // One call per batch, the returned arrays are joined in order.
	};

private:
	Mode mode = MODE_TASK;
	Callable action;
	String description;
	int count = 0;
	int batch_size = 1;
	uint32_t batch_count = 0;
	bool exact_size = true;
	bool high_priority = false;

	// Claims on data (see Parallel), released when the last batch is done.
	Vector<Pair<String, bool>> claims;

	Mutex state_mutex; // Guards `error`, and the start (so no batch can finish before the ids are stored).
	Mutex finalize_mutex; // Only one caller finishes the job.
	WorkerThreadPool::GroupID group_id = WorkerThreadPool::INVALID_TASK_ID;
	WorkerThreadPool::TaskID task_id = WorkerThreadPool::INVALID_TASK_ID;
	SafeNumeric<uint32_t> batches_done;
	SafeFlag failed;
	SafeFlag all_done;
	String error;
	bool finalized = false;

	LocalVector<Variant> chunk_results; // One slot per batch, each written by one thread.
	Variant result;

	void _run_batch(int p_index);
	void _run_task();
	void _record_error(const String &p_error);
	void _batch_finished();
	void _all_batches_done();
	void _finalize();
	void _on_complete();
	void _start();
	void _fail_at_start(const String &p_error);

protected:
	static void _bind_methods();

public:
	bool is_done() const;
	bool is_failed() const;
	String get_error() const;
	String get_description() const;
	float get_progress() const;
	Variant get_result();
	Variant wait();

	ParallelJob() {}
};
