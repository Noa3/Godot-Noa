extends Node3D

# A white floor next to a tall white wall, lit by ambient light only, as in tests/gtao. The Environment has no ambient occlusion.
# Prints "AOVOL d=<distance>:<ratio> ..." for each state, where ratio is the floor brightness divided by the brightness without occlusion
# (1.0 = no occlusion):
#   env     the same occlusion set directly on the Environment (the reference),
#   volume  a global PostProcessVolume3D with a PostProcessAmbientOcclusion override with the same values (must equal env),
#   half    the override at intensity 0.5 (every value halfway between the Environment's and the override's),
#   box     a volume box that does not reach the camera (must be 1.0, like without a volume),
#   dim     the world Environment's ambient energy is set to 0.5 while the volume is active (the copy must follow: about 0.5 times "volume"),
#   camera  the camera's own Environment is replaced while the volume is active (the override must follow it),
#   removed the volume is gone again (must be back at 1.0).
#
# User arguments (after "--"):  --method=gtao|ssao (default gtao)  --radius=<float> (default 2)  --out=<file.png>  --frames=<n>

const DISTANCES := [0.25, 0.5, 1.0, 2.0]

func _measure(cam: Camera3D, frames: int, base: Image) -> String:
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	var line := ""
	for d in DISTANCES:
		var p := cam.unproject_position(Vector3(d, 0, 0))
		var a := 0.0
		var b := 0.0
		for dy in range(-1, 2):
			for dx in range(-1, 2):
				a += img.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
				b += base.get_pixel(int(p.x) + dx, int(p.y) + dy).srgb_to_linear().r
		line += " d=%s:%.3f" % [d, a / maxf(b, 0.0001)]
	return line

func _ready() -> void:
	var out := ""
	var frames := 12
	var method := "gtao"
	var radius := 2.0
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out = arg.substr(6)
		elif arg.begins_with("--frames="):
			frames = int(arg.substr(9))
		elif arg.begins_with("--method="):
			method = arg.substr(9)
		elif arg.begins_with("--radius="):
			radius = float(arg.substr(9))
	var ao_method := Environment.SSAO_METHOD_GTAO if method == "gtao" else Environment.SSAO_METHOD_ASSAO

	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(1, 1, 1)
	env.ambient_light_energy = 1.0
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var white := StandardMaterial3D.new()
	white.albedo_color = Color(1, 1, 1)
	white.roughness = 1.0
	white.metallic_specular = 0.0
	var floor_mesh := BoxMesh.new()
	floor_mesh.size = Vector3(40, 0.2, 40)
	var floor_instance := MeshInstance3D.new()
	floor_instance.mesh = floor_mesh
	floor_instance.material_override = white
	floor_instance.position = Vector3(0, -0.1, 0)
	add_child(floor_instance)
	var wall_mesh := BoxMesh.new()
	wall_mesh.size = Vector3(1.0, 10.0, 40)
	var wall := MeshInstance3D.new()
	wall.mesh = wall_mesh
	wall.material_override = white
	wall.position = Vector3(-0.5, 5.0, 0)
	add_child(wall)
	var cam := Camera3D.new()
	cam.fov = 50.0
	cam.far = 100.0
	add_child(cam)
	cam.look_at_from_position(Vector3(7.0, 6.0, 6.0), Vector3(1.5, 0.0, 0.0), Vector3.UP)
	cam.current = true

	# The first picture, without occlusion, is the reference for all ratios.
	for i in frames:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var base := get_viewport().get_texture().get_image()

	var result := "AOVOL method=%s radius=%s" % [method, radius]
	result += "\n  base   " + await _measure(cam, 2, base)

	# Reference: set on the Environment.
	env.ssao_enabled = true
	env.ssao_method = ao_method
	env.ssao_radius = radius
	env.ssao_intensity = 2.0
	env.ssao_power = 1.0
	result += "\n  env    " + await _measure(cam, frames, base)
	var ref_image := get_viewport().get_texture().get_image()
	if out != "":
		ref_image.save_png(out)
	env.ssao_enabled = false
	env.ssao_method = Environment.SSAO_METHOD_ASSAO
	env.ssao_radius = 1.0
	env.ssao_power = 1.5

	var override := PostProcessAmbientOcclusion.new()
	override.method = PostProcessAmbientOcclusion.METHOD_GTAO if method == "gtao" else PostProcessAmbientOcclusion.METHOD_SSAO
	override.radius = radius
	override.strength = 2.0
	override.power = 1.0
	var profile := PostProcessProfile.new()
	profile.add_override(override)
	var volume := PostProcessVolume3D.new()
	volume.global = true
	volume.profile = profile
	add_child(volume)
	result += "\n  volume " + await _measure(cam, frames, base)

	override.intensity = 0.5
	result += "\n  half   " + await _measure(cam, frames, base)
	override.intensity = 1.0

	# A box far away: the camera is outside, so nothing changes.
	volume.global = false
	volume.size = Vector3(2, 2, 2)
	volume.blend_distance = 0.0
	volume.position = Vector3(30, 0, 30)
	result += "\n  box    " + await _measure(cam, frames, base)
	volume.global = true

	# A change of the world Environment must reach the copy.
	env.ambient_light_energy = 0.5
	result += "\n  dim    " + await _measure(cam, frames, base)
	env.ambient_light_energy = 1.0

	# The camera gets its own Environment while the override is active: the copy must follow.
	var own := env.duplicate() as Environment
	cam.environment = own
	result += "\n  camera " + await _measure(cam, frames, base)
	cam.environment = null

	volume.queue_free()
	result += "\n  removed" + await _measure(cam, frames, base)
	print(result)
	get_tree().quit()
