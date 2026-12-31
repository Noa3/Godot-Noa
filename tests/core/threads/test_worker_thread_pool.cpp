/**************************************************************************/
/*  test_worker_thread_pool.cpp                                           */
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

TEST_FORCE_LINK(test_worker_thread_pool)

#include "core/object/callable_mp.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/templates/hash_set.h"

namespace TestWorkerThreadPool {

static LocalVector<SafeNumeric<int>> counter;
static SafeFlag exit;

static void static_test(void *p_arg) {
	counter[(uint64_t)p_arg].increment();
	counter[0].add(2);
}
static void static_callable_test() {
	counter[0].sub(2);
}
TEST_CASE("[WorkerThreadPool] Process threads using individual tasks") {
	for (int iterations = 0; iterations < 500; iterations++) {
		const int count = Math::pow(2.0f, Math::random(0.0f, 5.0f));
		const bool low_priority = Math::rand() % 2;

		LocalVector<WorkerThreadPool::TaskID> tasks1;
		LocalVector<WorkerThreadPool::TaskID> tasks2;
		tasks1.resize(count);
		tasks2.resize(count);

		counter.clear();
		counter.resize(count);
		for (int i = 0; i < count; i++) {
			tasks1[i] = WorkerThreadPool::get_singleton()->add_native_task(static_test, (void *)(uintptr_t)i, low_priority);
			tasks2[i] = WorkerThreadPool::get_singleton()->add_task(callable_mp_static(static_callable_test), !low_priority);
		}
		for (int i = 0; i < count; i++) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(tasks1[i]);
			WorkerThreadPool::get_singleton()->wait_for_task_completion(tasks2[i]);
		}

		bool all_run_once = true;
		for (int i = 0; i < count; i++) {
			//Reduce number of check messages
			all_run_once &= counter[i].get() == 1;
		}
		CHECK(all_run_once);
	}
}

static void static_group_test(void *p_arg, uint32_t p_index) {
	counter[p_index].increment();
	counter[0].add((uintptr_t)p_arg);
}
static void static_callable_group_test(uint32_t p_index) {
	counter[p_index].increment();
	counter[0].sub(2);
}
TEST_CASE("[WorkerThreadPool] Process elements using group tasks") {
	for (int iterations = 0; iterations < 500; iterations++) {
		const int count = Math::pow(2.0f, Math::random(0.0f, 5.0f));
		const int tasks = Math::pow(2.0f, Math::random(0.0f, 5.0f));
		const bool low_priority = Math::rand() % 2;

		counter.clear();
		counter.resize(count);
		WorkerThreadPool::GroupID group1 = WorkerThreadPool::get_singleton()->add_native_group_task(static_group_test, (void *)2, count, tasks, !low_priority);
		WorkerThreadPool::GroupID group2 = WorkerThreadPool::get_singleton()->add_group_task(callable_mp_static(static_callable_group_test), count, tasks, low_priority);
		WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group1);
		WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group2);

		bool all_run_once = true;
		for (int i = 0; i < count; i++) {
			//Reduce number of check messages
			all_run_once &= counter[i].get() == 2;
		}
		CHECK(all_run_once);
	}
}

static void static_count_group_test(void *p_arg, uint32_t p_index) {
	counter[p_index].increment();
}
TEST_CASE("[WorkerThreadPool] Group tasks run every element exactly once, whatever the batch size") {
	// Sizes around the batch limits, fewer elements than tasks, and many cheap elements.
	const int sizes[] = { 1, 2, 3, 7, 16, 17, 255, 1023, 1024, 1025, 4097, 100000 };
	const int task_counts[] = { 1, 2, 3, 8, 64 };
	for (int count : sizes) {
		for (int tasks : task_counts) {
			counter.clear();
			counter.resize(count);
			WorkerThreadPool::GroupID group = WorkerThreadPool::get_singleton()->add_native_group_task(static_count_group_test, nullptr, count, tasks, true);
			WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group);

			int runs_wrong = 0;
			for (int i = 0; i < count; i++) {
				if (counter[i].get() != 1) {
					runs_wrong++;
				}
			}
			CHECK_MESSAGE(runs_wrong == 0, vformat("%d elements, %d tasks: %d elements did not run exactly once.", count, tasks, runs_wrong));
		}
	}
}

