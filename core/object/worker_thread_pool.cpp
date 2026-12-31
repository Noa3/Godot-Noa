/**************************************************************************/
/*  worker_thread_pool.cpp                                                */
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

#include "worker_thread_pool.h"

#include "core/object/class_db.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/os/safe_binary_mutex.h"
#include "core/os/thread_safe.h"

WorkerThreadPool::Task *const WorkerThreadPool::ThreadData::YIELDING = (Task *)1;

HashMap<StringName, WorkerThreadPool *> WorkerThreadPool::named_pools;

void WorkerThreadPool::Task::free_template_userdata() {
	ERR_FAIL_NULL(template_userdata);
	ERR_FAIL_NULL(native_func_userdata);
	BaseTemplateUserdata *btu = (BaseTemplateUserdata *)native_func_userdata;
	memdelete(btu);
}

WorkerThreadPool *WorkerThreadPool::singleton = nullptr;

#ifdef THREADS_ENABLED
thread_local WorkerThreadPool::UnlockableLocks WorkerThreadPool::unlockable_locks[MAX_UNLOCKABLE_LOCKS];
#endif

bool WorkerThreadPool::_run_group_elements(Group *p_group, void (*p_native_func)(void *, uint32_t), void *p_native_userdata, BaseTemplateUserdata *p_template_userdata, const Callable &p_callable, uint32_t *r_elements_run) {
	bool do_post = false;
	uint32_t elements_run = 0;
	const uint32_t group_max = p_group->max;
	uint32_t probe_batches_left = GROUP_PROBE_BATCHES;

	while (true) {
		// Claim a batch of elements per atomic operation instead of one. Batches start large and shrink
		// towards the end of the group (guided scheduling), so cheap elements don't pay one contended
		// atomic each, while the tail of the group is still handed out one element at a time.
		uint32_t claimed = p_group->index.get();
		if (claimed >= group_max) {
			break;
		}
		const uint32_t group_workers = MAX(1u, p_group->tasks_used.get());
		uint32_t batch = CLAMP((group_max - claimed) / (group_workers * GROUP_BATCHES_PER_WORKER), 1u, GROUP_MAX_BATCH);
		// While the group has tasks it has not posted, the first batches are small and timed: they tell how long
		// an element takes, and with that whether more workers are worth waking.
		const bool ramping = p_group->ramp_pending.get() > 0;
		uint64_t probe_start = 0;
		if (ramping && probe_batches_left > 0) {
			batch = MIN(batch, CLAMP(group_max / 16, 1u, GROUP_PROBE_BATCH));
			probe_batches_left--;
		}
		uint32_t first = p_group->index.postadd(batch);
		if (first >= group_max) {
			break;
		}
		uint32_t last = MIN(first + batch, group_max);
		if (ramping) {
			probe_start = OS::get_singleton()->get_ticks_usec();
		}

		for (uint32_t work_index = first; work_index < last; work_index++) {
			if (p_native_func) {
				p_native_func(p_native_userdata, work_index);
			} else if (p_template_userdata) {
				p_template_userdata->callback_indexed(work_index);
			} else {
				p_callable.call(work_index);
			}
		}

		// More workers are woken before this batch is reported as done, so the group cannot complete (and be
		// freed) while it still posts tasks.
		if (ramping && p_group->ramp_pending.get() > 0) {
			const uint64_t now = OS::get_singleton()->get_ticks_usec();
			const uint32_t next = p_group->index.get();
			_group_ramp_up(p_group, next >= group_max ? 0 : group_max - next, now - probe_start, last - first);
		}

		// This is the only way to ensure posting is done when all tasks are really complete.
		uint32_t completed_amount = p_group->completed_index.add(last - first);
		elements_run += last - first;

		if (completed_amount == group_max) {
			do_post = true;
		}
	}
	if (r_elements_run) {
		*r_elements_run = elements_run;
	}
	return do_post;
}

