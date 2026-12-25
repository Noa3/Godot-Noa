extends SceneTree
## Headless-Test fuer den RPG-Maker-Import mit einem kuenstlich erzeugten MV-Projekt.
## Aufruf (im Testprojekt, in dem das Plugin unter res://addons/rpgmaker_import liegt):
##   godot --headless --path <testprojekt> --script res://run_tests.gd
## Quellordner wird in user:// erzeugt, Ausgabe unter res://rpgmaker_import/TestGame.

var failures := 0

func check(cond: bool, what: String) -> void:
	if cond:
		print("  ok   ", what)
	else:
		print("  FAIL ", what)
		failures += 1

func qcolor(qx: int, qy: int) -> Color:
	return Color8(qx * 40 + 10, qy * 40 + 10, 100)

func make_autotile_sheet(w: int, h: int) -> Image:
	# Jede Viertelkachel (24x24) bekommt eine Farbe, die ihre Position im Autotile-Raster kodiert.
	var img := Image.create_empty(w, h, false, Image.FORMAT_RGBA8)
	for ty in h / 48:
		for tx in w / 48:
			for q in 4:
				var qx := (tx % 2) * 2 + q % 2
				var qy := (ty % 3) * 2 + q / 2
				img.fill_rect(Rect2i(tx * 48 + (q % 2) * 24, ty * 48 + (q / 2) * 24, 24, 24), qcolor(qx, qy))
	return img

func write_json(path: String, data: Variant) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(JSON.stringify(data))

func make_sample(src: String) -> void:
	for d in ["data", "js", "img/tilesets", "img/characters", "audio/bgm"]:
		DirAccess.make_dir_recursive_absolute(src.path_join(d))
	FileAccess.open(src.path_join("Game.rpgproject"), FileAccess.WRITE).store_string("RPGMV 1.6.2")
	write_json(src.path_join("data/System.json"), {"gameTitle": "TestGame", "startMapId": 1, "startX": 1, "startY": 1,
		"hasEncryptedImages": false, "hasEncryptedAudio": false, "partyMembers": [1]})
	write_json(src.path_join("data/MapInfos.json"), [null, {"id": 1, "name": "Dorf", "parentId": 0, "order": 1}])
	var flags: Array = []
	flags.resize(8192)
	flags.fill(0)
	flags[5] = 0x10  # Stern: ueber Figuren
	flags[2816] = 0x0f
	write_json(src.path_join("data/Tilesets.json"), [null, {"id": 1, "name": "Aussen", "mode": 1,
		"tilesetNames": ["", "Test_A2", "Test_A3", "", "", "Test_B", "", "", ""], "flags": flags, "note": ""}])
	var w := 4
	var h := 4
	var data: Array = []
	data.resize(w * h * 6)
	data.fill(0)
	for i in range(4, w * h):
		data[i] = 6   # Boden: B-Kachel 6 ohne Flags
	data[0] = 2816 + 0   # Ebene 0, (0,0): A2 Form 0
	data[1] = 2816 + 46  # (1,0): Form 46
	data[2] = 2816 + 47  # (2,0): Form 47
	data[3] = 2048 + 32 * 48 + 0 + 0  # (3,0): A3 (Kind 32 = erste A3), Form 0 -> Wand
	data[0] = 2816
	data[(1 * h + 1) * w + 0] = 5       # Ebene 1, (0,1): B-Kachel 5 mit Stern
	data[(1 * h + 2) * w + 0] = 6       # Ebene 1, (0,2): B-Kachel 6
	data[(4 * h + 3) * w + 3] = 5       # Schatten (3,3), Bits 5 = TL + BL
	data[(5 * h + 2) * w + 2] = 7       # Region 7 bei (2,2)
	write_json(src.path_join("data/Map001.json"), {"displayName": "Dorf", "tilesetId": 1, "width": w, "height": h,
		"data": data, "bgm": {"name": "Theme1", "volume": 90, "pitch": 100, "pan": 0}, "note": "",
		"events": [null, {"id": 1, "name": "Alte Frau", "note": "", "x": 2, "y": 1, "pages": [
			{"conditions": {}, "image": {"characterName": "Actor1", "characterIndex": 2, "direction": 2, "pattern": 1, "tileId": 0},
				"trigger": 0, "list": [{"code": 101, "indent": 0, "parameters": ["", 0, 0, 2]}, {"code": 401, "indent": 0, "parameters": ["Hallo!"]}, {"code": 0, "indent": 0, "parameters": []}]}]}]})
	write_json(src.path_join("data/Actors.json"), [null, {"id": 1, "name": "Held", "classId": 1, "level": 1, "characterName": "Actor1", "characterIndex": 0}])
	FileAccess.open(src.path_join("js/plugins.js"), FileAccess.WRITE).store_string(
		'// comment\nvar $plugins =\n[\n{"name":"Community_Basic","status":true,"description":"x","parameters":{}}\n];\n')
	make_autotile_sheet(768, 576).save_png(src.path_join("img/tilesets/Test_A2.png"))
	make_autotile_sheet(768, 384).save_png(src.path_join("img/tilesets/Test_A3.png"))
	var b := Image.create_empty(768, 768, false, Image.FORMAT_RGBA8)
	b.fill_rect(Rect2i(5 * 48, 0, 48, 48), Color(1, 0, 0))   # Kachel 5: Index 5 -> x=5,y=0
	b.fill_rect(Rect2i(6 * 48, 0, 48, 48), Color(0, 1, 0))
	b.save_png(src.path_join("img/tilesets/Test_B.png"))
	make_autotile_sheet(576, 384).save_png(src.path_join("img/characters/Actor1.png"))
	make_autotile_sheet(48, 48).save_png(src.path_join("img/characters/Default_RTP_Char.png"))
	FileAccess.open(src.path_join("audio/bgm/Theme1.ogg"), FileAccess.WRITE).store_string("fake")
	FileAccess.open(src.path_join("audio/bgm/Secret.rpgmvo"), FileAccess.WRITE).store_string("enc")

