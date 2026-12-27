class_name PuppeteerCubismFiles
extends RefCounted
## Reads the plain text files that belong to a Live2D Cubism model: "<name>.model3.json" (which files the model uses, its
## hit areas, which parameters blink and lip-sync), the optional "<name>.cdi3.json" (names and groups of parameters and parts)
## and the length of each motion. These are JSON files described in Live2D's public documentation. The binary ".moc3" is never
## read here: the model is played by Live2D's own library through the backend (see [PuppeteerCubismBackend]).

## Cubism's standard parameter ids, by the names Puppeteer uses for them.
const STANDARD_IDS := {
	"eye_open_left": "ParamEyeLOpen", "eye_open_right": "ParamEyeROpen",
	"look_x": "ParamEyeBallX", "look_y": "ParamEyeBallY",
	"mouth_open": "ParamMouthOpenY", "mouth_smile": "ParamMouthForm", "breath": "ParamBreath",
	"angle_x": "ParamAngleX", "angle_y": "ParamAngleY", "angle_z": "ParamAngleZ",
}


## Reads a model3.json. Returns {ok, error, path, dir, version, moc, textures[], physics, pose, display_info, expressions[]
## ({name, file}), motions {group: [{file, duration, fade_in, fade_out}]}, hit_areas[] ({id, name}), blink_ids[], lipsync_ids[],
## missing[] (referenced files that do not exist)}.
static func read_model(path: String) -> Dictionary:
	var out := {"ok": false, "error": "", "path": path, "dir": path.get_base_dir(), "version": 0, "moc": "", "textures": [],
			"physics": "", "pose": "", "display_info": "", "expressions": [], "motions": {}, "hit_areas": [],
			"blink_ids": [], "lipsync_ids": [], "missing": []}
	if not FileAccess.file_exists(path):
		out["error"] = "Cannot find %s." % path
		return out
	var json := JSON.new()
	if json.parse(FileAccess.get_file_as_string(path)) != OK or not (json.data is Dictionary):
		out["error"] = "%s is not valid JSON (line %d: %s)." % [path.get_file(), json.get_error_line(), json.get_error_message()]
		return out
	var doc: Dictionary = json.data
	out["version"] = int(doc.get("Version", 0))
	if out["version"] != 3:
		out["error"] = "%s is not a Cubism 3 or later model (Version is %d)." % [path.get_file(), out["version"]]
		return out
	var refs: Dictionary = doc.get("FileReferences", {}) if doc.get("FileReferences") is Dictionary else {}
	out["moc"] = String(refs.get("Moc", ""))
	if (out["moc"] as String).is_empty():
		out["error"] = "%s names no .moc3 file (FileReferences.Moc)." % path.get_file()
		return out
	for t: Variant in refs.get("Textures", []) if refs.get("Textures") is Array else []:
		out["textures"].append(String(t))
	out["physics"] = String(refs.get("Physics", ""))
	out["pose"] = String(refs.get("Pose", ""))
	out["display_info"] = String(refs.get("DisplayInfo", ""))
	for e: Variant in refs.get("Expressions", []) if refs.get("Expressions") is Array else []:
		if e is Dictionary and (e as Dictionary).has("Name"):
			out["expressions"].append({"name": String(e["Name"]), "file": String(e.get("File", ""))})
	var motions: Dictionary = refs.get("Motions", {}) if refs.get("Motions") is Dictionary else {}
	for group: String in motions:
		var list := []
		for m: Variant in motions[group] if motions[group] is Array else []:
			if not (m is Dictionary):
				continue
			var entry := {"file": String((m as Dictionary).get("File", "")), "duration": -1.0,
					"fade_in": float((m as Dictionary).get("FadeInTime", -1.0)), "fade_out": float((m as Dictionary).get("FadeOutTime", -1.0))}
			entry["duration"] = _motion_duration(out["dir"], entry["file"])
			list.append(entry)
		out["motions"][group] = list
	for h: Variant in doc.get("HitAreas", []) if doc.get("HitAreas") is Array else []:
		if h is Dictionary and (h as Dictionary).has("Id"):
			out["hit_areas"].append({"id": String(h["Id"]), "name": String(h.get("Name", h["Id"]))})
	for g: Variant in doc.get("Groups", []) if doc.get("Groups") is Array else []:
		if not (g is Dictionary) or String((g as Dictionary).get("Target", "")) != "Parameter":
			continue
		var ids: Array = []
		for i: Variant in (g as Dictionary).get("Ids", []):
			ids.append(String(i))
		match String((g as Dictionary).get("Name", "")):
			"EyeBlink": out["blink_ids"] = ids
			"LipSync": out["lipsync_ids"] = ids
	var needed := [out["moc"]]
	needed.append_array(out["textures"])
	for key: String in ["physics", "pose", "display_info"]:
		if not (out[key] as String).is_empty():
			needed.append(out[key])
	for e: Dictionary in out["expressions"]:
		needed.append(e["file"])
	for group: String in out["motions"]:
		for m: Dictionary in out["motions"][group]:
			needed.append(m["file"])
	for f: Variant in needed:
		var file := String(f)
		if not file.is_empty() and not FileAccess.file_exists(out["dir"].path_join(file)):
			out["missing"].append(file)
	out["ok"] = true
	return out


