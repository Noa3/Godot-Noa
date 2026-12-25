@tool
class_name RpgmImporter
extends RefCounted
## Importiert einen editierbaren RPG-Maker-MV/MZ-Projektordner in das aktuelle Godot-Projekt.
##
## Ergebnis unter <dst>/ :
##   maps/        eine Szene pro Karte (TileMapLayer + Event-Knoten)
##   tilesets/    ein TileSet pro RPG-Maker-Tileset (nur benutzte Kacheln, eingebettetes Atlasbild)
##   img/, audio/ kopierte Projektdateien (ohne erkannte Standard-Assets und ohne verschluesselte Dateien)
##   database.res Datenbank (Actors, Items, Skills, ...) als Resource mit Dictionary `tables`
##   runtime/     kleine Hilfsskripte, damit die Szenen ohne dieses Plugin laufen
##   IMPORT_REPORT.md

const COPY_FOLDERS := ["img", "audio"]
## Skripte, die zur Laufzeit gebraucht werden und in <dst>/runtime/ kopiert werden.
const RUNTIME_SCRIPTS := ["rpgm_database.gd", "rpgm_state.gd", "rpgm_character.gd", "rpgm_event.gd",
	"rpgm_player.gd", "rpgm_message.gd", "rpgm_interpreter.gd", "rpgm_map.gd"]
const DB_TABLES := ["Actors", "Classes", "Skills", "Items", "Weapons", "Armors", "Enemies", "Troops",
	"States", "Animations", "CommonEvents", "System", "Tilesets", "MapInfos"]

var warnings: PackedStringArray = []
var notes: PackedStringArray = []
var stats := {"maps": 0, "events": 0, "tiles_requested": 0, "files_copied": 0,
	"files_skipped_default": 0, "files_skipped_encrypted": 0, "tilesets": 0}

var _plugin_dir: String

func _init() -> void:
	_plugin_dir = (get_script() as Script).resource_path.get_base_dir()

