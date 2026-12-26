extends SceneTree
# Godot-Noa: checks ContentUnityImport on a fake Unity project (see test_content_packs.py). Prints "RESULT: name ok|FAIL detail".

var failed := 0

func ok(name: String, cond: bool, detail := "") -> void:
	print("RESULT: ", name, " ", "ok" if cond else "FAIL", " ", detail)
	if not cond:
		failed += 1

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	ok("class_available", ClassDB.class_exists("ContentUnityImport"))
	ok("has_addressables", ContentUnityImport.has_addressables())
	var r: Dictionary = ContentUnityImport.import_addressables("res://imported_groups.tres", true)
	ok("import_ok", r.ok, str(r.report))
	ok("counts", r.groups == 2 and r.entries == 4, str(r.groups) + " groups, " + str(r.entries) + " entries")
	var groups = ResourceLoader.load("res://imported_groups.tres", "", ResourceLoader.CACHE_MODE_IGNORE)
	var by_name := {}
	for g in groups.groups:
		by_name[g.group_name] = g
	ok("names", by_name.has("Default_Local_Group") and by_name.has("Remote_Levels") and not by_name.has("Skipped_Group"), str(by_name.keys()))
	if by_name.has("Remote_Levels") and by_name.has("Default_Local_Group"):
		ok("delivery", by_name["Remote_Levels"].delivery == 2 and by_name["Default_Local_Group"].delivery == 0)
		var remote = by_name["Remote_Levels"].entries
		var paths := []
		for e in remote:
			paths.append(e.asset_path)
		ok("remote_entries", paths.has("res://Assets/Levels/level1.prefab") and paths.has("res://Assets/Levels/level2.prefab"), str(paths))
		var local = by_name["Default_Local_Group"].entries
		var hero = null
		var dlc = null
		for e in local:
			if e.asset_path == "res://Assets/Hero/hero.prefab":
				hero = e
			if e.asset_path == "res://Assets/Dlc/extra.prefab":
				dlc = e
		ok("custom_address", hero != null and hero.address == "hero", str(hero.address if hero else "missing"))
		ok("default_address_empty", dlc != null and dlc.address == "", str(dlc.address if dlc else "missing"))
		ok("labels", dlc != null and dlc.labels == PackedStringArray(["dlc", "seasonal"]), str(dlc.labels if dlc else ""))
	# The existing file is kept when overwrite is false.
	var again: Dictionary = ContentUnityImport.import_addressables("res://imported_groups.tres", false)
	ok("no_overwrite", not again.ok and "exists" in again.report)
	print("DONE failed=", failed)
	quit(1 if failed > 0 else 0)
