@tool
class_name PuppeteerRigBuilder
extends RefCounted
## Makes a figure (.puppet and its atlas pictures) from a layered PSD, and updates it when the artist saves the PSD again.
##
## First import: every visible layer becomes a mesh (outline from its transparency plus a few inner points), every layer
## group a part; the pictures are packed into an atlas. The origin of the figure is the center of the PSD canvas.
##
## Update: layers are matched to the nodes of the existing figure by Photoshop layer id, then by path, then by a unique
## name, so everything the rig author added stays: sliders, key shapes, deformers, masks, physics, expressions, motions,
## the parents they gave the meshes and the vertices they moved. Layers that are new are added, layers that are gone are
## hidden (not deleted, their key shapes stay) and listed in the report. A mesh keeps its vertices when its layer has the
## same size; when the size changed it gets a new mesh and loses its vertex key shapes, and the report says so.
##
## Editor code: it is not part of an exported game.

const ATLAS_SIZES := [512, 1024, 2048, 4096]
const PADDING := 2
const MAX_MESH_VERTICES := 300


## Imports [param psd_path] into [param puppet_path] (written next to its atlas pictures). If [param puppet_path] exists
## it is updated, otherwise created. Returns the report: {ok, error, created, kept, added, removed, resized, moved, warnings}.
static func import_psd(psd_path: String, puppet_path: String, options := {}) -> Dictionary:
	var report := _new_report()
	var bytes := FileAccess.get_file_as_bytes(psd_path)
	if bytes.is_empty():
		report["error"] = "Cannot read %s" % psd_path
		return report
	var psd := PuppeteerPsd.read(bytes)
	if psd["error"] != "":
		report["error"] = psd["error"]
		return report
	return _import(psd, psd_path, puppet_path, options, report)


## Imports a folder of layer pictures instead of a PSD: [param json_path] is a "layers.json" next to the PNG files,
## {"width": 1024, "height": 1536, "layers": [{"name": "Front hair", "file": "front_hair.png", "x": 120, "y": 80, "group": "Hair"}, ...]},
## listed from the back-most layer to the front-most one. "x" and "y" place the picture's top left corner on the canvas (default 0, 0),
## "group" is an optional path ("Hair" or "Hair/Front") that becomes a part, "visible" and "opacity" are optional. Everything else
## works as for a PSD (the same report, the same update that keeps the rig when the pictures change).
static func import_layers(json_path: String, puppet_path: String, options := {}) -> Dictionary:
	var report := _new_report()
	var psd := read_layers(json_path)
	if psd["error"] != "":
		report["error"] = psd["error"]
		return report
	return _import(psd, json_path, puppet_path, options, report)


## Compares the layers of [param source_path] (layers.json or PSD) with the picture they were cut from and returns the result of
## [method PuppeteerCoverage.analyze]; see there. [param picture_path] "" = the "picture" of the layers.json.
static func check_coverage(source_path: String, picture_path := "") -> Dictionary:
	return PuppeteerCoverage.from_files(source_path, picture_path)


## Reads the pictures of a PSD or of a layers.json (by its extension) in the form [method build_document] takes.
static func read_source(path: String) -> Dictionary:
	if path.get_extension().to_lower() == "json":
		return read_layers(path)
	return PuppeteerPsd.read(FileAccess.get_file_as_bytes(path))


