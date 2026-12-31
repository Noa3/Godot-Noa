/**************************************************************************/
/*  worker_thread_pool.h                                                  */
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

#include "core/object/object.h"
#include "core/os/condition_variable.h"
#include "core/os/memory.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/templates/local_vector.h"
#include "core/templates/paged_allocator.h"
#include "core/templates/safe_refcount.h"
#include "core/templates/self_list.h"
#include "core/variant/callable.h"

class WorkerThreadPool : public Object {
	GDCLASS(WorkerThreadPool, Object)
public:
	enum {
		INVALID_TASK_ID = -1
	};

	typedef int64_t TaskID;
	typedef int64_t GroupID;

private:
	struct Task;

	struct BaseTemplateUserdata {
		virtual void callback() {}
		virtual void callback_indexed(uint32_t p_index) {}
		virtual ~BaseTemplateUserdata() {}
	};

	// Group scheduling: aim for this many batches per worker, and never claim more than the cap in one go.
	// A thread runs the elements of its batch one after the other, so an element that waits for another element of the same
	// group can block for good (documented in WorkerThreadPool.xml).
	static const uint32_t GROUP_BATCHES_PER_WORKER = 16;
	static const uint32_t GROUP_MAX_BATCH = 1024;
	// How many more threads a thread wakes when it takes a task and more are waiting (run_native_group_task()).
	static const uint32_t CASCADE_FAN_OUT = 2;

	// Groups that ask for the automatic number of tasks (add_*_group_task with tasks = -1) start with a few tasks and
	// wake more only when the work that is left is worth the wake-up (see _group_ramp_up). GROUP_PROBE_BATCH is the
	// size of the elements a task runs to measure how long an element takes, group_start_tasks the first wave.
	static const uint32_t GROUP_PROBE_BATCH = 8; // At most; a small group probes with a sixteenth of its elements.
	static const uint32_t GROUP_PROBE_BATCHES = 2;

	struct Group {
		GroupID self = -1;
		SafeNumeric<uint32_t> index;
		// Keep the counter that every worker bumps while claiming work away from the one bumped when
		// finishing it: with many cores they would otherwise share a cache line and fight over it.
		uint8_t cache_line_padding[64] = {};
		SafeNumeric<uint32_t> completed_index;
		uint32_t max = 0;
		Semaphore done_semaphore;
		SafeFlag completed;
		SafeNumeric<uint32_t> finished;
		// Tasks posted so far. It only grows while the group ramps up, and only before the group completes
		// (a task that wakes more runs before it reports its own batch as done).
		SafeNumeric<uint32_t> tasks_used;
		// What is needed to post more tasks later: tasks not posted yet, and the prototype of a task.
		SafeNumeric<uint32_t> ramp_pending;
		bool high_priority = false;
		Callable callable;
		void (*native_group_func)(void *, uint32_t) = nullptr;
		void *native_func_userdata = nullptr;
		BaseTemplateUserdata *template_userdata = nullptr;
		String description;
	};

	struct Task {
		TaskID self = -1;
		Callable callable;
		void (*native_func)(void *) = nullptr;
		void (*native_group_func)(void *, uint32_t) = nullptr;
		void *native_func_userdata = nullptr;
		String description;
		Semaphore done_semaphore; // For user threads awaiting.
		bool completed : 1;
		bool pending_notify_yield_over : 1;
		// Set by `notify_yield_over()` for a task that is yielding. Kept per task (and not per thread), so a task
		// nested on the same thread (run while this one waits) cannot take the notification meant for it.
		bool yield_is_over : 1;
		bool is_pump_task : 1;
		Group *group = nullptr;
		SelfList<Task> task_elem;
		uint32_t waiting_pool = 0;
		uint32_t waiting_user = 0;
		bool low_priority = false;
		BaseTemplateUserdata *template_userdata = nullptr;
		int pool_thread_index = -1;

		void free_template_userdata();
		Task() :
				completed(false),
				pending_notify_yield_over(false),
				yield_is_over(false),
				is_pump_task(false),
				task_elem(this) {}
	};

	static const uint32_t TASKS_PAGE_SIZE = 1024;
	static const uint32_t GROUPS_PAGE_SIZE = 256;

	PagedAllocator<Task, false, TASKS_PAGE_SIZE> task_allocator;
	PagedAllocator<Group, false, GROUPS_PAGE_SIZE> group_allocator;

	SelfList<Task>::List low_priority_task_queue;
	SelfList<Task>::List task_queue;

	BinaryMutex task_mutex;

