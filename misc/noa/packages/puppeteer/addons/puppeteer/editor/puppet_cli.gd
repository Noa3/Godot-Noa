extends SceneTree
## Command line toolbox for building and checking Puppeteer figures from scripts and AI agents. Every step prints plain text and
## says what went wrong in words; the exit code is 0 when the step worked, 1 when it found problems or was refused, 2 for wrong use.
##
##   godot --headless --path <project> -s res://addons/puppeteer/editor/puppet_cli.gd -- <command> [arguments]
##
## Commands: help, info, validate, import-layers, import-psd, coverage, clean-edges, presets, points, methods, call, check, render, vowels. `help` lists them with their arguments.
## The project must have been opened once (`godot --headless --editor --quit --path <project>`) so the classes of the addon are known.
## `render` needs a display: run it under a virtual one (`xvfb-run -a godot --rendering-driver opengl3 --rendering-method gl_compatibility ...`).
##
## Editor code: it is not part of an exported game.

const HELP := """Puppeteer command line (godot --headless --path <project> -s res://addons/puppeteer/editor/puppet_cli.gd -- <command> ...)

  info <figure.puppet>                     what the figure has: sliders (range, default), layers as a tree with their roles, key shapes,
                                           chains, springs, expressions, motions
  validate <figure.puppet>                 checks the file against the format; one line per problem
  import-layers <layers.json> <figure.puppet> [--density N] [--clean-edges [RRGGBB]] [--edge-width N]
                                           makes (or updates, keeping the rig) a figure from a folder of PNG layers, see FORMAT.md "layers.json".
                                           With a "picture" in the layers.json the import also says how much of the character is in a layer.
                                           --clean-edges removes the page colour (default ffffff) from the layer edges, up to --edge-width px (3)
  import-psd <art.psd> <figure.puppet> [--density N] [--clean-edges [RRGGBB]] [--edge-width N]
                                           the same from a layered PSD
  coverage <layers.json|art.psd> [picture.png] [--out overlay.png]
                                           compares the layers with the picture they were cut from: the share of the character that is in a
                                           layer, the biggest gaps, layers lying on plain background; --out writes a picture (gaps red)
  clean-edges <layers.json> <out-folder|-> [--background RRGGBB] [--width N] [--preview file.png]
                                           shows (--preview: before and after side by side) or writes (a folder) the layers with the page colour
                                           taken off their edges; nothing is written for "-" and the original files are never changed
  presets <figure.puppet> [kind ...]       adds the starting rig the layer names allow (head turn, blink, mouth, breath, hair, ...); no kind = all
  points <figure.puppet> <node>            the points of a layer's mesh or of a lattice/curve (index, x, y) and its place in the figure,
                                           for key shapes that move single points (add_offsets)
  methods                                  lists the editing steps `call` can run, with their arguments
  call <figure.puppet> <method> '<json list of arguments>'
                                           runs one editing step on the figure and saves it, e.g.
                                           call hero.puppet add_chain '["hair", [{"param":"angle_x","kind":"x"}], [], {"segments":4,"length":200,"bend":"hair_curve"}]'
  check <figure.puppet> [--json file] [--quick] [--no-motions]
                                           the deformation check (flipped, stretched, crushed, jittering triangles per layer and pose)
  render <figure.puppet> <out.png> [--pose a=1,b=-0.5]... [--motion id@seconds]... [--size 512] [--physics] [--focus face|x,y,w,h] [--same-frame]
                                           draws the figure into a picture; every --pose or --motion adds one tile next to the others;
                                           --physics plays the motion frame by frame so hair, skirts and springs swing;
                                           --focus face (or a rectangle in figure units) draws a close-up, for judging eyes, mouth and nose;
                                           --same-frame uses one picture frame for all tiles (the box of all the poses together), so a
                                           wing that opens looks like a wing that opens, not like a head that moves (only for --pose tiles)
  vowels <sound.wav> [out.json] [--fps 50] [--profile japanese|european] [--hold 0.06]
                                           finds the vowels (a i u e o) in a voice and writes a vowel file for the speaker
                                           (default: beside the sound, name.vowels.json); approximate, about 10 ms of work per frame;
                                           "european" also finds the open e of German and English (as in "bed");
                                           --hold is how many seconds a vowel is kept over a gap (0.12 = the steadier mouth before 0.28.6)
"""