## The layers of a layers.json as [method build_document] takes them; {"error": text} if the file or a picture is wrong.
static func read_layers(json_path: String) -> Dictionary:
	var fail := func(message: String) -> Dictionary:
		return {"error": message, "layers": [], "warnings": PackedStringArray(), "width": 0, "height": 0}
	if not FileAccess.file_exists(json_path):
		return fail.call("Cannot read %s" % json_path)
	var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(json_path))
	if not (parsed is Dictionary) or not (parsed as Dictionary).has("layers") or not ((parsed as Dictionary)["layers"] is Array):
		return fail.call("%s is not a layer list: expected {\"width\": .., \"height\": .., \"layers\": [{\"name\", \"file\", \"x\", \"y\"}, ...]}." % json_path)
	var spec: Dictionary = parsed
	var width := int(spec.get("width", 0))
	var height := int(spec.get("height", 0))
	if width <= 0 or height <= 0 or width > 8192 or height > 8192:
		return fail.call("\"width\" and \"height\" of %s must be the canvas size in pixels (1 to 8192)." % json_path)
	var dir := json_path.get_base_dir()
	var layers: Array = []
	var warnings := PackedStringArray()
	var problems := PackedStringArray()
	var groups := {}
	var seen := {}
	var order := 0
	for i in (spec["layers"] as Array).size():
		var entry: Variant = spec["layers"][i]
		if not (entry is Dictionary) or String(entry.get("name", "")) == "" or String(entry.get("file", "")) == "":
			problems.append("layer %d needs a \"name\" and a \"file\"." % i)
			continue
		var name := String(entry["name"])
		var file := String(entry["file"])
		if file.is_absolute_path() or file.contains(".."):
			problems.append("layer \"%s\": \"file\" must be a path inside the folder of the layer list (%s)." % [name, file])
			continue
		var group := String(entry.get("group", "")).strip_edges().trim_prefix("/").trim_suffix("/")
		var path := name if group == "" else group + "/" + name
		if seen.has(path):
			problems.append("layer name \"%s\" is used twice%s; names are how the figure is kept in step with the pictures." % [name, "" if group == "" else " in group " + group])
			continue
		seen[path] = true
		var image_path := dir.path_join(file)
		if not FileAccess.file_exists(image_path):
			problems.append("layer \"%s\": the picture %s does not exist." % [name, file])
			continue
		var image := Image.new()
		if image.load_png_from_buffer(FileAccess.get_file_as_bytes(image_path)) != OK:
			problems.append("layer \"%s\": %s is not a readable PNG." % [name, file])
			continue
		image.convert(Image.FORMAT_RGBA8)
		var rect := Rect2i(int(entry.get("x", 0)), int(entry.get("y", 0)), image.get_width(), image.get_height())
		if rect.position.x < 0 or rect.position.y < 0 or rect.end.x > width or rect.end.y > height:
			warnings.append("Layer \"%s\" reaches outside the canvas (%s of %dx%d)." % [name, str(rect), width, height])
		# groups first, so they come before their layers in the list
		var acc := ""
		for part in group.split("/", false):
			var parent_path := acc
			acc = part if acc == "" else acc + "/" + part
			if not groups.has(acc):
				groups[acc] = true
				layers.append({"name": part, "path": acc, "group_path": parent_path, "id": -1, "rect": Rect2i(), "visible": true,
						"opacity": 1.0, "is_group": true, "image": null, "order": order})
				order += 1
		layers.append({"name": name, "path": path, "group_path": group, "id": -1, "rect": rect, "visible": bool(entry.get("visible", true)),
				"opacity": float(entry.get("opacity", 1.0)), "is_group": false, "image": image, "order": order})
		order += 1
	if not problems.is_empty():
		return fail.call("%s: %s" % [json_path, " ".join(problems)])
	var picture := String(spec.get("picture", ""))
	if picture != "" and (picture.is_absolute_path() or picture.contains("..")):
		warnings.append("\"picture\" must be a path inside the folder of the layer list (%s); it is ignored." % picture)
		picture = ""
	return {"error": "", "width": width, "height": height, "layers": layers, "warnings": warnings,
			"picture": "" if picture == "" else dir.path_join(picture)}