TEST_CASE("[WorkerThreadPool] Group task with default task count and fewer elements than threads") {
	const int count = 2;
	counter.clear();
	counter.resize(count);
	WorkerThreadPool::GroupID group = WorkerThreadPool::get_singleton()->add_native_group_task(static_count_group_test, nullptr, count, -1, true);
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group);
	CHECK(counter[0].get() == 1);
	CHECK(counter[1].get() == 1);
}

static Mutex ramp_mutex;
static HashSet<Thread::ID> ramp_threads;
static void static_slow_group_test(void *p_arg, uint32_t p_index) {
	// An element that takes about 100 microseconds, so a group of a few hundred of them is worth many workers.
	const uint64_t end = OS::get_singleton()->get_ticks_usec() + 100;
	while (OS::get_singleton()->get_ticks_usec() < end) {
	}
	counter[p_index].increment();
	MutexLock lock(ramp_mutex);
	ramp_threads.insert(Thread::get_caller_id());
}

TEST_CASE("[WorkerThreadPool] Group tasks with the automatic count start small, ramp up, and run every element once") {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const int threads = pool->get_thread_count();
	if (threads < 2) {
		return;
	}
	// Start with one task, allow all threads, wake more once an element is known to take long.
	pool->set_group_tuning(threads, 200, 1);

	// Long elements: every element runs once, and more than one worker takes part.
	const int count = 2000;
	counter.clear();
	counter.resize(count);
	ramp_threads.clear();
	WorkerThreadPool::GroupID group = pool->add_native_group_task(static_slow_group_test, nullptr, count, -1, true);
	pool->wait_for_group_task_completion(group);
	int wrong = 0;
	for (int i = 0; i < count; i++) {
		wrong += counter[i].get() != 1;
	}
	CHECK(wrong == 0);
	CHECK(ramp_threads.size() >= 2);

	// Cheap elements and every size around the start wave: every element runs exactly once.
	const int sizes[] = { 1, 2, 7, 8, 9, 63, 64, 65, 1000, 100000 };
	for (int n : sizes) {
		counter.clear();
		counter.resize(n);
		WorkerThreadPool::GroupID g = pool->add_native_group_task(static_count_group_test, nullptr, n, -1, true);
		pool->wait_for_group_task_completion(g);
		int bad = 0;
		for (int i = 0; i < n; i++) {
			bad += counter[i].get() != 1;
		}
		CHECK_MESSAGE(bad == 0, vformat("%d elements: %d did not run exactly once.", n, bad));
	}

	// Ramp switched off: all at once, same result.
	pool->set_group_tuning(threads, 0, 1);
	counter.clear();
	counter.resize(count);
	group = pool->add_native_group_task(static_slow_group_test, nullptr, count, -1, true);
	pool->wait_for_group_task_completion(group);
	wrong = 0;
	for (int i = 0; i < count; i++) {
		wrong += counter[i].get() != 1;
	}
	CHECK(wrong == 0);

	pool->set_group_tuning(0, 200, 2); // Back to the defaults (the width is clamped to the thread count).
}

static void static_uneven_group_test(void *p_arg, uint32_t p_element) {
	const uint32_t p_index = p_element + uint32_t(reinterpret_cast<uintptr_t>(p_arg)); // Slice of the counters of this group.
	// The first element is long and the others are cheap. The thread that runs the long one asks for more workers
	// (its measurement says the rest of the group is long) while the other thread, which only saw cheap elements,
	// runs the group out of elements, which is the moment the number of tasks of the group must not change anymore.
	const uint64_t spin_usec = p_element == 0 ? 500 : 1;
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	while (OS::get_singleton()->get_ticks_usec() - start < spin_usec) {
	}
	counter[p_index].increment();
}

