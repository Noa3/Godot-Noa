class_name PuppeteerCoverage
extends RefCounted
## Compares the layers of a figure with the picture they were cut from: how much of the character in the picture is in some layer,
## and where it is not (a missing body, a missing wing), and how much of the layers lies on plain background (a halo, a fill that
## reached outside the character). The check works on a coarse grid (at most [constant MAX_SIDE] cells along the long side), so it
## takes a fraction of a second for a 2000 px picture. Pure data: it reads pictures and writes nothing unless asked to.

## A picture pixel is "figure" when one of its colour channels differs from the background by more than this (0 to 255).
const DIFFERENCE := 20
## The longest side of the grid the check works on.
const MAX_SIDE := 640
## A gap is reported when it holds at least this share of the figure.
const MIN_GAP := 0.01
## Below this share of the figure in layers, [method notes] warns.
const WARN_BELOW := 0.9
## More than this share of the layers on plain background is reported as a halo.
const WARN_OUTSIDE := 0.03


## The check from files: [param source_path] is a layers.json or a PSD, [param picture_path] the picture the layers were cut from
## ("" = the "picture" of the layers.json). Returns [method analyze]'s result, or {"ok": false, "error": text}.
static func from_files(source_path: String, picture_path := "") -> Dictionary:
	var source := PuppeteerRigBuilder.read_source(source_path)
	if String(source.get("error", "")) != "":
		return {"ok": false, "error": String(source["error"])}
	var path := picture_path if picture_path != "" else String(source.get("picture", ""))
	if path == "":
		return {"ok": false, "error": "No picture to compare with: give the picture the layers were cut from (for a layers.json also as \"picture\": \"file.png\")."}
	var picture := load_picture(path)
	if picture == null:
		return {"ok": false, "error": "Cannot read the picture %s (PNG, JPG or WebP)." % path}
	return analyze(source, picture)


static func load_picture(path: String) -> Image:
	if not FileAccess.file_exists(path):
		return null
	var bytes := FileAccess.get_file_as_bytes(path)
	var image := Image.new()
	var err := ERR_FILE_UNRECOGNIZED
	match path.get_extension().to_lower():
		"png": err = image.load_png_from_buffer(bytes)
		"jpg", "jpeg": err = image.load_jpg_from_buffer(bytes)
		"webp": err = image.load_webp_from_buffer(bytes)
	if err != OK:
		return null
	image.convert(Image.FORMAT_RGBA8)
	return image