## options: rtp_dir (String), set_main_scene (bool), copy_assets (bool, Standard true)
func import_project(src_dir: String, dst_dir: String, options: Dictionary = {}) -> Dictionary:
	var project := RpgmProject.new()
	if not project.open(src_dir):
		return {"ok": false, "message": project.error}
	var dst_abs := ProjectSettings.globalize_path(dst_dir)
	DirAccess.make_dir_recursive_absolute(dst_abs)
	for sub in ["maps", "tilesets", "runtime"]:
		DirAccess.make_dir_recursive_absolute(dst_abs.path_join(sub))

	var license := RpgmLicense.new()
	license.load_rtp_folder(str(options.get("rtp_dir", "")))
	if str(options.get("rtp_dir", "")) == "":
		notes.append("Kein RTP-Ordner angegeben: Standard-Assets von RPG Maker koennen nicht erkannt und uebersprungen werden.")
	else:
		notes.append("RTP-Ordner gelesen: %d Dateien zum Vergleich." % license.rtp_file_count)
	if project.has_encrypted_assets():
		warnings.append("Das Projekt ist als verschluesselt markiert (System.json). Verschluesselte Dateien werden nicht entschluesselt; Karten und Datenbank werden trotzdem importiert.")

	if options.get("copy_assets", true):
		_copy_assets(project, license, dst_abs)

	var runtime_scripts := {}
	for f in RUNTIME_SCRIPTS:
		runtime_scripts[f] = _install_runtime_script(f, dst_abs)
	var runtime_db: String = runtime_scripts["rpgm_database.gd"]

	# Karten einlesen, Kacheln sammeln.
	var map_infos: Array = RpgmProject.read_json(project.data_dir.path_join("MapInfos.json")) if FileAccess.file_exists(project.data_dir.path_join("MapInfos.json")) else []
	var tilesets_json: Array = RpgmProject.read_json(project.data_dir.path_join("Tilesets.json")) if FileAccess.file_exists(project.data_dir.path_join("Tilesets.json")) else []
	var builders: Dictionary = {}
	var prepared: Array = []
	for info in map_infos:
		if info == null:
			continue
		var map_id := int(info.get("id", 0))
		var file := project.data_dir.path_join("Map%03d.json" % map_id)
		if not FileAccess.file_exists(file):
			warnings.append("Karte %d (%s): Datei %s fehlt." % [map_id, info.get("name", ""), file.get_file()])
			continue
		var map_json: Dictionary = RpgmProject.read_json(file)
		if map_json.is_empty():
			warnings.append("Karte %d: Datei nicht lesbar." % map_id)
			continue
		var ts_id := int(map_json.get("tilesetId", 1))
		if not builders.has(ts_id):
			var ts_def := _tileset_def(tilesets_json, ts_id)
			builders[ts_id] = RpgmTilesetBuilder.new(ts_id, project.tile_size,
				ts_def.get("tilesetNames", []), RpgmProject.intify(ts_def.get("flags", [])),
				project.path.path_join("img/tilesets"))
		prepared.append({"id": map_id, "name": str(info.get("name", "")), "json": map_json,
			"cells": _collect_cells(map_json, builders[ts_id])})

	var map_paths: Dictionary = {}
	for m in prepared:
		map_paths[m.id] = dst_dir.path_join("maps/%s.tscn" % _node_name("Map%03d_%s" % [m.id, m.name]))

	# TileSets speichern.
	var tilesets: Dictionary = {}
	for ts_id in builders:
		var b: RpgmTilesetBuilder = builders[ts_id]
		warnings.append_array(b.warnings)
		stats.tiles_requested += b.requested_count()
		var ts := b.build()
		var ts_path := dst_dir.path_join("tilesets/Tileset_%03d.res" % ts_id)
		ts.resource_path = ts_path
		var err := ResourceSaver.save(ts, ts_path)
		if err != OK:
			warnings.append("TileSet %d konnte nicht gespeichert werden (Fehler %d)." % [ts_id, err])
			continue
		tilesets[ts_id] = ts
		stats.tilesets += 1

	# Szenen schreiben.
	var written_paths: Dictionary = {}
	var characters_dir := dst_dir.path_join("img/characters")
	for m in prepared:
		var ts_id := int(m.json.get("tilesetId", 1))
		if not tilesets.has(ts_id):
			continue
		var path := _write_map_scene(m, tilesets[ts_id], dst_dir, runtime_scripts, characters_dir, project.tile_size, map_paths)
		if path != "":
			written_paths[m.id] = path
			stats.maps += 1

	_write_database(project, dst_dir, runtime_db)

	var main_scene := ""
	if options.get("set_main_scene", false):
		main_scene = _set_main_scene(project, written_paths)

	var report_path := dst_dir.path_join("IMPORT_REPORT.md")
	_write_report(project, report_path, main_scene, license)
	return {"ok": true, "message": "Import fertig: %d Karten, %d Events, %d TileSets." % [stats.maps, stats.events, stats.tilesets],
		"report": report_path, "maps": written_paths, "warnings": warnings}

# ---------------------------------------------------------------- Dateien

func _copy_assets(project: RpgmProject, license: RpgmLicense, dst_abs: String) -> void:
	for folder in COPY_FOLDERS:
		_copy_dir(project.path.path_join(folder), dst_abs.path_join(folder), license)

func _copy_dir(src: String, dst: String, license: RpgmLicense) -> void:
	var da := DirAccess.open(src)
	if da == null:
		return
	for f in da.get_files():
		var from := src.path_join(f)
		if RpgmLicense.is_encrypted_file(from):
			stats.files_skipped_encrypted += 1
			continue
		if license.is_default_asset(from):
			stats.files_skipped_default += 1
			continue
		DirAccess.make_dir_recursive_absolute(dst)
		if DirAccess.copy_absolute(from, dst.path_join(f)) == OK:
			stats.files_copied += 1
		else:
			warnings.append("Kopieren fehlgeschlagen: " + from)
	for sub in da.get_directories():
		_copy_dir(src.path_join(sub), dst.path_join(sub), license)

func _install_runtime_script(file: String, dst_abs: String) -> String:
	var from := _plugin_dir.path_join(file)
	var to := dst_abs.path_join("runtime").path_join(file)
	DirAccess.copy_absolute(ProjectSettings.globalize_path(from), to)
	return ProjectSettings.localize_path(to)

# ---------------------------------------------------------------- Karten

func _tileset_def(tilesets: Array, id: int) -> Dictionary:
	if id >= 0 and id < tilesets.size() and tilesets[id] != null:
		return tilesets[id]
	for t in tilesets:
		if t != null and int(t.get("id", -1)) == id:
			return t
	warnings.append("Tileset %d nicht in Tilesets.json gefunden." % id)
	return {}

