extends SceneTree

class FakeCloud extends SaveCloudProvider:
	var uploads := []
	func _get_provider_name() -> String: return "fake"
	func _is_available() -> bool: return true
	func _upload_slot(slot: String, file_data: PackedByteArray, sequence: int) -> void:
		uploads.append([slot, file_data.size(), sequence])
	func _list_remote_slots() -> Array: return [{"slot": "x"}]
	func _download_slot(slot: String) -> PackedByteArray: return SaveSystem.export_slot_data(slot)
	func _delete_slot(slot: String) -> void: uploads.append(["deleted", slot])

var results := []
var saved_signal := []
var autosave_reasons := []

func _init():
	var ok := true
	print("dir: ", SaveSystem.save_directory)
	print("info: ", SaveSystem.get_platform_info())
	SaveSystem.save_directory = "user://gdtest_saves"
	SaveSystem.add_migration(1, func(d): d["v2"] = true; return d)
	SaveSystem.save_finished.connect(func(slot, err, msg, info): saved_signal.append([slot, err, info != null]))
	SaveSystem.autosave_requested.connect(func(reason): autosave_reasons.append(reason))
	var cloud := FakeCloud.new()
	SaveSystem.cloud_provider = cloud

	var err := SaveSystem.save_slot("slot1", {"a": 1, "arr": [1, 2, {"x": Vector2(1, 2)}]}, {"display_name": "Test", "version": 1})
	print("save err ", err)
	var r := SaveSystem.load_slot("slot1")
	print("load ok=", r.is_ok(), " data=", r.data, " migrated_from=", r.migrated_from)
	ok = ok and r.is_ok() and r.data.get("v2") == true and r.migrated_from == 1

	# Unsafe value from script.
	var node := Node.new()
	err = SaveSystem.save_slot("slot2", {"n": node})
	print("object save err ", err, " msg: ", SaveSystem.get_last_error_message())
	ok = ok and err != OK
	node.free()
	err = SaveSystem.save_slot("../hack", {})
	print("bad id err ", err)
	ok = ok and err != OK

	SaveSystem.save_slot_async("auto", {"n": 1})
	SaveSystem.load_slot_async("slot1")
	SaveSystem.load_finished.connect(func(slot, res): results.append([slot, res.is_ok()]))
	await create_timer(0.3).timeout
	print("signals: ", saved_signal, " loads: ", results)
	ok = ok and saved_signal.size() >= 2 and cloud.uploads.size() >= 2

	# Marker from script
	var n2 := Node2D.new()
	n2.name = "P"
	var m := SaveMarker.new()
	m.save_id = "p"
	m.properties = PackedStringArray(["position"])
	n2.add_child(m)
	root.add_child(n2)
	n2.position = Vector2(5, 6)
	var st := SaveSystem.collect_state()
	print("state ", st)
	n2.position = Vector2.ZERO
	print("report ", SaveSystem.apply_state(st), " pos ", n2.position)
	ok = ok and n2.position == Vector2(5, 6)

	# Prefs: also creates hook
	PlayerPrefs.set_file_path("user://gdtest_prefs.save")
	PlayerPrefs.set_int("volume", 4)
	print("prefs dirty ", PlayerPrefs.is_dirty())
	await create_timer(2.6).timeout
	print("prefs dirty after delay ", PlayerPrefs.is_dirty())
	ok = ok and not PlayerPrefs.is_dirty()

	# Pause notification through the hook
	PlayerPrefs.set_int("volume", 5)
	root.propagate_notification(NOTIFICATION_APPLICATION_PAUSED)
	print("reasons ", autosave_reasons, " dirty ", PlayerPrefs.is_dirty())
	ok = ok and autosave_reasons == ["pause"] and not PlayerPrefs.is_dirty()
	cloud.uploads.clear()
	print("cloud list ", SaveSystem.cloud_list_slots(), " pull ", SaveSystem.cloud_pull_slot("slot1"))
	print("list: ", SaveSystem.list_slots().map(func(i): return i.slot))
	SaveSystem.delete_slot("slot1")
	print("RESULT ", "PASS" if ok else "FAIL")
	quit(0 if ok else 1)