void WorkerThreadPool::_process_task(Task *p_task) {
#ifdef THREADS_ENABLED
	int pool_thread_index = thread_ids[Thread::get_caller_id()];
	ThreadData &curr_thread = threads[pool_thread_index];
	Task *prev_task = nullptr; // In case this is recursively called.

	bool safe_for_nodes_backup = is_current_thread_safe_for_nodes();
	CallQueue *call_queue_backup = MessageQueue::get_singleton() != MessageQueue::get_main_singleton() ? MessageQueue::get_singleton() : nullptr;

	{
		// Tasks must start with these at default values. They are free to set-and-forget otherwise.
		set_current_thread_safe_for_nodes(false);
		MessageQueue::set_thread_singleton_override(nullptr);

		// Since the WorkerThreadPool is started before the script server,
		// its pre-created threads can't have ScriptServer::thread_enter() called on them early.
		// Therefore, we do it late at the first opportunity, so in case the task
		// about to be run uses scripting, guarantees are held.
		ScriptServer::thread_enter();

		task_mutex.lock();
		p_task->pool_thread_index = pool_thread_index;
		prev_task = curr_thread.current_task;
		curr_thread.current_task = p_task;
		curr_thread.has_pump_task = p_task->is_pump_task;
		if (p_task->pending_notify_yield_over) {
			p_task->yield_is_over = true;
		}
		task_mutex.unlock();
	}
#endif

#ifdef THREADS_ENABLED
	bool low_priority = p_task->low_priority;
#endif

	if (p_task->group) {
		// Handling a group
		bool do_post = _run_group_elements(p_task->group, p_task->native_group_func, p_task->native_func_userdata, p_task->template_userdata, p_task->callable);

		if (do_post && p_task->template_userdata) {
			memdelete(p_task->template_userdata); // This is no longer needed at this point, so get rid of it.
		}

		if (do_post) {
			p_task->group->done_semaphore.post();
			p_task->group->completed.set_to(true);
		}
		uint32_t max_users = _group_get_final_users(p_task->group); // Read before to avoid another thread freeing task after increment.
		_group_test_delay();
		uint32_t finished_users = p_task->group->finished.increment();

		if (finished_users == max_users) {
			// Get rid of the group, because nobody else is using it.
			DEV_ASSERT(p_task->group->ramp_pending.get() == 0 || p_task->group->index.get() >= p_task->group->max);
			DEV_ASSERT(p_task->group->completed_index.get() == p_task->group->max);
			_group_check_final_users(p_task->group, max_users);
			MutexLock task_lock(task_mutex);
			group_allocator.free(p_task->group);
		}

		// For groups, tasks get rid of themselves.

		task_mutex.lock();
		task_allocator.free(p_task);
	} else {
		if (p_task->native_func) {
			p_task->native_func(p_task->native_func_userdata);
		} else if (p_task->template_userdata) {
			p_task->template_userdata->callback();
			memdelete(p_task->template_userdata);
		} else {
			p_task->callable.call();
		}

		task_mutex.lock();
		p_task->completed = true;
		p_task->pool_thread_index = -1;
		if (p_task->waiting_user) {
			p_task->done_semaphore.post(p_task->waiting_user);
		}
		// Let awaiters know.
		for (uint32_t i = 0; i < threads.size(); i++) {
			if (threads[i].awaited_task == p_task) {
				threads[i].cond_var.notify_one();
				threads[i].signaled = true;
			}
		}
	}

#ifdef THREADS_ENABLED
	{
		curr_thread.current_task = prev_task;
		if (low_priority) {
			low_priority_threads_used--;

			if (_try_promote_low_priority_task()) {
				if (prev_task) { // Otherwise, this thread will catch it.
					_notify_threads(&curr_thread, 1, 0);
				}
			}
		}

		// Workers may have gone back to sleep while low-priority tasks were still queued.
		// Wake them so they can report being idle.
		if (runlevel == RUNLEVEL_PRE_EXIT_LANGUAGES && !task_queue.first() && !low_priority_task_queue.first()) {
			for (uint32_t i = 0; i < threads.size(); i++) {
				if (!threads[i].pre_exited_languages) {
					threads[i].cond_var.notify_one();
					threads[i].signaled = true;
				}
			}
		}

		task_mutex.unlock();
	}

	set_current_thread_safe_for_nodes(safe_for_nodes_backup);
	MessageQueue::set_thread_singleton_override(call_queue_backup);
#endif
}

void WorkerThreadPool::_thread_function(void *p_user) {
	ThreadData *thread_data = (ThreadData *)p_user;
	Thread::set_name(vformat("WorkerThread %d", thread_data->index));

	while (true) {
		Task *task_to_process = nullptr;
		{
			// Create the lock outside the inner loop so it isn't needlessly unlocked and relocked
			//  when no task was found to process, and the loop is re-entered.
			MutexLock lock(thread_data->pool->task_mutex);

			while (true) {
				bool exit = thread_data->pool->_handle_runlevel(thread_data, lock);
				if (unlikely(exit)) {
					return;
				}

				thread_data->signaled = false;

				if (!thread_data->pool->task_queue.first()) {
					// There wasn't a task available yet.
					// Let's wait for the next notification, then recheck.
					thread_data->cond_var.wait(lock);
					continue;
				}

				// Got a task to process! Remove it from the queue, then break into the task handling section.
				task_to_process = thread_data->pool->task_queue.first()->self();
				thread_data->pool->task_queue.remove(thread_data->pool->task_queue.first());
				thread_data->pool->_cascade_wake(thread_data);
				break;
			}
		}

		DEV_ASSERT(task_to_process);
		thread_data->pool->_process_task(task_to_process);
	}
}

void WorkerThreadPool::_post_tasks(Task **p_tasks, uint32_t p_count, bool p_high_priority, MutexLock<BinaryMutex> &p_lock, bool p_pump_task, uint32_t p_notify_limit) {
	// Fall back to processing on the calling thread if there are no worker threads.
	// Separated into its own variable to make it easier to extend this logic
	// in custom builds.

	// Avoid calling pump tasks or low priority tasks from the calling thread.
	bool process_on_calling_thread = threads.is_empty() && !p_pump_task;
	if (process_on_calling_thread) {
		p_lock.temp_unlock();
		for (uint32_t i = 0; i < p_count; i++) {
			_process_task(p_tasks[i]);
		}
		p_lock.temp_relock();
		return;
	}

	while (runlevel == RUNLEVEL_EXIT_LANGUAGES) {
		control_cond_var.wait(p_lock);
	}

	uint32_t to_process = 0;
	uint32_t to_promote = 0;

	ThreadData *caller_pool_thread = thread_ids.has(Thread::get_caller_id()) ? &threads[thread_ids[Thread::get_caller_id()]] : nullptr;

	for (uint32_t i = 0; i < p_count; i++) {
		p_tasks[i]->low_priority = !p_high_priority;
		if (p_high_priority || low_priority_threads_used < max_low_priority_threads) {
			task_queue.add_last(&p_tasks[i]->task_elem);
			if (!p_high_priority) {
				low_priority_threads_used++;
			}
			to_process++;
		} else {
			// Too many threads using low priority, must go to queue.
			low_priority_task_queue.add_last(&p_tasks[i]->task_elem);
			to_promote++;
		}
	}

	if (to_process > p_notify_limit) {
		// Only wake some threads. Each of them wakes more when it finds tasks still waiting.
		unnotified_tasks += to_process - p_notify_limit;
		to_process = p_notify_limit;
	}

	_notify_threads(caller_pool_thread, to_process, to_promote);
}

void WorkerThreadPool::_cascade_wake(const ThreadData *p_current_thread_data) {
	// Called with the task mutex held by a thread that has just taken a task from the queue.
	if (unnotified_tasks == 0) {
		return;
	}
	if (!task_queue.first()) {
		unnotified_tasks = 0;
		return;
	}
	// Wake two more threads: the number of awake threads doubles per step, so all of them are up after log2(n) steps.
	uint32_t wake = MIN(unnotified_tasks, CASCADE_FAN_OUT);
	unnotified_tasks -= wake;
	_notify_threads(p_current_thread_data, wake, 0);
}