## Liest die sechs Kartenebenen und sammelt die benoetigten Atlas-Kacheln.
## Rueckgabe: { "layers": [ {name, above, cells: PackedInt32Array(x,y,idx,...)} ], "regions": PackedInt32Array }
func _collect_cells(map_json: Dictionary, builder: RpgmTilesetBuilder) -> Dictionary:
	var w := int(map_json.get("width", 0))
	var h := int(map_json.get("height", 0))
	var data: Array = map_json.get("data", [])
	var layers: Array = []
	var above := {"name": "Ueber_Figuren", "above": true, "cells": PackedInt32Array()}
	if data.size() < w * h * 6:
		warnings.append("Karte mit unvollstaendigen Daten (%d statt %d Werte)." % [data.size(), w * h * 6])
		return {"layers": layers, "above": above, "regions": PackedInt32Array(),
			"passable": PackedByteArray(), "cell_flags": PackedInt32Array()}
	for z in 4:
		var layer := {"name": "Ebene%d" % z, "above": false, "cells": PackedInt32Array()}
		for y in h:
			for x in w:
				var id := int(data[(z * h + y) * w + x])
				if id <= 0 or id >= RpgmTileRules.ID_END:
					continue
				var idx := builder.request(id)
				var flag := int(builder.flags[id]) if id < builder.flags.size() else 0
				var target: Dictionary = above if flag & RpgmTileRules.FLAG_ABOVE_PLAYER != 0 else layer
				target.cells.append_array(PackedInt32Array([x, y, idx]))
		layers.append(layer)
	var shadow := {"name": "Schatten", "above": false, "cells": PackedInt32Array()}
	var regions := PackedInt32Array()
	regions.resize(w * h)
	for y in h:
		for x in w:
			var bits := int(data[(4 * h + y) * w + x]) & 15
			if bits != 0:
				shadow.cells.append_array(PackedInt32Array([x, y, builder.request(-bits)]))
			regions[y * w + x] = int(data[(5 * h + y) * w + x])
	layers.append(shadow)
	var pass_data := _passability(data, w, h, builder.flags)
	return {"layers": layers, "above": above, "regions": regions,
		"passable": pass_data.passable, "cell_flags": pass_data.cell_flags}

## Durchgang je Kachel und Richtung nach den Kachel-Flags (Ebenen von oben nach unten, Sterne
## zaehlen nicht): Bit 0..3 der Flags sperren unten, links, rechts, oben.
func _passability(data: Array, w: int, h: int, flags: Array) -> Dictionary:
	var passable := PackedByteArray()
	passable.resize(w * h)
	var cell_flags := PackedInt32Array()
	cell_flags.resize(w * h)
	for y in h:
		for x in w:
			var mask := 0
			var bits_or := 0
			var terrain := 0
			for bit in [1, 2, 4, 8]:
				var ok := false
				for z in [3, 2, 1, 0]:
					var id := int(data[(z * h + y) * w + x])
					if id == 0:
						continue  # leere Ebene: im Editor ist Kachel 0 mit dem Stern-Flag belegt
					var f := int(flags[id]) if id >= 0 and id < flags.size() else 0
					if f & 0x10 != 0:
						continue
					if f & bit == 0:
						ok = true
						break
					if f & bit == bit:
						break
				if ok:
					mask |= bit
			for z in 4:
				var id := int(data[(z * h + y) * w + x])
				var f := int(flags[id]) if id >= 0 and id < flags.size() else 0
				bits_or |= f & 0x0FF0
				if (f >> 12) != 0:
					terrain = f >> 12
			passable[y * w + x] = mask
			cell_flags[y * w + x] = bits_or | (terrain << 16)
	return {"passable": passable, "cell_flags": cell_flags}

