class_name PuppeteerEdgeClean
extends RefCounted
## Removes the colour of the page a layer was cut from along its edge: the light halo that shows around a cut-out on a dark background.
## Two steps, both only where the edge carries the background colour:
## 1. pixels that are partly transparent get the page colour taken out of their colour (a pixel that was mixed with white becomes the
##    colour it would have without the white);
## 2. up to [param width] pixels of opaque rim that have (nearly) the background colour and touch the edge are made transparent.
## It changes the artist's pixels, so nothing calls it unless asked (import option, command line); [method preview] shows the result
## next to the original first.


## Returns {image: the cleaned copy, removed: pixels made transparent, recoloured: pixels whose colour changed}. [param image] is not changed.
static func clean(image: Image, background := Color.WHITE, width := 3, tolerance := 15) -> Dictionary:
	var img := image.duplicate() as Image
	img.convert(Image.FORMAT_RGBA8)
	var w := img.get_width()
	var h := img.get_height()
	var data := img.get_data()
	var bg := [int(background.r8), int(background.g8), int(background.b8)]
	var recoloured := 0
	# 1. take the page colour out of partly transparent pixels
	for i in w * h:
		var a := int(data[i * 4 + 3])
		if a == 0 or a == 255:
			continue
		var af := a / 255.0
		var changed := false
		for c in 3:
			var v: float = (float(data[i * 4 + c]) - (1.0 - af) * float(bg[c])) / af
			var nv := clampi(roundi(v), 0, 255)
			if nv != int(data[i * 4 + c]):
				data[i * 4 + c] = nv
				changed = true
		if changed:
			recoloured += 1
	# 2. peel the rim: breadth first from the edge, only through pixels that have the background colour
	var removed := 0
	if width > 0:
		var depth := PackedInt32Array()
		depth.resize(w * h)
		var queue: Array[int] = []
		for y in h:
			for x in w:
				var i := y * w + x
				if data[i * 4 + 3] >= 128 and _near(data, i, bg, tolerance) and _touches_edge(data, w, h, x, y):
					depth[i] = 1
					queue.append(i)
		var head := 0
		while head < queue.size():
			var i: int = queue[head]
			head += 1
			data[i * 4 + 3] = 0
			removed += 1
			if depth[i] >= width:
				continue
			var x := i % w
			var y := i / w
			for d: Vector2i in [Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1)]:
				var nx := x + d.x
				var ny := y + d.y
				if nx < 0 or ny < 0 or nx >= w or ny >= h:
					continue
				var n := ny * w + nx
				if depth[n] == 0 and data[n * 4 + 3] >= 128 and _near(data, n, bg, tolerance):
					depth[n] = depth[i] + 1
					queue.append(n)
	return {"image": Image.create_from_data(w, h, false, Image.FORMAT_RGBA8, data), "removed": removed, "recoloured": recoloured}


static func _near(data: PackedByteArray, i: int, bg: Array, tolerance: int) -> bool:
	return absi(int(data[i * 4]) - int(bg[0])) <= tolerance and absi(int(data[i * 4 + 1]) - int(bg[1])) <= tolerance and absi(int(data[i * 4 + 2]) - int(bg[2])) <= tolerance


## True if a 4-neighbour of the pixel is outside the picture or (nearly) transparent.
static func _touches_edge(data: PackedByteArray, w: int, h: int, x: int, y: int) -> bool:
	for d: Vector2i in [Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1)]:
		var nx := x + d.x
		var ny := y + d.y
		if nx < 0 or ny < 0 or nx >= w or ny >= h or data[(ny * w + nx) * 4 + 3] < 128:
			return true
	return false


## The original and the cleaned layer side by side on a mid-dark background, for a look before anything is written.
static func preview(image: Image, cleaned: Image) -> Image:
	var w := image.get_width()
	var h := image.get_height()
	var out := Image.create(w * 2 + 12, h + 8, false, Image.FORMAT_RGBA8)
	out.fill(Color(0.22, 0.22, 0.25, 1.0))
	var a := image.duplicate() as Image
	a.convert(Image.FORMAT_RGBA8)
	out.blend_rect(a, Rect2i(0, 0, w, h), Vector2i(4, 4))
	out.blend_rect(cleaned, Rect2i(0, 0, w, h), Vector2i(w + 8, 4))
	return out


## Cleans every picture layer of [param source] (what [method PuppeteerRigBuilder.read_source] returns) in place.
## Returns {layers: how many layers changed, removed, recoloured}.
static func clean_source(source: Dictionary, background := Color.WHITE, width := 3, tolerance := 15) -> Dictionary:
	var totals := {"layers": 0, "removed": 0, "recoloured": 0}
	for l: Dictionary in source.get("layers", []):
		if bool(l.get("is_group", false)) or l.get("image") == null:
			continue
		var r := clean(l["image"], background, width, tolerance)
		if int(r["removed"]) + int(r["recoloured"]) > 0:
			l["image"] = r["image"]
			totals["layers"] += 1
			totals["removed"] += int(r["removed"])
			totals["recoloured"] += int(r["recoloured"])
	return totals