static func _import(psd: Dictionary, source_path: String, puppet_path: String, options: Dictionary, report: Dictionary) -> Dictionary:
	report["warnings"].append_array(psd["warnings"])
	var clean: Variant = options.get("clean_edges", null)
	if clean is Dictionary:
		var t := PuppeteerEdgeClean.clean_source(psd, clean.get("background", Color.WHITE), int(clean.get("width", 3)), int(clean.get("tolerance", 15)))
		report["warnings"].append("Edge clean-up (background %s, up to %d px): %d layers changed, %d pixels made transparent, %d recoloured." % [
				(clean.get("background", Color.WHITE) as Color).to_html(false), int(clean.get("width", 3)), t["layers"], t["removed"], t["recoloured"]])
	var existing := {}
	if FileAccess.file_exists(puppet_path):
		var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(puppet_path))
		if parsed is Dictionary and (parsed as Dictionary).get("format", "") == PuppeteerFigureData.FORMAT_NAME:
			existing = parsed
		else:
			report["error"] = "%s exists but is not a Puppeteer figure; it was not changed." % puppet_path
			return report
	var built := build_document(psd, existing, options, puppet_path, source_path)
	if built["error"] != "":
		report["error"] = built["error"]
		return report
	var dir := puppet_path.get_base_dir()
	var names: Array = []
	for i in (built["atlases"] as Array).size():
		var file_name := "%s_atlas%s.png" % [puppet_path.get_file().get_basename(), "" if i == 0 else "_%d" % (i + 1)]
		var err := (built["atlases"][i] as Image).save_png(dir.path_join(file_name))
		if err != OK:
			report["error"] = "Cannot write %s (error %d)." % [file_name, err]
			return report
		names.append(file_name)
	var doc: Dictionary = built["document"]
	doc["textures"] = names
	for n: Dictionary in doc.get("nodes", []):
		if n.has("indices"): # JSON gives numbers back as floats; keep triangle lists as integers so files stay stable
			var ints := []
			for i in n["indices"]:
				ints.append(int(i))
			n["indices"] = ints
	var f := FileAccess.open(puppet_path, FileAccess.WRITE)
	if f == null:
		report["error"] = "Cannot write %s" % puppet_path
		return report
	f.store_string(JSON.stringify(doc, "\t", false))
	f.close()
	var rep: Dictionary = built["report"]
	rep["ok"] = true
	rep["warnings"].append_array(report["warnings"])
	if String(psd.get("picture", "")) != "":
		var picture := PuppeteerCoverage.load_picture(String(psd["picture"]))
		var cov := PuppeteerCoverage.analyze(psd, picture) if picture != null else {"ok": false, "error": "Cannot read the picture %s." % psd["picture"]}
		rep["coverage"] = cov
		if cov["ok"]:
			rep["warnings"].append_array(PuppeteerCoverage.notes(cov))
		else:
			rep["warnings"].append("Coverage check skipped: %s" % cov["error"])
	rep["created"] = existing.is_empty()
	return rep


static func _new_report() -> Dictionary:
	return {"ok": false, "error": "", "created": false, "kept": 0, "added": [], "removed": [], "resized": [], "moved": [], "warnings": PackedStringArray()}