func _write_map_scene(m: Dictionary, ts: TileSet, dst_dir: String, runtime: Dictionary, characters_dir: String, tile_size: int, map_paths: Dictionary) -> String:
	var json: Dictionary = m.json
	var root := Node2D.new()
	root.name = _node_name("Map%03d_%s" % [m.id, m.name])
	root.set_meta("rpgm_map_id", m.id)
	root.set_meta("rpgm_map_name", m.name)
	root.set_meta("rpgm_display_name", str(json.get("displayName", "")))
	root.set_meta("rpgm_size", Vector2i(int(json.get("width", 0)), int(json.get("height", 0))))
	root.set_meta("rpgm_tile_size", tile_size)
	for key in ["bgm", "bgs", "battleback1Name", "battleback2Name", "parallaxName", "parallaxLoopX",
			"parallaxLoopY", "parallaxSx", "parallaxSy", "scrollType", "specifyBattleback",
			"disableDashing", "encounterStep", "encounterList", "autoplayBgm", "autoplayBgs", "note"]:
		if json.has(key):
			root.set_meta("rpgm_" + key, RpgmProject.intify(json[key]))
	root.set_meta("rpgm_regions", m.cells.regions)
	var map_script := load(runtime["rpgm_map.gd"]) as Script
	if map_script != null:
		root.set_script(map_script)
		root.set("map_id", m.id)
		root.set("map_width", int(json.get("width", 0)))
		root.set("map_height", int(json.get("height", 0)))
		root.set("tile_size", tile_size)
		root.set("characters_dir", characters_dir)
		root.set("audio_dir", dst_dir.path_join("audio"))
		root.set("database_path", dst_dir.path_join("database.res"))
		root.set("map_paths", map_paths)
		root.set("passable", m.cells.passable)
		root.set("cell_flags", m.cells.cell_flags)

	for layer in m.cells.layers:
		_add_layer(root, layer, ts, 0)
	_add_layer(root, m.cells.above, ts, 10)

	var events_root := Node2D.new()
	events_root.name = "Events"
	events_root.z_index = 5
	root.add_child(events_root)
	events_root.owner = root
	var script := load(runtime["rpgm_event.gd"]) as Script
	for ev in json.get("events", []):
		if ev == null:
			continue
		var node := Node2D.new()
		node.name = _node_name("Event%03d_%s" % [int(ev.get("id", 0)), ev.get("name", "")])
		node.position = Vector2(int(ev.get("x", 0)) * tile_size, int(ev.get("y", 0)) * tile_size)
		if script != null:
			node.set_script(script)
			node.set("event_id", int(ev.get("id", 0)))
			node.set("event_name", str(ev.get("name", "")))
			node.set("note", str(ev.get("note", "")))
			node.set("pages", RpgmProject.intify(ev.get("pages", [])))
			node.set("characters_dir", characters_dir)
			node.set("tile_size", tile_size)
		events_root.add_child(node)
		node.owner = root
		stats.events += 1

	var packed := PackedScene.new()
	if packed.pack(root) != OK:
		warnings.append("Karte %d konnte nicht verpackt werden." % m.id)
		root.free()
		return ""
	var path := dst_dir.path_join("maps/%s.tscn" % root.name)
	root.free()
	var err := ResourceSaver.save(packed, path)
	if err != OK:
		warnings.append("Karte %d konnte nicht gespeichert werden (Fehler %d)." % [m.id, err])
		return ""
	return path

func _add_layer(root: Node, layer: Dictionary, ts: TileSet, z: int) -> void:
	var cells: PackedInt32Array = layer.cells
	if cells.is_empty():
		return
	var tml := TileMapLayer.new()
	tml.name = layer.name
	tml.tile_set = ts
	tml.z_index = z
	root.add_child(tml)
	tml.owner = root
	for i in range(0, cells.size(), 3):
		tml.set_cell(Vector2i(cells[i], cells[i + 1]), 0, RpgmTilesetBuilder.atlas_coords(cells[i + 2]))

static func _node_name(s: String) -> String:
	var out := ""
	for c in s:
		if c in ['.', ':', '@', '/', '"', '%']:
			out += "_"
		else:
			out += c
	return out.strip_edges()

# ---------------------------------------------------------------- Datenbank / Einstellungen / Bericht

func _write_database(project: RpgmProject, dst_dir: String, runtime_db: String) -> void:
	var script := load(runtime_db) as Script
	if script == null:
		warnings.append("Datenbank-Hilfsskript konnte nicht geladen werden.")
		return
	var db: Resource = Resource.new()
	db.set_script(script)
	var tables := {}
	for t in DB_TABLES:
		var file := project.data_dir.path_join(t + ".json")
		if FileAccess.file_exists(file):
			tables[t] = RpgmProject.intify(RpgmProject.read_json(file))
	db.set("engine", project.engine)
	db.set("tables", tables)
	var err := ResourceSaver.save(db, dst_dir.path_join("database.res"))
	if err != OK:
		warnings.append("Datenbank konnte nicht gespeichert werden (Fehler %d)." % err)

