@tool
class_name PuppeteerTakeCheck
extends RefCounted
## Strict check of a "take": the folder an outside helper (a person's own AI agent, or any artist) hands back for a commission.
## Nothing in a take is trusted. The checker reads only plain data: it allows a fixed list of file names and kinds, limits the
## size of everything, never follows links, refuses any text that points outside the take (a path, "res://", "user://", a URL)
## and any key that could name a script or resource, and only then lets [PuppeteerFigureData] check the figure itself. A take
## that passes is data a figure can be built from; it is still shown to the person before it is used.
##
## The same check runs when the Studio lists takes and when the helper runs `godot --headless -s validate.gd -- <take folder>`
## (the commission folder holds that small script) before handing the take in.
## Editor code: it is not part of an exported game.

const FIGURE_FILE := "figure.puppet"
const READY_FILE := "READY"
const REJECTED_FILE := "REJECTED"
const REPORT_FILE := "report.md"
const PICTURE_EXTENSIONS := ["png", "jpg", "jpeg", "webp"]

const MAX_FILES := 64
const MAX_FILE_BYTES := 16 * 1024 * 1024
const MAX_TAKE_BYTES := 64 * 1024 * 1024
const MAX_JSON_BYTES := 8 * 1024 * 1024
const MAX_REPORT_BYTES := 256 * 1024
const MAX_PICTURE_SIDE := 8192
const MAX_PICTURE_PIXELS := 36 * 1024 * 1024
const MAX_JSON_DEPTH := 24
const MAX_NODES := 4000
const MAX_PARAMETERS := 512
const MAX_BINDINGS := 8000
const MAX_STRING := 2000
const FORBIDDEN_KEYS := ["script", "scripts", "resource", "resources", "uid", "path", "paths", "url", "urls", "command", "exec", "load", "preload", "class", "class_name", "extends", "source", "import", "include"]


## Checks the folder of one take. Returns {ok, errors: PackedStringArray, warnings: PackedStringArray, figure: String (path of
## the figure file), pictures: Array of file names, report: String (the text of report.md, shortened)}.
static func check_take(dir: String) -> Dictionary:
	var out := {"ok": false, "errors": PackedStringArray(), "warnings": PackedStringArray(), "figure": "", "pictures": [], "report": ""}
	var errors: PackedStringArray = out["errors"]
	if not DirAccess.dir_exists_absolute(dir):
		errors.append("The folder %s does not exist." % dir)
		return out
	var files := _list_files(dir, errors)
	if not errors.is_empty():
		return out
	if not files.has(FIGURE_FILE):
		errors.append("There is no %s in the take." % FIGURE_FILE)
		return out
	var total := 0
	for f in files:
		var path := dir.path_join(f)
		var size := _file_size(path)
		total += size
		var ext := f.get_extension().to_lower()
		if f == FIGURE_FILE:
			if size > MAX_JSON_BYTES:
				errors.append("%s is larger than %d MB." % [f, MAX_JSON_BYTES / 1048576])
		elif f == REPORT_FILE:
			if size > MAX_REPORT_BYTES:
				errors.append("%s is larger than %d KB." % [f, MAX_REPORT_BYTES / 1024])
		elif f == READY_FILE or f == REJECTED_FILE:
			if size > 1024:
				errors.append("%s must be an empty marker file." % f)
		elif PICTURE_EXTENSIONS.has(ext):
			if size > MAX_FILE_BYTES:
				errors.append("%s is larger than %d MB." % [f, MAX_FILE_BYTES / 1048576])
			else:
				var why := _check_picture(path, ext)
				if why != "":
					errors.append("%s: %s" % [f, why])
				else:
					out["pictures"].append(f)
		else:
			errors.append("%s is not allowed in a take (only %s, %s, %s and pictures: %s)." % [f, FIGURE_FILE, REPORT_FILE, READY_FILE, ", ".join(PICTURE_EXTENSIONS)])
	if total > MAX_TAKE_BYTES:
		errors.append("The take is larger than %d MB." % [MAX_TAKE_BYTES / 1048576])
	if not errors.is_empty():
		return out
	var doc := _read_figure(dir.path_join(FIGURE_FILE), errors)
	if doc.is_empty():
		return out
	_check_document(doc, files, errors)
	if errors.is_empty():
		var probe := doc.duplicate(true)
		var problems := PuppeteerFigureData.validate(probe)
		for p in problems:
			errors.append(p)
	if files.has(REPORT_FILE):
		out["report"] = FileAccess.get_file_as_string(dir.path_join(REPORT_FILE)).left(4000)
	if not files.has(READY_FILE):
		var notes := PackedStringArray()
		notes.append("There is no %s file yet: the helper has not said it is finished." % READY_FILE)
		out["warnings"] = notes
	out["figure"] = dir.path_join(FIGURE_FILE)
	out["ok"] = errors.is_empty()
	return out


