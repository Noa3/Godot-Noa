/**************************************************************************/
/*  parallel.cpp                                                          */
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

#include "parallel.h"

#include "core/object/class_db.h"
#include "core/object/worker_thread_pool.h"

Parallel *Parallel::singleton = nullptr;

// The identity of a piece of data that can be claimed: the same Object, Array, Dictionary or Packed array gives the same key.
// Returns false when the value cannot be claimed. r_skip is set for empty or null values, which cannot clash with anything.
static bool _claim_identity(const Variant &p_value, String &r_key, String &r_name, bool &r_skip) {
	r_skip = false;
	switch (p_value.get_type()) {
		case Variant::OBJECT: {
			Object *obj = p_value.get_validated_object();
			if (!obj) {
				r_skip = true;
				return true;
			}
			r_key = "o" + String::num_uint64((uint64_t)obj->get_instance_id());
			r_name = obj->get_class();
			return true;
		}
		case Variant::ARRAY: {
			Array array = p_value;
			r_key = "a" + String::num_uint64((uint64_t)(uintptr_t)array.id(), 16);
			r_name = "Array";
			return true;
		}
		case Variant::DICTIONARY: {
			Dictionary dict = p_value;
			r_key = "d" + String::num_uint64((uint64_t)(uintptr_t)dict.id(), 16);
			r_name = "Dictionary";
			return true;
		}
#define PARALLEL_CLAIM_PACKED(m_variant_type, m_array_type) \
	case Variant::m_variant_type: { \
		m_array_type array = p_value; \
		if (array.is_empty()) { \
			r_skip = true; \
			return true; \
		} \
		r_key = "p" + String::num_uint64((uint64_t)(uintptr_t)array.ptr(), 16); \
		r_name = Variant::get_type_name(Variant::m_variant_type); \
		return true; \
	}
			PARALLEL_CLAIM_PACKED(PACKED_BYTE_ARRAY, PackedByteArray)
			PARALLEL_CLAIM_PACKED(PACKED_INT32_ARRAY, PackedInt32Array)
			PARALLEL_CLAIM_PACKED(PACKED_INT64_ARRAY, PackedInt64Array)
			PARALLEL_CLAIM_PACKED(PACKED_FLOAT32_ARRAY, PackedFloat32Array)
			PARALLEL_CLAIM_PACKED(PACKED_FLOAT64_ARRAY, PackedFloat64Array)
			PARALLEL_CLAIM_PACKED(PACKED_STRING_ARRAY, PackedStringArray)
			PARALLEL_CLAIM_PACKED(PACKED_VECTOR2_ARRAY, PackedVector2Array)
			PARALLEL_CLAIM_PACKED(PACKED_VECTOR3_ARRAY, PackedVector3Array)
			PARALLEL_CLAIM_PACKED(PACKED_COLOR_ARRAY, PackedColorArray)
			PARALLEL_CLAIM_PACKED(PACKED_VECTOR4_ARRAY, PackedVector4Array)
#undef PARALLEL_CLAIM_PACKED
		default:
			return false;
	}
}

String Parallel::_acquire_claims(ParallelJob *p_job, const Variant &p_reads, const Variant &p_writes, Vector<Pair<String, bool>> &r_claims) {
	struct Wanted {
		bool write = false;
		String name;
	};
	HashMap<String, Wanted> wanted;

	for (int pass = 0; pass < 2; pass++) {
		const bool write = pass == 1;
		const Variant &list = write ? p_writes : p_reads;
		const String option_name = write ? "writes" : "reads";
		if (list.get_type() == Variant::NIL) {
			continue;
		}
		if (list.get_type() != Variant::ARRAY) {
			return vformat("The option \"%s\" must be an Array that lists the data. To list one Array itself, put it in another Array: %s = [my_array].", option_name, option_name);
		}
		Array items = list;
		for (int i = 0; i < items.size(); i++) {
			String key;
			String name;
			bool skip = false;
			if (!_claim_identity(items[i], key, name, skip)) {
				return vformat("The option \"%s\" can only list Objects, Arrays, Dictionaries and Packed arrays, but entry %d is a %s.", option_name, i, Variant::get_type_name(items[i].get_type()));
			}
			if (skip) {
				continue;
			}
			Wanted &w = wanted[key];
			w.name = name;
			w.write = w.write || write;
		}
	}

	MutexLock lock(claims_mutex);
	for (const KeyValue<String, Wanted> &kv : wanted) {
		const Claim *claim = claim_map.getptr(kv.key);
		if (!claim) {
			continue;
		}
		if (kv.value.write && (claim->readers > 0 || claim->writer)) {
			return vformat("it writes to a %s that the job \"%s\" is still %s. Wait for that job first (job.wait()).", kv.value.name, claim->owner, claim->writer ? "writing to" : "reading");
		}
		if (!kv.value.write && claim->writer) {
			return vformat("it reads a %s that the job \"%s\" is still writing to. Wait for that job first (job.wait()).", kv.value.name, claim->owner);
		}
	}
	for (const KeyValue<String, Wanted> &kv : wanted) {
		Claim &claim = claim_map[kv.key];
		if (kv.value.write) {
			claim.writer = true;
		} else {
			claim.readers++;
		}
		claim.owner = p_job->description;
		r_claims.push_back(Pair<String, bool>(kv.key, kv.value.write));
	}
	return String();
}

