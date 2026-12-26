extends UpscalerPlugin

var frames := 0
var next_handle := 100
var live := {}
var last_params := {}

func _get_name() -> String:
	return "mock"
func _get_display_name() -> String:
	return "Mock Upscaler"
func _get_features() -> int:
	return FEATURE_UPSCALING
func _get_license_notice() -> String:
	return "Mock licence notice"
func _initialize(device_info: Dictionary) -> bool:
	if OS.get_environment("MOCK_MODE") == "init_false":
		return false
	print("MOCK _initialize ", device_info.keys(), " api=", device_info.get("api"), " dev=", device_info.get("device_name"))
	return true
func _get_render_size(target: Vector2i, scale: float) -> Vector2i:
	# Pretend the vendor library only allows even sizes.
	var w := int(ceil(target.x * scale))
	var h := int(ceil(target.y * scale))
	return Vector2i(w + (w % 2), h + (h % 2))
func _create_context(info: Dictionary) -> int:
	if OS.get_environment("MOCK_MODE") == "create_zero":
		return 0
	next_handle += 1
	live[next_handle] = info
	print("MOCK _create_context ", info, " -> ", next_handle)
	return next_handle
func _destroy_context(ctx: int) -> void:
	print("MOCK _destroy_context ", ctx)
	live.erase(ctx)
func _is_ready(ctx: int) -> bool:
	return frames > 2
func _evaluate(ctx: int, params: Dictionary) -> void:
	frames += 1
	last_params = params
	if frames <= 2 or frames % 50 == 0:
		var summary := {}
		for k in params.keys():
			var v = params[k]
			if v is Dictionary and v.has("image"):
				summary[k] = "tex %dx%d img!=0:%s view!=0:%s fmt=%d layout=%d" % [v.width, v.height, v.image != 0, v.view != 0, v.native_format, v.layout]
			elif v is Dictionary:
				summary[k] = "guides:%s" % [v.keys()]
			elif v is Projection or v is Transform3D:
				summary[k] = "matrix"
			else:
				summary[k] = v
		print("MOCK _evaluate ctx=", ctx, " frame=", frames, " ", summary)
