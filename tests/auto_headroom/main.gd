# Drives the headroom option of the automatic quality level without a real GPU time, for software Vulkan (lavapipe):
# GODOT_NOA_FAKE_HEADROOM="<gpu base ms>,<ms per step>,<cpu ms>" makes the frame take the base time plus the cost of
# every step that is on. The script lets the steps climb (a scene change every 3 s opens the window for steps that
# hitch), then makes the scene heavy so they go back, in the opposite order. Run (Godot needs a build with Vulkan, x11
# and the glslang module, and path overrides):
#   VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a godot --path tests/auto_headroom --rendering-driver vulkan --verbose
# Expect "HP change" lines: the steps raised about every 10 s, then taken back about every 3 s after t = 135 s.
extends Node3D

var t := 0.0
var last := ""
var phase := 0
var _notified := false
var _last_sec := -1

func _ready() -> void:
	print("HP start level=", RenderQuality.get_level(), " auto=", RenderQuality.is_auto_level_active(), " ladder=", RenderQuality.get_headroom_ladder(RenderQuality.get_level()))
	OS.set_environment("GODOT_NOA_FAKE_HEADROOM", "3,0.5,3")
	RenderQuality.headroom_changed.connect(func(step, raised): print("HP change t=%.1f %s %s steps=%s" % [t, step, "raised" if raised else "back", RenderQuality.get_headroom_steps()]))

func _process(delta: float) -> void:
	t += delta
	var vp := get_viewport()
	var key := "%s | msaa=%d scale=%.2f shadow_atlas=%d dir_filter? aniso=%d lod=%.1f ssao=%s" % [RenderQuality.get_headroom_steps(), vp.msaa_3d, vp.scaling_3d_scale, vp.positional_shadow_atlas_size, vp.anisotropic_filtering_level, vp.mesh_lod_threshold, $WorldEnvironment.environment.ssao_enabled]
	if key != last:
		last = key
		print("HP state t=%.1f %s" % [t, key])
	if int(t) != _last_sec:
		_last_sec = int(t)
		_notified = false
	if t > 2.0 and t < 135.0 and int(t) % 3 == 0 and not _notified:
		_notified = true
		RenderQuality.notify_scene_change()
	if phase == 0 and t > 2.0:
		RenderQuality.notify_scene_change()
		phase = 1
	if phase == 1 and t > 135.0:
		# Heavy scene: every step costs more, over the 16.7 ms limit.
		OS.set_environment("GODOT_NOA_FAKE_HEADROOM", "16,2,3")
		phase = 2
	if phase == 2 and t > 165.0:
		RenderQuality.headroom_max_steps = 0
		phase = 3
	if phase == 3 and t > 175.0:
		print("HP end steps=", RenderQuality.get_headroom_steps())
		get_tree().quit()
