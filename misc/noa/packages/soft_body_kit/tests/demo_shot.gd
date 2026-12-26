extends SceneTree
var demo: Node
var frame := 0
func _initialize() -> void:
	demo = load("res://addons/soft_body_kit/demo/soft_demo.tscn").instantiate()
	root.add_child(demo)
	demo.sway = false
	demo.hand.show_debug = false
	demo.camera.fov = 8
	demo.camera.look_at_from_position(Vector3(0.0, 0.8, 0.2), Vector3(-1.6, 0.8, 0.2), Vector3.UP)
func _process(_d: float) -> bool:
	frame += 1
	if frame == 10:
		demo.poke_time = 0.0
		root.get_viewport().get_texture().get_image().save_png("/tmp/sbk/poke_0.png")
	if frame in [30, 45, 60]:
		root.get_viewport().get_texture().get_image().save_png("/tmp/sbk/poke_%d.png" % frame)
		print("frame ", frame, " peak offset mm ", snappedf(demo.belly.get_peak_offset() * 1000.0, 0.1), " hand z ", demo.hand_holder.position.z)
	if frame == 61:
		quit()
	return false