TEST_CASE("[WorkerThreadPool] Groups that wake more workers while their elements run out are freed exactly once") {
	// Stress test for the accounting that frees a group: the number of tasks of a group can still grow while its
	// elements run out (a ramp-up posts more tasks), and the thread that frees the group must know the final
	// number. The test stretches the critical places on purpose (set_group_test_delay). Against the unfixed
	// accounting (number read without task_mutex) this crashes with a use after free every time.
	WorkerThreadPool pool(false);
	pool.init(12, 0.3, 12, 200);
	// Two start tasks, a very low wake-up threshold: every probe batch wants to wake more workers.
	pool.set_group_tuning(12, 200, 2);
	pool.set_group_test_delay(3000);

	const int groups_at_once = 1;
	const int rounds = 40;
	const int count = 700;
	counter.clear();
	counter.resize(count * groups_at_once);
	int wrong = 0;
	for (int r = 0; r < rounds; r++) {
		for (int i = 0; i < count * groups_at_once; i++) {
			counter[i].set(0);
		}
		WorkerThreadPool::GroupID ids[groups_at_once];
		for (int g = 0; g < groups_at_once; g++) {
			// Each group counts into its own slice of the counters.
			ids[g] = pool.add_native_group_task(static_uneven_group_test, reinterpret_cast<void *>(uintptr_t(g * count)), count, -1, true);
		}
		// Wait in a different order than they were added.
		for (int g = groups_at_once - 1; g >= 0; g--) {
			pool.wait_for_group_task_completion(ids[g]);
		}
		for (int i = 0; i < count * groups_at_once; i++) {
			wrong += counter[i].get() != 1;
		}
	}
	CHECK(wrong == 0);
	CHECK_MESSAGE(pool.get_group_accounting_errors() == 0, "A group was freed with a stale number of users.");
	pool.finish();
}

TEST_CASE("[WorkerThreadPool] Synchronous group task runs every element exactly once") {
	const int sizes[] = { 1, 2, 3, 5, 31, 64, 1000, 5000, 100000 };
	const int task_counts[] = { -1, 1, 2, 3, 100 };
	for (int count : sizes) {
		for (int tasks : task_counts) {
			counter.clear();
			counter.resize(count);
			WorkerThreadPool::get_singleton()->run_native_group_task(static_count_group_test, nullptr, count, tasks);

			int runs_wrong = 0;
			for (int i = 0; i < count; i++) {
				if (counter[i].get() != 1) {
					runs_wrong++;
				}
			}
			CHECK_MESSAGE(runs_wrong == 0, vformat("%d elements, %d tasks: %d elements did not run exactly once.", count, tasks, runs_wrong));
		}
	}
	// Nothing to do must not hang.
	WorkerThreadPool::get_singleton()->run_native_group_task(static_count_group_test, nullptr, 0);
}

static void static_nested_group_test(void *p_arg, uint32_t p_index) {
	// A synchronous group started from inside a pool task (and from inside a synchronous group).
	WorkerThreadPool::get_singleton()->run_native_group_task(static_count_group_test, nullptr, 50);
	counter[100].increment();
}
TEST_CASE("[WorkerThreadPool] Synchronous group task inside group tasks") {
	for (int round = 0; round < 50; round++) {
		counter.clear();
		counter.resize(101);
		WorkerThreadPool::get_singleton()->run_native_group_task(static_nested_group_test, nullptr, 20);
		// 20 outer elements, each runs 50 inner elements counting into slots 0..49 and one into slot 100.
		bool ok = counter[100].get() == 20;
		for (int i = 0; i < 50; i++) {
			ok &= counter[i].get() == 20;
		}
		CHECK(ok);
	}
}

static void static_slot_test(void *p_arg) {
	counter[(uint64_t)p_arg].increment();
}
TEST_CASE("[WorkerThreadPool] Synchronous group task next to other tasks") {
	for (int round = 0; round < 200; round++) {
		counter.clear();
		counter.resize(400);
		LocalVector<WorkerThreadPool::TaskID> ids;
		for (int i = 0; i < 20; i++) {
			ids.push_back(WorkerThreadPool::get_singleton()->add_native_task(static_slot_test, (void *)(uintptr_t)(300 + i), i % 2 == 0));
		}
		WorkerThreadPool::get_singleton()->run_native_group_task(static_count_group_test, nullptr, 200, round % 7 == 0 ? 2 : -1);
		for (WorkerThreadPool::TaskID id : ids) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(id);
		}
		bool ok = true;
		for (int i = 0; i < 200; i++) {
			ok &= counter[i].get() == 1;
		}
		for (int i = 300; i < 320; i++) {
			ok &= counter[i].get() == 1;
		}
		CHECK(ok);
	}
}

static Mutex hint_mutex;
static HashSet<Thread::ID> hint_threads;
static uint64_t hint_spin_usec = 0;
static void static_hint_test(void *p_arg, uint32_t p_index) {
	if (hint_spin_usec > 0) {
		const uint64_t end = OS::get_singleton()->get_ticks_usec() + hint_spin_usec;
		while (OS::get_singleton()->get_ticks_usec() < end) {
		}
	}
	counter[p_index].increment();
	MutexLock lock(hint_mutex);
	hint_threads.insert(Thread::get_caller_id());
}