void WorkerThreadPool::_notify_threads(const ThreadData *p_current_thread_data, uint32_t p_process_count, uint32_t p_promote_count) {
	uint32_t to_process = p_process_count;
	uint32_t to_promote = p_promote_count;

	// This is where which threads are awaken is decided according to the workload.
	// Threads that will anyway have a chance to check the situation and process/promote tasks
	// are excluded from being notified. Others will be tried anyway to try to distribute load.
	// The current thread, if is a pool thread, is also excluded depending on the promoting/processing
	// needs because it will anyway loop again. However, it will contribute to decreasing the count,
	// which helps reducing sync traffic.

	uint32_t thread_count = threads.size();

	// First round:
	// 1. For processing: notify threads that are not running tasks, to keep the stacks as shallow as possible.
	// 2. For promoting: since it's exclusive with processing, we fin threads able to promote low-prio tasks now.
	for (uint32_t i = 0;
			i < thread_count && (to_process || to_promote);
			i++, notify_index = (notify_index + 1) % thread_count) {
		ThreadData &th = threads[notify_index];

		if (th.signaled) {
			continue;
		}
		if (th.current_task) {
			// Good thread for promoting low-prio?
			if (to_promote && th.awaited_task && th.current_task->low_priority) {
				if (likely(&th != p_current_thread_data)) {
					th.cond_var.notify_one();
				}
				th.signaled = true;
				to_promote--;
			}
		} else {
			if (to_process) {
				if (likely(&th != p_current_thread_data)) {
					th.cond_var.notify_one();
				}
				th.signaled = true;
				to_process--;
			}
		}
	}

	// Second round:
	// For processing: if the first round wasn't enough, let's try now with threads processing tasks but currently awaiting.
	for (uint32_t i = 0;
			i < thread_count && to_process;
			i++, notify_index = (notify_index + 1) % thread_count) {
		ThreadData &th = threads[notify_index];

		if (th.signaled) {
			continue;
		}
		if (th.awaited_task) {
			if (likely(&th != p_current_thread_data)) {
				th.cond_var.notify_one();
			}
			th.signaled = true;
			to_process--;
		}
	}
}

bool WorkerThreadPool::_try_promote_low_priority_task() {
	if (low_priority_task_queue.first()) {
		Task *low_prio_task = low_priority_task_queue.first()->self();
		low_priority_task_queue.remove(low_priority_task_queue.first());
		task_queue.add_last(&low_prio_task->task_elem);
		low_priority_threads_used++;
		return true;
	} else {
		return false;
	}
}

WorkerThreadPool::TaskID WorkerThreadPool::add_native_task(void (*p_func)(void *), void *p_userdata, bool p_high_priority, const String &p_description) {
	return _add_task(Callable(), p_func, p_userdata, nullptr, p_high_priority, p_description);
}

WorkerThreadPool::TaskID WorkerThreadPool::_add_task(const Callable &p_callable, void (*p_func)(void *), void *p_userdata, BaseTemplateUserdata *p_template_userdata, bool p_high_priority, const String &p_description, bool p_pump_task) {
	MutexLock<BinaryMutex> lock(task_mutex);

	// Get a free task
	Task *task = task_allocator.alloc();
	TaskID id = last_task++;
	task->self = id;
	task->callable = p_callable;
	task->native_func = p_func;
	task->native_func_userdata = p_userdata;
	task->description = p_description;
	task->template_userdata = p_template_userdata;
	task->is_pump_task = p_pump_task;
	tasks.insert(id, task);

#ifdef THREADS_ENABLED
	if (p_pump_task) {
		pump_task_count++;
		int thread_count = get_thread_count();
		if (pump_task_count >= thread_count) {
			print_verbose(vformat("A greater number of dedicated threads were requested (%d) than threads available (%d). Please increase the number of available worker task threads. Recovering this session by spawning more worker task threads.", pump_task_count + 1, thread_count)); // +1 because we want to keep a Thread without any pump tasks free.

			// Re-sizing implies relocation, which is not supported for this array.
			CRASH_COND_MSG(thread_count + 1 > (int)threads.get_capacity(), "Reserve trick for worker thread pool failed. Crashing.");
			threads.resize_initialized(thread_count + 1);
			threads[thread_count].index = thread_count;
			threads[thread_count].pool = this;
			threads[thread_count].thread.start(&WorkerThreadPool::_thread_function, &threads[thread_count]);
			thread_ids.insert(threads[thread_count].thread.get_id(), thread_count);
		}
	}
#endif

	_post_tasks(&task, 1, p_high_priority, lock, p_pump_task);

	return id;
}

WorkerThreadPool::TaskID WorkerThreadPool::add_task(const Callable &p_action, bool p_high_priority, const String &p_description, bool p_pump_task) {
	return _add_task(p_action, nullptr, nullptr, nullptr, p_high_priority, p_description, p_pump_task);
}

WorkerThreadPool::TaskID WorkerThreadPool::add_task_bind(const Callable &p_action, bool p_high_priority, const String &p_description) {
	return _add_task(p_action, nullptr, nullptr, nullptr, p_high_priority, p_description, false);
}

bool WorkerThreadPool::is_task_completed(TaskID p_task_id) const {
	MutexLock task_lock(task_mutex);
	const Task *const *taskp = tasks.getptr(p_task_id);
	if (!taskp) {
		ERR_FAIL_V_MSG(false, "Invalid Task ID"); // Invalid task
	}

	return (*taskp)->completed;
}

