extends Node3D

# The ambient occlusion override of a post-processing volume watches the Environment of the camera (signal "changed"). Setting the same
# Environment again, swapping it, adding a second camera, removing and re-adding the volume must never leave a connection twice or
# forgotten: an Environment that at least one camera uses has exactly one connection from PostProcess (a second camera on the same Environment shares it, and when that camera goes the first keeps it), one that nobody uses has none,
# and the log must not show "Signal 'changed' is already connected".
# Prints "AOSIGNAL <step>: connections=<n> expected=<m>" for every step and "AOSIGNAL result=PASS|FAIL".
#
# User arguments (after "--"):  --frames=<n> (frames to wait after each step, default 4)

var frames := 4
var failed := false

func _count(env: Environment) -> int:
	if env == null:
		return 0
	var n := 0
	for c in env.get_signal_connection_list("changed"):
		if str(c.callable).contains("_source_environment_changed"):
			n += 1
	return n

func _check(step: String, envs: Array, expected: Array) -> void:
	for i in frames:
		await get_tree().process_frame
	var line := "AOSIGNAL %s:" % step
	for i in envs.size():
		var n := _count(envs[i])
		line += " env%d connections=%d expected=%d" % [i, n, expected[i]]
		if n != expected[i]:
			failed = true
	print(line)

func _ready() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--frames="):
			frames = int(arg.substr(9))

	var env_a := Environment.new()
	env_a.background_mode = Environment.BG_COLOR
	env_a.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env_a.ambient_light_color = Color(1, 1, 1)
	var env_b := env_a.duplicate() as Environment
	var we := WorldEnvironment.new()
	we.environment = env_a
	add_child(we)

	var cam := Camera3D.new()
	add_child(cam)
	cam.position = Vector3(0, 2, 5)
	cam.current = true

	var override := PostProcessAmbientOcclusion.new()
	var profile := PostProcessProfile.new()
	profile.add_override(override)
	var volume := PostProcessVolume3D.new()
	volume.global = true
	volume.profile = profile
	add_child(volume)

	var envs := [env_a, env_b]
	await _check("volume on, world environment A", envs, [1, 0])

	# The same Environment again, many times.
	for i in 5:
		we.environment = env_a
		we.environment = null
		we.environment = env_a
	await _check("A set again", envs, [1, 0])

	we.environment = env_b
	await _check("world environment B", envs, [0, 1])
	we.environment = env_a
	await _check("world environment A again", envs, [1, 0])

	# The camera gets the same Environment as the world, then another one, then none.
	cam.environment = env_a
	await _check("camera environment = world environment", envs, [1, 0])
	cam.environment = env_b
	await _check("camera environment B", envs, [0, 1])
	cam.environment = null
	await _check("camera environment removed", envs, [1, 0])

	# A second camera in a SubViewport that shows the same world and has a volume of its own: the same Environment is watched by both.
	var sub := SubViewport.new()
	sub.size = Vector2i(64, 64)
	sub.world_3d = get_viewport().world_3d
	sub.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(sub)
	var cam2 := Camera3D.new()
	sub.add_child(cam2)
	cam2.position = Vector3(0, 2, 5)
	cam2.current = true
	var volume2 := PostProcessVolume3D.new()
	volume2.global = true
	volume2.profile = profile
	sub.add_child(volume2)
	await _check("second camera with its own volume", envs, [1, 0])
	we.environment = env_b
	await _check("both cameras: world environment B", envs, [0, 1])
	we.environment = env_a
	await _check("both cameras: world environment A", envs, [1, 0])
	sub.queue_free()
	await _check("second camera gone", envs, [1, 0])

	# The volume goes and comes back, and its override switches off and on.
	volume.visible = false
	volume.process_mode = Node.PROCESS_MODE_DISABLED
	remove_child(volume)
	await _check("volume removed", envs, [0, 0])
	add_child(volume)
	await _check("volume back", envs, [1, 0])
	override.active = false
	await _check("override disabled", envs, [0, 0])
	override.active = true
	await _check("override enabled", envs, [1, 0])
	we.environment = null
	await _check("no world environment", envs, [0, 0])
	we.environment = env_a
	await _check("world environment back", envs, [1, 0])

	print("AOSIGNAL result=", "FAIL" if failed else "PASS")
	get_tree().quit()
