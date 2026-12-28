extends SceneTree
## Strips the rig from an ".iki" model (keeps the layers and their names), adds the presets, and takes a picture of the Studio in a
## pose. A way to look at what the presets do on real layer names (nothing is bundled):
##   xvfb-run godot --rendering-driver opengl3 --rendering-method gl_compatibility --resolution 1280x720 --path . -s tests/shot_presets.gd -- model.iki out.png [ParamAngleX=20 ...]

func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 2:
		print("usage: -- model.iki out.png [parameter=value ...]")
		quit(1)
		return
	var result := PuppeteerIkiImport.import_file(args[0])
	if not result["ok"]:
		print(result["error"])
		quit(1)
		return
	var doc: Dictionary = result["document"]
	var meshes := []
	for n: Dictionary in doc["nodes"]:
		if n["type"] == "mesh":
			n["parent"] = ""
			n.erase("masks")
			meshes.append(n)
	doc["nodes"] = meshes
	for key in ["bindings", "parameters", "physics", "expressions", "motions"]:
		doc[key] = []
	doc["standard"] = {}
	var document := PuppeteerDocument.from_parts(doc, result["images"], args[0].get_basename() + "_bare.puppet")
	var report := document.apply_presets([])
	print(PuppeteerPresets.describe(report))
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	studio.set_document(document)
	for i in 3:
		await process_frame
	for a in args.slice(2):
		var kv := String(a).split("=")
		if kv.size() == 2:
			studio._set_slider(kv[0], float(kv[1]))
	studio.view.frame_figure()
	for i in 8:
		await process_frame
	root.get_texture().get_image().save_png(args[1])
	quit()
