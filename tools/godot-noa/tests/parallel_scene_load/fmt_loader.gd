class_name TestFmtLoader
extends ResourceFormatLoader
# A custom loader written in a script for the extension ".myfmt".

static var load_threads: Array[int] = []
# Called from several worker threads at once when loading in parallel, and Array is not thread safe.
static var _lock := Mutex.new()


func _get_recognized_extensions() -> PackedStringArray:
	return PackedStringArray(["myfmt"])


func _handles_type(type: StringName) -> bool:
	return type == &"Resource"


func _get_resource_type(path: String) -> String:
	return "Resource" if path.get_extension() == "myfmt" else ""


func _load(path: String, original_path: String, use_sub_threads: bool, cache_mode: int) -> Variant:
	_lock.lock()
	load_threads.append(OS.get_thread_caller_id())
	_lock.unlock()
	var r := SideEffectResource.new()
	r.value = FileAccess.get_file_as_string(path).strip_edges().to_int()
	return r
