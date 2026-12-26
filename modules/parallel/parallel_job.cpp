/**************************************************************************/
/*  parallel_job.cpp                                                      */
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

#include "parallel_job.h"

#include "parallel.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/message_queue.h"

static bool _is_joinable_type(Variant::Type p_type) {
	switch (p_type) {
		case Variant::ARRAY:
		case Variant::PACKED_BYTE_ARRAY:
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_STRING_ARRAY:
		case Variant::PACKED_VECTOR2_ARRAY:
		case Variant::PACKED_VECTOR3_ARRAY:
		case Variant::PACKED_COLOR_ARRAY:
		case Variant::PACKED_VECTOR4_ARRAY:
			return true;
		default:
			return false;
	}
}

static int _element_count(const Variant &p_value) {
	Variant value = p_value;
	Variant ret;
	Callable::CallError ce;
	value.callp(SNAME("size"), nullptr, 0, ret, ce);
	return ce.error == Callable::CallError::CALL_OK ? (int)ret : -1;
}

void ParallelJob::_record_error(const String &p_error) {
	bool first = false;
	{
		MutexLock lock(state_mutex);
		if (!failed.is_set()) {
			failed.set();
			error = p_error;
			first = true;
		}
	}
	if (first) {
		ERR_PRINT(vformat("Parallel job \"%s\" failed: %s", description, p_error));
	}
}

void ParallelJob::_run_task() {
	Callable::CallError ce;
	Variant ret;
	action.callp(nullptr, 0, ret, ce);
	if (ce.error != Callable::CallError::CALL_OK) {
		_record_error(Variant::get_callable_error_text(action, nullptr, 0, ce));
	} else {
		result = ret;
	}
	_batch_finished();
}

void ParallelJob::_run_batch(int p_index) {
	if (!failed.is_set()) {
		const int64_t begin = (int64_t)p_index * batch_size;
		const int end = (int)MIN((int64_t)count, begin + batch_size);
		Callable::CallError ce;
		Variant ret;
		if (mode == MODE_EACH) {
			for (int i = (int)begin; i < end && !failed.is_set(); i++) {
				Variant index = i;
				const Variant *args[1] = { &index };
				action.callp(args, 1, ret, ce);
				if (ce.error != Callable::CallError::CALL_OK) {
					_record_error(Variant::get_callable_error_text(action, args, 1, ce));
					break;
				}
			}
		} else {
			Variant from = (int)begin;
			Variant to = end;
			const Variant *args[2] = { &from, &to };
			action.callp(args, 2, ret, ce);
			if (ce.error != Callable::CallError::CALL_OK) {
				_record_error(Variant::get_callable_error_text(action, args, 2, ce));
			} else if (mode == MODE_COLLECT) {
				if (!_is_joinable_type(ret.get_type())) {
					_record_error(vformat("The function must return an Array or a Packed array for the range %d to %d, but it returned %s.", (int)begin, end, Variant::get_type_name(ret.get_type())));
				} else if (exact_size && _element_count(ret) != end - (int)begin) {
					_record_error(vformat("The function must return one element for each index (%d for the range %d to %d), but it returned %d. Use the option exact_size = false to allow other sizes.", end - (int)begin, (int)begin, end, _element_count(ret)));
				} else {
					chunk_results[p_index] = ret;
				}
			}
		}
	}
	_batch_finished();
}

void ParallelJob::_batch_finished() {
	if (batches_done.increment() == batch_count) {
		_all_batches_done();
	}
}

void ParallelJob::_all_batches_done() {
	// Waits for the end of _start, so the ids are stored before the job can end.
	MutexLock lock(state_mutex);
	if (Parallel::get_singleton()) {
		Parallel::get_singleton()->_release_claims(this);
	}
	all_done.set();
	if (MessageQueue::get_singleton()) {
		MessageQueue::get_singleton()->push_callable(callable_mp(this, &ParallelJob::_on_complete));
	}
}

