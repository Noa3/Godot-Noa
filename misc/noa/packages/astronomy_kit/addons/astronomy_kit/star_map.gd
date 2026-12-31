class_name StarMap
extends RefCounted
## The fixed stars of the Yale Bright Star Catalogue (8404 stars to magnitude 6.5, public domain, see data/stars.json) painted
## into an equirectangular picture in the frame of the star sphere. The picture does not change with time: the sky turns, the
## stars do not. [SkyAstronomy] rotates it with the time and the place of the observer and hands the result to the night
## sky of the sky material.
##
## The star sphere frame: the direction (x, y, z) is the equatorial J2000 vector (X to the vernal equinox, Y to right
## ascension 90 degrees, Z to the celestial north pole) as Vector3(X, Z, -Y). Pixel (u, v) of the picture is the
## direction with u = 0.5 - atan2(x, z) / TAU and v = acos(y) / PI, the mapping Godot uses for panoramas (measured on the engine:
## -Z is the seam, +X is at u = 0.25, +Z at 0.5, -X at 0.75).

const DATA_PATH := "res://addons/astronomy_kit/data/stars.json"

## Stars as an Array of PackedFloat32Array rows: ra, dec, vmag, pm_ra_cos_dec, pm_dec, r, g, b (degrees, magnitudes,
## arcseconds per year, colours with the brightest channel 1).
static var _cache: Array = []


## Loads the catalogue (once). Returns the rows, or an empty array if the file is missing.
static func load_catalogue(path := DATA_PATH) -> Array:
	if not _cache.is_empty() and path == DATA_PATH:
		return _cache
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		push_error("StarMap: cannot open %s" % path)
		return []
	var parsed: Variant = JSON.parse_string(file.get_as_text())
	if typeof(parsed) != TYPE_DICTIONARY or not parsed.has("stars"):
		push_error("StarMap: %s is not a star catalogue" % path)
		return []
	var rows: Array = []
	for row in parsed["stars"]:
		rows.append(PackedFloat32Array(row))
	if path == DATA_PATH:
		_cache = rows
	return rows


## Direction of a star in the star sphere frame (unit vector).
static func direction_of(ra_deg: float, dec_deg: float) -> Vector3:
	var v := AstroCalc.sph_to_vec(ra_deg, dec_deg)
	return Vector3(v[0], v[2], -v[1])


## Pixel position (as float, may be fractional) of a direction in a picture of the given size.
static func pixel_of(direction: Vector3, width: int, height: int) -> Vector2:
	var d := direction.normalized()
	return Vector2((0.5 - atan2(d.x, d.z) / TAU) * width, acos(clampf(d.y, -1.0, 1.0)) / PI * height)


## Brightness (0 to 1) of the centre of a star of magnitude [param vmag]: magnitude 2 and brighter are full, magnitude 6.5
## about 0.16, which is what a dark sky looks like.
static func brightness_of(vmag: float) -> float:
	return clampf(pow(2.512, (2.0 - vmag) * 0.45), 0.0, 1.0)


## Paints the stars into a new picture. [param width] times width/2 pixels, RGB8. [param max_magnitude]: dimmer stars are
## left out (6.5 keeps all). [param years_since_j2000]: moves the stars by their proper motion (0 = the year 2000; over a
## few thousand years it matters for the nearest stars). [param gain] brightens or dims all stars.
static func bake(width := 4096, max_magnitude := 6.5, years_since_j2000 := 0.0, gain := 1.0) -> Image:
	var height := width / 2
	var data := PackedByteArray()
	data.resize(width * height * 3)
	data.fill(0)
	for row in load_catalogue():
		var vmag: float = row[2]
		if vmag > max_magnitude:
			continue
		var ra: float = row[0]
		var dec: float = row[1]
		if years_since_j2000 != 0.0:
			var moved := AstroCalc.apply_proper_motion(ra, dec, row[3], row[4], years_since_j2000)
			ra = moved.x
			dec = moved.y
		var pixel := pixel_of(direction_of(ra, dec), width, height)
		var peak := brightness_of(vmag) * gain
		var sigma_v := clampf((0.55 + 0.3 * maxf(0.0, 3.5 - vmag)) * width / 4096.0, 0.5, 3.0)
		var sin_theta := maxf(sin(pixel.y / height * PI), 0.004)
		var sigma_u := sigma_v / sin_theta
		var reach_v := int(ceil(sigma_v * 2.6))
		var reach_u := mini(int(ceil(sigma_u * 2.6)), 600)
		var cx := int(floor(pixel.x))
		var cy := int(floor(pixel.y))
		var r_color: float = row[5] * 255.0 * peak
		var g_color: float = row[6] * 255.0 * peak
		var b_color: float = row[7] * 255.0 * peak
		for dy in range(-reach_v, reach_v + 1):
			var y := cy + dy
			if y < 0 or y >= height:
				continue
			var fy := float(y) + 0.5 - pixel.y
			for dx in range(-reach_u, reach_u + 1):
				var x := posmod(cx + dx, width)
				var fx := float(cx + dx) + 0.5 - pixel.x
				var w := exp(-0.5 * (fx * fx / (sigma_u * sigma_u) + fy * fy / (sigma_v * sigma_v)))
				if w < 0.01:
					continue
				var i := (y * width + x) * 3
				data[i] = mini(255, data[i] + int(r_color * w))
				data[i + 1] = mini(255, data[i + 1] + int(g_color * w))
				data[i + 2] = mini(255, data[i + 2] + int(b_color * w))
	return Image.create_from_data(width, height, false, Image.FORMAT_RGB8, data)
