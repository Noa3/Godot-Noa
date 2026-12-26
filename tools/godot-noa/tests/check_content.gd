extends SceneTree
# Godot-Noa: drives ContentPacks in a game for tools/godot-noa/test_content_packs.py. Prints "RESULT: name ok|FAIL detail".

var failed := 0

func ok(name: String, cond: bool, detail := "") -> void:
	print("RESULT: ", name, " ", "ok" if cond else "FAIL", " ", detail)
	if not cond:
		failed += 1

func wait(op) -> void:
	await op.completed

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	var args := OS.get_cmdline_user_args()
	var scenario: String = args[0] if args.size() > 0 else "basic"
	match scenario:
		"basic": await _basic()
		"download": await _download_only()
		"expect_fail": await _expect_fail()
		"load_v": await _load_version(args[1] if args.size() > 1 else "")
		"update": await _update()
		"check_bad": await _check_bad()
		"key_update": await _key_update()
		"bg_start": await _bg_start()
		"bg_use": await _bg_use()
		"bg_cancel": await _bg_cancel()
		"local_tamper": await _local_tamper()
		"offline": await _offline()
		"direct": await _direct()
		"screen": await _screen("v1")
		"screen_update": await _screen("v2")
	print("DONE failed=", failed)
	quit(1 if failed > 0 else 0)

func _basic() -> void:
	ok("not_in_main", not ResourceLoader.exists("res://levels/level1.tscn") and not ResourceLoader.exists("res://art/shared.png") and not ResourceLoader.exists("res://art/tex1.png") and not ResourceLoader.exists("res://bonus/gift.tscn"))
	ok("in_main", ResourceLoader.exists("res://main.tscn") and ResourceLoader.exists("res://ui/menu.tscn") and ResourceLoader.exists("res://ui/icon.png"))
	ok("groups", ContentPacks.get_groups().size() == 3, str(ContentPacks.get_groups()))
	ok("addresses", ContentPacks.has_address("levels/level1.tscn") and ContentPacks.has_address("menu") and ContentPacks.has_address("bonus/gift.tscn"))
	ok("labels", ContentPacks.get_labels() == PackedStringArray(["dlc"]) and "bonus/gift.tscn" in ContentPacks.get_addresses("dlc") and not ("menu" in ContentPacks.get_addresses("dlc")))
	ok("group_of", ContentPacks.get_group_of("levels/level2.tscn") == "levels")
	ok("not_available_before", not ContentPacks.is_available("levels/level1.tscn"))
	ok("download_size", ContentPacks.get_download_size("levels/level1.tscn") > 100000, str(ContentPacks.get_download_size("levels/level1.tscn")))
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("load_remote", op.succeeded(), op.get_error_message())
	if op.succeeded():
		var node = op.result.instantiate()
		var tex: Texture2D = node.get_node("A").texture
		ok("texture_size", tex.get_width() == 400 and node.get_node("B").texture.get_width() == 200, str(tex.get_width()))
		node.free()
	ok("refcount_1", ContentPacks.get_reference_count("levels/level1.tscn") == 1)
	var op2 = ContentPacks.load_asset("levels/level1.tscn")
	await op2.completed
	ok("refcount_2", ContentPacks.get_reference_count("levels/level1.tscn") == 2)
	ok("same_resource", op2.result == op.result)
	op.release()
	ok("refcount_after_release_1", ContentPacks.get_reference_count("levels/level1.tscn") == 1)
	op2.release()
	ok("refcount_0", ContentPacks.get_reference_count("levels/level1.tscn") == 0)
	ok("available_after", ContentPacks.is_available("levels/level1.tscn") and ContentPacks.get_download_size("levels/level2.tscn") == 0)
	var g = ContentPacks.get_group_info("levels")
	ok("group_info", g.state == "ready" and g.delivery == "remote" and g.cached, str(g))
	var inst = ContentPacks.instantiate("levels/level2.tscn", self.root)
	await inst.completed
	ok("instantiate", inst.succeeded() and inst.result is Node2D and inst.result.get_parent() == root, inst.get_error_message())
	inst.release()
	var m = ContentPacks.instantiate("menu")
	await m.completed
	ok("bundled", m.succeeded(), m.get_error_message())
	if m.succeeded():
		m.result.free()
	var b = ContentPacks.load_asset("bonus/gift.tscn")
	await b.completed
	ok("local_pack", b.succeeded(), b.get_error_message())
	var bad = ContentPacks.load_asset("nope/none.tscn")
	await bad.completed
	ok("unknown_address", bad.get_status() == ContentOperation.STATUS_FAILED)

func _download_only() -> void:
	var op = ContentPacks.download("levels/level1.tscn")
	await op.completed
	ok("download", op.succeeded(), op.get_error_message())
	ok("cached_size_0", ContentPacks.get_download_size("levels/level1.tscn") == 0)

func _expect_fail() -> void:
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("rejected", op.get_status() == ContentOperation.STATUS_FAILED, op.get_error_message())
	ok("message_hash", "hash" in op.get_error_message() or "match" in op.get_error_message(), op.get_error_message())
	var g = ContentPacks.get_group_info("levels")
	ok("not_mounted", g.state == "failed", str(g))