## [param source] is what [method PuppeteerRigBuilder.read_source] returns, [param picture] the full picture (same size as the layers' canvas).
## Returns {ok, error, covered (0..1 of the figure that is in a layer), outside (0..1 of the layers' area that lies on background),
## figure_pixels, gaps: [{rect: Rect2i in canvas pixels, share: 0..1 of the figure}], overlay: Image}.
static func analyze(source: Dictionary, picture: Image) -> Dictionary:
	var w := int(source.get("width", 0))
	var h := int(source.get("height", 0))
	if picture == null or picture.get_width() != w or picture.get_height() != h:
		var got := "no picture" if picture == null else "%dx%d" % [picture.get_width(), picture.get_height()]
		return {"ok": false, "error": "The picture (%s) must have the size of the layers' canvas (%dx%d)." % [got, w, h]}
	var s := maxi(1, ceili(maxf(w, h) / float(MAX_SIDE)))
	var gw := ceili(w / float(s))
	var gh := ceili(h / float(s))
	var half := s / 2
	# what the picture shows: transparent background, or the colour of its border
	var transparent := false
	var reds := PackedInt32Array()
	var greens := PackedInt32Array()
	var blues := PackedInt32Array()
	for i in gw:
		for y in [0, h - 1]:
			var c := picture.get_pixel(mini(i * s + half, w - 1), y)
			transparent = transparent or c.a < 0.9
			reds.append(int(c.r8)); greens.append(int(c.g8)); blues.append(int(c.b8))
	for j in gh:
		for x in [0, w - 1]:
			var c := picture.get_pixel(x, mini(j * s + half, h - 1))
			transparent = transparent or c.a < 0.9
			reds.append(int(c.r8)); greens.append(int(c.g8)); blues.append(int(c.b8))
	reds.sort(); greens.sort(); blues.sort()
	var bg := Vector3i(reds[reds.size() / 2], greens[greens.size() / 2], blues[blues.size() / 2])
	var figure := PackedByteArray() # the cell's center shows the character
	figure.resize(gw * gh)
	var barrier := PackedByteArray() # any of five samples in the cell shows it, so a thin outline is not stepped over
	barrier.resize(gw * gh)
	var reach := maxi(1, s / 3)
	for gy in gh:
		for gx in gw:
			var k := 0
			for o: Vector2i in [Vector2i(0, 0), Vector2i(-reach, -reach), Vector2i(reach, -reach), Vector2i(-reach, reach), Vector2i(reach, reach)]:
				var c := picture.get_pixel(clampi(gx * s + half + o.x, 0, w - 1), clampi(gy * s + half + o.y, 0, h - 1))
				var is_figure := false
				if transparent:
					is_figure = c.a > 0.1
				else:
					is_figure = maxi(absi(int(c.r8) - bg.x), maxi(absi(int(c.g8) - bg.y), absi(int(c.b8) - bg.z))) > DIFFERENCE
				if is_figure:
					barrier[gy * gw + gx] = 1
					if k == 0:
						figure[gy * gw + gx] = 1
					else:
						break
				k += 1
	if not transparent:
		# a part of the character that has the colour of the page (white feathers, a white dress) counts as character when the
		# outline closes around it: only background that is connected to the border of the picture is background
		var page := PackedByteArray()
		page.resize(gw * gh)
		var stack: Array[int] = []
		for gx in gw:
			stack.append(gx)
			stack.append((gh - 1) * gw + gx)
		for gy in gh:
			stack.append(gy * gw)
			stack.append(gy * gw + gw - 1)
		while not stack.is_empty():
			var i: int = stack.pop_back()
			if page[i] == 1 or barrier[i] == 1:
				continue
			page[i] = 1
			var x := i % gw
			var y := i / gw
			if x > 0: stack.append(i - 1)
			if x < gw - 1: stack.append(i + 1)
			if y > 0: stack.append(i - gw)
			if y < gh - 1: stack.append(i + gw)
		for i in gw * gh:
			if page[i] == 0 and barrier[i] == 0:
				figure[i] = 1
	var figure_cells := 0
	for i in gw * gh:
		figure_cells += figure[i]
	if figure_cells == 0:
		return {"ok": false, "error": "The picture shows nothing but its background."}
	# what the layers draw
	var layer := PackedByteArray()
	layer.resize(gw * gh)
	var layer_cells := 0
	for l: Dictionary in source.get("layers", []):
		if bool(l.get("is_group", false)) or not bool(l.get("visible", true)) or float(l.get("opacity", 1.0)) <= 0.0 or l.get("image") == null:
			continue
		var image: Image = l["image"]
		var rect: Rect2i = l["rect"]
		var gx0 := maxi(0, ceili((rect.position.x - half) / float(s)))
		var gx1 := mini(gw - 1, floori((rect.end.x - 1 - half) / float(s)))
		var gy0 := maxi(0, ceili((rect.position.y - half) / float(s)))
		var gy1 := mini(gh - 1, floori((rect.end.y - 1 - half) / float(s)))
		for gy in range(gy0, gy1 + 1):
			var py := gy * s + half - rect.position.y
			for gx in range(gx0, gx1 + 1):
				if layer[gy * gw + gx] == 0 and image.get_pixel(gx * s + half - rect.position.x, py).a > 0.25:
					layer[gy * gw + gx] = 1
					layer_cells += 1
	var covered_cells := 0
	var outside_cells := 0
	var gap := PackedByteArray()
	gap.resize(gw * gh)
	for i in gw * gh:
		if figure[i] == 1 and layer[i] == 1:
			covered_cells += 1
		elif figure[i] == 1:
			gap[i] = 1
		elif layer[i] == 1:
			outside_cells += 1
	var result := {
		"ok": true, "error": "", "covered": covered_cells / float(figure_cells),
		"outside": outside_cells / float(maxi(1, layer_cells)),
		"figure_pixels": figure_cells * s * s, "gaps": _gaps(gap, gw, gh, s, figure_cells, w, h),
	}
	result["overlay"] = _overlay(picture, figure, layer, gw, gh, s)
	return result