Error WorkerThreadPool::wait_for_task_completion(TaskID p_task_id) {
	task_mutex.lock();
	Task **taskp = tasks.getptr(p_task_id);
	if (!taskp) {
		task_mutex.unlock();
		ERR_FAIL_V_MSG(ERR_INVALID_PARAMETER, "Invalid Task ID"); // Invalid task
	}
	Task *task = *taskp;

	if (task->completed) {
		if (task->waiting_pool == 0 && task->waiting_user == 0) {
			tasks.erase(p_task_id);
			task_allocator.free(task);
		}
		task_mutex.unlock();
		return OK;
	}

	ThreadData *caller_pool_thread = thread_ids.has(Thread::get_caller_id()) ? &threads[thread_ids[Thread::get_caller_id()]] : nullptr;
	if (caller_pool_thread && p_task_id <= caller_pool_thread->current_task->self) {
		// Deadlock prevention:
		// When a pool thread wants to wait for an older task, the following situations can happen:
		// 1. Awaited task is deep in the stack of the awaiter.
		// 2. A group of awaiter threads end up depending on some tasks buried in the stack
		//    of their worker threads in such a way that progress can't be made.
		// Both would entail a deadlock. Some may be handled here in the WorkerThreadPool
		// with some extra logic and bookkeeping. However, there would still be unavoidable
		// cases of deadlock because of the way waiting threads process outstanding tasks.
		// Taking into account there's no feasible solution for every possible case
		// with the current design, we just simply reject attempts to await on older tasks,
		// with a specific error code that signals the situation so the caller can handle it.
		task_mutex.unlock();
		return ERR_BUSY;
	}

	if (caller_pool_thread) {
		task->waiting_pool++;
	} else {
		task->waiting_user++;
	}

	if (caller_pool_thread) {
		task_mutex.unlock();
		_wait_collaboratively(caller_pool_thread, task);
		task_mutex.lock();
		task->waiting_pool--;
		if (task->waiting_pool == 0 && task->waiting_user == 0) {
			tasks.erase(p_task_id);
			task_allocator.free(task);
		}
	} else {
		task_mutex.unlock();
		task->done_semaphore.wait();
		task_mutex.lock();
		task->waiting_user--;
		if (task->waiting_pool == 0 && task->waiting_user == 0) {
			tasks.erase(p_task_id);
			task_allocator.free(task);
		}
	}

	task_mutex.unlock();
	return OK;
}

void WorkerThreadPool::_lock_unlockable_mutexes() {
#ifdef THREADS_ENABLED
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		if (unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock->lock();
		}
	}
#endif
}

void WorkerThreadPool::_unlock_unlockable_mutexes() {
#ifdef THREADS_ENABLED
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		if (unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock->unlock();
		}
	}
#endif
}

void WorkerThreadPool::thread_sleep_unlocking_allowance_zones(uint32_t p_usec) {
#ifdef THREADS_ENABLED
	// The registered locks are thread local, so this does not depend on which pool the caller runs in.
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		if (unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock->unlock();
		}
	}
#endif
	OS::get_singleton()->delay_usec(p_usec);
#ifdef THREADS_ENABLED
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		if (unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock->lock();
		}
	}
#endif
}

void WorkerThreadPool::_wait_collaboratively(ThreadData *p_caller_pool_thread, Task *p_task) {
	// Keep processing tasks until the condition to stop waiting is met.

	while (true) {
		Task *task_to_process = nullptr;
		bool relock_unlockables = false;
		{
			MutexLock lock(task_mutex);

			bool was_signaled = p_caller_pool_thread->signaled;
			p_caller_pool_thread->signaled = false;

			bool exit = _handle_runlevel(p_caller_pool_thread, lock);
			if (unlikely(exit)) {
				break;
			}

			bool wait_is_over = false;
			if (unlikely(p_task == ThreadData::YIELDING)) {
				// The yielding task is the one this thread is currently running; tasks run nested while
				// waiting have restored it as the current one by the time we look again.
				Task *yielding_task = p_caller_pool_thread->current_task;
				if (yielding_task && yielding_task->yield_is_over) {
					yielding_task->yield_is_over = false;
					wait_is_over = true;
				}
			} else {
				if (p_task->completed) {
					wait_is_over = true;
				}
			}

			if (wait_is_over) {
				if (was_signaled) {
					// This thread was awaken for some additional reason, but it's about to exit.
					// Let's find out what may be pending and forward the requests.
					uint32_t to_process = task_queue.first() ? 1 : 0;
					uint32_t to_promote = p_caller_pool_thread->current_task->low_priority && low_priority_task_queue.first() ? 1 : 0;
					if (to_process || to_promote) {
						// This thread must be left alone since it won't loop again.
						p_caller_pool_thread->signaled = true;
						_notify_threads(p_caller_pool_thread, to_process, to_promote);
					}
				}

				break;
			}

			if (p_caller_pool_thread->current_task->low_priority && low_priority_task_queue.first()) {
				if (_try_promote_low_priority_task()) {
					_notify_threads(p_caller_pool_thread, 1, 0);
				}
			}

			if (p_caller_pool_thread->pool->task_queue.first()) {
				task_to_process = task_queue.first()->self();
				if ((p_task == ThreadData::YIELDING || p_caller_pool_thread->has_pump_task == true) && task_to_process->is_pump_task) {
					task_to_process = nullptr;
					_notify_threads(p_caller_pool_thread, 1, 0);
				} else {
					task_queue.remove(task_queue.first());
					_cascade_wake(p_caller_pool_thread);
				}
			}

			if (!task_to_process) {
				p_caller_pool_thread->awaited_task = p_task;

				if (this == singleton) {
					_unlock_unlockable_mutexes();
				}
				relock_unlockables = true;

				p_caller_pool_thread->cond_var.wait(lock);

				p_caller_pool_thread->awaited_task = nullptr;
			}
		}

		if (relock_unlockables && this == singleton) {
			_lock_unlockable_mutexes();
		}

		if (task_to_process) {
			_process_task(task_to_process);
		}
	}
}

void WorkerThreadPool::_switch_runlevel(Runlevel p_runlevel) {
	DEV_ASSERT(p_runlevel > runlevel);
	runlevel = p_runlevel;
	memset(&runlevel_data, 0, sizeof(runlevel_data));
	for (uint32_t i = 0; i < threads.size(); i++) {
		threads[i].cond_var.notify_one();
		threads[i].signaled = true;
	}
	control_cond_var.notify_all();
}