func _load_version(expect: String) -> void:
	# expect: "v1" (tex1 is 400 wide, level2 exists) or "v2" (tex1 is 300 wide, level3 exists, level2 gone).
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("load_level1", op.succeeded(), op.get_error_message())
	if op.succeeded():
		var n = op.result.instantiate()
		var w: int = n.get_node("A").texture.get_width()
		ok("level1_width_" + expect, w == (400 if expect == "v1" else 300), str(w))
		n.free()
	ok("level2_" + expect, ContentPacks.has_address("levels/level2.tscn") == (expect == "v1"))
	ok("level3_" + expect, ContentPacks.has_address("levels/level3.tscn") == (expect == "v2"))
	print("SOURCE: ", ContentPacks.get_catalog_source())

func _update() -> void:
	var chk = ContentPacks.check_catalog_update()
	await chk.completed
	ok("check", chk.succeeded() and chk.result.available, str(chk.result) + chk.get_error_message())
	ok("check_size", chk.result.download_bytes > 0 and "levels" in chk.result.changed_groups, str(chk.result))
	var prep = ContentPacks.prepare_update()
	await prep.completed
	ok("prepare", prep.succeeded() and prep.result.applied == false, str(prep.result) + prep.get_error_message())
	ok("pending", ContentPacks.has_pending_update())
	ok("still_old", ContentPacks.has_address("levels/level2.tscn") and not ContentPacks.has_address("levels/level3.tscn"))
	ok("apply", ContentPacks.apply_update())
	ok("now_new", not ContentPacks.has_address("levels/level2.tscn") and ContentPacks.has_address("levels/level3.tscn"))
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("load_new", op.succeeded(), op.get_error_message())
	if op.succeeded():
		var n = op.result.instantiate()
		ok("new_width", n.get_node("A").texture.get_width() == 300, str(n.get_node("A").texture.get_width()))
		n.free()
	var again = ContentPacks.check_catalog_update()
	await again.completed
	ok("no_more_update", again.succeeded() and not again.result.available, str(again.result))

func _key_update() -> void:
	var chk = ContentPacks.check_catalog_update()
	await chk.completed
	ok("key_check", chk.succeeded() and chk.result.available, str(chk.result) + chk.get_error_message())
	var prep = ContentPacks.prepare_update()
	await prep.completed
	ok("key_prepare", prep.succeeded(), prep.get_error_message())
	ok("key_apply", ContentPacks.apply_update())
	ok("key_new_catalog", ContentPacks.has_address("levels/level3.tscn"))

func _bg_start() -> void:
	ok("bg_supported", ContentPacks.is_background_download_supported())
	ok("bg_none_before", ContentPacks.get_background_status("levels/level1.tscn").state == "none")
	var r: Dictionary = ContentPacks.start_background_download("levels/level1.tscn", true)
	ok("bg_started", r.started == 1 and r.bytes > 100000 and r.error == "", str(r))
	var again: Dictionary = ContentPacks.start_background_download("levels/level1.tscn", true)
	ok("bg_not_twice", again.started == 0 and again.already_running == 1, str(again))
	var st: Dictionary = ContentPacks.get_background_status("levels/level1.tscn")
	ok("bg_waiting", st.state == "waiting" and st.groups.has("levels"), str(st))
	ok("bg_not_available_yet", not ContentPacks.is_available("levels/level1.tscn"))

func _bg_use() -> void:
	var st: Dictionary = ContentPacks.get_background_status("levels/level1.tscn")
	ok("bg_done", st.state == "done", str(st))
	ok("bg_no_download_needed", ContentPacks.get_download_size("levels/level1.tscn") == 0)
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("bg_load", op.succeeded(), op.get_error_message())
	if op.succeeded():
		var n = op.result.instantiate()
		ok("bg_texture", n.get_node("A").texture.get_width() == 400, str(n.get_node("A").texture.get_width()))
		n.free()

func _bg_cancel() -> void:
	ContentPacks.cancel_background_download("levels/level1.tscn")
	ok("bg_canceled", ContentPacks.get_background_status("levels/level1.tscn").state == "none")

func _check_bad() -> void:
	var chk = ContentPacks.check_catalog_update()
	await chk.completed
	ok("bad_signature_refused", chk.get_status() == ContentOperation.STATUS_FAILED and "signed" in chk.get_error_message(), chk.get_error_message())

func _local_tamper() -> void:
	var op = ContentPacks.load_asset("bonus/gift.tscn")
	await op.completed
	ok("local_rejected", op.get_status() == ContentOperation.STATUS_FAILED and "hash" in op.get_error_message(), op.get_error_message())

func _offline() -> void:
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("offline_load", op.succeeded(), op.get_error_message())
	ok("offline_size", ContentPacks.get_download_size("levels/level1.tscn") == 0)

func _direct() -> void:
	# Run from the project (no export): all groups behave as bundled.
	ok("direct_source", ContentPacks.get_catalog_source() == "project", ContentPacks.get_catalog_source())
	var op = ContentPacks.load_asset("levels/level1.tscn")
	await op.completed
	ok("direct_load", op.succeeded(), op.get_error_message())
	ok("direct_available", ContentPacks.is_available("levels/level1.tscn"))

func _screen(expect: String) -> void:
	var screen := ContentDownloadScreen.new()
	screen.keys = PackedStringArray(["levels/level1.tscn"])
	root.add_child(screen)
	var result := []
	screen.finished.connect(func(success, message): result.append([success, message]))
	screen.start()
	var frames := 0
	while result.is_empty() and frames < 3000:
		await process_frame
		frames += 1
	ok("screen_finished", not result.is_empty() and result[0][0], str(result))
	ok("screen_available", ContentPacks.is_available("levels/level1.tscn"))
	await _load_version(expect)
