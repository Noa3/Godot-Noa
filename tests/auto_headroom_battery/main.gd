# Battery mode of the automatic quality headroom on software Vulkan (lavapipe), with made up frame times
# (GODOT_NOA_FAKE_HEADROOM, see tests/auto_headroom). power_mode is Efficient and the requested target is 40 fps; the
# display has no known refresh rate under xvfb, so the target becomes 30 and Engine.max_fps 30. A heavy scene at t = 10 s
# makes the steps go back (render scale first), a light one at t = 40 s lets them come back slowly (after the steady
# frame gate and 20 s of room), and at t = 130 s the performance mode gives the frame limit back. Run:
#   VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a godot --path tests/auto_headroom_battery --rendering-driver vulkan --verbose
extends Node3D
# Battery mode check on software Vulkan: see tests/auto_headroom for the fake frame times.
var t := 0.0
var last := ""
var phase := 0
var sec := -1

func _ready() -> void:
	OS.set_environment("GODOT_NOA_FAKE_HEADROOM", "10,0.5,3")
	RenderQuality.headroom_changed.connect(func(step, raised): print("HP change t=%.1f %s %s" % [t, step, "raised" if raised else "back"]))

func _process(delta: float) -> void:
	t += delta
	if int(t) != sec:
		sec = int(t)
		if sec % 3 == 0 and phase < 4:
			RenderQuality.notify_scene_change()
	var vp := get_viewport()
	var key := "mode=%d efficient_target=%.0f frame_target=%.0f max_fps=%d steps=%s scale=%.2f ssao=%s" % [RenderQuality.power_mode, RenderQuality.efficient_target_fps, RenderQuality.get_frame_target(), Engine.max_fps, RenderQuality.get_headroom_steps().size(), vp.scaling_3d_scale, $WorldEnvironment.environment.ssao_enabled]
	if key != last:
		last = key
		print("HP state t=%.1f %s" % [t, key])
	if phase == 0 and t > 1.0:
		print("HP ladder ", RenderQuality.get_headroom_ladder(RenderQuality.get_level(), 1023, true), " level=", RenderQuality.get_level())
		phase = 1
	if phase == 1 and t > 10.0:
		# Heavy scene: the frames miss the target, steps go back, render scale first.
		OS.set_environment("GODOT_NOA_FAKE_HEADROOM", "40,3,3")
		phase = 2
	if phase == 2 and t > 40.0:
		# The scene is light again: steps only come back slowly (20 s with room, one at a time).
		OS.set_environment("GODOT_NOA_FAKE_HEADROOM", "6,0.5,3")
		phase = 3
	if phase == 3 and t > 130.0:
		RenderQuality.power_mode = RenderQuality.POWER_MODE_PERFORMANCE
		phase = 4
	if phase == 4 and t > 135.0:
		print("HP end max_fps=", Engine.max_fps, " steps=", RenderQuality.get_headroom_steps())
		get_tree().quit()
