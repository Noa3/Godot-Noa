@tool
class_name RpgmProject
extends RefCounted
## Liest einen editierbaren RPG-Maker-MV/MZ-Projektordner (JSON-Daten).

var path: String
var engine: String = ""  # "MV" oder "MZ"
var data_dir: String
var system: Dictionary = {}
var tile_size: int = 48
var error: String = ""

static func detect(dir: String) -> String:
	## Gibt "MZ", "MV", "VXAce"/"VX"/"XP" (nicht unterstuetzt) oder "" zurueck.
	var da := DirAccess.open(dir)
	if da == null:
		return ""
	for f in da.get_files():
		var lower := f.to_lower()
		if lower.ends_with(".rmmzproject"):
			return "MZ"
		if lower.ends_with(".rpgproject"):
			return "MV"
		if lower.ends_with(".rvproj2"):
			return "VXAce"
		if lower.ends_with(".rvproj"):
			return "VX"
		if lower.ends_with(".rxproj"):
			return "XP"
	if FileAccess.file_exists(dir.path_join("data/System.json")) and FileAccess.file_exists(dir.path_join("data/MapInfos.json")):
		return "MV"
	return ""

func open(dir: String) -> bool:
	path = dir
	engine = detect(dir)
	if engine == "":
		error = "Kein RPG-Maker-MV/MZ-Projekt gefunden (weder .rpgproject/.rmmzproject noch data/System.json)."
		return false
	if engine != "MV" and engine != "MZ":
		error = "RPG Maker %s wird in dieser Stufe nicht unterstuetzt (Ruby-Marshal-Daten statt JSON). Unterstuetzt: MV und MZ." % engine
		return false
	data_dir = dir.path_join("data")
	system = read_json(data_dir.path_join("System.json"))
	if system.is_empty():
		error = "data/System.json fehlt oder ist nicht lesbar."
		return false
	tile_size = int(system.get("tileSize", 48))
	if tile_size <= 0:
		tile_size = 48
	return true

func game_title() -> String:
	return str(system.get("gameTitle", "")).strip_edges()

static func read_json(file: String) -> Variant:
	if not FileAccess.file_exists(file):
		return {}
	var text := FileAccess.get_file_as_string(file)
	var parsed: Variant = JSON.parse_string(text)
	if parsed == null:
		return {}
	return parsed

## JSON liefert nur Gleitkommazahlen; ganze Zahlen werden zu int zurueckgewandelt.
static func intify(v: Variant) -> Variant:
	match typeof(v):
		TYPE_FLOAT:
			if v == floorf(v) and absf(v) < 9.0e15:
				return int(v)
			return v
		TYPE_ARRAY:
			var a: Array = []
			a.resize(v.size())
			for i in v.size():
				a[i] = intify(v[i])
			return a
		TYPE_DICTIONARY:
			var d := {}
			for k in v:
				d[k] = intify(v[k])
			return d
	return v

func plugins() -> Array:
	## js/plugins.js: "var $plugins = [ ... ];"
	var file := path.path_join("js/plugins.js")
	if not FileAccess.file_exists(file):
		return []
	var text := FileAccess.get_file_as_string(file)
	var start := text.find("[")
	var end := text.rfind("]")
	if start < 0 or end < start:
		return []
	var parsed: Variant = JSON.parse_string(text.substr(start, end - start + 1))
	return parsed if parsed is Array else []

func has_encrypted_assets() -> bool:
	return bool(system.get("hasEncryptedImages", false)) or bool(system.get("hasEncryptedAudio", false))