void Parallel::_release_claims(ParallelJob *p_job) {
	MutexLock lock(claims_mutex);
	for (const Pair<String, bool> &entry : p_job->claims) {
		Claim *claim = claim_map.getptr(entry.first);
		if (!claim) {
			continue;
		}
		if (entry.second) {
			claim->writer = false;
		} else if (claim->readers > 0) {
			claim->readers--;
		}
		if (claim->readers == 0 && !claim->writer) {
			claim_map.erase(entry.first);
		}
	}
	p_job->claims.clear();
}

void Parallel::_job_started(const Ref<ParallelJob> &p_job) {
	MutexLock lock(jobs_mutex);
	active_jobs.push_back(p_job);
}

void Parallel::_job_ended(ParallelJob *p_job) {
	MutexLock lock(jobs_mutex);
	for (uint32_t i = 0; i < active_jobs.size(); i++) {
		if (active_jobs[i].ptr() == p_job) {
			active_jobs.remove_at_unordered(i);
			return;
		}
	}
}

Ref<ParallelJob> Parallel::_make_job(ParallelJob::Mode p_mode, int p_count, const Callable &p_action, const Dictionary &p_options) {
	Ref<ParallelJob> job;
	job.instantiate();
	job->mode = p_mode;
	job->count = p_count;
	job->action = p_action;
	job->description = "Parallel job";
	// Calculations over many items use all cores. A single background task keeps to the ordinary share of the pool.
	job->high_priority = p_mode != ParallelJob::MODE_TASK;
	_job_started(job);

	String err;
	int batch_size = 0;
	Variant reads;
	Variant writes;

	for (const Variant &key : p_options.get_key_list()) {
		const String name = key;
		const Variant &value = p_options[key];
		if (name == "batch_size") {
			if (value.get_type() != Variant::INT || (int)value < 1) {
				err = "The option \"batch_size\" must be a whole number of 1 or more.";
			} else {
				batch_size = value;
			}
		} else if (name == "high_priority") {
			if (value.get_type() != Variant::BOOL) {
				err = "The option \"high_priority\" must be true or false.";
			} else {
				job->high_priority = value;
			}
		} else if (name == "exact_size") {
			if (value.get_type() != Variant::BOOL) {
				err = "The option \"exact_size\" must be true or false.";
			} else {
				job->exact_size = value;
			}
		} else if (name == "description") {
			job->description = String(value);
		} else if (name == "reads") {
			reads = value;
		} else if (name == "writes") {
			writes = value;
		} else {
			err = vformat("Unknown option \"%s\". Known options: batch_size, high_priority, exact_size, description, reads, writes.", name);
		}
		if (!err.is_empty()) {
			break;
		}
	}

	if (err.is_empty() && !p_action.is_valid()) {
		err = "The function to run is not valid (the object it belongs to may be gone).";
	}
	if (err.is_empty() && p_count < 0) {
		err = "The count must not be negative.";
	}
	if (err.is_empty()) {
		err = _acquire_claims(job.ptr(), reads, writes, job->claims);
		if (!err.is_empty() && !err.begins_with("The option")) {
			err = "The job could not start: " + err;
		}
	}

	if (!err.is_empty()) {
		_release_claims(job.ptr());
		job->_fail_at_start(err);
		return job;
	}

	if (batch_size == 0) {
		// Several batches per thread, so a slow batch does not keep the others waiting.
		batch_size = MAX(1, p_count / (get_thread_count() * 4));
	}
	job->batch_size = batch_size;
	job->_start();
	return job;
}

Ref<ParallelJob> Parallel::run(const Callable &p_action, const Dictionary &p_options) {
	return _make_job(ParallelJob::MODE_TASK, 1, p_action, p_options);
}

Ref<ParallelJob> Parallel::for_each(int p_count, const Callable &p_action, const Dictionary &p_options) {
	return _make_job(ParallelJob::MODE_EACH, p_count, p_action, p_options);
}

Ref<ParallelJob> Parallel::for_range(int p_count, const Callable &p_action, const Dictionary &p_options) {
	return _make_job(ParallelJob::MODE_RANGE, p_count, p_action, p_options);
}

Ref<ParallelJob> Parallel::collect(int p_count, const Callable &p_action, const Dictionary &p_options) {
	return _make_job(ParallelJob::MODE_COLLECT, p_count, p_action, p_options);
}

int Parallel::get_thread_count() const {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	return pool ? MAX(1, pool->get_thread_count()) : 1;
}

int Parallel::get_active_job_count() const {
	MutexLock lock(jobs_mutex);
	return (int)active_jobs.size();
}

void Parallel::wait_for_all() {
	LocalVector<Ref<ParallelJob>> jobs;
	{
		MutexLock lock(jobs_mutex);
		jobs = active_jobs;
	}
	for (const Ref<ParallelJob> &job : jobs) {
		job->wait();
	}
}

void Parallel::_bind_methods() {
	ClassDB::bind_method(D_METHOD("run", "action", "options"), &Parallel::run, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("for_each", "count", "action", "options"), &Parallel::for_each, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("for_range", "count", "action", "options"), &Parallel::for_range, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("collect", "count", "action", "options"), &Parallel::collect, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("get_thread_count"), &Parallel::get_thread_count);
	ClassDB::bind_method(D_METHOD("get_active_job_count"), &Parallel::get_active_job_count);
	ClassDB::bind_method(D_METHOD("wait_for_all"), &Parallel::wait_for_all);
}

Parallel::Parallel() {
	singleton = this;
}

Parallel::~Parallel() {
	if (WorkerThreadPool::get_singleton() && get_active_job_count() > 0) {
		wait_for_all();
	}
	singleton = nullptr;
}