// Returns whether threads have to exit. This may perform the check about handling needed.
bool WorkerThreadPool::_handle_runlevel(ThreadData *p_thread_data, MutexLock<BinaryMutex> &p_lock) {
	bool exit = false;
	switch (runlevel) {
		case RUNLEVEL_NORMAL: {
		} break;
		case RUNLEVEL_PRE_EXIT_LANGUAGES: {
			if (!p_thread_data->pre_exited_languages) {
				if (!task_queue.first() && !low_priority_task_queue.first()) {
					p_thread_data->pre_exited_languages = true;
					runlevel_data.pre_exit_languages.num_idle_threads++;
					control_cond_var.notify_all();
				}
			}
		} break;
		case RUNLEVEL_EXIT_LANGUAGES: {
			if (!p_thread_data->exited_languages) {
				p_lock.temp_unlock();
				ScriptServer::thread_exit();
				p_lock.temp_relock();
				p_thread_data->exited_languages = true;
				runlevel_data.exit_languages.num_exited_threads++;
				control_cond_var.notify_all();
			}
		} break;
		case RUNLEVEL_EXIT: {
			exit = true;
		} break;
	}
	return exit;
}

void WorkerThreadPool::yield() {
	int th_index = get_thread_index();
	ERR_FAIL_COND_MSG(th_index == -1, "This function can only be called from a worker thread.");
	_wait_collaboratively(&threads[th_index], ThreadData::YIELDING);

	task_mutex.lock();
	if (runlevel < RUNLEVEL_EXIT_LANGUAGES) {
		// If this long-lived task started before the scripting server was initialized,
		// now is a good time to have scripting languages ready for the current thread.
		// Otherwise, such a piece of setup won't happen unless another task has been
		// run during the collaborative wait.
		task_mutex.unlock();
		ScriptServer::thread_enter();
	} else {
		task_mutex.unlock();
	}
}

void WorkerThreadPool::notify_yield_over(TaskID p_task_id) {
	MutexLock task_lock(task_mutex);
	Task **taskp = tasks.getptr(p_task_id);
	if (!taskp) {
		ERR_FAIL_MSG("Invalid Task ID.");
	}
	Task *task = *taskp;
	if (task->pool_thread_index == -1) { // Completed or not started yet.
		if (!task->completed) {
			// This avoids a race condition where a task is created and yield-over called before it's processed.
			task->pending_notify_yield_over = true;
		}
		return;
	}

	ThreadData &td = threads[task->pool_thread_index];
	task->yield_is_over = true;
	td.signaled = true;
	td.cond_var.notify_one();
}

void WorkerThreadPool::_group_test_delay() {
	// Lets a test stretch the time between a thread reading the number of users of a group and reporting that it
	// is done, which is the window in which the number could go stale.
	const uint32_t delay = group_test_delay_usec.get();
	if (delay > 0) {
		const uint64_t start = OS::get_singleton()->get_ticks_usec();
		while (OS::get_singleton()->get_ticks_usec() - start < delay) {
		}
	}
}

void WorkerThreadPool::_group_check_final_users(Group *p_group, uint32_t p_max_users) {
	// No task may have been added to the group after the count was read.
	DEV_ASSERT(p_group->tasks_used.get() + 1 == p_max_users);
	if (p_group->tasks_used.get() + 1 != p_max_users) {
		group_accounting_errors.increment();
	}
}

uint32_t WorkerThreadPool::_group_get_final_users(Group *p_group) {
	// Users of a group are its tasks plus the thread waiting for it. Tasks can still be added to a group while it
	// has pending ones (_group_ramp_up), even after its elements ran out for the thread asking. That thread's
	// ramp-up check and add happen under task_mutex, so reading the count under the same mutex returns the final
	// number: either the add already happened, or the ramp-up sees the elements are gone and adds nothing.
	// Groups without pending tasks never change their count and need no lock.
	if (p_group->ramp_pending.get() == 0) {
		return p_group->tasks_used.get() + 1;
	}
	MutexLock lock(task_mutex);
	return p_group->tasks_used.get() + 1;
}

void WorkerThreadPool::_group_ramp_up(Group *p_group, uint32_t p_remaining_elements, uint64_t p_probe_usec, uint32_t p_probe_elements) {
	if (p_remaining_elements == 0 || p_probe_elements == 0 || group_ramp_min_us == 0) {
		return;
	}
	// A timer that reads 0 means "under 1 microsecond for the whole batch": assume half of it.
	const double usec_per_element = MAX(double(p_probe_usec), 0.5) / double(p_probe_elements);
	const double remaining_usec = usec_per_element * double(p_remaining_elements);
	const uint32_t active = MAX(1u, p_group->tasks_used.get());
	// Every worker should get at least group_ramp_min_us of work, otherwise waking it costs more than it brings.
	const uint32_t useful = uint32_t(MIN(remaining_usec / double(group_ramp_min_us), 4096.0));
	if (useful <= active) {
		return;
	}

	MutexLock lock(task_mutex);
	const uint32_t pending = p_group->ramp_pending.get();
	if (pending == 0 || p_group->index.get() >= p_group->max) {
		return;
	}
	// At most as many new tasks as there are running ones: the group grows by doubling, and the next batch of
	// every task measures again.
	const uint32_t add = MIN(MIN(pending, active), useful - active);
	if (add == 0) {
		return;
	}
	// Tests stretch the time between the check above and the add below (still under the mutex).
	_group_test_delay();
	// The count of tasks goes up before the pending count goes down: a thread that sees no pending tasks (see
	// _group_get_final_users) is then guaranteed to see the final count too.
	p_group->tasks_used.add(add);
	p_group->ramp_pending.sub(add);

	Task **tasks_posted = (Task **)alloca(sizeof(Task *) * add);
	for (uint32_t i = 0; i < add; i++) {
		Task *task = task_allocator.alloc();
		task->native_group_func = p_group->native_group_func;
		task->native_func_userdata = p_group->native_func_userdata;
		task->description = p_group->description;
		task->group = p_group;
		task->callable = p_group->callable;
		task->template_userdata = p_group->template_userdata;
		tasks_posted[i] = task;
	}
	_post_tasks(tasks_posted, add, p_group->high_priority, lock, false);
}