const _ALLOWED := ["add_", "set_", "remove_", "capture_", "apply_presets", "update_from_psd"]


func _initialize() -> void:
	await process_frame
	var args := OS.get_cmdline_user_args()
	if args.is_empty() or args[0] == "help":
		print(HELP)
		quit(0 if not args.is_empty() else 2)
		return
	var command := args[0]
	var rest := args.slice(1)
	var code := 2
	match command:
		"info": code = _info(rest)
		"validate": code = _validate(rest)
		"import-layers": code = _import(rest, false)
		"import-psd": code = _import(rest, true)
		"coverage": code = _coverage(rest)
		"clean-edges": code = _clean_edges(rest)
		"presets": code = _presets(rest)
		"points": code = _points(rest)
		"methods": code = _methods()
		"call": code = _call(rest)
		"check": code = _check(rest)
		"render": code = await _render(rest)
		"vowels": code = _vowels(rest)
		_:
			print("ERROR: unknown command \"%s\". Run with the command `help` to see the list." % command)
	quit(code)


# ---------------------------------------------------------------------------------------------------------------

func _fail(message: String) -> int:
	print("ERROR: " + message)
	return 1


func _wrong(message: String) -> int:
	print("ERROR: " + message + " (see `help`)")
	return 2


func _flag(args: PackedStringArray, name: String, default := "") -> String:
	var i := args.find(name)
	return args[i + 1] if i >= 0 and i + 1 < args.size() else default


## The arguments that are not flags or the values of flags.
func _positional(args: PackedStringArray, flags_with_value: Array) -> PackedStringArray:
	var out := PackedStringArray()
	var i := 0
	while i < args.size():
		if args[i].begins_with("--"):
			i += 2 if flags_with_value.has(args[i]) else 1
			continue
		out.append(args[i])
		i += 1
	return out


func _load(path: String) -> PuppeteerDocument:
	var errors := []
	var doc := PuppeteerDocument.load_file(path, errors)
	if doc == null:
		print("ERROR: cannot open %s: %s" % [path, "; ".join(PackedStringArray(errors.map(func(e: Variant) -> String: return str(e))))])
	return doc


func _info(args: PackedStringArray) -> int:
	var pos := _positional(args, [])
	if pos.size() != 1:
		return _wrong("info needs one figure file")
	var doc := _load(pos[0])
	if doc == null:
		return 1
	var d: Dictionary = doc.document
	var lines := PackedStringArray()
	lines.append("Figure \"%s\" (%s)" % [d.get("name", ""), pos[0]])
	var roles := PuppeteerPresets.find_roles(d)
	var role_of := {}
	for role: String in roles:
		for id in roles[role]:
			role_of[String(id)] = role
	lines.append("Sliders:")
	for p: Dictionary in d.get("parameters", []):
		lines.append("  %s  %s .. %s  default %s%s" % [p["id"], p["min"], p["max"], p["default"], "  (" + String(p["group"]) + ")" if String(p.get("group", "")) != "" else ""])
	lines.append("Layers and deformers (indented under their parent; role in brackets where the name tells one):")
	var children := {}
	for n: Dictionary in d.get("nodes", []):
		var parent := String(n.get("parent", ""))
		var arr: Array = children.get(parent, [])
		arr.append(n)
		children[parent] = arr
	_tree_lines(children, "", 0, role_of, lines)
	var bound := {}
	for b: Dictionary in d.get("bindings", []):
		bound[String(b["node"])] = int(bound.get(String(b["node"]), 0)) + 1
	lines.append("Key shapes: %d bindings on %d nodes" % [(d.get("bindings", []) as Array).size(), bound.size()])
	for key: String in ["springs", "chains", "expressions", "motions"]:
		var ids := PackedStringArray()
		for e: Dictionary in d.get(key, []):
			ids.append(String(e["id"]))
		lines.append("%s: %s" % [key.capitalize(), ", ".join(ids) if not ids.is_empty() else "none"])
	lines.append("Standard names: %s" % JSON.stringify(d.get("standard", {})))
	print("\n".join(lines))
	return 0