void ParallelJob::_finalize() {
	MutexLock lock(finalize_mutex);
	if (finalized) {
		return;
	}
	WorkerThreadPool::GroupID group;
	WorkerThreadPool::TaskID task;
	{
		MutexLock state_lock(state_mutex);
		group = group_id;
		task = task_id;
	}
	if (group != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group);
	} else if (task != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(task);
	}

	if (mode == MODE_COLLECT && !failed.is_set()) {
		Variant joined;
		bool first = true;
		for (uint32_t i = 0; i < chunk_results.size(); i++) {
			if (first) {
				joined = chunk_results[i];
				first = false;
				continue;
			}
			if (chunk_results[i].get_type() != joined.get_type()) {
				_record_error(vformat("The function returned %s for one range and %s for another. All ranges must return the same type.", Variant::get_type_name(joined.get_type()), Variant::get_type_name(chunk_results[i].get_type())));
				joined = Variant();
				break;
			}
			Variant part = chunk_results[i];
			const Variant *args[1] = { &part };
			Variant ret;
			Callable::CallError ce;
			joined.callp(SNAME("append_array"), args, 1, ret, ce);
		}
		result = failed.is_set() ? Variant() : joined;
	}
	chunk_results.clear();
	chunk_results.reset();
	finalized = true;
}

void ParallelJob::_on_complete() {
	Ref<ParallelJob> keep_alive(this);
	_finalize();
	emit_signal(SNAME("finished"));
	if (Parallel::get_singleton()) {
		Parallel::get_singleton()->_job_ended(this);
	}
}

void ParallelJob::_start() {
	MutexLock lock(state_mutex);
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	if (mode == MODE_TASK) {
		batch_count = 1;
		task_id = pool->add_task(callable_mp(this, &ParallelJob::_run_task), high_priority, description);
		return;
	}
	if (count == 0) {
		// Nothing to do: ends at once.
		if (mode == MODE_COLLECT) {
			result = Array();
		}
		batch_count = 0;
		_all_batches_done();
		return;
	}
	batch_count = (uint32_t)(((int64_t)count + batch_size - 1) / batch_size);
	if (mode == MODE_COLLECT) {
		chunk_results.resize(batch_count);
	}
	group_id = pool->add_group_task(callable_mp(this, &ParallelJob::_run_batch), (int)batch_count, MIN((int)batch_count, MAX(1, pool->get_thread_count())), high_priority, description);
}

void ParallelJob::_fail_at_start(const String &p_error) {
	_record_error(p_error);
	MutexLock lock(state_mutex);
	batch_count = 0;
	_all_batches_done();
}

bool ParallelJob::is_done() const {
	return all_done.is_set();
}

bool ParallelJob::is_failed() const {
	return failed.is_set();
}

String ParallelJob::get_error() const {
	MutexLock lock(state_mutex);
	return error;
}

String ParallelJob::get_description() const {
	return description;
}

float ParallelJob::get_progress() const {
	if (all_done.is_set() || batch_count == 0) {
		return all_done.is_set() ? 1.0f : 0.0f;
	}
	return (float)batches_done.get() / (float)batch_count;
}

Variant ParallelJob::get_result() {
	if (!all_done.is_set()) {
		ERR_FAIL_V_MSG(Variant(), vformat("The result of the job \"%s\" is not ready. Use wait() or wait for the finished signal.", description));
	}
	_finalize();
	return result;
}

Variant ParallelJob::wait() {
	_finalize();
	return result;
}

void ParallelJob::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_done"), &ParallelJob::is_done);
	ClassDB::bind_method(D_METHOD("is_failed"), &ParallelJob::is_failed);
	ClassDB::bind_method(D_METHOD("get_error"), &ParallelJob::get_error);
	ClassDB::bind_method(D_METHOD("get_description"), &ParallelJob::get_description);
	ClassDB::bind_method(D_METHOD("get_progress"), &ParallelJob::get_progress);
	ClassDB::bind_method(D_METHOD("get_result"), &ParallelJob::get_result);
	ClassDB::bind_method(D_METHOD("wait"), &ParallelJob::wait);

	ADD_SIGNAL(MethodInfo("finished"));
}
