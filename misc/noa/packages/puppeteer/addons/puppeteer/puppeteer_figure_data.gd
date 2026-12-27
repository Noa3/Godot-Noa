@tool
class_name PuppeteerFigureData
extends Resource
## A figure of Puppeteer's own format: the document (see FORMAT.md) and its textures. The import of a ".puppet"
## file makes one of these, with the pictures embedded, so exported games need nothing else.

const FORMAT_NAME := "puppeteer-figure"
const FORMAT_VERSION := 1

## "puppeteer" = played by [PuppeteerRuntime]. Other values name a backend of another system (see FORMAT.md).
@export var backend := "puppeteer"
## The parsed JSON document.
@export var document := {}
@export var textures: Array[Texture2D] = []
## For messages and for backends that need the file next to it. Not used by the Puppeteer runtime.
@export var source_path := ""


## Reads a ".puppet" file and the pictures next to it. Returns null and fills [param errors] if it does not work. With
## [param keep_notes] false the Studio's pinned notes are left out (what the import does, so a game does not carry them).
static func from_file(path: String, errors: Array = [], keep_notes := true) -> PuppeteerFigureData:
	var text := FileAccess.get_file_as_string(path)
	if text.is_empty():
		errors.append("Cannot read %s" % path)
		return null
	var json := JSON.new()
	if json.parse(text) != OK or not (json.data is Dictionary):
		errors.append("%s is not valid JSON: line %d: %s" % [path, json.get_error_line(), json.get_error_message()])
		return null
	var doc: Dictionary = json.data
	var problems := validate(doc)
	if not problems.is_empty():
		errors.append_array(problems)
		return null
	if not keep_notes:
		doc.erase("notes")
	var data := PuppeteerFigureData.new()
	data.document = doc
	data.backend = String(doc.get("backend", "puppeteer"))
	data.source_path = path
	var dir := path.get_base_dir()
	for tex_name in doc.get("textures", []):
		var tex_path := String(tex_name)
		if tex_path.is_relative_path():
			tex_path = dir.path_join(tex_path)
		var img := Image.new()
		var bytes := FileAccess.get_file_as_bytes(tex_path)
		var load_err := ERR_FILE_UNRECOGNIZED
		match tex_path.get_extension().to_lower():
			"png": load_err = img.load_png_from_buffer(bytes)
			"jpg", "jpeg": load_err = img.load_jpg_from_buffer(bytes)
			"webp": load_err = img.load_webp_from_buffer(bytes)
		if bytes.is_empty() or load_err != OK or img.is_empty():
			errors.append("Cannot read the texture %s" % tex_path)
			return null
		img.generate_mipmaps()
		data.textures.append(ImageTexture.create_from_image(img))
	return data