func _tree_lines(children: Dictionary, parent: String, depth: int, role_of: Dictionary, lines: PackedStringArray) -> void:
	for n: Dictionary in children.get(parent, []):
		var id := String(n["id"])
		var extra := ""
		if n["type"] == "mesh":
			extra = " %d vertices" % ((n.get("vertices", []) as Array).size() / 2)
		lines.append("%s%s [%s]%s%s" % ["  ".repeat(depth + 1), id, n["type"], extra, " role: " + String(role_of[id]) if role_of.has(id) else ""])
		_tree_lines(children, id, depth + 1, role_of, lines)


func _validate(args: PackedStringArray) -> int:
	var pos := _positional(args, [])
	if pos.size() != 1:
		return _wrong("validate needs one figure file")
	var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(pos[0]))
	if not (parsed is Dictionary):
		return _fail("%s is not a readable JSON file." % pos[0])
	var errors := PuppeteerFigureData.validate(parsed)
	if errors.is_empty():
		print("OK: %s is a valid figure." % pos[0])
		return 0
	for e in errors:
		print("ERROR: " + str(e))
	return 1


func _vowels(args: PackedStringArray) -> int:
	var pos := _positional(args, ["--fps", "--profile", "--hold"])
	if pos.is_empty() or pos.size() > 2:
		return _wrong("vowels needs a WAV file and, if you like, the file to write")
	var bytes := FileAccess.get_file_as_bytes(pos[0])
	if bytes.is_empty():
		return _fail("%s cannot be read." % pos[0])
	var stream := AudioStreamWAV.load_from_buffer(bytes)
	if stream == null:
		return _fail("%s is not a WAV file that can be read (8 or 16 bit PCM)." % pos[0])
	var errors := []
	var pcm := PuppeteerLipTrack.decode_wav(stream, errors)
	if pcm.is_empty():
		return _fail("%s: %s" % [pos[0], str(errors[0]) if not errors.is_empty() else "no sound in it"])
	var options := {}
	if _flag(args, "--fps") != "":
		options["fps"] = float(_flag(args, "--fps"))
	if _flag(args, "--hold") != "":
		if not _flag(args, "--hold").is_valid_float():
			return _wrong("--hold is a number of seconds")
		options["hold"] = float(_flag(args, "--hold"))
	if _flag(args, "--profile") != "":
		if not [PuppeteerVowelDetector.JAPANESE, PuppeteerVowelDetector.EUROPEAN].has(_flag(args, "--profile")):
			return _wrong("--profile is japanese or european")
		options["profile"] = _flag(args, "--profile")
	var timeline := PuppeteerVowelDetector.analyze_pcm(pcm, float(stream.mix_rate), options)
	var out := pos[1] if pos.size() == 2 else pos[0].get_basename() + ".vowels.json"
	var file := FileAccess.open(out, FileAccess.WRITE)
	if file == null:
		return _fail("%s cannot be written." % out)
	file.store_string(JSON.stringify(timeline))
	file.close()
	var counts := {}
	for row: Array in timeline["w"]:
		var k := -1
		for i in 5:
			if float(row[i]) > 0.0:
				k = i
		var letter := PuppeteerVowelDetector.VOWELS[k] if k >= 0 else "-"
		counts[letter] = int(counts.get(letter, 0)) + 1
	print("OK: wrote %s (%d frames at %d per second, %.1f s). Frames per vowel: %s" % [out, (timeline["w"] as Array).size(), int(timeline["rate"]), float(pcm.size()) / float(stream.mix_rate), JSON.stringify(counts)])
	return 0


