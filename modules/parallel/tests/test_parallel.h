/**************************************************************************/
/*  test_parallel.h                                                       */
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

#include "../parallel.h"

#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "core/templates/safe_refcount.h"
#include "tests/test_macros.h"

namespace TestParallel {

static Vector<int64_t> each_results;
static SafeNumeric<int> finished_count;
static SafeFlag release_flag;

static void write_square(int p_index) {
	each_results.write[p_index] = (int64_t)p_index * p_index;
}

static Variant squares_of_range(int p_from, int p_to) {
	PackedInt32Array out;
	for (int i = p_from; i < p_to; i++) {
		out.push_back(i * 2);
	}
	return out;
}

static Variant wrong_size(int p_from, int p_to) {
	return PackedInt32Array();
}

static Variant answer() {
	return 42;
}

static void wait_for_release() {
	while (!release_flag.is_set()) {
		OS::get_singleton()->delay_usec(200);
	}
}

static void count_finished() {
	finished_count.increment();
}

TEST_CASE("[Modules][Parallel] for_each calls the function once for every index") {
	const int count = 10007;
	each_results.resize(count);
	each_results.fill(-1);
	Ref<ParallelJob> job = Parallel::get_singleton()->for_each(count, callable_mp_static(&write_square));
	job->wait();
	CHECK(job->is_done());
	CHECK_FALSE(job->is_failed());
	bool all_right = true;
	for (int i = 0; i < count; i++) {
		all_right = all_right && each_results[i] == (int64_t)i * i;
	}
	CHECK(all_right);
	CHECK(job->get_progress() == 1.0f);
}

TEST_CASE("[Modules][Parallel] collect joins the results in order, whatever the batch size") {
	const int count = 50021;
	const int sizes[] = { 0, 1, 7, 1000, 100000 };
	for (int batch : sizes) {
		Dictionary options;
		if (batch > 0) {
			options["batch_size"] = batch;
		}
		Ref<ParallelJob> job = Parallel::get_singleton()->collect(count, callable_mp_static(&squares_of_range), options);
		PackedInt32Array result = job->wait();
		REQUIRE(result.size() == count);
		bool in_order = true;
		for (int i = 0; i < count; i++) {
			in_order = in_order && result[i] == i * 2;
		}
		CHECK_MESSAGE(in_order, "batch size ", batch);
	}
}

TEST_CASE("[Modules][Parallel] collect with no elements gives an empty array") {
	Ref<ParallelJob> job = Parallel::get_singleton()->collect(0, callable_mp_static(&squares_of_range));
	Array result = job->wait();
	CHECK(job->is_done());
	CHECK_FALSE(job->is_failed());
	CHECK(result.is_empty());
}

TEST_CASE("[Modules][Parallel] run gives the return value") {
	Ref<ParallelJob> job = Parallel::get_singleton()->run(callable_mp_static(&answer));
	CHECK((int)job->wait() == 42);
	CHECK((int)job->get_result() == 42);
}

TEST_CASE("[Modules][Parallel] a result of the wrong size fails the job with a clear error") {
	ERR_PRINT_OFF;
	Ref<ParallelJob> job = Parallel::get_singleton()->collect(100, callable_mp_static(&wrong_size));
	job->wait();
	ERR_PRINT_ON;
	CHECK(job->is_failed());
	CHECK(job->get_error().contains("exact_size"));

	Dictionary options;
	options["exact_size"] = false;
	job = Parallel::get_singleton()->collect(100, callable_mp_static(&wrong_size), options);
	job->wait();
	CHECK_FALSE(job->is_failed());
}

TEST_CASE("[Modules][Parallel] bad options and bad calls fail the job and do not run it") {
	ERR_PRINT_OFF;
	Dictionary options;
	options["batchsize"] = 4;
	Ref<ParallelJob> job = Parallel::get_singleton()->for_each(10, callable_mp_static(&write_square), options);
	CHECK(job->is_failed());
	CHECK(job->get_error().contains("batchsize"));
	CHECK(job->is_done());

	job = Parallel::get_singleton()->for_each(-1, callable_mp_static(&write_square));
	CHECK(job->is_failed());

	job = Parallel::get_singleton()->for_each(10, Callable());
	CHECK(job->is_failed());

	Dictionary bad_list;
	bad_list["writes"] = 5;
	job = Parallel::get_singleton()->run(callable_mp_static(&answer), bad_list);
	CHECK(job->is_failed());
	ERR_PRINT_ON;
}

TEST_CASE("[Modules][Parallel] two jobs cannot write the same data at the same time") {
	Array shared;
	Array other;
	Array shared_list;
	shared_list.push_back(shared);
	Array other_list;
	other_list.push_back(other);
	Array both_list;
	both_list.push_back(shared);
	both_list.push_back(other);

	release_flag.clear();
	Dictionary writer_options;
	writer_options["writes"] = shared_list;
	writer_options["description"] = "slow writer";
	Ref<ParallelJob> writer = Parallel::get_singleton()->run(callable_mp_static(&wait_for_release), writer_options);
	CHECK_FALSE(writer->is_failed());

	ERR_PRINT_OFF;
	Dictionary second_options;
	second_options["writes"] = shared_list;
	Ref<ParallelJob> second = Parallel::get_singleton()->run(callable_mp_static(&answer), second_options);
	CHECK(second->is_failed());
	CHECK(second->get_error().contains("slow writer"));

	Dictionary reader_options;
	reader_options["reads"] = shared_list;
	Ref<ParallelJob> reader = Parallel::get_singleton()->run(callable_mp_static(&answer), reader_options);
	CHECK(reader->is_failed());
	ERR_PRINT_ON;

	// Other data is not affected.
	Dictionary free_options;
	free_options["writes"] = other_list;
	free_options["high_priority"] = true; // The slow writer holds the one slot for ordinary tasks.
	Ref<ParallelJob> free_job = Parallel::get_singleton()->run(callable_mp_static(&answer), free_options);
	CHECK_FALSE(free_job->is_failed());
	free_job->wait();

	release_flag.set();
	writer->wait();

	// The data is free again.
	Ref<ParallelJob> again = Parallel::get_singleton()->run(callable_mp_static(&answer), second_options);
	CHECK_FALSE(again->is_failed());
	again->wait();
}

TEST_CASE("[Modules][Parallel] jobs may read the same data together") {
	Array shared;
	Array list;
	list.push_back(shared);
	Dictionary options;
	options["reads"] = list;
	Ref<ParallelJob> first = Parallel::get_singleton()->run(callable_mp_static(&answer), options);
	Ref<ParallelJob> second = Parallel::get_singleton()->run(callable_mp_static(&answer), options);
	CHECK_FALSE(first->is_failed());
	CHECK_FALSE(second->is_failed());
	first->wait();
	second->wait();
}

TEST_CASE("[Modules][Parallel] the finished signal comes once, after the job ends, and never in the same call") {
	finished_count.set(0);
	Ref<ParallelJob> job = Parallel::get_singleton()->run(callable_mp_static(&answer));
	job->connect("finished", callable_mp_static(&count_finished));
	CHECK(finished_count.get() == 0);
	job->wait();
	CHECK(finished_count.get() == 0);
	MessageQueue::get_singleton()->flush();
	CHECK(finished_count.get() == 1);
	MessageQueue::get_singleton()->flush();
	CHECK(finished_count.get() == 1);

	ERR_PRINT_OFF;
	Ref<ParallelJob> failed = Parallel::get_singleton()->for_each(-5, callable_mp_static(&write_square));
	ERR_PRINT_ON;
	failed->connect("finished", callable_mp_static(&count_finished));
	MessageQueue::get_singleton()->flush();
	CHECK(finished_count.get() == 2);
}

TEST_CASE("[Modules][Parallel] finished jobs are forgotten") {
	Parallel::get_singleton()->wait_for_all();
	MessageQueue::get_singleton()->flush();
	CHECK(Parallel::get_singleton()->get_active_job_count() == 0);
}

} // namespace TestParallel