## Builds the document from the result of [method PuppeteerPsd.read] and the existing document ({} for a new figure).
## Returns {error, document, atlases: Array[Image], report}. Pure data, no files are written.
static func build_document(psd: Dictionary, existing: Dictionary, options: Dictionary, puppet_path := "", psd_path := "") -> Dictionary:
	var report := _new_report()
	var include_hidden: bool = options.get("include_hidden", false)
	var density: float = options.get("mesh_density", 24.0)
	var canvas := Vector2(psd["width"], psd["height"])
	var origin := (canvas * 0.5).floor()

	# Which layers become nodes. A group is kept if something visible is in it.
	var layers: Array = psd["layers"]
	var drawn: Array = []
	for l: Dictionary in layers:
		if l["is_group"]:
			continue
		if (not l["visible"] and not include_hidden) or l["image"] == null:
			continue
		l["draw"] = true
		drawn.append(l)
	var used_groups := {}
	for l: Dictionary in drawn:
		var parts := String(l["group_path"]).split("/", false)
		var acc := ""
		for p in parts:
			acc = p if acc.is_empty() else acc + "/" + p
			used_groups[acc] = true

	# Pack the pictures.
	var packed := _pack_atlases(drawn)
	if packed["error"] != "":
		return {"error": packed["error"], "document": {}, "atlases": [], "report": report}

	# Existing nodes by source.
	var old_nodes: Array = existing.get("nodes", [])
	var by_id := {}
	var by_path := {}
	var by_name := {}
	var by_node_id := {}
	for n: Dictionary in old_nodes:
		by_node_id[String(n["id"])] = n
		var src: Dictionary = n.get("source", {})
		if src.is_empty():
			continue
		if int(src.get("layer_id", -1)) >= 0:
			by_id[int(src["layer_id"])] = n
		by_path[String(src.get("path", ""))] = n
		var nm := String(src.get("name", ""))
		by_name[nm] = (by_name[nm] + 1) if by_name.has(nm) else 1
	var matched := {} # node id -> true
	var new_nodes: Array = []
	var used_ids := {}
	for id in by_node_id:
		used_ids[id] = true
	var id_of_path := {} # layer path -> node id (for parents)

	var entries: Array = []
	for l: Dictionary in layers:
		if l["is_group"] and used_groups.has(l["path"]):
			entries.append(l)
		elif not l["is_group"] and l.get("draw", false):
			entries.append(l)

	var draw_index := 0
	for l: Dictionary in entries:
		var old := _match(l, by_id, by_path, by_name, by_node_id, matched)
		var node: Dictionary
		if old.is_empty():
			node = {}
		else:
			node = old.duplicate(true)
			matched[String(old["id"])] = true
			node.erase("__by")
		var is_new := node.is_empty()
		var node_id: String
		if is_new:
			node_id = _unique_id(String(l["path"]), used_ids)
			used_ids[node_id] = true
			node = {"id": node_id, "type": "part" if l["is_group"] else "mesh"}
		else:
			node_id = String(node["id"])
		id_of_path[l["path"]] = node_id
		node["name"] = l["name"]
		var src := {"path": l["path"], "name": l["name"], "layer_id": l["id"], "rect": [l["rect"].position.x, l["rect"].position.y, l["rect"].size.x, l["rect"].size.y]}
		var old_src: Dictionary = node.get("source", {})
		node["source"] = src
		if bool(old_src.get("missing", false)):
			node.erase("hidden") # the layer is back; a node hidden by the person stays hidden
		if is_new:
			node["parent"] = id_of_path.get(l["group_path"], "") if not String(l["group_path"]).is_empty() else ""
			report["added"].append(l["path"])
		else:
			report["kept"] += 1
			if old_src.get("path", l["path"]) != l["path"]:
				report["moved"].append("%s -> %s" % [old_src.get("path", "?"), l["path"]])
		if not l["is_group"]:
			var rect: Rect2i = l["rect"]
			var slot: Dictionary = packed["slots"][l["order"]]
			var local_pos := Vector2(rect.position) - origin
			var verts: PackedVector2Array
			var keep_mesh := false
			if not is_new and node.has("vertices") and old_src.has("rect"):
				var orect: Array = old_src["rect"]
				if int(orect[2]) == rect.size.x and int(orect[3]) == rect.size.y:
					keep_mesh = true
					var delta := Vector2(rect.position.x - int(orect[0]), rect.position.y - int(orect[1]))
					verts = PuppeteerRuntime._vec2_array(node["vertices"])
					if delta != Vector2.ZERO:
						for i in verts.size():
							verts[i] += delta
				else:
					report["resized"].append(l["path"])
			if not keep_mesh:
				var mesh := make_mesh(l["image"], density)
				if mesh["vertices"].is_empty():
					report["warnings"].append("Layer \"%s\" has no visible pixels; it is left out." % l["path"])
					continue
				verts = mesh["vertices"]
				for i in verts.size():
					verts[i] += local_pos
				node["indices"] = Array(mesh["indices"])
				if not is_new:
					_drop_vertex_bindings(existing, node_id)
			node["vertices"] = _flat(verts)
			# UVs: the picture is projected on the layer rectangle, so a moved vertex keeps its texture.
			var atlas_size: Vector2 = Vector2(packed["atlases"][slot["atlas"]].get_size())
			var uvs := PackedVector2Array()
			uvs.resize(verts.size())
			for i in verts.size():
				var local := (verts[i] - local_pos).clamp(Vector2.ZERO, Vector2(rect.size))
				uvs[i] = (Vector2(slot["pos"]) + local) / atlas_size
			node["uvs"] = _flat(uvs, 5)
			node["texture"] = slot["atlas"]
			node["draw_order"] = draw_index * 10
			node["opacity"] = l["opacity"]
			draw_index += 1
		new_nodes.append(node)
	# Parents of new nodes that came before their group was seen (a group record follows its members in the file order
	# we walk, but the walk is bottom to top over group_path, which we resolve here once all ids exist).
	for node: Dictionary in new_nodes:
		var src: Dictionary = node.get("source", {})
		if src.is_empty() or by_node_id.has(String(node["id"])):
			continue
		var gp := String(src["path"]).get_base_dir()
		node["parent"] = id_of_path.get(gp, "") if gp != "" else ""

	# Nodes of the existing figure that are not from this PSD (warps, rig parts) stay; layer nodes whose layer is gone are
	# hidden.
	var kept_extra: Array = []
	for n: Dictionary in old_nodes:
		if matched.has(String(n["id"])):
			continue
		var node: Dictionary = n.duplicate(true)
		if node.has("source"):
			var src: Dictionary = node["source"]
			if not src.get("missing", false):
				report["removed"].append(String(src.get("path", node["id"])))
			src["missing"] = true
			node["hidden"] = true
		kept_extra.append(node)
	var doc := {}
	for k in existing:
		doc[k] = existing[k]
	doc["format"] = PuppeteerFigureData.FORMAT_NAME
	doc["version"] = PuppeteerFigureData.FORMAT_VERSION
	if not doc.has("name"):
		doc["name"] = (puppet_path if psd_path.get_extension().to_lower() == "json" and puppet_path != "" else psd_path).get_file().get_basename() if psd_path != "" else "Figure"
	doc["nodes"] = new_nodes + kept_extra
	for key in ["parameters", "bindings"]:
		if not doc.has(key):
			doc[key] = []
	var rel_psd := psd_path
	if puppet_path != "" and psd_path.get_base_dir() == puppet_path.get_base_dir():
		rel_psd = psd_path.get_file()
	doc["source"] = {"psd": rel_psd, "canvas": [int(canvas.x), int(canvas.y)], "origin": [int(origin.x), int(origin.y)]}
	doc["textures"] = []
	return {"error": "", "document": doc, "atlases": packed["atlases"], "report": report}