func _import(args: PackedStringArray, psd: bool) -> int:
	var pos := _positional(args, ["--density", "--edge-width"])
	var clean_at := args.find("--clean-edges")
	if clean_at >= 0 and clean_at + 1 < args.size() and not args[clean_at + 1].begins_with("--") and args[clean_at + 1].is_valid_html_color():
		pos = _positional(args, ["--density", "--edge-width", "--clean-edges"]) # a colour after the flag belongs to it
	if pos.size() != 2:
		return _wrong("%s needs the source and the figure file" % ("import-psd" if psd else "import-layers"))
	var options := {}
	if _flag(args, "--density") != "":
		options["mesh_density"] = float(_flag(args, "--density"))
	if clean_at >= 0:
		var bg := Color.WHITE
		if clean_at + 1 < args.size() and args[clean_at + 1].is_valid_html_color():
			bg = Color.html(args[clean_at + 1])
		options["clean_edges"] = {"background": bg, "width": int(_flag(args, "--edge-width", "3"))}
	var report := PuppeteerRigBuilder.import_psd(pos[0], pos[1], options) if psd else PuppeteerRigBuilder.import_layers(pos[0], pos[1], options)
	if not report.get("ok", false):
		return _fail(String(report["error"]))
	print(preload("psd_tools.gd").describe_report(report))
	return 0


func _coverage(args: PackedStringArray) -> int:
	var pos := _positional(args, ["--out"])
	if pos.is_empty() or pos.size() > 2:
		return _wrong("coverage needs a layers.json or PSD and, unless the layers.json names one as \"picture\", the picture it was cut from")
	var result := PuppeteerCoverage.from_files(pos[0], pos[1] if pos.size() > 1 else "")
	if not result.get("ok", false):
		return _fail(String(result["error"]))
	print(PuppeteerCoverage.describe(result))
	for note in PuppeteerCoverage.notes(result):
		print("Warning: " + note)
	var out := _flag(args, "--out")
	if out != "":
		var err := (result["overlay"] as Image).save_png(out)
		if err != OK:
			return _fail("cannot write %s (error %d)" % [out, err])
		print("Wrote %s (the character that is in no layer is red, layers on plain background are blue)." % out)
	return 0


func _clean_edges(args: PackedStringArray) -> int:
	var pos := _positional(args, ["--background", "--width", "--preview", "--tolerance"])
	if pos.size() != 2:
		return _wrong("clean-edges needs a layers.json and an output folder (or - to write nothing)")
	var source := PuppeteerRigBuilder.read_layers(pos[0])
	if String(source["error"]) != "":
		return _fail(String(source["error"]))
	var bg := Color.html(_flag(args, "--background", "ffffff"))
	var width := int(_flag(args, "--width", "3"))
	var tolerance := int(_flag(args, "--tolerance", "15"))
	var before := (source["layers"] as Array).duplicate(true)
	var totals := PuppeteerEdgeClean.clean_source(source, bg, width, tolerance)
	print("Edge clean-up (background %s, up to %d px): %d layers changed, %d pixels made transparent, %d recoloured." % [bg.to_html(false), width, totals["layers"], totals["removed"], totals["recoloured"]])
	var preview := _flag(args, "--preview")
	if preview != "":
		var w := int(source["width"])
		var h := int(source["height"])
		var a := Image.create(w, h, false, Image.FORMAT_RGBA8)
		var b := Image.create(w, h, false, Image.FORMAT_RGBA8)
		a.fill(Color(0.22, 0.22, 0.25))
		b.fill(Color(0.22, 0.22, 0.25))
		for i in (source["layers"] as Array).size():
			var l: Dictionary = source["layers"][i]
			if bool(l["is_group"]) or l["image"] == null:
				continue
			a.blend_rect(before[i]["image"], Rect2i(Vector2i.ZERO, (l["image"] as Image).get_size()), l["rect"].position)
			b.blend_rect(l["image"], Rect2i(Vector2i.ZERO, (l["image"] as Image).get_size()), l["rect"].position)
		var out := Image.create(w * 2 + 8, h, false, Image.FORMAT_RGBA8)
		out.blit_rect(a, Rect2i(0, 0, w, h), Vector2i.ZERO)
		out.blit_rect(b, Rect2i(0, 0, w, h), Vector2i(w + 8, 0))
		if out.get_height() > 1400:
			out.resize(roundi(out.get_width() * 1400.0 / out.get_height()), 1400, Image.INTERPOLATE_BILINEAR)
		if out.save_png(preview) != OK:
			return _fail("cannot write %s" % preview)
		print("Wrote %s (original left, cleaned right)." % preview)
	if pos[1] != "-":
		DirAccess.make_dir_recursive_absolute(pos[1])
		var spec: Variant = JSON.parse_string(FileAccess.get_file_as_string(pos[0]))
		var by_path := {}
		for l: Dictionary in source["layers"]:
			if not bool(l["is_group"]):
				by_path[String(l["path"])] = l
		for entry: Dictionary in (spec as Dictionary)["layers"]:
			var group := String(entry.get("group", "")).strip_edges().trim_prefix("/").trim_suffix("/")
			var path := String(entry["name"]) if group == "" else group + "/" + String(entry["name"])
			if by_path.has(path):
				var err := (by_path[path]["image"] as Image).save_png(pos[1].path_join(String(entry["file"])))
				if err != OK:
					return _fail("cannot write %s (error %d)" % [entry["file"], err])
		var f := FileAccess.open(pos[1].path_join("layers.json"), FileAccess.WRITE)
		if f == null:
			return _fail("cannot write layers.json in %s" % pos[1])
		var out_spec: Dictionary = (spec as Dictionary).duplicate()
		out_spec.erase("picture")
		f.store_string(JSON.stringify(out_spec, "\t"))
		f.close()
		print("Wrote the cleaned layers and a layers.json to %s (the originals are unchanged)." % pos[1])
	return 0


