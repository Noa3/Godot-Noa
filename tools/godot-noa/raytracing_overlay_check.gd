# Check for material_overlay under path tracing (Godot-Noa, PR 185 and 179): a grey sphere with a half transparent blue
# overlay. In path tracing mode the overlay must be drawn over the traced image, so the middle of the sphere is tinted blue.
#
# godot --rendering-driver vulkan --path <project with rendering/raytracing/enabled=true> -s raytracing_overlay_check.gd
#
# Expected: "blue tint" is positive in the middle for mode 0 and mode 2 (blue clearly above red and green, roughly the
# same in both). If the overlay is invisible in mode 2, blue minus red is about 0.
extends SceneTree

var _f := 0
var _mat: StandardMaterial3D

func _initialize() -> void:
	var m := MeshInstance3D.new()
	m.mesh = SphereMesh.new()
	var base := StandardMaterial3D.new()
	base.albedo_color = Color(0.6, 0.6, 0.6)
	m.material_override = base
	_mat = StandardMaterial3D.new()
	_mat.albedo_color = Color(0, 0, 1, 0.5)
	_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.material_overlay = _mat
	root.add_child(m)
	var c := Camera3D.new()
	c.position = Vector3(0, 0, 4)
	root.add_child(c)
	root.add_child(DirectionalLight3D.new())
	var we := WorldEnvironment.new()
	we.environment = Environment.new()
	root.add_child(we)

func _process(_d: float) -> bool:
	_f += 1
	if _f == 1:
		RenderingServer.set_raytracing_mode(0)
	if _f == 15:
		_print(0)
		RenderingServer.set_raytracing_mode(2)
	if _f == 40:
		_print(2)
		quit()
	return false

func _print(mode: int) -> void:
	var img := root.get_texture().get_image()
	var col := img.get_pixel(img.get_width() / 2, img.get_height() / 2)
	print("mode %d  pixel r %.2f g %.2f b %.2f  blue tint %.2f" % [mode, col.r, col.g, col.b, col.b - col.r])
