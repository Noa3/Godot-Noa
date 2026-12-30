extends RefCounted
## Sample play script: hold D for a while, check that the cube moved and the label follows, take pictures.
##   godot --path <project> -s res://addons/test_framework/playtest_cli.gd -- --scene=res://tests/play/demo_scene.tscn --play=res://tests/play/play_demo.gd


func run(p) -> void:
	await p.step(5)
	var cube: Node3D = p.find("Cube")
	p.check(cube != null, "scene has a Cube")
	if cube == null:
		return
	var before := cube.global_position.x
	await p.screenshot("start")
	await p.key(KEY_D, 30)
	p.check(cube.global_position.x > before + 0.5, "cube moved right (x %.2f -> %.2f)" % [before, cube.global_position.x])
	p.check_eq(p.find("Position").text.begins_with("x = "), true, "label shows the position")
	var dump: Dictionary = p.dump()
	var found := false
	for n in dump["nodes"]:
		if n["path"] == "Cube":
			found = true
			p.check(n.get("groups", []).has("actors"), "dump lists the group")
	p.check(found, "dump has the Cube")
	await p.screenshot("moved")
	p.contact_sheet("sheet", PackedStringArray([p.out_dir.path_join("start.png"), p.out_dir.path_join("moved.png")]), 2)