## Finds the existing node of a layer: by Photoshop layer id, then by path, then by a name that is unique.
static func _match(layer: Dictionary, by_id: Dictionary, by_path: Dictionary, by_name: Dictionary, _by_node_id: Dictionary, matched: Dictionary) -> Dictionary:
	var cand: Dictionary = {}
	var how := ""
	if int(layer["id"]) >= 0 and by_id.has(int(layer["id"])) and not matched.has(String(by_id[int(layer["id"])]["id"])):
		cand = by_id[int(layer["id"])]
		how = "id"
	elif by_path.has(layer["path"]) and not matched.has(String(by_path[layer["path"]]["id"])):
		cand = by_path[layer["path"]]
		how = "path"
	elif by_name.get(layer["name"], 0) == 1:
		for p in by_path:
			var n: Dictionary = by_path[p]
			if String(n.get("source", {}).get("name", "")) == layer["name"] and not matched.has(String(n["id"])):
				cand = n
				how = "name"
				break
	if cand.is_empty():
		return {}
	# The type must fit (a group stays a part, a layer a mesh).
	if (cand["type"] == "part") != bool(layer["is_group"]):
		return {}
	var out: Dictionary = cand.duplicate(true)
	out["__by"] = how
	return out


static func _unique_id(path: String, used: Dictionary) -> String:
	var base := path.to_lower().replace("/", ".")
	var clean := ""
	for ch in base:
		clean += ch if (ch >= "a" and ch <= "z") or (ch >= "0" and ch <= "9") or ch == "_" or ch == "." else "_"
	if clean.is_empty():
		clean = "layer"
	var id := clean
	var n := 2
	while used.has(id):
		id = "%s_%d" % [clean, n]
		n += 1
	return id


## Removes the bindings that move vertices of [param node_id] (their pairs of numbers do not fit a new mesh).
static func _drop_vertex_bindings(doc: Dictionary, node_id: String) -> void:
	var bindings: Array = doc.get("bindings", [])
	for i in range(bindings.size() - 1, -1, -1):
		if bindings[i].get("node", "") == node_id and bindings[i].get("property", "") == "offsets":
			bindings.remove_at(i)


static func _flat(a: PackedVector2Array, decimals := 2) -> Array:
	var out := []
	var m := pow(10.0, decimals)
	for p in a:
		out.append(snappedf(p.x, 1.0 / m))
		out.append(snappedf(p.y, 1.0 / m))
	return out


