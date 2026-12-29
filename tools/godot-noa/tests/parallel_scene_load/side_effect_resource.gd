@tool
class_name SideEffectResource
extends Resource
# _init has a side effect: it records on which thread it ran. Serial loading runs it on the main
# thread, parallel loading on a worker thread. That is the visible difference of the two modes.

static var init_threads: Array[int] = []

@export var value := 0


func _init() -> void:
	init_threads.append(OS.get_thread_caller_id())
