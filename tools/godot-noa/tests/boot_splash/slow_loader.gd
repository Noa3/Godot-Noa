class_name SlowLoader
extends ResourceFormatLoader
## Stands in for big textures and models: every ".slow" file takes a while to load, on whatever thread asks.

const DELAY_MSEC := 250


func _get_recognized_extensions() -> PackedStringArray:
	return PackedStringArray(["slow"])


func _handles_type(type: StringName) -> bool:
	return type == &"Resource"


func _get_resource_type(path: String) -> String:
	return "Resource" if path.get_extension() == "slow" else ""


func _load(path: String, original_path: String, use_sub_threads: bool, cache_mode: int) -> Variant:
	printerr("SLOW begin %s at %d ms thread %d" % [path.get_file(), Time.get_ticks_msec(), OS.get_thread_caller_id()])
	OS.delay_msec(DELAY_MSEC)
	printerr("SLOW end   %s at %d ms thread %d" % [path.get_file(), Time.get_ticks_msec(), OS.get_thread_caller_id()])
	var res := Resource.new()
	res.resource_name = path.get_file()
	return res