func _presets(args: PackedStringArray) -> int:
	var pos := _positional(args, [])
	if pos.is_empty():
		return _wrong("presets needs a figure file")
	var doc := _load(pos[0])
	if doc == null:
		return 1
	var kinds: Array = Array(pos.slice(1))
	for k in kinds:
		if not PuppeteerPresets.KINDS.has(k):
			return _fail("unknown preset \"%s\". Known: %s" % [k, ", ".join(PackedStringArray(PuppeteerPresets.KINDS))])
	var report := doc.apply_presets(kinds)
	var err := doc.save()
	if err != OK:
		return _fail("cannot save %s (error %d)" % [pos[0], err])
	print(PuppeteerPresets.describe(report))
	return 0


func _points(args: PackedStringArray) -> int:
	var pos := _positional(args, [])
	if pos.size() != 2:
		return _wrong("points needs a figure file and a node id")
	var doc := _load(pos[0])
	if doc == null:
		return 1
	var node := doc.find_node(pos[1])
	if node.is_empty():
		return _fail("no node named \"%s\". Run `info` for the ids." % pos[1])
	var flat: Array = node.get("vertices", node.get("points", []))
	var lines := PackedStringArray()
	match String(node["type"]):
		"mesh": lines.append("%s: mesh with %d vertices (positions in the space of its parent; the figure's origin is the middle of the canvas)" % [pos[1], flat.size() / 2])
		"warp": lines.append("%s: lattice %d x %d control points over rect %s" % [pos[1], int(node.get("cols", 0)) + 1, int(node.get("rows", 0)) + 1, str(node.get("rect", []))])
		"curve": lines.append("%s: curve with %d control points from %s to %s" % [pos[1], int(node.get("count", 0)), str(node.get("from", [])), str(node.get("to", []))])
		_: lines.append("%s: %s" % [pos[1], node["type"]])
	if flat.is_empty() and String(node["type"]) == "warp":
		var r: Array = node["rect"]
		var cols := int(node["cols"])
		var rows := int(node["rows"])
		for j in rows + 1:
			for i in cols + 1:
				lines.append("%d  %.1f  %.1f" % [j * (cols + 1) + i, float(r[0]) + float(r[2]) * i / cols, float(r[1]) + float(r[3]) * j / rows])
	elif flat.is_empty() and String(node["type"]) == "curve":
		var a: Array = node["from"]
		var b: Array = node["to"]
		var n := int(node["count"])
		for i in n:
			lines.append("%d  %.1f  %.1f" % [i, lerpf(float(a[0]), float(b[0]), float(i) / (n - 1)), lerpf(float(a[1]), float(b[1]), float(i) / (n - 1))])
	else:
		for i in range(0, flat.size() - 1, 2):
			lines.append("%d  %.1f  %.1f" % [i / 2, float(flat[i]), float(flat[i + 1])])
	print("\n".join(lines))
	return 0


