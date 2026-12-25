# Shows the difference between the three ray tracing modes (Godot-Noa).
#
# A closed room with a red left wall, a green right wall, white floor, back wall and ceiling. The sun
# only enters through a hole in the ceiling and lights a patch on the floor. Everything else is lit by
# bounced light:
#   Off:          rasterized, no bounced light. Walls and ceiling are only lit by the weak sky ambient.
#   Ray Tracing:  one bounce. The floor patch lights the walls (red and green tint appears), the
#                 ceiling stays dark because it needs a second bounce.
#   Path Tracing: several bounces. The ceiling is visibly lit, colors bleed further.
#
# Run: godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_modes_scene.gd
# Prints the average brightness of the ceiling region per mode and saves modes_<n>.png in the working
# directory (OUT_DIR environment variable overrides). Expected: ceiling brightness Off <= Ray Tracing < Path Tracing.
extends SceneTree

var _frame := 0
var _mode := 0
var _ceiling_means := {}

func _wall(holder: Node3D, size: Vector3, pos: Vector3, color: Color) -> void:
	var mi := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = size
	mi.mesh = box
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = 1.0
	mi.material_override = m
	mi.position = pos
	holder.add_child(mi)

func _initialize() -> void:
	var h := Node3D.new()
	root.add_child(h)
	var white := Color(0.9, 0.9, 0.9)
	_wall(h, Vector3(6, 0.2, 6), Vector3(0, -0.1, 0), white) # floor
	_wall(h, Vector3(0.2, 4, 6), Vector3(-3.1, 2, 0), Color(0.9, 0.1, 0.1)) # left, red
	_wall(h, Vector3(0.2, 4, 6), Vector3(3.1, 2, 0), Color(0.1, 0.8, 0.1)) # right, green
	_wall(h, Vector3(6.4, 4, 0.2), Vector3(0, 2, -3.1), white) # back
	# Ceiling in two parts with a gap in the middle (x from -0.6 to 0.6).
	_wall(h, Vector3(2.7, 0.2, 6.4), Vector3(-1.95, 4.1, 0), white)
	_wall(h, Vector3(2.7, 0.2, 6.4), Vector3(1.95, 4.1, 0), white)
	# Front wall so the room is closed; the camera looks through a gap in it.
	_wall(h, Vector3(6.4, 1.2, 0.2), Vector3(0, 0.6, 3.1), white)
	_wall(h, Vector3(6.4, 1.2, 0.2), Vector3(0, 3.4, 3.1), white)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.light_energy = 3.0
	sun.rotation_degrees = Vector3(-80, 10, 0)
	h.add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.02, 0.02, 0.03)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.05, 0.05, 0.06)
	var we := WorldEnvironment.new()
	we.environment = env
	h.add_child(we)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 2.0, 2.6)
	cam.rotation_degrees = Vector3(8, 0, 0)
	h.add_child(cam)
	RenderingServer.set_raytracing_mode(0)
	print("raytracing available=", RenderingServer.is_raytracing_available())

func _process(_delta: float) -> bool:
	_frame += 1
	if _frame % 90 == 0:
		var img := root.get_texture().get_image()
		var dir := OS.get_environment("OUT_DIR")
		if dir == "":
			dir = "."
		img.save_png(dir + "/modes_%d.png" % _mode)
		# Ceiling region: top strip of the image.
		var sum := 0.0
		var n := 0
		for y in range(int(img.get_height() * 0.02), int(img.get_height() * 0.12)):
			for x in range(int(img.get_width() * 0.3), int(img.get_width() * 0.7)):
				sum += img.get_pixel(x, y).get_luminance()
				n += 1
		_ceiling_means[_mode] = sum / n
		print("mode ", _mode, " ceiling brightness=", snappedf(_ceiling_means[_mode], 0.0001))
		_mode += 1
		if _mode > 2:
			quit()
		else:
			RenderingServer.set_raytracing_mode(_mode)
	return false