## The file names in a folder (no sub-folders, no links, plain names). Problems go to [param errors].
static func _list_files(dir: String, errors: PackedStringArray) -> PackedStringArray:
	var out := PackedStringArray()
	var d := DirAccess.open(dir)
	if d == null:
		errors.append("Cannot read the folder %s." % dir)
		return out
	d.include_hidden = true
	d.list_dir_begin()
	var name := d.get_next()
	while name != "":
		var path := dir.path_join(name)
		if name == "." or name == "..":
			pass
		elif d.is_link(path):
			errors.append("%s is a link; links are not allowed." % name)
		elif d.current_is_dir():
			errors.append("%s is a folder; a take is flat, with no folders." % name)
		elif not _plain_name(name):
			errors.append("The file name \"%s\" is not allowed (letters, digits, _ - . only, up to 64 characters)." % name)
		else:
			out.append(name)
		name = d.get_next()
	d.list_dir_end()
	if out.size() > MAX_FILES:
		errors.append("There are %d files; at most %d are allowed." % [out.size(), MAX_FILES])
	out.sort()
	return out


static func _plain_name(name: String) -> bool:
	if name.is_empty() or name.length() > 64 or name.begins_with("."):
		return false
	for i in name.length():
		var c := name.unicode_at(i)
		var ok := (c >= 48 and c <= 57) or (c >= 65 and c <= 90) or (c >= 97 and c <= 122) or c == 95 or c == 45 or c == 46
		if not ok:
			return false
	return true


static func _file_size(path: String) -> int:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return 0
	var n := f.get_length()
	f.close()
	return n


## Reads the width and height from the header of a picture without decoding it. Returns "" if it is fine, else the reason.
static func _check_picture(path: String, ext: String) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return "cannot be read"
	var head := f.get_buffer(mini(f.get_length(), 65536 * 4))
	f.close()
	var size := Vector2i.ZERO
	match ext:
		"png": size = _png_size(head)
		"jpg", "jpeg": size = _jpeg_size(head)
		"webp": size = _webp_size(head)
	if size.x <= 0 or size.y <= 0:
		return "is not a valid %s picture" % ext
	if size.x > MAX_PICTURE_SIDE or size.y > MAX_PICTURE_SIDE or size.x * size.y > MAX_PICTURE_PIXELS:
		return "is %d x %d pixels; the limit is %d on a side and %d million pixels" % [size.x, size.y, MAX_PICTURE_SIDE, MAX_PICTURE_PIXELS / 1000000]
	return ""


static func _be32(b: PackedByteArray, at: int) -> int:
	return (b[at] << 24) | (b[at + 1] << 16) | (b[at + 2] << 8) | b[at + 3]


static func _png_size(b: PackedByteArray) -> Vector2i:
	if b.size() < 24 or b.slice(0, 8) != PackedByteArray([137, 80, 78, 71, 13, 10, 26, 10]) or b.slice(12, 16) != "IHDR".to_ascii_buffer():
		return Vector2i.ZERO
	return Vector2i(_be32(b, 16), _be32(b, 20))


static func _jpeg_size(b: PackedByteArray) -> Vector2i:
	if b.size() < 4 or b[0] != 0xFF or b[1] != 0xD8:
		return Vector2i.ZERO
	var i := 2
	while i + 9 < b.size():
		if b[i] != 0xFF:
			return Vector2i.ZERO
		var marker := b[i + 1]
		if marker == 0xFF:
			i += 1
			continue
		if marker == 0xD8 or (marker >= 0xD0 and marker <= 0xD7) or marker == 0x01:
			i += 2
			continue
		var length := (b[i + 2] << 8) | b[i + 3]
		if marker >= 0xC0 and marker <= 0xCF and marker != 0xC4 and marker != 0xC8 and marker != 0xCC:
			return Vector2i((b[i + 7] << 8) | b[i + 8], (b[i + 5] << 8) | b[i + 6])
		if length < 2:
			return Vector2i.ZERO
		i += 2 + length
	return Vector2i.ZERO