func _allowed_methods() -> Array:
	var out := []
	for m: Dictionary in PuppeteerDocument.new().get_script().get_script_method_list():
		var name := String(m["name"])
		if name.begins_with("_") or name == "set_state":
			continue
		for prefix: String in _ALLOWED:
			if name.begins_with(prefix):
				out.append(m)
				break
	return out


func _methods() -> int:
	for m: Dictionary in _allowed_methods():
		var parts := PackedStringArray()
		var defaults: Array = m["default_args"]
		var first_default := (m["args"] as Array).size() - defaults.size()
		for i in (m["args"] as Array).size():
			var a: Dictionary = m["args"][i]
			var type_name := "" if int(a["type"]) == TYPE_NIL else type_string(int(a["type"]))
			var text := "%s: %s" % [a["name"], type_name]
			if i >= first_default:
				text += " = " + var_to_str(defaults[i - first_default])
			parts.append(text)
		print("%s(%s)" % [m["name"], ", ".join(parts)])
	return 0


func _convert(value: Variant, type: int) -> Variant:
	match type:
		TYPE_VECTOR2:
			if value is Array and (value as Array).size() == 2:
				return Vector2(float(value[0]), float(value[1]))
		TYPE_PACKED_INT32_ARRAY:
			if value is Array:
				var out := PackedInt32Array()
				for v in value:
					out.append(int(v))
				return out
		TYPE_PACKED_VECTOR2_ARRAY:
			if value is Array:
				var out := PackedVector2Array()
				if (value as Array).size() % 2 == 0 and not (value.size() > 0 and value[0] is Array):
					for i in range(0, (value as Array).size(), 2):
						out.append(Vector2(float(value[i]), float(value[i + 1])))
				else:
					for v in value:
						out.append(Vector2(float(v[0]), float(v[1])))
				return out
		TYPE_FLOAT:
			if value is int or value is float:
				return float(value)
		TYPE_INT:
			if value is float or value is int:
				return int(value)
		TYPE_PACKED_STRING_ARRAY:
			if value is Array:
				return PackedStringArray(value)
	return value


func _call(args: PackedStringArray) -> int:
	if args.size() < 2 or args.size() > 3:
		return _wrong("call needs a figure file, a method and a JSON list of arguments")
	var method := args[1]
	var info := {}
	for m: Dictionary in _allowed_methods():
		if m["name"] == method:
			info = m
	if info.is_empty():
		return _fail("\"%s\" is not an editing step. Run `methods` for the list." % method)
	var raw: Variant = JSON.parse_string(args[2] if args.size() > 2 else "[]")
	if not (raw is Array):
		return _fail("the arguments must be a JSON list, for example '[\"id\", 3]'.")
	var declared: Array = info["args"]
	var required := declared.size() - (info["default_args"] as Array).size()
	if (raw as Array).size() < required or (raw as Array).size() > declared.size():
		var names := PackedStringArray()
		for a: Dictionary in declared:
			names.append(String(a["name"]))
		var count := str(required) if required == declared.size() else "%d to %d" % [required, declared.size()]
		return _fail("%s takes %s arguments (%s), got %d." % [method, count, ", ".join(names), (raw as Array).size()])
	var converted := []
	for i in (raw as Array).size():
		converted.append(_convert(raw[i], int((declared[i] as Dictionary)["type"])))
	var doc := _load(args[0])
	if doc == null:
		return 1
	if (method == "set_key_value" or method == "add_key" or method == "add_offsets" or method == "remove_key") and converted.size() >= 2:
		var node := doc.find_node(String(converted[0]))
		if node.is_empty():
			return _fail("no node named \"%s\". Run `info` for the ids (layers inside a group have ids like head.mouth)." % converted[0])
		if method != "add_offsets":
			var allowed := PuppeteerKeyShapes.properties_of(String(node["type"]))
			if not allowed.has(String(converted[1])):
				var hint := " To move, rotate or scale a layer, put it in a group (add_group) and use these on the group." if String(node["type"]) == "mesh" else ""
				return _fail("%s is a %s and takes %s, not \"%s\".%s" % [converted[0], node["type"], ", ".join(PackedStringArray(allowed)), converted[1], hint])
	var before := doc.document.hash()
	var result: Variant = doc.callv(method, converted)
	if (result is bool and not result) or (result is Array and result.is_empty() and method.begins_with("add_")) or (result is String and result == "" and method.begins_with("add_") and info.get("return", {}).get("type", 0) == TYPE_STRING):
		return _fail("%s was refused: nothing was changed. Check the ids (run `info`) and the values." % method)
	if result is Dictionary and result.has("ok") and not result["ok"]:
		return _fail(String(result.get("error", "%s failed" % method)))
	var err := doc.save()
	if err != OK:
		return _fail("cannot save %s (error %d)" % [args[0], err])
	var changed := doc.document.hash() != before
	var made := ""
	if result is String and result != "":
		made = " -> " + str(result)
	elif result is Array and not result.is_empty():
		made = " -> " + ", ".join(PackedStringArray(result))
	print("OK: %s%s%s" % [method, made, "" if changed else " (the figure did not change)"])
	return 0