WorkerThreadPool::GroupID WorkerThreadPool::_add_group_task(const Callable &p_callable, void (*p_func)(void *, uint32_t), void *p_userdata, BaseTemplateUserdata *p_template_userdata, int p_elements, int p_tasks, bool p_high_priority, const String &p_description, uint32_t p_notify_limit, Group **r_group) {
	ERR_FAIL_COND_V(p_elements < 0, INVALID_TASK_ID);
	// The automatic count: as many tasks as there are cores that do real work. SMT siblings share a core with a task that
	// already runs, and with a busy machine the extra tasks only wait for each other.
	const bool automatic = p_tasks < 0;
	if (automatic) {
		p_tasks = MAX(1u, group_width > 0 ? MIN(group_width, (uint32_t)threads.size()) : (uint32_t)threads.size());
	}
	if (p_elements > 0 && p_tasks > p_elements) {
		// More tasks than elements would only wake threads that find nothing to do.
		p_tasks = p_elements;
	}
	// Only the first tasks are posted at once; the rest follow when the elements take long enough. A synchronous
	// group (p_notify_limit set, the caller runs elements and wakes threads gradually itself) does not ramp.
	int ramp_pending = 0;
	if (automatic && p_notify_limit == UINT32_MAX && group_ramp_min_us > 0 && p_tasks > (int)group_start_tasks && p_elements > (int)group_start_tasks) {
		ramp_pending = p_tasks - group_start_tasks;
		p_tasks = group_start_tasks;
	}

	MutexLock<BinaryMutex> lock(task_mutex);

	Group *group = group_allocator.alloc();
	GroupID id = last_task++;
	group->max = p_elements;
	group->self = id;

	Task **tasks_posted = nullptr;
	if (p_elements == 0) {
		// Should really not call it with zero Elements, but at least it should work.
		group->completed.set_to(true);
		group->done_semaphore.post();
		group->tasks_used.set(0);
		p_tasks = 0;
		memdelete(p_template_userdata);

	} else {
		group->tasks_used.set(p_tasks);
		if (ramp_pending > 0) {
			group->ramp_pending.set(ramp_pending);
			group->high_priority = p_high_priority;
			group->callable = p_callable;
			group->native_group_func = p_func;
			group->native_func_userdata = p_userdata;
			group->template_userdata = p_template_userdata;
			group->description = p_description;
		}
		tasks_posted = (Task **)alloca(sizeof(Task *) * p_tasks);
		for (int i = 0; i < p_tasks; i++) {
			Task *task = task_allocator.alloc();
			task->native_group_func = p_func;
			task->native_func_userdata = p_userdata;
			task->description = p_description;
			task->group = group;
			task->callable = p_callable;
			task->template_userdata = p_template_userdata;
			tasks_posted[i] = task;
			// No task ID is used.
		}
	}

	groups[id] = group;
	if (r_group) {
		*r_group = group;
	}

	_post_tasks(tasks_posted, p_tasks, p_high_priority, lock, false, p_notify_limit);

	return id;
}

WorkerThreadPool::GroupID WorkerThreadPool::add_native_group_task(void (*p_func)(void *, uint32_t), void *p_userdata, int p_elements, int p_tasks, bool p_high_priority, const String &p_description) {
	return _add_group_task(Callable(), p_func, p_userdata, nullptr, p_elements, p_tasks, p_high_priority, p_description);
}

void WorkerThreadPool::_cancel_unstarted_group_tasks(Group *p_group) {
	// Tasks of the group that no thread has picked up yet have nothing left to do once all elements are
	// claimed. Take them out of the queue instead of waking threads just to find that out.
	MutexLock lock(task_mutex);
	uint32_t removed = 0;
	SelfList<Task> *elem = task_queue.first();
	while (elem) {
		SelfList<Task> *next = elem->next();
		Task *task = elem->self();
		if (task->group == p_group) {
			task_queue.remove(elem);
			task_allocator.free(task);
			removed++;
		}
		elem = next;
	}
	if (removed) {
		unnotified_tasks -= MIN(unnotified_tasks, removed);
		// These tasks count as finished users of the group. The waiting thread has not left yet, so the group stays alive.
		p_group->finished.add(removed);
	}
}