## The biggest connected gaps as [{rect, share}]: the uncovered cells are counted in blocks of 8x8 cells, blocks that are at least an eighth
## full are joined when they touch.
static func _gaps(gap: PackedByteArray, gw: int, gh: int, s: int, figure_cells: int, w: int, h: int) -> Array:
	const B := 8
	var bw := ceili(gw / float(B))
	var bh := ceili(gh / float(B))
	var count := PackedInt32Array()
	count.resize(bw * bh)
	for gy in gh:
		for gx in gw:
			if gap[gy * gw + gx] == 1:
				count[(gy / B) * bw + gx / B] += 1
	var seen := PackedByteArray()
	seen.resize(bw * bh)
	var out := []
	for start in bw * bh:
		if seen[start] == 1 or count[start] < B * B / 8:
			continue
		var stack := [start]
		seen[start] = 1
		var cells := 0
		var lo := Vector2i(bw, bh)
		var hi := Vector2i(-1, -1)
		while not stack.is_empty():
			var b: int = stack.pop_back()
			var bx := b % bw
			var by := b / bw
			cells += count[b]
			lo = Vector2i(mini(lo.x, bx), mini(lo.y, by))
			hi = Vector2i(maxi(hi.x, bx), maxi(hi.y, by))
			for d: Vector2i in [Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1)]:
				var nx := bx + d.x
				var ny := by + d.y
				if nx < 0 or ny < 0 or nx >= bw or ny >= bh:
					continue
				var n := ny * bw + nx
				if seen[n] == 0 and count[n] >= B * B / 8:
					seen[n] = 1
					stack.append(n)
		var share := cells / float(figure_cells)
		if share >= MIN_GAP:
			var rect := Rect2i(lo.x * B * s, lo.y * B * s, (hi.x - lo.x + 1) * B * s, (hi.y - lo.y + 1) * B * s).intersection(Rect2i(0, 0, w, h))
			out.append({"rect": rect, "share": share})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["share"] > b["share"])
	return out


## The picture dimmed, with the figure that is in no layer in red and layers on plain background in blue.
static func _overlay(picture: Image, figure: PackedByteArray, layer: PackedByteArray, gw: int, gh: int, s: int) -> Image:
	var small := Image.create(gw, gh, false, Image.FORMAT_RGBA8)
	for gy in gh:
		for gx in gw:
			var c := picture.get_pixel(mini(gx * s + s / 2, picture.get_width() - 1), mini(gy * s + s / 2, picture.get_height() - 1))
			var i := gy * gw + gx
			var lit := Color(c.r * 0.45 + 0.1, c.g * 0.45 + 0.1, c.b * 0.45 + 0.1, 1.0)
			if figure[i] == 1 and layer[i] == 0:
				lit = Color(0.95, 0.15 + c.g * 0.2, 0.15 + c.b * 0.2, 1.0)
			elif figure[i] == 0 and layer[i] == 1:
				lit = Color(0.2, 0.4, 0.95, 1.0)
			small.set_pixel(gx, gy, lit)
	return small


## Plain text for a window or the command line.
static func describe(result: Dictionary) -> String:
	if not result.get("ok", false):
		return "Coverage check not possible: %s" % result.get("error", "unknown error")
	var lines := PackedStringArray()
	lines.append("%d %% of the character in the picture is in a layer." % roundi(float(result["covered"]) * 100.0))
	for g: Dictionary in result["gaps"]:
		var r: Rect2i = g["rect"]
		lines.append("In no layer: %d %% of the character, around x %d to %d, y %d to %d." % [roundi(float(g["share"]) * 100.0), r.position.x, r.end.x, r.position.y, r.end.y])
	if float(result["outside"]) > 0.0:
		lines.append("%d %% of the layers' area lies where the picture shows only background (a halo or a fill that reached outside)." % roundi(float(result["outside"]) * 100.0))
	return "\n".join(lines)


## The lines that are warnings (for an import report): empty when the layers cover the character well.
static func notes(result: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	if not result.get("ok", false):
		return out
	if float(result["covered"]) < WARN_BELOW:
		out.append("Only %d %% of the character in the picture is in a layer; the rest cannot move or turn. %s" % [
				roundi(float(result["covered"]) * 100.0), _gap_sentence(result["gaps"])])
	if float(result["outside"]) > WARN_OUTSIDE:
		out.append("%d %% of the layers lies where the picture shows only background: look for a light halo around cut-out layers (the import can clean it with the edge clean-up option)." % roundi(float(result["outside"]) * 100.0))
	return out


static func _gap_sentence(gaps: Array) -> String:
	if gaps.is_empty():
		return ""
	var parts := PackedStringArray()
	for i in mini(3, gaps.size()):
		var r: Rect2i = gaps[i]["rect"]
		parts.append("x %d to %d, y %d to %d (%d %%)" % [r.position.x, r.end.x, r.position.y, r.end.y, roundi(float(gaps[i]["share"]) * 100.0)])
	return "Biggest gaps: " + "; ".join(parts) + "."