func _check(args: PackedStringArray) -> int:
	var pos := _positional(args, ["--json"])
	if pos.size() != 1:
		return _wrong("check needs one figure file")
	var options := {}
	if args.has("--quick"):
		options["quick"] = true
	if args.has("--no-motions"):
		options["motions"] = false
	var report := PuppeteerRigCheck.check_file(pos[0], root, options)
	print(PuppeteerRigCheck.describe(report))
	var json_path := _flag(args, "--json")
	if json_path != "":
		var f := FileAccess.open(json_path, FileAccess.WRITE)
		if f == null:
			return _fail("cannot write " + json_path)
		f.store_string(JSON.stringify(report, "\t"))
	return 0 if report["ok"] else 1


func _parse_pose(text: String) -> Dictionary:
	var pose := {}
	for part in text.split(",", false):
		var kv := part.split("=")
		if kv.size() == 2:
			pose[kv[0].strip_edges()] = float(kv[1])
	return pose


func _render(args: PackedStringArray) -> int:
	var pos := _positional(args, ["--pose", "--motion", "--size", "--focus"])
	if pos.size() != 2:
		return _wrong("render needs a figure file and a picture file")
	var physics := args.has("--physics")
	if DisplayServer.get_name() == "headless":
		return _fail("rendering needs a display. Run it under a virtual one: xvfb-run -a godot --rendering-driver opengl3 --rendering-method gl_compatibility --path <project> -s res://addons/puppeteer/editor/puppet_cli.gd -- render ...")
	var doc := _load(pos[0])
	if doc == null:
		return 1
	var tile := clampi(int(_flag(args, "--size", "512")), 64, 2048)
	var focus := _focus_rect(doc.document, _flag(args, "--focus"))
	var poses: Array = []
	for i in args.size():
		if args[i] == "--pose" and i + 1 < args.size():
			poses.append(_parse_pose(args[i + 1]))
	var motions: Array = []
	for i in args.size():
		if args[i] == "--motion" and i + 1 < args.size():
			motions.append(args[i + 1])
	if args.has("--same-frame") and not focus.has_area() and not poses.is_empty() and motions.is_empty():
		focus = await _union_frame(doc, tile, poses)
	var tiles := maxi(poses.size(), motions.size())
	while poses.size() < tiles:
		poses.append(poses[poses.size() - 1] if not poses.is_empty() else {})
	if poses.is_empty():
		poses.append({})
		tiles = 1
	var sheet := Image.create(tile * poses.size(), tile, false, Image.FORMAT_RGB8)
	for t in poses.size():
		var motion: String = motions[t] if t < motions.size() else ""
		var view := PuppeteerFramePicture.new(doc, Vector2i(tile, tile))
		view.render_target_update_mode = SubViewport.UPDATE_ONCE
		root.add_child(view)
		view.focus = focus
		view.figure.physics_enabled = physics
		for i in 2:
			await process_frame
		var rt := view.figure.get_backend() as PuppeteerRuntime
		if rt == null:
			view.queue_free()
			return _fail("the figure has errors and cannot be drawn: %s" % view.figure.get_error_text())
		var unknown := []
		for id: String in poses[t]:
			if not rt.has_parameter(id):
				unknown.append(id)
		if not unknown.is_empty():
			view.queue_free()
			return _fail("no slider named %s. Run `info` for the list." % ", ".join(PackedStringArray(unknown)))
		view.set_pose(poses[t])
		if motion != "":
			var parts := motion.split("@")
			if rt.play_motion(parts[0]) < 0.0:
				view.queue_free()
				return _fail("no motion named \"%s\"." % parts[0])
			var until := float(parts[1]) if parts.size() > 1 else 0.0
			if physics:
				for k in int(round(until * 60.0)):
					rt.advance(1.0 / 60.0)
			else:
				rt.advance(until)
		else:
			rt.advance(0.0)
		view.frame()
		view.render_target_update_mode = SubViewport.UPDATE_ONCE
		await RenderingServer.frame_post_draw
		await RenderingServer.frame_post_draw
		var img := view.get_texture().get_image()
		view.queue_free()
		if img == null or img.is_empty():
			return _fail("nothing was drawn (is there a renderer?).")
		img.convert(Image.FORMAT_RGB8)
		sheet.blit_rect(img, Rect2i(0, 0, tile, tile), Vector2i(t * tile, 0))
	if sheet.save_png(pos[1]) != OK:
		return _fail("cannot write " + pos[1])
	var names := PackedStringArray()
	for t in poses.size():
		names.append("tile %d: %s" % [t + 1, _describe_pose(poses[t], motions[t] if t < motions.size() else "")])
	print("OK: wrote %s (%dx%d). %s" % [pos[1], sheet.get_width(), sheet.get_height(), "; ".join(names)])
	return 0