void WorkerThreadPool::run_native_group_task(void (*p_func)(void *, uint32_t), void *p_userdata, int p_elements, int p_tasks, const String &p_description, GroupCostHint *p_hint) {
	ERR_FAIL_COND(p_elements < 0);
	if (p_elements == 0) {
		return;
	}
	const bool use_hint = p_hint && sync_group_inline_us > 0;
	// Decide where to run from what the last call of this call site cost. The cost of an element is learned in both modes:
	// alone on the calling thread it is measured over the whole group, in a parallel group over the elements the caller ran.
	// Going parallel needs twice the work that going inline needs, and an estimate that was too low keeps the next calls parallel.
	bool run_inline = false;
	if (use_hint && p_hint->usec_per_element >= 0.0f) {
		const float estimate = p_hint->usec_per_element * float(p_elements);
		const float cutoff = float(sync_group_inline_us);
		if (p_hint->parallel_hold > 0) {
			p_hint->parallel_hold--;
		} else if (p_hint->run_inline) {
			run_inline = estimate <= cutoff * 2.0f;
		} else {
			run_inline = estimate < cutoff;
		}
	}
#ifdef THREADS_ENABLED
	if (!run_inline && p_elements > 1 && !threads.is_empty()) {
		Group *group = nullptr;
		GroupID id = _add_group_task(Callable(), p_func, p_userdata, nullptr, p_elements, p_tasks, true, p_description, 1, &group);
		if (id != INVALID_TASK_ID && group) {
			// The group stays alive until we have waited for it below.
			if (this == singleton) {
				_unlock_unlockable_mutexes();
			}
			const uint64_t start = use_hint ? OS::get_singleton()->get_ticks_usec() : 0;
			uint32_t elements_run = 0;
			bool do_post = _run_group_elements(group, p_func, p_userdata, nullptr, Callable(), &elements_run);
			if (use_hint && elements_run > 0) {
				const float measured = float(OS::get_singleton()->get_ticks_usec() - start) / float(elements_run);
				p_hint->usec_per_element = p_hint->usec_per_element < 0.0f ? measured : (p_hint->usec_per_element + measured) * 0.5f;
				p_hint->run_inline = false;
			}
			if (this == singleton) {
				_lock_unlockable_mutexes();
			}
			if (do_post) {
				group->done_semaphore.post();
				group->completed.set_to(true);
			}
			_cancel_unstarted_group_tasks(group);
			wait_for_group_task_completion(id);
			return;
		}
	}
#endif
	if (use_hint) {
		const uint64_t start = OS::get_singleton()->get_ticks_usec();
		for (int i = 0; i < p_elements; i++) {
			p_func(p_userdata, i);
		}
		const float measured = float(OS::get_singleton()->get_ticks_usec() - start) / float(p_elements);
		p_hint->usec_per_element = measured;
		if (run_inline && measured * float(p_elements) > float(sync_group_inline_us) * 2.0f) {
			// The estimate was too low: stay parallel for a while instead of flipping back every frame.
			p_hint->parallel_hold = 60;
			p_hint->run_inline = false;
		} else {
			p_hint->run_inline = true;
		}
		return;
	}
	for (int i = 0; i < p_elements; i++) {
		p_func(p_userdata, i);
	}
}

WorkerThreadPool::GroupID WorkerThreadPool::add_group_task(const Callable &p_action, int p_elements, int p_tasks, bool p_high_priority, const String &p_description) {
	return _add_group_task(p_action, nullptr, nullptr, nullptr, p_elements, p_tasks, p_high_priority, p_description);
}

uint32_t WorkerThreadPool::get_group_processed_element_count(GroupID p_group) const {
	MutexLock task_lock(task_mutex);
	const Group *const *groupp = groups.getptr(p_group);
	if (!groupp) {
		ERR_FAIL_V_MSG(0, "Invalid Group ID");
	}
	return (*groupp)->completed_index.get();
}
bool WorkerThreadPool::is_group_task_completed(GroupID p_group) const {
	MutexLock task_lock(task_mutex);
	const Group *const *groupp = groups.getptr(p_group);
	if (!groupp) {
		ERR_FAIL_V_MSG(false, "Invalid Group ID");
	}
	return (*groupp)->completed.is_set();
}

void WorkerThreadPool::wait_for_group_task_completion(GroupID p_group) {
	task_mutex.lock();
	Group **groupp = groups.getptr(p_group);
	task_mutex.unlock();
	if (!groupp) {
		ERR_FAIL_MSG("Invalid Group ID.");
	}

	{
		Group *group = *groupp;

		if (this == singleton) {
			_unlock_unlockable_mutexes();
		}
		group->done_semaphore.wait();
		if (this == singleton) {
			_lock_unlockable_mutexes();
		}

		uint32_t max_users = _group_get_final_users(group); // Read before to avoid another thread freeing task after increment.
		_group_test_delay();
		uint32_t finished_users = group->finished.increment(); // fetch happens before inc, so increment later.

		if (finished_users == max_users) {
			// All tasks using this group are gone (finished before the group), so clear the group too.
			_group_check_final_users(group, max_users);
			MutexLock task_lock(task_mutex);
			group_allocator.free(group);
		}
	}

	MutexLock task_lock(task_mutex); // This mutex is needed when Physics 2D and/or 3D is selected to run on a separate thread.
	groups.erase(p_group);
}

int WorkerThreadPool::get_thread_index() const {
	Thread::ID tid = Thread::get_caller_id();
	return thread_ids.has(tid) ? thread_ids[tid] : -1;
}

WorkerThreadPool::TaskID WorkerThreadPool::get_caller_task_id() const {
	int th_index = get_thread_index();
	if (th_index != -1 && threads[th_index].current_task) {
		return threads[th_index].current_task->self;
	} else {
		return INVALID_TASK_ID;
	}
}

WorkerThreadPool::GroupID WorkerThreadPool::get_caller_group_id() const {
	int th_index = get_thread_index();
	if (th_index != -1 && threads[th_index].current_task && threads[th_index].current_task->group) {
		return threads[th_index].current_task->group->self;
	} else {
		return INVALID_TASK_ID;
	}
}

#ifdef THREADS_ENABLED
uint32_t WorkerThreadPool::_thread_enter_unlock_allowance_zone(THREADING_NAMESPACE::unique_lock<THREADING_NAMESPACE::mutex> &p_ulock) {
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		DEV_ASSERT((bool)unlockable_locks[i].ulock == (bool)unlockable_locks[i].rc);
		if (unlockable_locks[i].ulock == &p_ulock) {
			// Already registered in the current thread.
			unlockable_locks[i].rc++;
			return i;
		} else if (!unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock = &p_ulock;
			unlockable_locks[i].rc = 1;
			return i;
		}
	}
	ERR_FAIL_V_MSG(UINT32_MAX, "No more unlockable lock slots available. Engine bug.");
}

void WorkerThreadPool::thread_exit_unlock_allowance_zone(uint32_t p_zone_id) {
	DEV_ASSERT(unlockable_locks[p_zone_id].ulock && unlockable_locks[p_zone_id].rc);
	unlockable_locks[p_zone_id].rc--;
	if (unlockable_locks[p_zone_id].rc == 0) {
		unlockable_locks[p_zone_id].ulock = nullptr;
	}
}
#endif