TEST_CASE("[WorkerThreadPool] Synchronous group with a cost hint runs small groups on the caller and big ones on the pool") {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	pool->set_sync_group_inline_us(20);
	WorkerThreadPool::GroupCostHint hint;

	// Cheap elements: the first call learns the cost, the following calls stay on the calling thread.
	hint_spin_usec = 0;
	for (int round = 0; round < 20; round++) {
		counter.clear();
		counter.resize(8);
		hint_threads.clear();
		pool->run_native_group_task(static_hint_test, nullptr, 8, -1, String(), &hint);
		int wrong = 0;
		for (int i = 0; i < 8; i++) {
			wrong += counter[i].get() != 1;
		}
		CHECK(wrong == 0);
		if (round >= 2) {
			const bool only_caller = hint_threads.size() == 1 && hint_threads.has(Thread::get_caller_id());
			CHECK_MESSAGE(only_caller, "A group below the cutoff left the calling thread.");
		}
	}
	CHECK(hint.run_inline);

	// Long elements: the estimate is far above the cutoff, so the group goes back to the pool and every element still runs once.
	if (pool->get_thread_count() >= 2) {
		hint_spin_usec = 200;
		int rounds_on_pool = 0;
		for (int round = 0; round < 200 && rounds_on_pool == 0; round++) {
			counter.clear();
			counter.resize(400);
			hint_threads.clear();
			pool->run_native_group_task(static_hint_test, nullptr, 400, -1, String(), &hint);
			int wrong = 0;
			for (int i = 0; i < 400; i++) {
				wrong += counter[i].get() != 1;
			}
			CHECK(wrong == 0);
			rounds_on_pool += hint_threads.size() > 1 ? 1 : 0;
		}
		CHECK_MESSAGE(rounds_on_pool > 0, "A group of 80 ms of work never used another thread.");
		CHECK_FALSE(hint.run_inline);
	}
	hint_spin_usec = 0;

	// Switched off: always the pool path, same result.
	pool->set_sync_group_inline_us(0);
	WorkerThreadPool::GroupCostHint off_hint;
	for (int round = 0; round < 5; round++) {
		counter.clear();
		counter.resize(8);
		pool->run_native_group_task(static_hint_test, nullptr, 8, -1, String(), &off_hint);
		int wrong = 0;
		for (int i = 0; i < 8; i++) {
			wrong += counter[i].get() != 1;
		}
		CHECK(wrong == 0);
	}
	CHECK(off_hint.usec_per_element < 0.0f);
	pool->set_sync_group_inline_us(20);
}

static LocalVector<uint32_t> bench_results;
static void static_cheap_work(void *p_arg, uint32_t p_index) {
	// Small element (a few dozen ns): arithmetic steps, written to its own slot so it can't be optimized away.
	uint32_t v = p_index * 2654435761u;
	for (int i = 0; i < 48; i++) {
		v = v * 1664525u + 1013904223u;
	}
	bench_results[p_index] = v;
}
TEST_CASE("[WorkerThreadPool][.bench] Group task scaling with cheap elements") {
	// Not run by default: `--test --test-case="*Group task scaling*" --no-skip`.
	// Prints microseconds per group for different element counts and task counts (= threads used).
	bench_results.resize(200000);
	const int max_tasks = MAX(1, WorkerThreadPool::get_singleton()->get_thread_count());
	const int counts[] = { 2, 8, 64, 1000, 200000 };
	for (int count : counts) {
		const int rounds = count >= 100000 ? 30 : 2000;
		// tasks = 0 stands for the automatic count (-1); negative values are the automatic count with that many
		// start tasks (-1 = one, -2 = two), to compare start waves.
		for (int tasks = -2; tasks <= max_tasks; tasks = (tasks == 0 ? 1 : (tasks < 1 ? tasks + 1 : tasks * 2))) {
			if (tasks < 0) {
				WorkerThreadPool::get_singleton()->set_group_tuning(max_tasks, 200, -tasks);
			} else if (tasks == 0) {
				WorkerThreadPool::get_singleton()->set_group_tuning(max_tasks, 200, 2);
			}
			uint64_t start = OS::get_singleton()->get_ticks_usec();
			for (int r = 0; r < rounds; r++) {
				WorkerThreadPool::GroupID group = WorkerThreadPool::get_singleton()->add_native_group_task(static_cheap_work, nullptr, count, tasks <= 0 ? -1 : tasks, true);
				WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group);
			}
			uint64_t elapsed = OS::get_singleton()->get_ticks_usec() - start;
			print_line(vformat("BENCH elements=%d tasks=%s us_per_group=%.1f", count, tasks < 0 ? vformat("auto-start%d", -tasks) : (tasks == 0 ? String("auto") : itos(tasks)), (double)elapsed / rounds));

			start = OS::get_singleton()->get_ticks_usec();
			for (int r = 0; r < rounds; r++) {
				WorkerThreadPool::get_singleton()->run_native_group_task(static_cheap_work, nullptr, count, tasks <= 0 ? -1 : tasks);
			}
			uint64_t elapsed_sync = OS::get_singleton()->get_ticks_usec() - start;
			WorkerThreadPool::GroupCostHint hint;
			start = OS::get_singleton()->get_ticks_usec();
			for (int r = 0; r < rounds; r++) {
				WorkerThreadPool::get_singleton()->run_native_group_task(static_cheap_work, nullptr, count, tasks <= 0 ? -1 : tasks, String(), &hint);
			}
			uint64_t elapsed_hint = OS::get_singleton()->get_ticks_usec() - start;
			print_line(vformat("BENCH elements=%d tasks=%s sync_hint_us_per_group=%.1f", count, tasks < 0 ? vformat("auto-start%d", -tasks) : (tasks == 0 ? String("auto") : itos(tasks)), (double)elapsed_hint / rounds));
			print_line(vformat("BENCH elements=%d tasks=%s sync_us_per_group=%.1f", count, tasks < 0 ? vformat("auto-start%d", -tasks) : (tasks == 0 ? String("auto") : itos(tasks)), (double)elapsed_sync / rounds));
		}
	}
	CHECK(bench_results[1] != 0);
}