func _set_main_scene(project: RpgmProject, map_paths: Dictionary) -> String:
	var start_id := int(project.system.get("startMapId", 0))
	if not map_paths.has(start_id):
		warnings.append("Startkarte %d wurde nicht importiert; Hauptszene bleibt unveraendert." % start_id)
		return ""
	ProjectSettings.set_setting("application/run/main_scene", map_paths[start_id])
	var adv: Dictionary = project.system.get("advanced", {})
	ProjectSettings.set_setting("display/window/size/viewport_width", int(adv.get("screenWidth", 816)))
	ProjectSettings.set_setting("display/window/size/viewport_height", int(adv.get("screenHeight", 624)))
	ProjectSettings.set_setting("display/window/stretch/mode", "canvas_items")
	ProjectSettings.save()
	return map_paths[start_id]

func _write_report(project: RpgmProject, path: String, main_scene: String, license: RpgmLicense) -> void:
	var lines := PackedStringArray()
	lines.append("# RPG-Maker-Import: %s" % (project.game_title() if project.game_title() != "" else project.path.get_file()))
	lines.append("")
	lines.append("- Quelle: `%s` (RPG Maker %s)" % [project.path, project.engine])
	lines.append("- Karten: %d, Events: %d, TileSets: %d, benutzte Kacheln: %d" % [stats.maps, stats.events, stats.tilesets, stats.tiles_requested])
	lines.append("- Dateien kopiert: %d, als Standard-Asset uebersprungen: %d, verschluesselt uebersprungen: %d" % [stats.files_copied, stats.files_skipped_default, stats.files_skipped_encrypted])
	if main_scene != "":
		lines.append("- Hauptszene gesetzt: `%s`" % main_scene)
	lines.append("- Startposition laut Projekt: Karte %s, x %s, y %s" % [project.system.get("startMapId", "?"), project.system.get("startX", "?"), project.system.get("startY", "?")])
	lines.append("")
	lines.append("## Lizenzhinweis")
	lines.append(RpgmLicense.NOTICE)
	lines.append("")
	if not notes.is_empty():
		lines.append("## Hinweise")
		for n in notes:
			lines.append("- " + n)
		lines.append("")
	var plugins := project.plugins()
	lines.append("## Plugins (nicht uebernommen)")
	if plugins.is_empty():
		lines.append("Keine Plugins gefunden.")
	for p in plugins:
		lines.append("- %s%s" % [p.get("name", "?"), "" if p.get("status", true) else " (deaktiviert)"])
	lines.append("")
	lines.append("## Was uebernommen wurde")
	lines.append("- Karten als Szenen: Ebenen 1 bis 4 als TileMapLayer, Schatten, Kacheln mit Stern ueber den Figuren, Regionen als Meta `rpgm_regions`.")
	lines.append("- Autotiles (A1 bis A4) werden aus den Viertelkacheln zusammengesetzt; Wasser-Animation fehlt (erstes Bild).")
	lines.append("- Passierbarkeits-Flags je Kachel als Custom Data `rpgm_flags`, ursprüngliche Kachel-ID als `rpgm_tile_id`; Durchgang je Kachel und Richtung steht in der Karte (`passable`).")
	lines.append("- Spielbar: Spielerfigur (erster Held der Startgruppe) mit Pfeiltasten, Aktionstaste (ui_accept), Kollision mit Kacheln und Events, Kartenwechsel, Kamera.")
	lines.append("- Events mit Seitenwahl nach Schaltern, Variablen, Selbstschaltern und Items; Ausloeser Aktionstaste, Spielerberuehrung, Autostart, Parallel.")
	lines.append("- Eventbefehle: Text, Auswahl, Bedingungen, Schleifen, Marken, Schalter, Variablen, Selbstschalter, Gold, Items, Waffen, Ruestungen, Gruppe, Kartenwechsel, Ereignis versetzen/loeschen, Warten, Gemeinsames Event, BGM/BGS/SE.")
	lines.append("- Datenbank (Actors, Items, Skills, ...) in `database.res`.")
	lines.append("")
	lines.append("## Noch nicht umgesetzt")
	lines.append("- Kampf, Menues, Bewegungsrouten und automatische Bewegung von Events, Bilder/Animationen/Bildschirmeffekte (werden uebersprungen), Fahrzeuge, Speichern.")
	lines.append("- Plugins und Skriptbefehle (JavaScript). Nicht unterstuetzte Eventbefehle werden einmal als Warnung ausgegeben und uebersprungen.")
	lines.append("")
	if not warnings.is_empty():
		lines.append("## Warnungen")
		for w in warnings:
			lines.append("- " + w)
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f != null:
		f.store_string("\n".join(lines) + "\n")