void WorkerThreadPool::set_group_tuning(int p_group_width, int p_group_ramp_min_us, int p_group_start_tasks) {
	if (p_group_width <= 0) {
		p_group_width = MAX(1, OS::get_singleton()->get_physical_processor_count());
	}
	MutexLock lock(task_mutex);
	group_width = CLAMP(p_group_width, 1, MAX(1, (int)threads.size()));
	group_ramp_min_us = MAX(0, p_group_ramp_min_us);
	group_start_tasks = MAX(1, p_group_start_tasks);
}

void WorkerThreadPool::init(int p_thread_count, float p_low_priority_task_ratio, int p_group_width, int p_group_ramp_min_us) {
	ERR_FAIL_COND(threads.size() > 0);

	runlevel = RUNLEVEL_NORMAL;

	if (p_thread_count < 0) {
		p_thread_count = OS::get_singleton()->get_default_thread_pool_size();
	}

	max_low_priority_threads = CLAMP(p_thread_count * p_low_priority_task_ratio, 1, p_thread_count - 1);

#ifdef THREADS_ENABLED
	// Reserve 4 threads in case we need separate threads for 1) 2D physics 2) 3D physics 3) GPU texture compression, 4) all other tasks.
	// We cannot safely increase the Vector size at runtime, so reserve enough up front, but only launch those needed.
	threads.reserve(4);
#endif
	threads.resize(p_thread_count);

	set_group_tuning(p_group_width, p_group_ramp_min_us, 2);
	print_verbose(vformat("WorkerThreadPool: %d threads, %d max low-priority, groups use up to %d tasks (wake more at %d us of work per worker).", p_thread_count, max_low_priority_threads, group_width, group_ramp_min_us));

	for (uint32_t i = 0; i < threads.size(); i++) {
		threads[i].index = i;
		threads[i].pool = this;
		threads[i].thread.start(&WorkerThreadPool::_thread_function, &threads[i]);
		thread_ids.insert(threads[i].thread.get_id(), i);
	}
}

void WorkerThreadPool::exit_languages_threads() {
	if (threads.is_empty()) {
		return;
	}

	MutexLock lock(task_mutex);

	// Wait until all threads are idle.
	_switch_runlevel(RUNLEVEL_PRE_EXIT_LANGUAGES);
	while (runlevel_data.pre_exit_languages.num_idle_threads != threads.size()) {
		control_cond_var.wait(lock);
	}

	// Wait until all threads have detached from scripting languages.
	_switch_runlevel(RUNLEVEL_EXIT_LANGUAGES);
	while (runlevel_data.exit_languages.num_exited_threads != threads.size()) {
		control_cond_var.wait(lock);
	}

	// Release the callables of completed tasks that were never waited for while the script languages are still
	// alive; finish() runs after they are gone. Done outside the lock, as a callable's destructor may use the pool.
	LocalVector<Callable> leftovers;
	for (KeyValue<TaskID, Task *> &E : tasks) {
		if (E.value->completed && E.value->callable.is_valid()) {
			leftovers.push_back(E.value->callable);
			E.value->callable = Callable();
		}
	}
	if (!leftovers.is_empty()) {
		lock.temp_unlock();
		leftovers.clear();
		lock.temp_relock();
	}
}

void WorkerThreadPool::finish() {
	if (threads.is_empty()) {
		return;
	}

	{
		MutexLock lock(task_mutex);
		for (const Task &task : low_priority_task_queue) {
			print_error("Task waiting was never re-claimed: " + task.description);
		}

		_switch_runlevel(RUNLEVEL_EXIT);
	}

	for (ThreadData &data : threads) {
		data.thread.wait_to_finish();
	}

	{
		MutexLock lock(task_mutex);
		for (KeyValue<TaskID, Task *> &E : tasks) {
			task_allocator.free(E.value);
		}
	}

	threads.clear();
}

void WorkerThreadPool::_bind_methods() {
	ClassDB::bind_method(D_METHOD("add_task", "action", "high_priority", "description"), &WorkerThreadPool::add_task_bind, DEFVAL(false), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("is_task_completed", "task_id"), &WorkerThreadPool::is_task_completed);
	ClassDB::bind_method(D_METHOD("wait_for_task_completion", "task_id"), &WorkerThreadPool::wait_for_task_completion);
	ClassDB::bind_method(D_METHOD("get_caller_task_id"), &WorkerThreadPool::get_caller_task_id);

	ClassDB::bind_method(D_METHOD("add_group_task", "action", "elements", "tasks_needed", "high_priority", "description"), &WorkerThreadPool::add_group_task, DEFVAL(-1), DEFVAL(false), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("is_group_task_completed", "group_id"), &WorkerThreadPool::is_group_task_completed);
	ClassDB::bind_method(D_METHOD("get_group_processed_element_count", "group_id"), &WorkerThreadPool::get_group_processed_element_count);
	ClassDB::bind_method(D_METHOD("wait_for_group_task_completion", "group_id"), &WorkerThreadPool::wait_for_group_task_completion);
	ClassDB::bind_method(D_METHOD("get_caller_group_id"), &WorkerThreadPool::get_caller_group_id);
}

WorkerThreadPool *WorkerThreadPool::get_named_pool(const StringName &p_name) {
	WorkerThreadPool **pool_ptr = named_pools.getptr(p_name);
	if (pool_ptr) {
		return *pool_ptr;
	} else {
		WorkerThreadPool *pool = memnew(WorkerThreadPool(false));
		pool->init();
		named_pools[p_name] = pool;
		return pool;
	}
}

WorkerThreadPool::WorkerThreadPool(bool p_singleton) {
	if (p_singleton) {
		singleton = this;
	}
}

WorkerThreadPool::~WorkerThreadPool() {
	finish();

	if (this == singleton) {
		singleton = nullptr;
		for (KeyValue<StringName, WorkerThreadPool *> &E : named_pools) {
			E.value->finish();
			memdelete(E.value);
		}
		named_pools.clear();
	}
}