static void static_test_daemon(void *p_arg) {
	while (!exit.is_set()) {
		counter[0].add(1);
		WorkerThreadPool::get_singleton()->yield();
	}
}

static void static_busy_task(void *p_arg) {
	while (!exit.is_set()) {
		OS::get_singleton()->delay_usec(1);
	}
}

static void static_legit_task(void *p_arg) {
	*((bool *)p_arg) = counter[0].get() > 0;
	counter[1].add(1);
}

TEST_CASE("[WorkerThreadPool] Run a yielding daemon as the only hope for other tasks to run") {
	exit.clear();
	counter.clear();
	counter.resize(2);

	WorkerThreadPool::TaskID daemon_task_id = WorkerThreadPool::get_singleton()->add_native_task(static_test_daemon, nullptr, true);

	int num_threads = WorkerThreadPool::get_singleton()->get_thread_count();

	// Keep all the other threads busy.
	LocalVector<WorkerThreadPool::TaskID> task_ids;
	for (int i = 0; i < num_threads - 1; i++) {
		task_ids.push_back(WorkerThreadPool::get_singleton()->add_native_task(static_busy_task, nullptr, true));
	}

	LocalVector<bool> legit_task_needed_yield;
	int legit_tasks_count = num_threads * 4;
	legit_task_needed_yield.resize(legit_tasks_count);
	for (int i = 0; i < legit_tasks_count; i++) {
		legit_task_needed_yield[i] = false;
		task_ids.push_back(WorkerThreadPool::get_singleton()->add_native_task(static_legit_task, &legit_task_needed_yield[i], i >= legit_tasks_count / 2));
	}

	while (counter[1].get() != legit_tasks_count) {
		OS::get_singleton()->delay_usec(1);
	}

	exit.set();
	for (uint32_t i = 0; i < task_ids.size(); i++) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(task_ids[i]);
	}
	WorkerThreadPool::get_singleton()->notify_yield_over(daemon_task_id);
	WorkerThreadPool::get_singleton()->wait_for_task_completion(daemon_task_id);

	CHECK_MESSAGE(counter[0].get() > 0, "Daemon task should have looped at least once.");
	CHECK_MESSAGE(counter[1].get() == legit_tasks_count, "All legit tasks should have been able to run.");

	bool all_needed_yield = true;
	for (int i = 0; i < legit_tasks_count; i++) {
		if (!legit_task_needed_yield[i]) {
			all_needed_yield = false;
			break;
		}
	}
	CHECK_MESSAGE(all_needed_yield, "All legit tasks should have needed the daemon yielding to run.");
}

} // namespace TestWorkerThreadPool