	struct ThreadData {
		static Task *const YIELDING; // Too bad constexpr doesn't work here.

		uint32_t index = 0;
		Thread thread;
		bool signaled : 1;
		bool pre_exited_languages : 1;
		bool exited_languages : 1;
		bool has_pump_task : 1; // Threads can only have one pump task.
		Task *current_task = nullptr;
		Task *awaited_task = nullptr; // Null if not awaiting the condition variable, or special value (YIELDING).
		ConditionVariable cond_var;
		WorkerThreadPool *pool = nullptr;

		ThreadData() :
				signaled(false),
				pre_exited_languages(false),
				exited_languages(false),
				has_pump_task(false) {}
	};

	TightLocalVector<ThreadData> threads;
	enum Runlevel {
		RUNLEVEL_NORMAL,
		RUNLEVEL_PRE_EXIT_LANGUAGES, // Block adding new tasks
		RUNLEVEL_EXIT_LANGUAGES, // All threads detach from scripting threads.
		RUNLEVEL_EXIT,
	} runlevel = RUNLEVEL_NORMAL;
	union { // Cleared on every runlevel change.
		struct {
			uint32_t num_idle_threads;
		} pre_exit_languages;
		struct {
			uint32_t num_exited_threads;
		} exit_languages;
	} runlevel_data;
	ConditionVariable control_cond_var;

	HashMap<Thread::ID, int> thread_ids;
	HashMap<
			TaskID,
			Task *,
			HashMapHasherDefault,
			HashMapComparatorDefault<TaskID>,
			PagedAllocator<HashMapElement<TaskID, Task *>, false, TASKS_PAGE_SIZE>>
			tasks;
	HashMap<
			GroupID,
			Group *,
			HashMapHasherDefault,
			HashMapComparatorDefault<GroupID>,
			PagedAllocator<HashMapElement<GroupID, Group *>, false, GROUPS_PAGE_SIZE>>
			groups;

	uint32_t max_low_priority_threads = 0;
	uint32_t low_priority_threads_used = 0;
	uint32_t notify_index = 0; // For rotating across threads, no help distributing load.
	// Tasks that sit in the queue without any thread having been woken for them (see run_native_group_task()).
	// Threads that pick up a task wake further threads while this is not zero, so the poster does not
	// have to make one system call per thread.
	uint32_t unnotified_tasks = 0;

	uint64_t last_task = 1;
	int pump_task_count = 0;

	static HashMap<StringName, WorkerThreadPool *> named_pools;

	static void _thread_function(void *p_user);

	void _process_task(Task *p_task);

	uint32_t group_width = 0; // Tasks of a group with the automatic task count, at most.
	uint32_t group_ramp_min_us = 200; // Work per worker (microseconds) that justifies waking another one; 0 = wake all at once.
	uint32_t group_start_tasks = 2; // Tasks of the first wave of a group with the automatic task count.
	uint32_t sync_group_inline_us = 20; // See GroupCostHint.
	uint32_t _group_get_final_users(Group *p_group);
	void _group_test_delay();
	void _group_check_final_users(Group *p_group, uint32_t p_max_users);
	SafeNumeric<uint32_t> group_test_delay_usec; // Set by tests only.
	SafeNumeric<uint32_t> group_accounting_errors; // Only ever raised if the accounting that frees groups is broken.
	void _group_ramp_up(Group *p_group, uint32_t p_remaining_elements, uint64_t p_probe_usec, uint32_t p_probe_elements);

	void _post_tasks(Task **p_tasks, uint32_t p_count, bool p_high_priority, MutexLock<BinaryMutex> &p_lock, bool p_pump_task, uint32_t p_notify_limit = UINT32_MAX);
	void _cascade_wake(const ThreadData *p_current_thread_data);
	bool _run_group_elements(Group *p_group, void (*p_native_func)(void *, uint32_t), void *p_native_userdata, BaseTemplateUserdata *p_template_userdata, const Callable &p_callable, uint32_t *r_elements_run = nullptr);
	void _cancel_unstarted_group_tasks(Group *p_group);
	void _notify_threads(const ThreadData *p_current_thread_data, uint32_t p_process_count, uint32_t p_promote_count);

	bool _try_promote_low_priority_task();

	static WorkerThreadPool *singleton;

#ifdef THREADS_ENABLED
	static const uint32_t MAX_UNLOCKABLE_LOCKS = 2;
	struct UnlockableLocks {
		THREADING_NAMESPACE::unique_lock<THREADING_NAMESPACE::mutex> *ulock = nullptr;
		uint32_t rc = 0;
	};
	static thread_local UnlockableLocks unlockable_locks[MAX_UNLOCKABLE_LOCKS];
#endif