# ---------------------------------------------------------------------------------------------------------------
# Atlas

## Packs the layer pictures. Returns {error, atlases: Array[Image], slots: {layer order -> {atlas, pos: Vector2i}}}.
static func _pack_atlases(drawn: Array) -> Dictionary:
	var slots := {}
	var atlases: Array = []
	if drawn.is_empty():
		return {"error": "", "atlases": atlases, "slots": slots}
	var items := drawn.duplicate()
	items.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["rect"].size.y > b["rect"].size.y)
	var max_size: int = ATLAS_SIZES[ATLAS_SIZES.size() - 1]
	for l: Dictionary in items:
		if l["rect"].size.x + PADDING * 2 > max_size or l["rect"].size.y + PADDING * 2 > max_size:
			return {"error": "The layer \"%s\" (%d x %d) is larger than the biggest atlas (%d)." % [l["path"], l["rect"].size.x, l["rect"].size.y, max_size], "atlases": [], "slots": {}}
	# Try the smallest single atlas that holds everything; otherwise fill 4096 atlases one after another.
	var placed: Dictionary = {}
	var sizes_used: Array = []
	var single := false
	for s: int in ATLAS_SIZES:
		var res := _shelf(items, s)
		if res["rest"].is_empty():
			placed = {"all": res["places"]}
			sizes_used = [s]
			single = true
			break
	var pages: Array = []
	if single:
		pages.append(placed["all"])
	else:
		var rest := items
		while not rest.is_empty():
			var res := _shelf(rest, max_size)
			if res["places"].is_empty():
				return {"error": "The layers do not fit into atlases.", "atlases": [], "slots": {}}
			pages.append(res["places"])
			sizes_used.append(max_size)
			rest = res["rest"]
	for pi in pages.size():
		var img := Image.create(sizes_used[pi], sizes_used[pi], false, Image.FORMAT_RGBA8)
		img.fill(Color(0, 0, 0, 0))
		for item: Dictionary in pages[pi]:
			var layer: Dictionary = item["layer"]
			var im: Image = layer["image"]
			img.blit_rect(im, Rect2i(Vector2i.ZERO, im.get_size()), item["pos"])
			slots[layer["order"]] = {"atlas": pi, "pos": item["pos"]}
		atlases.append(img)
	return {"error": "", "atlases": atlases, "slots": slots}


static func _shelf(items: Array, size: int) -> Dictionary:
	var places: Array = []
	var rest: Array = []
	var x := PADDING
	var y := PADDING
	var row_h := 0
	for l: Dictionary in items:
		var w: int = l["rect"].size.x + PADDING
		var h: int = l["rect"].size.y + PADDING
		if x + w > size:
			x = PADDING
			y += row_h
			row_h = 0
		if y + h > size:
			rest.append(l)
			continue
		places.append({"layer": l, "pos": Vector2i(x, y)})
		x += w
		row_h = maxi(row_h, h)
	return {"places": places, "rest": rest}


# ---------------------------------------------------------------------------------------------------------------
# Mesh from a picture