## The box that holds the figure in every one of [param poses] (figure units), for `render --same-frame`.
func _union_frame(doc: PuppeteerDocument, tile: int, poses: Array) -> Rect2:
	var box := Rect2()
	var first := true
	for pose: Dictionary in poses:
		var view := PuppeteerFramePicture.new(doc, Vector2i(tile, tile))
		root.add_child(view)
		for i in 2:
			await process_frame
		var rt := view.figure.get_backend() as PuppeteerRuntime
		if rt != null:
			view.set_pose(pose)
			rt.advance(0.0)
			var r := view.figure.get_figure_rect()
			if r.has_area():
				box = r if first else box.merge(r)
				first = false
		view.queue_free()
	return box


## The rectangle of a close-up: "face" = the layers of the face (face, eyes, brows, nose, mouth), or "x,y,w,h" in figure units.
func _focus_rect(doc: Dictionary, text: String) -> Rect2:
	if text == "":
		return Rect2()
	if text != "face":
		var p := text.split(",")
		return Rect2(float(p[0]), float(p[1]), float(p[2]), float(p[3])) if p.size() == 4 else Rect2()
	var roles := PuppeteerPresets.find_roles(doc)
	var ids := []
	for role in ["face", "eye_l", "eye_r", "eye", "brow", "nose", "mouth"]:
		ids.append_array(roles.get(role, []))
	var box := Rect2()
	for n: Dictionary in doc.get("nodes", []):
		if ids.has(String(n["id"])) and n.has("vertices"):
			var v: Array = n["vertices"]
			for i in range(0, v.size() - 1, 2):
				box = box.expand(Vector2(float(v[i]), float(v[i + 1]))) if box.has_area() or box.position != Vector2.ZERO else Rect2(Vector2(float(v[i]), float(v[i + 1])), Vector2.ZERO)
	return box.grow(box.size.x * 0.08)


func _describe_pose(pose: Dictionary, motion: String) -> String:
	var parts := PackedStringArray()
	for id: String in pose:
		parts.append("%s=%s" % [id, String.num(float(pose[id]), 2)])
	if motion != "":
		parts.append("motion " + motion)
	return ", ".join(parts) if not parts.is_empty() else "rest pose"
