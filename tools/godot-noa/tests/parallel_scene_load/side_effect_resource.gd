@tool
class_name SideEffectResource
extends Resource
# _init has a side effect: it records on which thread it ran. Serial loading runs it on the main
# thread, parallel loading on a worker thread. That is the visible difference of the two modes.

static var init_threads: Array[int] = []
# _init runs on several worker threads at once when loading in parallel, and Array is not thread safe.
static var _lock := Mutex.new()

@export var value := 0


func _init() -> void:
	_lock.lock()
	init_threads.append(OS.get_thread_caller_id())
	_lock.unlock()
