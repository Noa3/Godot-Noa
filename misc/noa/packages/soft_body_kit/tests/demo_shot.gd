extends SceneTree
## Pictures of the demo. Arguments after "--": "objects" = look at the free objects, "sway" = let the
## figure move, "wide" = keep the demo camera as it is, "close" = closer on the belly, "side" = from the side with the hand visible. Without one, the
## hand pokes the belly (frames 10 to 60).
var demo: Node
var frame := 0

func _process(_d: float) -> bool:
	var args := OS.get_cmdline_user_args()
	frame += 1
	if frame == 1:
		demo = load("res://addons/soft_body_kit/demo/soft_demo.tscn").instantiate()
		root.add_child(demo)
		return false
	if frame == 2:
		demo.sway = args.has("sway")
		demo.hand.show_debug = false
		if args.has("objects"):
			demo.focus_figure = false
			demo.distance = 7.5
			demo.pitch = -0.35
			demo.yaw = -0.5
			demo._update_camera()
		elif args.has("side"):
			demo.hand.show_debug = true
			demo.distance = 1.9
			demo.yaw = 1.45
			demo.pitch = -0.05
			demo._update_camera()
		elif args.has("close"):
			demo.distance = 2.0
			demo.yaw = 0.5
			demo.pitch = -0.1
			demo._update_camera()
		return false
	if frame == 10 and not args.has("sway") and not args.has("objects"):
		demo.poke_time = 0.0
	if frame in [10, 30, 45, 60, 90, 150]:
		var tag := "sway" if args.has("sway") else ("objects" if args.has("objects") else "poke")
		root.get_viewport().get_texture().get_image().save_png("/tmp/sbk/%s_%d.png" % [tag, frame])
		print("frame ", frame, " belly peak mm ", snappedf(demo.belly.get_peak_offset() * 1000.0, 0.1), " arms peak mm ", snappedf(demo.side.get_peak_offset() * 1000.0, 0.1))
	if frame == 151:
		quit()
	return false