## A triangle mesh over the visible pixels of [param image]: the outline of the transparency plus inner points about
## [param density] pixels apart. Returns {vertices: PackedVector2Array (pixels, 0,0 = top left of the image), indices}.
static func make_mesh(image: Image, density: float) -> Dictionary:
	var size := image.get_size()
	var bm := BitMap.new()
	bm.create_from_image_alpha(image, 0.1)
	var polys: Array = []
	for p in bm.opaque_to_polygons(Rect2i(Vector2i.ZERO, size), 1.5):
		var poly: PackedVector2Array = p
		if poly.size() >= 3 and absf(_area(poly)) >= 4.0:
			polys.append(poly)
	if polys.is_empty():
		return {"vertices": PackedVector2Array(), "indices": PackedInt32Array()}
	var step := maxf(density, 4.0)
	var outline := PackedVector2Array()
	for poly: PackedVector2Array in polys:
		outline.append_array(poly)
	var opaque := float(maxi(bm.get_true_bit_count(), 1))
	var points := PackedVector2Array()
	var idx := PackedInt32Array()
	# Raise the spacing until the mesh is small enough.
	for attempt in 6:
		points = outline.duplicate()
		points.append_array(_inner_points(image, outline, step))
		if points.size() <= MAX_MESH_VERTICES:
			break
		step *= 1.5
	if points.size() > MAX_MESH_VERTICES:
		points = _thin(outline, MAX_MESH_VERTICES)
	idx = _triangulate(points, polys)
	# A thin stroke (an eyebrow, a lash line, a lip) has no room for inner points at this spacing, and triangles that cross the stroke are
	# dropped, which leaves gaps: put points along the stroke until the triangles cover the drawn pixels.
	var fine := step
	while _coverage(points, idx) < 0.93 * opaque and fine > 2.0:
		fine = maxf(2.0, fine * 0.5)
		var more := outline.duplicate()
		more.append_array(_inner_points(image, outline, fine))
		if more.size() > MAX_MESH_VERTICES:
			break
		points = more
		idx = _triangulate(points, polys)
	if idx.is_empty(): # no usable triangle: fall back to the bounding rectangle
		var r := Rect2(Vector2.ZERO, Vector2(size))
		return {"vertices": PackedVector2Array([r.position, Vector2(r.end.x, r.position.y), r.end, Vector2(r.position.x, r.end.y)]),
				"indices": PackedInt32Array([0, 1, 2, 0, 2, 3])}
	return {"vertices": _compact(points, idx), "indices": _remap(points, idx)}


static func _triangulate(points: PackedVector2Array, polys: Array) -> PackedInt32Array:
	var tri := Geometry2D.triangulate_delaunay(points)
	var idx := PackedInt32Array()
	for t in range(0, tri.size(), 3):
		var a := points[tri[t]]
		var b := points[tri[t + 1]]
		var c := points[tri[t + 2]]
		var center := (a + b + c) / 3.0
		if absf((b - a).cross(c - a)) < 0.01:
			continue
		var inside := 0
		for poly: PackedVector2Array in polys:
			if Geometry2D.is_point_in_polygon(center, poly):
				inside += 1
		if inside % 2 == 1:
			idx.append_array([tri[t], tri[t + 1], tri[t + 2]])
	return idx


static func _coverage(points: PackedVector2Array, idx: PackedInt32Array) -> float:
	var total := 0.0
	for t in range(0, idx.size(), 3):
		total += absf((points[idx[t + 1]] - points[idx[t]]).cross(points[idx[t + 2]] - points[idx[t]])) * 0.5
	return total


static func _inner_points(image: Image, outline: PackedVector2Array, step: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	var size := image.get_size()
	var y := step * 0.5
	while y < size.y:
		var x := step * 0.5
		while x < size.x:
			if image.get_pixel(int(x), int(y)).a > 0.5:
				var d2 := PackedMath.vec2_distance_squared_to(outline, Vector2(x, y))
				if PackedMath.min_value(d2) >= step * step * 0.2:
					out.append(Vector2(x, y))
			x += step
		y += step
	return out


static func _thin(poly: PackedVector2Array, count: int) -> PackedVector2Array:
	var out := PackedVector2Array()
	var stride := float(poly.size()) / count
	for i in count:
		out.append(poly[int(i * stride)])
	return out


static func _area(poly: PackedVector2Array) -> float:
	var a := 0.0
	for i in poly.size():
		var p := poly[i]
		var q := poly[(i + 1) % poly.size()]
		a += p.x * q.y - q.x * p.y
	return a * 0.5


## Vertices that no triangle uses are dropped (outline points of discarded triangles); returns the kept vertices.
static func _compact(points: PackedVector2Array, idx: PackedInt32Array) -> PackedVector2Array:
	var used := {}
	for i in idx:
		used[i] = true
	var keys: Array = used.keys()
	keys.sort()
	var out := PackedVector2Array()
	for k: int in keys:
		out.append(points[k])
	return out


static func _remap(points: PackedVector2Array, idx: PackedInt32Array) -> PackedInt32Array:
	var used := {}
	for i in idx:
		used[i] = true
	var keys: Array = used.keys()
	keys.sort()
	var new_index := {}
	for i in keys.size():
		new_index[keys[i]] = i
	var out := PackedInt32Array()
	for i in idx:
		out.append(new_index[i])
	return out