## Checks a document. Returns the problems (empty = fine). Written to give a message a person can act on.
static func validate(doc: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	if doc.get("format", "") != FORMAT_NAME:
		out.append("Not a Puppeteer figure: \"format\" must be \"%s\"." % FORMAT_NAME)
		return out
	if int(doc.get("version", 0)) > FORMAT_VERSION:
		out.append("This figure uses format version %d, this package reads up to %d. Update the package." % [int(doc.get("version", 0)), FORMAT_VERSION])
		return out
	if String(doc.get("backend", "puppeteer")) != "puppeteer":
		return out
	var ids := {}
	var params := {}
	for p: Variant in doc.get("parameters", []):
		if not (p is Dictionary) or not (p as Dictionary).has("id"):
			out.append("A parameter has no \"id\".")
			continue
		params[String(p["id"])] = true
	var tex_count := (doc.get("textures", []) as Array).size()
	var mesh_ids := {}
	for n: Variant in doc.get("nodes", []):
		if n is Dictionary and (n as Dictionary).get("type", "") == "mesh":
			mesh_ids[String((n as Dictionary).get("id", ""))] = true
	for n: Variant in doc.get("nodes", []):
		if not (n is Dictionary) or not (n as Dictionary).has("id") or not (n as Dictionary).has("type"):
			out.append("A node needs \"id\" and \"type\".")
			continue
		var d: Dictionary = n
		var id := String(d["id"])
		if ids.has(id):
			out.append("The node id \"%s\" is used twice." % id)
		ids[id] = true
		match String(d["type"]):
			"part":
				pass
			"warp":
				if not d.has("rect") or not d.has("cols") or not d.has("rows") or int(d["cols"]) < 1 or int(d["rows"]) < 1:
					out.append("Warp \"%s\" needs \"rect\", \"cols\" and \"rows\" (at least 1)." % id)
			"curve":
				if not d.has("from") or not d.has("to") or int(d.get("count", 0)) < 3 or (d["from"] as Array).size() != 2 or (d["to"] as Array).size() != 2:
					out.append("Curve \"%s\" needs \"from\" and \"to\" ([x, y]) and \"count\" (at least 3 control points)." % id)
				elif d["from"] == d["to"]:
					out.append("Curve \"%s\": \"from\" and \"to\" must differ." % id)
			"mesh":
				var vc: int = (d.get("vertices", []) as Array).size() / 2
				if vc < 3 or (d.get("uvs", []) as Array).size() != vc * 2 or (d.get("indices", []) as Array).size() % 3 != 0 or (d.get("indices", []) as Array).is_empty():
					out.append("Mesh \"%s\": \"vertices\" and \"uvs\" need the same number of pairs (at least 3) and \"indices\" a multiple of 3." % id)
				else:
					for ix: Variant in d["indices"]:
						if int(ix) < 0 or int(ix) >= vc:
							out.append("Mesh \"%s\": index %d is outside the %d vertices." % [id, int(ix), vc])
							break
				if int(d.get("texture", 0)) >= tex_count:
					out.append("Mesh \"%s\" uses texture %d but the figure lists %d." % [id, int(d.get("texture", 0)), tex_count])
				if d.has("occluded_by"):
					if not (d["occluded_by"] is Array):
						out.append("Mesh \"%s\": \"occluded_by\" must be a list of mesh ids." % id)
					else:
						for oid: Variant in d["occluded_by"]:
							if not mesh_ids.has(String(oid)) or String(oid) == id:
								out.append("Mesh \"%s\": \"occluded_by\" names \"%s\", which is not another mesh." % [id, String(oid)])
						if not (d.get("masks", []) as Array).is_empty() and not (d["occluded_by"] as Array).is_empty():
							out.append("Mesh \"%s\" has \"masks\" and \"occluded_by\"; use one of them." % id)
			_:
				out.append("Node \"%s\": unknown type \"%s\" (part, warp, curve or mesh)." % [id, String(d["type"])])
	for b: Variant in doc.get("bindings", []):
		if not (b is Dictionary):
			out.append("A binding must be an object.")
			continue
		var bd: Dictionary = b
		var pids: Array = bd.get("params", [])
		if pids.is_empty() or pids.size() > 2:
			out.append("A binding for \"%s\" needs one or two parameters." % String(bd.get("node", "?")))
			continue
		for pid in pids:
			if not params.has(String(pid)):
				out.append("A binding of \"%s\" uses the unknown parameter \"%s\"." % [String(bd.get("node", "?")), String(pid)])
		var count := 1
		if pids.size() == 1:
			count = (bd.get("keys", []) as Array).size()
		else:
			var keys: Array = bd.get("keys", [])
			if keys.size() != 2:
				out.append("A two-parameter binding of \"%s\" needs keys as two lists." % String(bd.get("node", "?")))
				continue
			count = (keys[0] as Array).size() * (keys[1] as Array).size()
		if count != (bd.get("values", []) as Array).size():
			out.append("A binding of \"%s\" has %d values for %d key positions." % [String(bd.get("node", "?")), (bd.get("values", []) as Array).size(), count])
	out.append_array(_validate_timed(doc, params))
	return out


## Spring physics, expressions and motions: ids once, only known sliders, keys in time order.
static func _validate_timed(doc: Dictionary, params: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	for kind: String in ["physics", "chains", "expressions", "motions"]:
		var seen := {}
		for e: Variant in doc.get(kind, []):
			if not (e is Dictionary) or not (e as Dictionary).has("id"):
				out.append("An entry of \"%s\" has no \"id\"." % kind)
				continue
			var d: Dictionary = e
			var id := String(d["id"])
			if seen.has(id):
				out.append("The %s id \"%s\" is used twice." % [kind, id])
			seen[id] = true
			match kind:
				"physics":
					var o: Variant = d.get("output")
					if not (o is Dictionary) or not params.has(String((o as Dictionary).get("param", ""))):
						out.append("Spring \"%s\" has no known output slider." % id)
					for inp: Variant in d.get("inputs", []):
						if not (inp is Dictionary) or not params.has(String((inp as Dictionary).get("param", ""))):
							out.append("Spring \"%s\" has an unknown input slider." % id)
				"chains":
					var segs: Variant = d.get("segments")
					if not (segs is float or segs is int) or int(segs) < 1 or int(segs) > 8 or float(segs) != float(int(segs)):
						out.append("Chain \"%s\" needs \"segments\" from 1 to 8." % id)
						segs = 1
					if not (d.get("length") is float or d.get("length") is int) or float(d["length"]) <= 0.0:
						out.append("Chain \"%s\" needs a \"length\" above 0." % id)
					for inp: Variant in d.get("inputs", []):
						if not (inp is Dictionary) or not params.has(String((inp as Dictionary).get("param", ""))):
							out.append("Chain \"%s\" has an unknown input slider." % id)
						elif not String((inp as Dictionary).get("kind", "x")) in ["x", "angle"]:
							out.append("Chain \"%s\": an input's kind is \"x\" or \"angle\"." % id)
					if d.has("bend"):
						var bend_ok := false
						for nd: Variant in doc.get("nodes", []):
							if nd is Dictionary and String((nd as Dictionary).get("id", "")) == String(d["bend"]) and String((nd as Dictionary).get("type", "")) == "curve":
								bend_ok = true
						if not bend_ok:
							out.append("Chain \"%s\": \"bend\" must name a curve node." % id)
					if (d.get("outputs", []) as Array).is_empty() and not d.has("bend"):
						out.append("Chain \"%s\" has no output slider (and does not bend a curve)." % id)
					for o: Variant in d.get("outputs", []):
						if not (o is Dictionary) or not params.has(String((o as Dictionary).get("param", ""))):
							out.append("Chain \"%s\" has an unknown output slider." % id)
							continue
						var seg: Variant = (o as Dictionary).get("segment", "tip")
						if not (seg is String and seg == "tip") and not ((seg is float or seg is int) and int(seg) >= 0 and int(seg) < int(segs)):
							out.append("Chain \"%s\": an output's segment is \"tip\" or 0 to %d." % [id, int(segs) - 1])
				"expressions":
					for en: Variant in d.get("entries", []):
						if not (en is Dictionary) or not params.has(String((en as Dictionary).get("param", ""))) or not (en as Dictionary).has("value"):
							out.append("Expression \"%s\" has an entry for an unknown slider or without a value." % id)
				"motions":
					for c: Variant in d.get("curves", []):
						if not (c is Dictionary) or not params.has(String((c as Dictionary).get("param", ""))):
							out.append("Motion \"%s\" has a curve for an unknown slider." % id)
							continue
						var last := -INF
						for k: Variant in (c as Dictionary).get("keys", []):
							if not (k is Array) or (k as Array).size() != 2 or float(k[0]) < last:
								out.append("Motion \"%s\", slider \"%s\": keys must be [time, value] in time order." % [id, String(c["param"])])
								break
							last = float(k[0])
	return out


func save_document(path: String) -> Error:
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return FileAccess.get_open_error()
	f.store_string(JSON.stringify(document, "\t", false))
	return OK
