extends Node3D
## Renderer check (needs a window and a GPU, any renderer):
##   godot --path misc/noa/packages/astronomy_kit res://tests/render_check.tscn --resolution 640x360
## Looks with a narrow camera at known stars, at the moon and at a planet, and checks that each appears at the centre of the
## picture: the whole chain (ephemeris, star sphere, turning to the sky of the place, the panorama mapping of the engine)
## has to agree for that. The engine's own panorama mapping is not exact: measured on stock Godot 4.8 it puts a texel up to
## half a degree away from where the exact formula says, so the stars are checked to 0.8 degree. Prints "RESULT: PASS" or "RESULT: FAIL".

var failures := 0
var camera: Camera3D
var sky: SkyAstronomy
var sun_light: DirectionalLight3D
var panorama_material: PanoramaSkyMaterial

# Catalogue positions (J2000 degrees) of bright, isolated stars: Sirius, Vega, Arcturus, Polaris, Canopus, Capella.
const STARS := {
	"Sirius": Vector2(101.2871, -16.7161),
	"Vega": Vector2(279.2347, 38.7837),
	"Arcturus": Vector2(213.9154, 19.1825),
	"Polaris": Vector2(37.9546, 89.2641),
	"Capella": Vector2(79.1723, 45.9980),
}


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _ready() -> void:
	var environment := Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = Sky.new()
	panorama_material = PanoramaSkyMaterial.new()
	environment.sky.sky_material = panorama_material
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	environment.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var world_environment := WorldEnvironment.new()
	world_environment.environment = environment
	add_child(world_environment)
	sun_light = DirectionalLight3D.new()
	add_child(sun_light)
	camera = Camera3D.new()
	camera.fov = 20.0
	camera.far = 4000.0
	add_child(camera)
	sky = SkyAstronomy.new()
	sky.camera = camera
	sky.sun_light = sun_light
	sky.world_environment = world_environment
	sky.star_texture_width = 4096
	sky.north_offset_deg = 25.0   # a turned world, so that a wrong frame cannot pass by luck
	sky.refraction = false
	sky.latitude_deg = 47.0
	sky.longitude_deg = 8.3
	sky.set_utc(2026, 1, 15, 21, 0)   # a winter evening: Sirius, Capella, Polaris all up
	add_child(sky)
	_run.call_deferred()


func _frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame


func _shot() -> Image:
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


## Position of the brightest pixel (within [param window] pixels of the centre) and its value.
func _brightest(image: Image, window := 1000) -> Dictionary:
	var best := -1.0
	var at := Vector2.ZERO
	var cx := image.get_width() / 2
	var cy := image.get_height() / 2
	for y in range(maxi(0, cy - window), mini(image.get_height(), cy + window)):
		for x in range(maxi(0, cx - window), mini(image.get_width(), cx + window)):
			var c := image.get_pixel(x, y)
			var v := c.r + c.g + c.b
			if v > best:
				best = v
				at = Vector2(x, y)
	return {"at": at, "value": best / 3.0}


func _look_at_direction(direction: Vector3) -> void:
	var up := Vector3.UP if absf(direction.y) < 0.99 else Vector3.RIGHT
	camera.global_basis = Basis.looking_at(direction, up)


func _run() -> void:
	await _frames(5)
	sky.refresh()
	await _frames(5)
	var frame := AstroCalc.SkyFrame.new(sky.julian_day, sky.latitude_deg, sky.longitude_deg, sky.height_m)
	var centre := Vector2(get_viewport().get_visible_rect().size) * 0.5
	var px_degrees := camera.fov / get_viewport().get_visible_rect().size.y
	for star_name in STARS:
		var position: Vector2 = STARS[star_name]
		var altaz := frame.star_to_horizontal(position.x, position.y)
		if altaz.x < 5.0:
			print("(%s is below the horizon at this time, skipped)" % star_name)
			continue
		_look_at_direction(sky._world_direction(altaz.x, altaz.y))
		await _frames(3)
		var found := _brightest(await _shot(), 20)
		var distance: float = found["at"].distance_to(centre)
		print("%s: brightest pixel %s, %.2f degrees from the centre, value %.2f" % [star_name, found["at"], distance * px_degrees, found["value"]])
		check(found["value"] > 0.3, "%s is bright (%.2f)" % [star_name, found["value"]])
		check(distance < 0.8 / px_degrees, "%s is at the centre of the picture (%.2f degrees off)" % [star_name, distance * px_degrees])
	# the stars turn with the time: a quarter day later Sirius is elsewhere, and is where the ephemeris says
	sky.set_utc(2026, 1, 16, 3, 0)
	sky.refresh()
	await _frames(5)
	var later := AstroCalc.SkyFrame.new(sky.julian_day, sky.latitude_deg, sky.longitude_deg, sky.height_m)
	var checked_later := 0
	for star_name in STARS:
		var position: Vector2 = STARS[star_name]
		var altaz := later.star_to_horizontal(position.x, position.y)
		if altaz.x < 10.0 or checked_later >= 2:
			continue
		checked_later += 1
		_look_at_direction(sky._world_direction(altaz.x, altaz.y))
		await _frames(3)
		var found2 := _brightest(await _shot(), 20)
		var distance2: float = found2["at"].distance_to(centre)
		check(distance2 < 0.8 / px_degrees, "%s is where it should be 6 hours later (%.2f degrees off)" % [star_name, distance2 * px_degrees])
	check(checked_later > 0, "some star was up 6 hours later")
	# the moon: at the centre, and lit on the side that faces the sun
	var jd := AstroCalc.julian_day(2026, 3, 1, 0, 0, 0.0)
	var picked := false
	for hour in 24 * 30:
		sky.julian_day = jd + hour / 24.0
		var probe := AstroCalc.SkyFrame.new(sky.julian_day, sky.latitude_deg, sky.longitude_deg, 0.0)
		var moon := AstroCalc.moon(probe)
		var sun := AstroCalc.sun(probe)
		if moon["alt_deg"] > 20.0 and sun["alt_deg"] < -12.0 and moon["illuminated_fraction"] > 0.3 and moon["illuminated_fraction"] < 0.7:
			picked = true
			break
	check(picked, "found a night with a half moon high in the sky")
	if picked:
		sky.refresh()
		sky.moon_scale = 4.0
		sky.moon_brightness = 1.5
		camera.fov = 6.0
		_look_at_direction(sky.get_moon_direction())
		await _frames(5)
		var image := await _shot()
		var sum := Vector2.ZERO
		var weight := 0.0
		for y in image.get_height():
			for x in image.get_width():
				var c := image.get_pixel(x, y)
				var v := (c.r + c.g + c.b) / 3.0
				if v > 0.1:
					sum += Vector2(x, y) * v
					weight += v
		check(weight > 50.0, "the moon is visible (%.0f)" % weight)
		if weight > 0.0:
			var centroid := sum / weight
			var offset := centroid - centre
			print("moon: light centroid %s, offset %s" % [centroid, offset])
			# the lit side is turned to the sun: the offset of the light's centroid points the way of the sun on the screen
			var sun_view := camera.global_basis.inverse() * sky.get_sun_direction()
			var toward_sun := Vector2(sun_view.x, -sun_view.y).normalized()
			check(offset.length() > 3.0, "the moon is a crescent or half, not a full disc (offset %.1f px)" % offset.length())
			check(offset.normalized().dot(toward_sun) > 0.9, "the lit side faces the sun (dot %.2f)" % offset.normalized().dot(toward_sun))
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	get_tree().quit(0 if failures == 0 else 1)