static func _webp_size(b: PackedByteArray) -> Vector2i:
	if b.size() < 30 or b.slice(0, 4) != "RIFF".to_ascii_buffer() or b.slice(8, 12) != "WEBP".to_ascii_buffer():
		return Vector2i.ZERO
	var kind := b.slice(12, 16).get_string_from_ascii()
	match kind:
		"VP8X":
			return Vector2i((b[24] | (b[25] << 8) | (b[26] << 16)) + 1, (b[27] | (b[28] << 8) | (b[29] << 16)) + 1)
		"VP8L":
			if b[20] != 0x2F:
				return Vector2i.ZERO
			var bits := b[21] | (b[22] << 8) | (b[23] << 16) | (b[24] << 24)
			return Vector2i((bits & 0x3FFF) + 1, ((bits >> 14) & 0x3FFF) + 1)
		"VP8 ":
			if b[23] != 0x9D or b[24] != 0x01 or b[25] != 0x2A:
				return Vector2i.ZERO
			return Vector2i((b[26] | (b[27] << 8)) & 0x3FFF, (b[28] | (b[29] << 8)) & 0x3FFF)
	return Vector2i.ZERO


static func _read_figure(path: String, errors: PackedStringArray) -> Dictionary:
	var text := FileAccess.get_file_as_string(path)
	if text.is_empty():
		errors.append("%s is empty or cannot be read." % FIGURE_FILE)
		return {}
	var json := JSON.new()
	if json.parse(text) != OK or not (json.data is Dictionary):
		errors.append("%s is not valid JSON (line %d: %s)." % [FIGURE_FILE, json.get_error_line(), json.get_error_message()])
		return {}
	return json.data


## Rules about what the document may contain, before the format check. Fills [param errors].
static func _check_document(doc: Dictionary, files: PackedStringArray, errors: PackedStringArray) -> void:
	if String(doc.get("backend", "puppeteer")) != "puppeteer":
		errors.append("A take must be a figure of Puppeteer's own format (backend \"puppeteer\"), not \"%s\"." % String(doc.get("backend")))
	_walk(doc, "figure", 0, errors)
	if errors.size() > 20:
		return
	var textures: Variant = doc.get("textures", [])
	if not (textures is Array):
		errors.append("\"textures\" must be a list of picture file names.")
		return
	for t: Variant in textures:
		var name := String(t)
		if not (t is String) or not _plain_name(name) or not PICTURE_EXTENSIONS.has(name.get_extension().to_lower()):
			errors.append("The texture \"%s\" must be a plain picture file name (no folders, no paths)." % str(t).left(60))
		elif not files.has(name):
			errors.append("The texture %s is listed but not in the take." % name)
	if (doc.get("nodes", []) as Array).size() > MAX_NODES:
		errors.append("There are more than %d nodes." % MAX_NODES)
	if (doc.get("parameters", []) as Array).size() > MAX_PARAMETERS:
		errors.append("There are more than %d parameters." % MAX_PARAMETERS)
	if (doc.get("bindings", []) as Array).size() > MAX_BINDINGS:
		errors.append("There are more than %d key shapes." % MAX_BINDINGS)
	for n: Variant in doc.get("nodes", []):
		if n is Dictionary and String((n as Dictionary).get("type", "")) == "mesh" and (n["vertices"] as Array).size() / 2 > 65536:
			errors.append("Mesh \"%s\" has more than 65536 vertices." % String(n.get("id", "?")))
			break


## Walks the whole document: depth, text length, forbidden keys, anything that looks like a path, a URL or a resource.
static func _walk(value: Variant, where: String, depth: int, errors: PackedStringArray) -> void:
	if errors.size() > 20:
		return
	if depth > MAX_JSON_DEPTH:
		errors.append("%s is nested deeper than %d levels." % [where, MAX_JSON_DEPTH])
		return
	if value is Dictionary:
		for k: Variant in value:
			var key := String(k)
			if FORBIDDEN_KEYS.has(key.to_lower()):
				errors.append("%s has the key \"%s\", which is not allowed (a figure holds data only)." % [where, key])
				continue
			_walk(value[k], "%s.%s" % [where, key], depth + 1, errors)
	elif value is Array:
		for i in (value as Array).size():
			var item: Variant = value[i]
			if item is Dictionary or item is Array:
				_walk(item, "%s[%d]" % [where, i], depth + 1, errors)
			elif item is String:
				_check_string(item, "%s[%d]" % [where, i], errors)
	elif value is String:
		_check_string(value, where, errors)


static func _check_string(s: String, where: String, errors: PackedStringArray) -> void:
	if s.length() > MAX_STRING:
		errors.append("%s is a text longer than %d characters." % [where, MAX_STRING])
	elif s.contains("://") or s == ".." or s.contains("../") or s.begins_with("/") or s.begins_with("\\") or s.contains("\\") or (s.length() > 1 and s[1] == ":" and s.length() > 2 and (s[2] == "/" or s[2] == "\\")):
		errors.append("%s (\"%s\") looks like a path or a link; that is not allowed." % [where, s.left(50)])
	elif s.begins_with("~") or s.contains("$(") or s.contains("`"):
		errors.append("%s (\"%s\") contains text that looks like a command; that is not allowed." % [where, s.left(50)])
