extends Node3D

const MockPlugin = preload("res://mock_plugin.gd")
var mock
var step := 0
var t := 0

func _ready():
	print("registry names before: ", UpscalerRegistry.get_plugin_names())
	mock = MockPlugin.new()
	var err := UpscalerRegistry.register_plugin(mock)
	print("register -> ", err, " names=", UpscalerRegistry.get_plugin_names(), " available=", UpscalerRegistry.get_available_plugin_names())
	print("active before mode: '", UpscalerRegistry.get_active_plugin_name(), "'")
	get_viewport().scaling_3d_scale = float(OS.get_environment("MOCK_SCALE")) if OS.get_environment("MOCK_SCALE") != "" else 0.5
	get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_PLUGIN

func _process(_d):
	t += 1
	if t == 20:
		print("--- switching to FSR2 (context must be destroyed)")
		get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
	if t == 30:
		print("--- back to plugin, scale 0.75")
		get_viewport().scaling_3d_scale = 0.75
		get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_PLUGIN
	if t == 40:
		print("--- unregister mock while in plugin mode")
		UpscalerRegistry.unregister_plugin(mock)
	if t == 50:
		print("frames evaluated: ", mock.frames)
		get_tree().quit()