## Every file of the model that is not a picture, as paths in the model's folder (the .model3.json itself, the .moc3, motions,
## expressions, physics, pose, display info): what an exported game has to carry besides the textures.
static func data_files(model: Dictionary) -> PackedStringArray:
	var files := PackedStringArray([String(model["path"]).get_file(), model["moc"]])
	for key: String in ["physics", "pose", "display_info"]:
		files.append(model[key])
	for e: Dictionary in model["expressions"]:
		files.append(e["file"])
	for group: String in model["motions"]:
		for m: Dictionary in model["motions"][group]:
			files.append(m["file"])
	var out := PackedStringArray()
	for f in files:
		if not f.is_empty() and not out.has(f):
			out.append(f)
	return out


## Names and groups from the cdi3.json: {parameters {id: {name, group}}, parts {id: name}}. Empty if there is none.
static func read_display_info(model: Dictionary) -> Dictionary:
	var out := {"parameters": {}, "parts": {}}
	var file: String = model.get("display_info", "")
	if file.is_empty():
		return out
	var path: String = (model["dir"] as String).path_join(file)
	if not FileAccess.file_exists(path):
		return out
	var json := JSON.new()
	if json.parse(FileAccess.get_file_as_string(path)) != OK or not (json.data is Dictionary):
		return out
	var doc: Dictionary = json.data
	var groups := {}
	for g: Variant in doc.get("ParameterGroups", []) if doc.get("ParameterGroups") is Array else []:
		if g is Dictionary and (g as Dictionary).has("Id"):
			groups[String(g["Id"])] = String(g.get("Name", g["Id"]))
	for p: Variant in doc.get("Parameters", []) if doc.get("Parameters") is Array else []:
		if p is Dictionary and (p as Dictionary).has("Id"):
			out["parameters"][String(p["Id"])] = {"name": String(p.get("Name", "")), "group": String(groups.get(String(p.get("GroupId", "")), ""))}
	for p: Variant in doc.get("Parts", []) if doc.get("Parts") is Array else []:
		if p is Dictionary and (p as Dictionary).has("Id"):
			out["parts"][String(p["Id"])] = String(p.get("Name", ""))
	return out


## Length in seconds from the motion3.json ("Meta.Duration"), -1 if it cannot be read.
static func _motion_duration(dir: String, file: String) -> float:
	if file.is_empty():
		return -1.0
	var path := dir.path_join(file)
	if not FileAccess.file_exists(path):
		return -1.0
	var json := JSON.new()
	if json.parse(FileAccess.get_file_as_string(path)) != OK or not (json.data is Dictionary):
		return -1.0
	var meta: Variant = (json.data as Dictionary).get("Meta")
	if meta is Dictionary and (meta as Dictionary).has("Duration"):
		return float(meta["Duration"])
	return -1.0


## Resolves the "model" entry of a ".puppet" stub: relative paths are relative to the stub.
static func resolve_model_path(document: Dictionary, source_path: String) -> String:
	var p := String(document.get("model", ""))
	if p.is_empty():
		return ""
	if p.is_relative_path() and not source_path.is_empty():
		return source_path.get_base_dir().path_join(p).simplify_path()
	return p