func _init() -> void:
	var src := ProjectSettings.globalize_path("user://rpgm_sample")
	make_sample(src)
	# "RTP": ein Ordner mit der gleichen Datei wie das Projekt
	var rtp := ProjectSettings.globalize_path("user://rpgm_rtp")
	DirAccess.make_dir_recursive_absolute(rtp)
	DirAccess.copy_absolute(src.path_join("img/characters/Default_RTP_Char.png"), rtp.path_join("Default_RTP_Char.png"))

	print("Erkennung")
	check(RpgmProject.detect(src) == "MV", "MV erkannt")

	print("Autotile-Regeln")
	var q0 := RpgmTileRules.quarters(RpgmTileRules.Mode.FLOOR, 0)
	check(q0 == [Vector2i(2, 4), Vector2i(1, 4), Vector2i(2, 3), Vector2i(1, 3)], "Boden Form 0 = Innenstueck")
	var q1 := RpgmTileRules.quarters(RpgmTileRules.Mode.FLOOR, 1)
	check(q1[0] == Vector2i(2, 0) and q1[1] == Vector2i(1, 4), "Boden Form 1 = Innenecke oben links")
	var q46 := RpgmTileRules.quarters(RpgmTileRules.Mode.FLOOR, 46)
	check(q46 == [Vector2i(0, 2), Vector2i(3, 2), Vector2i(0, 5), Vector2i(3, 5)], "Boden Form 46 = einzelne Kachel (Boxecken)")
	var q16 := RpgmTileRules.quarters(RpgmTileRules.Mode.FLOOR, 16)
	check(q16 == [Vector2i(0, 4), Vector2i(1, 4), Vector2i(0, 3), Vector2i(1, 3)], "Boden Form 16 = linke Kante")
	var w0 := RpgmTileRules.quarters(RpgmTileRules.Mode.WALL, 0)
	check(w0 == [Vector2i(2, 2), Vector2i(1, 2), Vector2i(2, 1), Vector2i(1, 1)], "Wand Form 0")
	var w15 := RpgmTileRules.quarters(RpgmTileRules.Mode.WALL, 15)
	check(w15 == [Vector2i(0, 0), Vector2i(3, 0), Vector2i(0, 3), Vector2i(3, 3)], "Wand Form 15")
	# Alle 48 Formen liefern vier gueltige Viertel im 4x6-Raster.
	var all_ok := true
	for s in 48:
		for q in RpgmTileRules.quarters(RpgmTileRules.Mode.FLOOR, s):
			all_ok = all_ok and q.x >= 0 and q.x < 4 and q.y >= 0 and q.y < 6
	check(all_ok, "alle 48 Bodenformen im Raster")
	var loc := RpgmTileRules.locate(5888 + 8 * 8 * 0 + 8 * 48)  # A4 Kind 8 -> Reihe 1 (Wand)
	check(loc.mode == RpgmTileRules.Mode.WALL and loc.y == 3, "A4 Wandreihe liegt bei y=3 Kacheln")
	check(RpgmTileRules.locate(256 + 130).x == 8 + 2 and RpgmTileRules.locate(256 + 130).y == 0, "C-Kachel in rechter Haelfte")

	print("Import")
	var imp := RpgmImporter.new()
	var dst := "res://rpgmaker_import/TestGame"
	var res := imp.import_project(src, dst, {"rtp_dir": rtp, "set_main_scene": false})
	check(res.ok, "Import ok: " + str(res.message))
	check(imp.stats.maps == 1 and imp.stats.events == 1, "1 Karte, 1 Event")
	check(imp.stats.files_skipped_default == 1, "RTP-Datei uebersprungen")
	check(imp.stats.files_skipped_encrypted == 1, "verschluesselte Datei uebersprungen")
	check(FileAccess.file_exists(ProjectSettings.globalize_path(dst + "/img/characters/Actor1.png")), "Figurenbild kopiert")
	check(not FileAccess.file_exists(ProjectSettings.globalize_path(dst + "/img/characters/Default_RTP_Char.png")), "RTP-Bild nicht kopiert")
	check(FileAccess.file_exists(ProjectSettings.globalize_path(dst + "/IMPORT_REPORT.md")), "Bericht geschrieben")

	print("TileSet")
	var ts := load(dst + "/tilesets/Tileset_001.res") as TileSet
	check(ts != null, "TileSet ladbar")
	if ts != null:
		var atlas := ts.get_source(0) as TileSetAtlasSource
		var img := atlas.texture.get_image()
		# Reihenfolge der Anforderung: Ebene 0: 2816, 2862, 2863, 4352(+0)... Index 0..
		var c0 := img.get_pixel(5, 5)       # Form 0, oben links -> Viertel (2,4)
		check(c0.is_equal_approx(qcolor(2, 4)), "Form 0 oben links = Viertel (2,4)")
		check(img.get_pixel(30, 5).is_equal_approx(qcolor(1, 4)), "Form 0 oben rechts = Viertel (1,4)")
		check(img.get_pixel(5, 30).is_equal_approx(qcolor(2, 3)), "Form 0 unten links = Viertel (2,3)")
		check(img.get_pixel(48 + 5, 5).is_equal_approx(qcolor(0, 2)), "Form 46 oben links = Viertel (0,2)")
		check(img.get_pixel(48 + 30, 30).is_equal_approx(qcolor(3, 5)), "Form 46 unten rechts = Viertel (3,5)")
		check(img.get_pixel(96 + 5, 5).is_equal_approx(qcolor(0, 0)), "Form 47 oben links = Insel (0,0)")
		var flags_td := atlas.get_tile_data(Vector2i(0, 0), 0)
		check(flags_td.get_custom_data("rpgm_flags") == 0x0f, "Flags der Kachel uebernommen")
		check(flags_td.get_custom_data("rpgm_tile_id") == 2816, "Original-Kachel-ID gespeichert")

	print("Karte")
	var scene := load(dst + "/maps/Map001_Dorf.tscn") as PackedScene
	check(scene != null, "Kartenszene ladbar")
	if scene != null:
		var root := scene.instantiate()
		check(root.get_node_or_null("Ebene0") is TileMapLayer, "Ebene0 vorhanden")
		check(root.get_node_or_null("Ebene1") is TileMapLayer, "Ebene1 vorhanden")
		check(root.get_node_or_null("Ueber_Figuren") is TileMapLayer, "Stern-Kacheln in eigener Ebene")
		check(root.get_node_or_null("Schatten") is TileMapLayer, "Schattenebene vorhanden")
		var l0 := root.get_node("Ebene0") as TileMapLayer
		check(l0.get_used_cells().size() == 16, "Ebene0 hat 16 Kacheln")
		check(root.get_meta("rpgm_map_id") == 1, "Karten-Meta")
		var regions: PackedInt32Array = root.get_meta("rpgm_regions")
		check(regions[2 * 4 + 2] == 7, "Region 7 bei (2,2)")
		var ev := root.get_node("Events").get_child(0)
		check(ev.position == Vector2(96, 48), "Event an Kachelposition")
		check(ev.get("event_name") == "Alte Frau", "Event-Name")
		check((ev.get("pages") as Array)[0]["list"][1]["parameters"][0] == "Hallo!", "Eventbefehl 'Hallo!' erhalten")
		check(typeof((ev.get("pages") as Array)[0]["image"]["characterIndex"]) == TYPE_INT, "Zahlen als int")
		root.free()

	print("Datenbank")
	var db := load(dst + "/database.res") as Resource
	check(db != null and db.get("tables")["Actors"][1]["name"] == "Held", "Actors[1].name == Held")
	check(db.get("engine") == "MV", "Engine MV")

	var report := FileAccess.get_file_as_string(ProjectSettings.globalize_path(dst + "/IMPORT_REPORT.md"))
	check("Community_Basic" in report, "Plugin im Bericht")
	check("Lizenzhinweis" in report, "Lizenzhinweis im Bericht")

	print("Ergebnis: ", failures, " Fehler")
	if imp.warnings.size() > 0:
		print("Warnungen: ", imp.warnings)
	quit(1 if failures > 0 else 0)
