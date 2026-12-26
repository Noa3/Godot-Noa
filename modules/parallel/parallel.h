/**************************************************************************/
/*  parallel.h                                                            */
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

#include "parallel_job.h"

#include "core/object/object.h"
#include "core/os/mutex.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "core/variant/dictionary.h"

// Splits work over all cores. The `Parallel` singleton.
class Parallel : public Object {
	GDCLASS(Parallel, Object);
	friend class ParallelJob;

	static Parallel *singleton;

	struct Claim {
		int readers = 0;
		bool writer = false;
		String owner;
	};

	Mutex claims_mutex;
	HashMap<String, Claim> claim_map;
	Mutex jobs_mutex;
	LocalVector<Ref<ParallelJob>> active_jobs;

	static bool _identity(const Variant &p_value, String &r_key, String &r_name);
	// Fills r_claims from the `reads` and `writes` lists and takes them for the job. Returns an error text, empty if fine.
	String _acquire_claims(ParallelJob *p_job, const Variant &p_reads, const Variant &p_writes, Vector<Pair<String, bool>> &r_claims);
	void _release_claims(ParallelJob *p_job);
	void _job_started(const Ref<ParallelJob> &p_job);
	void _job_ended(ParallelJob *p_job);

	Ref<ParallelJob> _make_job(ParallelJob::Mode p_mode, int p_count, const Callable &p_action, const Dictionary &p_options);

protected:
	static void _bind_methods();

public:
	static Parallel *get_singleton() { return singleton; }

	Ref<ParallelJob> run(const Callable &p_action, const Dictionary &p_options = Dictionary());
	Ref<ParallelJob> for_each(int p_count, const Callable &p_action, const Dictionary &p_options = Dictionary());
	Ref<ParallelJob> for_range(int p_count, const Callable &p_action, const Dictionary &p_options = Dictionary());
	Ref<ParallelJob> collect(int p_count, const Callable &p_action, const Dictionary &p_options = Dictionary());

	int get_thread_count() const;
	int get_active_job_count() const;
	void wait_for_all();

	Parallel();
	~Parallel();
};
