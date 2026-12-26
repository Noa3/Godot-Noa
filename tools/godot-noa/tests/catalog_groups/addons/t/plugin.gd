@tool
extends EditorPlugin

const SHA := "0000000000000000000000000000000000000000000000000000000000000000"

func _e(d: Dictionary) -> Dictionary:
	var base := {"name": d.id.capitalize(), "version": "1.0", "install_to": "res://addons/" + d.id, "download_url": "https://example.com/" + d.id + ".zip", "sha256": SHA.replace("0", "a")}
	base.merge(d, true)
	var r = ExtensionCatalog.parse_entry(JSON.stringify(base))
	if r.error != 0:
		print("parse failed: ", d.id, " ", r.message)
		return {}
	return r.entry

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var cloth := _e({"id": "cloth", "category": "Physics", "tags": ["fabric", "soft body"], "renderers": ["forward_plus", "bogus"], "size_bytes": 1000, "description": "Cloth simulation"})
	var destr := _e({"id": "destruction", "category": "physics", "depends": ["cloth", "bad id!", "common"], "size_bytes": 2000})
	var common := _e({"id": "common", "category": "Tools", "size_bytes": 500})
	var old := _e({"id": "old_entry"}) # An old entry without the new fields.
	var steam := _e({"id": "steam_x", "category": "Services", "requires_user_consent": {"title": "Steam", "text": "agree"}})
	var bundle: Dictionary = ExtensionCatalog.parse_entry(JSON.stringify({"id": "all_physics", "name": "Everything for physics", "kind": "bundle", "category": "Physics", "includes": ["cloth", "destruction", "nope", "bad id!"]})).entry
	ok = ok and ExtensionCatalog.parse_entry(JSON.stringify({"id": "empty_bundle", "kind": "bundle", "includes": []})).error != 0

	# Fields: invalid values are dropped, old entries get defaults.
	ok = ok and cloth.tags == PackedStringArray(["fabric", "soft body"]) and cloth.renderers == PackedStringArray(["forward_plus"])
	ok = ok and destr.depends == PackedStringArray(["cloth", "common"])
	ok = ok and old.category == "" and old.tags.is_empty() and old.size_bytes == -1
	ok = ok and bundle.includes == PackedStringArray(["cloth", "destruction", "nope"])
	ok = ok and ExtensionCatalog.get_group(cloth) == "Physics" and ExtensionCatalog.get_group(destr) == "Physics" and ExtensionCatalog.get_group(old) == "Other"
	ok = ok and ExtensionCatalog.get_categories() == PackedStringArray(["Graphics", "Physics", "World", "Services", "Tools"])

	# Search: every word must match name, id, description, group or tag.
	ok = ok and ExtensionCatalog.matches_query(cloth, "") and ExtensionCatalog.matches_query(cloth, "FABRIC") and ExtensionCatalog.matches_query(cloth, "physics simulation")
	ok = ok and not ExtensionCatalog.matches_query(cloth, "physics steam") and ExtensionCatalog.matches_query(old, "other")

	# Installing: dependencies first, bundle members expanded, installed ones and duplicates left out.
	var catalog := [cloth, destr, common, old, steam, bundle]
	var plan: Dictionary = ExtensionCatalog.resolve_install(destr, catalog, PackedStringArray())
	var ids := []
	for x in plan.entries:
		ids.append(x.id)
	print("destruction: ", ids, " ", plan)
	ok = ok and ids == ["cloth", "common", "destruction"] and plan.bytes == 3500 and plan.unknown_sizes == 0
	plan = ExtensionCatalog.resolve_install(bundle, catalog, PackedStringArray(["cloth"]))
	ids = []
	for x in plan.entries:
		ids.append(x.id)
	print("bundle: ", ids, " unknown ", plan.unknown)
	ok = ok and ids == ["common", "destruction"] and plan.unknown == PackedStringArray(["nope"])
	plan = ExtensionCatalog.resolve_install(bundle, catalog, PackedStringArray(["cloth", "common", "destruction", "nope"]))
	ok = ok and plan.entries.is_empty() and plan.unknown.is_empty()
	# A cycle does not hang.
	var a := _e({"id": "cyc_a", "depends": ["cyc_b"]})
	var b := _e({"id": "cyc_b", "depends": ["cyc_a"]})
	plan = ExtensionCatalog.resolve_install(a, [a, b], PackedStringArray())
	ok = ok and plan.entries.size() == 2
	ok = ok and ExtensionCatalog.resolve_install(old, [old], PackedStringArray()).unknown_sizes == 1

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