	TaskID _add_task(const Callable &p_callable, void (*p_func)(void *), void *p_userdata, BaseTemplateUserdata *p_template_userdata, bool p_high_priority, const String &p_description, bool p_pump_task = false);
	GroupID _add_group_task(const Callable &p_callable, void (*p_func)(void *, uint32_t), void *p_userdata, BaseTemplateUserdata *p_template_userdata, int p_elements, int p_tasks, bool p_high_priority, const String &p_description, uint32_t p_notify_limit = UINT32_MAX, Group **r_group = nullptr);

	template <typename C, typename M, typename U>
	struct TaskUserData : public BaseTemplateUserdata {
		C *instance;
		M method;
		U userdata;
		virtual void callback() override {
			(instance->*method)(userdata);
		}
	};

	template <typename C, typename M, typename U>
	struct GroupUserData : public BaseTemplateUserdata {
		C *instance;
		M method;
		U userdata;
		virtual void callback_indexed(uint32_t p_index) override {
			(instance->*method)(p_index, userdata);
		}
	};

	void _wait_collaboratively(ThreadData *p_caller_pool_thread, Task *p_task);

	void _switch_runlevel(Runlevel p_runlevel);
	bool _handle_runlevel(ThreadData *p_thread_data, MutexLock<BinaryMutex> &p_lock);

#ifdef THREADS_ENABLED
	static uint32_t _thread_enter_unlock_allowance_zone(THREADING_NAMESPACE::unique_lock<THREADING_NAMESPACE::mutex> &p_ulock);
#endif

	void _lock_unlockable_mutexes();
	void _unlock_unlockable_mutexes();

protected:
	static void _bind_methods();

public:
	template <typename C, typename M, typename U>
	TaskID add_template_task(C *p_instance, M p_method, U p_userdata, bool p_high_priority = false, const String &p_description = String()) {
		typedef TaskUserData<C, M, U> TUD;
		TUD *ud = memnew(TUD);
		ud->instance = p_instance;
		ud->method = p_method;
		ud->userdata = p_userdata;
		return _add_task(Callable(), nullptr, nullptr, ud, p_high_priority, p_description);
	}
	TaskID add_native_task(void (*p_func)(void *), void *p_userdata, bool p_high_priority = false, const String &p_description = String());
	TaskID add_task(const Callable &p_action, bool p_high_priority = false, const String &p_description = String(), bool p_pump_task = false);
	TaskID add_task_bind(const Callable &p_action, bool p_high_priority = false, const String &p_description = String());

	bool is_task_completed(TaskID p_task_id) const;
	Error wait_for_task_completion(TaskID p_task_id);

	void yield();
	void notify_yield_over(TaskID p_task_id);

	template <typename C, typename M, typename U>
	GroupID add_template_group_task(C *p_instance, M p_method, U p_userdata, int p_elements, int p_tasks = -1, bool p_high_priority = false, const String &p_description = String()) {
		typedef GroupUserData<C, M, U> GroupUD;
		GroupUD *ud = memnew(GroupUD);
		ud->instance = p_instance;
		ud->method = p_method;
		ud->userdata = p_userdata;
		return _add_group_task(Callable(), nullptr, nullptr, ud, p_elements, p_tasks, p_high_priority, p_description);
	}
	GroupID add_native_group_task(void (*p_func)(void *, uint32_t), void *p_userdata, int p_elements, int p_tasks = -1, bool p_high_priority = false, const String &p_description = String());

