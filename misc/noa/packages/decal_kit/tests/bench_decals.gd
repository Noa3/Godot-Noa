extends SceneTree
## Cost of the Decal Kit's baking and bookkeeping (best of 5 rounds, the first call of DecalExamples.library() once):
##   godot --headless --path misc/noa/packages/decal_kit -s tests/bench_decals.gd
## Use an optimised build. Each line has a checksum of the result, so that a change of the code can show
## that the result stayed the same.

const ROUNDS := 5


func _time(label: String, calls: int, work: Callable, rounds := ROUNDS) -> void:
	var best := INF
	var checksum := 0
	for r in range(rounds):
		var start := Time.get_ticks_usec()
		for i in range(calls):
			checksum = work.call()
		best = minf(best, float(Time.get_ticks_usec() - start) / 1000.0 / calls)
	print("%-44s %9.3f ms   check %d" % [label, best, checksum])


func _image_hash(v: DecalVariant) -> int:
	var h := 0
	for t in [v.albedo, v.normal, v.orm]:
		if t != null:
			h = h * 31 + hash((t as Texture2D).get_image().get_data())
	return h


func _initialize() -> void:
	await process_frame
	_time("DecalTextures.bullet_hole 192", 1, func() -> int: return _image_hash(DecalTextures.bullet_hole(1, 192)))
	_time("DecalTextures.blood_splat 192", 1, func() -> int: return _image_hash(DecalTextures.blood_splat(1, 192)))
	_time("DecalTextures.footprint 192", 1, func() -> int: return _image_hash(DecalTextures.footprint(false, &"dry", 192)))
	_time("DecalTextures.tyre_ribbon 128x256", 1, func() -> int: return _image_hash(DecalTextures.tyre_ribbon(&"rubber", 128, 256)))
	_time("DecalTextures.puddle 256", 1, func() -> int: return _image_hash(DecalTextures.puddle(1, 256)))
	_time("DecalTextures.crack 192", 1, func() -> int: return _image_hash(DecalTextures.crack(1, 192)))
	_time("DecalTextures.dirt", 1, func() -> int: return _image_hash(DecalTextures.dirt(1)))
	# Normal map from a height field alone.
	var heights := PackedFloat32Array()
	heights.resize(512 * 512)
	for i in range(heights.size()):
		heights[i] = sin(i * 0.013) * cos((i / 512) * 0.021)
	_time("normal map 512x512", 1, func() -> int:
		return hash(DecalTextures._normal_from_height_rect(heights, 512, 512, 1.0, false).get_data()))
	_time("DecalExamples.library(), first call (all)", 1, func() -> int:
		var lib := DecalExamples.library()
		return lib.get_class().length(), 1)
	quit()