	// Runs `p_elements` calls of `p_func(p_userdata, index)` and returns when all are done. Same as adding a
	// high priority group task and waiting for it right away, but the calling thread takes part in the work
	// and only one pool thread is woken by the caller (it wakes the next ones if there is enough left to do),
	// so a small group is finished by the caller alone without a round trip through other threads.
	// Only for plain computation: elements run on the calling thread too, with that thread's state.
	//
	// A caller that runs the same kind of group again and again (a physics step does every frame) can pass a
	// GroupCostHint that belongs to that call site. The pool remembers how long an element took last time and
	// runs a group whose whole work is below `sync_group_inline_us` on the calling thread alone, without waking
	// any other thread: on a many core machine even the cheapest wake-up costs more than the work. The hint
	// only decides where elements run, never whether they run. One hint per call site, one caller at a time.
	struct GroupCostHint {
		float usec_per_element = -1.0f; // Average cost of an element the last time, negative while unknown.
		uint32_t parallel_hold = 0; // Calls that stay parallel after an estimate turned out too low.
		bool run_inline = false; // The last call ran on the calling thread alone.
	};
	void run_native_group_task(void (*p_func)(void *, uint32_t), void *p_userdata, int p_elements, int p_tasks = -1, const String &p_description = String(), GroupCostHint *p_hint = nullptr);
	template <typename C, typename M, typename U>
	void run_template_group_task(C *p_instance, M p_method, U p_userdata, int p_elements, int p_tasks = -1, const String &p_description = String(), GroupCostHint *p_hint = nullptr) {
		struct Call {
			C *instance;
			M method;
			U userdata;
			static void run(void *p_call, uint32_t p_index) {
				Call *call = static_cast<Call *>(p_call);
				(call->instance->*call->method)(p_index, call->userdata);
			}
		} call = { p_instance, p_method, p_userdata };
		run_native_group_task(&Call::run, &call, p_elements, p_tasks, p_description, p_hint);
	}
	GroupID add_group_task(const Callable &p_action, int p_elements, int p_tasks = -1, bool p_high_priority = false, const String &p_description = String());
	uint32_t get_group_processed_element_count(GroupID p_group) const;
	bool is_group_task_completed(GroupID p_group) const;
	void wait_for_group_task_completion(GroupID p_group);

	_FORCE_INLINE_ int get_thread_count() const {
#ifdef THREADS_ENABLED
		return threads.size();
#else
		return 1;
#endif
	}

	// Note: Do not use this unless you know what you are doing, and it is absolutely necessary. Main thread pool (`get_singleton()`) should be preferred instead.
	static WorkerThreadPool *get_named_pool(const StringName &p_name);

	static WorkerThreadPool *get_singleton() { return singleton; }
	int get_thread_index() const;
	TaskID get_caller_task_id() const;
	GroupID get_caller_group_id() const;

#ifdef THREADS_ENABLED
	_ALWAYS_INLINE_ static uint32_t thread_enter_unlock_allowance_zone(const MutexLock<BinaryMutex> &p_lock) { return _thread_enter_unlock_allowance_zone(p_lock._get_lock()); }
	template <int Tag>
	_ALWAYS_INLINE_ static uint32_t thread_enter_unlock_allowance_zone(const SafeBinaryMutex<Tag> &p_mutex) { return _thread_enter_unlock_allowance_zone(p_mutex._get_lock()); }
	static void thread_exit_unlock_allowance_zone(uint32_t p_zone_id);
#else
	static uint32_t thread_enter_unlock_allowance_zone(const MutexLock<BinaryMutex> &p_lock) { return UINT32_MAX; }
	template <int Tag>
	static uint32_t thread_enter_unlock_allowance_zone(const SafeBinaryMutex<Tag> &p_mutex) { return UINT32_MAX; }
	static void thread_exit_unlock_allowance_zone(uint32_t p_zone_id) {}
#endif

	// Sleeps like `OS::delay_usec()`, but lets go of the locks the calling thread registered with
	// `thread_enter_unlock_allowance_zone()` while it sleeps. Use it instead of a plain sleep when polling
	// for work another thread does, so that thread cannot get stuck on a lock this thread holds.
	static void thread_sleep_unlocking_allowance_zones(uint32_t p_usec);

	// p_group_width: most tasks of a group that asks for the automatic count (0 = the number of physical cores).
	// p_group_ramp_min_us: see group_ramp_min_us.
	void init(int p_thread_count = -1, float p_low_priority_task_ratio = 0.3, int p_group_width = 0, int p_group_ramp_min_us = 200);
	// Changes the group settings of init() while the pool runs (groups that already started keep their plan). A width of 0 or less means the number of physical cores. Used by tests.
	// Number of groups that were freed with a stale count of users (always 0 unless the accounting is broken).
	uint32_t get_group_accounting_errors() const { return group_accounting_errors.get(); }
	void set_group_test_delay(uint32_t p_usec) { group_test_delay_usec.set(p_usec); }
	void set_group_tuning(int p_group_width, int p_group_ramp_min_us, int p_group_start_tasks = 2);
	// Work (microseconds) below which a synchronous group with a GroupCostHint runs on the caller alone; 0 = never.
	void set_sync_group_inline_us(uint32_t p_usec) { sync_group_inline_us = p_usec; }
	void exit_languages_threads();
	void finish();
	WorkerThreadPool(bool p_singleton = true);
	~WorkerThreadPool();
};
