extends Node3D
## Tests of SurfaceStateMap. Run (Linux, no GPU needed, lavapipe):
##   VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a godot --rendering-driver vulkan --path . -- unit
##   ... -- picture /tmp/out        (writes boot_fine.png, boot_coarse.png: a boot print and a tyre track, lit)
##   ... -- ground /tmp/out /tmp/textures dirt,sand   (prints on a material: <name>_albedo/_normal/_orm.png in the folder; writes dry and wet pictures)
##   ... -- grass /tmp/out misc/noa/packages/wind_kit/addons/wind_kit   (trampled grass of the wind kit; writes grass_*.png)
##   ... -- terrain /tmp/out       (needs the terrain module too: BBTerrain and BBTerrainFoliage reading the map; writes terrain_*.png)
##   ... -- snow /tmp/out          (needs the weather module too: snow builds up, prints soften, melt wets the ground; writes snow_*.png)
##   ... -- weather /tmp/out        (needs the weather module too: SurfaceWeather reading the map; writes weather_*.png)
## `unit` prints ok/FAIL lines and "SURFACE STATE TESTS DONE, failures: N".

var failures := 0
var holders: Array[Node3D] = []

func check(ok: bool, msg: String) -> void:
	print(("ok   " if ok else "FAIL ") + msg)
	if not ok:
		failures += 1

func make_map(gpu: bool, record := false, fine_size := 512) -> SurfaceStateMap:
	var holder := Node3D.new()
	add_child(holder)
	holders.append(holder)
	var m := SurfaceStateMap.new()
	m.prefer_gpu = gpu
	m.auto_advance = false
	m.record_events = record
	m.fine_size = fine_size
	holder.add_child(m)
	return m

func wait_ready(m: SurfaceStateMap) -> bool:
	for i in 60:
		if m.is_ready():
			return true
		await get_tree().process_frame
	return false

## Reads both layers of a level: [image A, image B].
func read(m: SurfaceStateMap, level: int) -> Array:
	m.flush()
	return [m.get_state_image(level, 0), m.get_state_image(level, 1)]

func at(m: SurfaceStateMap, imgs: Array, level: int, layer: int, x: float, z: float) -> Color:
	var cell := m.get_level_cell(level)
	var size := m.get_level_size(level)
	var cx := posmod(int(floor(x / cell)), size)
	var cz := posmod(int(floor(z / cell)), size)
	return (imgs[layer] as Image).get_pixel(cx, cz)

func _ready() -> void:
	RenderingServer.render_loop_enabled = true
	var args := OS.get_cmdline_user_args()
	var mode := args[0] if args.size() > 0 else "unit"
	if mode == "picture":
		await picture(args[1] if args.size() > 1 else "/tmp/ss_out")
	elif mode == "ground":
		await ground(args[1], args[2], args[3] if args.size() > 3 else "dirt,sand")
	elif mode == "grass":
		await grass(args[1], args[2])
	elif mode == "terrain":
		await terrain(args[1] if args.size() > 1 else "/tmp/ss_out")
	elif mode == "showcase":
		await terrain(args[1] if args.size() > 1 else "/tmp/ss_out", true)
	elif mode == "snow":
		await snow_pictures(args[1] if args.size() > 1 else "/tmp/ss_out")
	elif mode == "weather":
		await weather(args[1] if args.size() > 1 else "/tmp/ss_out")
	else:
		await unit()
	get_tree().quit(1 if failures > 0 else 0)

func unit() -> void:
	var gpu_map := make_map(true, true)
	var cpu_map := make_map(false, false)
	check(await wait_ready(gpu_map), "gpu map becomes ready")
	check(await wait_ready(cpu_map), "cpu map becomes ready")
	print("backends: ", gpu_map.get_backend(), " / ", cpu_map.get_backend())
	check(cpu_map.get_backend() == "cpu", "prefer_gpu = false gives the cpu backend")
	var have_gpu := gpu_map.get_backend() == "gpu"
	check(have_gpu, "this device has compute shaders (the gpu backend runs)")
	check(gpu_map.get_level_size(0) == 1024 and gpu_map.get_level_size(1) == 512, "gpu window sizes 1024 and 512")
	check(is_equal_approx(gpu_map.get_level_cell(0), 0.04) and is_equal_approx(gpu_map.get_level_cell(1), 0.01), "cells 4 cm and 1 cm")

	for m in [gpu_map, cpu_map]:
		# Precision: shallow and deep prints.
		m.stamp(Vector3(0.5, 0, 0.5), 0.0, 0.1, 0.1, 0.002, SurfaceStateMap.PATTERN_ELLIPSE, {"softness": 0.3})
		m.stamp(Vector3(1.0, 0, -0.6), 0.0, 0.1, 0.1, 0.3, SurfaceStateMap.PATTERN_ELLIPSE, {"softness": 0.3})
		# A boot print with tread on ground that was wet, and a tyre track.
		m.wet(Vector3(-0.5, 0, 0.5), 0.3, 0.8)
		m.stamp(Vector3(-0.5, 0, 0.5), 0.0, 0.14, 0.05, 0.01, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.6, "mud": 1.0})
		m.stamp_line(Vector3(-0.6, 0, 1.0), Vector3(0.4, 0, 1.0), 0.2, 0.02, {"tread_period": 0.04, "tread_depth": 0.5})
		m.wet(Vector3(-0.9, 0, -0.8), 0.3, 0.8)
	var g := read(gpu_map, 1)
	var c := read(cpu_map, 1)
	var g0 := read(gpu_map, 0)
	var shallow := at(gpu_map, g, 1, 0, 0.505, 0.505).r
	check(absf(shallow + 0.002) < 2e-5, "2 mm print is stored to 0.02 mm (got %.6f)" % shallow)
	var deep := at(gpu_map, g, 1, 0, 1.005, -0.595).r
	check(absf(deep + 0.3) < 3e-4, "30 cm print is stored to 0.3 mm (got %.5f)" % deep)
	check(at(cpu_map, c, 1, 0, 0.505, 0.505).r < -0.0019, "cpu backend 2 mm print")
	# Boot: one outline, the arch between heel and sole is shallow, the tread varies on the fine level only.
	var row := ""
	for i in 30:
		row += "%.3f " % at(gpu_map, g, 1, 0, -0.5 - 0.98 * 0.14 + i * 0.0065, 0.505).r
	print("boot row along the print: ", row)
	var sole := at(gpu_map, g, 1, 0, -0.5 + 0.3 * 0.14, 0.505).r
	var gap := at(gpu_map, g, 1, 0, -0.5 - 0.47 * 0.14, 0.505).r
	var heel := at(gpu_map, g, 1, 0, -0.5 - 0.74 * 0.14, 0.505).r
	check(absf(gap) < 0.5 * absf(heel), "boot: the arch is pressed in much less than the heel (arch %.4f, heel %.4f)" % [gap, heel])
	check(heel < -0.002, "boot: heel is pressed in (got %.4f)" % heel)
	var vals := []
	for i in 20:
		vals.append(at(gpu_map, g, 1, 0, -0.5 + 0.15 * 0.14 + i * 0.01, 0.505).r)
	var vmin: float = vals.min()
	var vmax: float = vals.max()
	check(vmax - vmin > 0.002, "boot: tread bars show on the 1 cm level (range %.4f)" % (vmax - vmin))
	var cvals := []
	for i in 3:
		cvals.append(at(gpu_map, g0, 0, 0, -0.5 + 0.1 * 0.14 + i * 0.04, 0.505).r)
	check((cvals.max() - cvals.min()) < 0.0035, "boot: the 4 cm level shows no aliased tread (range %.4f)" % (cvals.max() - cvals.min()))
	check(at(gpu_map, g, 1, 1, -0.5 + 0.3 * 0.14, 0.505).g > 0.2, "boot: mud forms where the ground was wet before")
	# Tyre track: pattern repeats every 4 cm along the line and differs in between.
	var t0 := at(gpu_map, g, 1, 0, -0.29, 1.005).r
	var t1 := at(gpu_map, g, 1, 0, -0.25, 1.005).r
	var th := at(gpu_map, g, 1, 0, -0.27, 1.005).r
	check(absf(t0 - t1) < 1e-3 and absf(t0 - th) > 0.004, "tyre: tread repeats every 4 cm (%.4f %.4f %.4f)" % [t0, t1, th])
	check(at(gpu_map, g, 1, 0, -0.25, 1.0 + 0.12).r > 0.0, "tyre: a lip of pushed-up ground beside the track")
	# GPU and CPU agree.
	var worst := 0.0
	var count := 0
	for pos in [Vector2(0.5, 0.5), Vector2(1.0, -0.6), Vector2(-0.5 + 0.3 * 0.14, 0.5), Vector2(-0.58, 0.52), Vector2(-0.45, 0.46), Vector2(-0.25, 1.0), Vector2(-0.27, 1.05), Vector2(-0.9, -0.8), Vector2(-0.85, -0.75)]:
		for layer in [0, 1]:
			var a := at(gpu_map, g, 1, layer, pos.x, pos.y)
			var b := at(cpu_map, c, 1, layer, pos.x, pos.y)
			worst = maxf(worst, maxf(maxf(absf(a.r - b.r), absf(a.g - b.g)), maxf(absf(a.b - b.b), absf(a.a - b.a))))
			count += 1
	check(worst < 1e-3, "gpu and cpu agree on %d samples (worst difference %.6f)" % [count, worst])
	check(at(gpu_map, g, 1, 0, -0.9, -0.8).g > 0.7, "wet() wets the ground")

	# Record and replay.
	var events := gpu_map.get_recorded_events()
	check(events.size() == 6 and int(events[5]["seq"]) == 5, "six events recorded in order (got %d)" % events.size())
	var replay := make_map(false)
	await wait_ready(replay)
	for e in events:
		replay.apply_event(e)
	var r := read(replay, 1)
	var same := true
	for pos in [Vector2(0.5, 0.5), Vector2(-0.58, 0.52), Vector2(-0.25, 1.0), Vector2(-0.45, 0.46)]:
		for layer in [0, 1]:
			if at(replay, r, 1, layer, pos.x, pos.y) != at(cpu_map, c, 1, layer, pos.x, pos.y):
				same = false
	check(same, "replaying the recorded events gives the same state")

	# Rain: soaks the ground, water collects in a pit.
	var rain_map := make_map(true)
	await wait_ready(rain_map)
	rain_map.step_rate = 1.0
	rain_map.stamp(Vector3(3, 0, 3), 0.0, 0.3, 0.3, 0.05, SurfaceStateMap.PATTERN_ELLIPSE, {"softness": 0.6, "compaction": 1.0})
	rain_map.rain = 1.0
	for i in 120:
		rain_map.advance(1.0)
	var rr := read(rain_map, 0)
	var pit := at(rain_map, rr, 0, 0, 3.0, 3.0)
	var far := at(rain_map, rr, 0, 0, 1.0, -1.0)
	print("rain: pit moisture %.2f water %.4f, far moisture %.2f water %.4f" % [pit.g, pit.b, far.g, far.b])
	check(far.g > 0.9, "rain soaks the ground")
	check(far.g > 1.5, "the soil soaks full (moisture %.2f, above 1 = soaked)" % far.g)
	check(pit.b > 0.01 and pit.b > far.b + 0.02, "water collects in the pit (pit %.4f, flat %.4f)" % [pit.b, far.b])
	rain_map.rain = 0.0
	rain_map.dry_rate = 0.05
	for i in 90:
		rain_map.advance(5.0)
	var rr2 := read(rain_map, 0)
	var soaked := at(rain_map, rr2, 0, 0, 1.0, -1.0)
	check(soaked.g > 1.0, "soaked soil stays wet minutes after the rain (moisture %.2f)" % soaked.g)
	check(at(rain_map, rr2, 0, 0, 3.0, 3.0).b > soaked.b, "standing water stays longer in the pit than on flat ground")
	for i in 600:
		rain_map.advance(5.0)
	var rr3 := read(rain_map, 0)
	check(at(rain_map, rr3, 0, 0, 1.0, -1.0).g < 0.2, "the flat ground dries again after an hour")

	# Scrolling: the window follows the target and the cells that enter are empty.
	var scroll := make_map(true)
	await wait_ready(scroll)
	scroll.stamp(Vector3(0.2, 0, 0.2), 0.0, 0.1, 0.1, 0.02)
	var s1 := read(scroll, 0)
	check(at(scroll, s1, 0, 0, 0.2, 0.2).r < -0.01, "print is in the coarse window")
	holders[holders.size() - 1].position = Vector3(30, 0, 0)
	for i in 4:
		await get_tree().process_frame
	var s2 := read(scroll, 0)
	var alias := at(scroll, s2, 0, 0, 0.2 + 1024 * 0.04, 0.2).r
	check(absf(alias) < 1e-6, "cells that enter the window are clear (alias %.6f)" % alias)
	check(scroll.get_level_centre(0).x > 25.0, "window followed the target")

	await snow_tests()
	await sample_tests()

	print("SURFACE STATE TESTS DONE, failures: ", failures)

var saved_bytes := PackedByteArray()
var saved_got := false

func on_bytes(b: PackedByteArray) -> void:
	saved_bytes = b
	saved_got = true

## Asks a map for its saved state and waits for it without blocking: returns the bytes and counts the frames that went by.
func save_bytes(m: SurfaceStateMap) -> Dictionary:
	saved_got = false
	if not m.state_bytes_ready.is_connected(on_bytes):
		m.state_bytes_ready.connect(on_bytes)
	var t0 := Time.get_ticks_usec()
	m.request_state_bytes()
	var call_ms := (Time.get_ticks_usec() - t0) / 1000.0
	var frames := 0
	while not saved_got and frames < 600:
		await get_tree().process_frame
		frames += 1
	m.state_bytes_ready.disconnect(on_bytes)
	return {"bytes": saved_bytes, "call_ms": call_ms, "frames": frames}

func sample_tests() -> void:
	for backend in ["gpu", "cpu"]:
		var gpu: bool = backend == "gpu"
		var tag: String = backend + ": "
		var m := make_map(gpu)
		await wait_ready(m)
		m.step_rate = 1.0
		m.snow_rate = 0.001
		m.temperature = -5.0
		m.snowfall = 1.0
		m.infiltration = 0.0
		m.flow = 0.0
		for i in 50:
			m.advance(1.0)
		m.snowfall = 0.0
		m.stamp(Vector3(1.0, 0, 1.0), 0.0, 0.1, 0.05, 0.02, SurfaceStateMap.PATTERN_ELLIPSE)
		m.flush() # The answer holds what was handed to the device; flush() hands over everything queued.
		var points := PackedVector3Array([Vector3(1.0, 0, 1.0), Vector3(10.0, 0, 10.0), Vector3(500.0, 0, 500.0)])
		check(m.request_samples(points), tag + "a sample request is accepted")
		check(not m.request_samples(points), tag + "a second request while one is out is refused")
		var got: Array = await m.samples_ready
		var d: PackedFloat32Array = got[1]
		check(got[0].size() == 3 and d.size() == 15, tag + "the answer holds five floats per point (%d)" % d.size())
		if d.size() == 15:
			check(d[0] == 1.0 and absf(d[4] - 0.05) < 0.002, tag + "fine window: covered, snow %.4f m (expected 0.05)" % d[4])
			check(d[1] < -0.005, tag + "the print is pressed in: displacement %.4f m" % d[1])
			check(d[5] == 1.0 and absf(d[9] - 0.05) < 0.002, tag + "coarse window only: covered, snow %.4f m" % d[9])
			check(d[10] == 0.0 and d[14] == 0.0, tag + "outside both windows: not covered, zeros")
		check(not m.request_samples(PackedVector3Array()), tag + "no points: refused")
		check(m.request_samples(PackedVector3Array([Vector3(1.0, 0, 1.0)])), tag + "a new request works after the answer")
		var again: Array = await m.samples_ready
		check(again[1].size() == 5, tag + "second answer arrives")

func snow_tests() -> void:
	for backend in ["gpu", "cpu"]:
		var gpu: bool = backend == "gpu"
		var tag: String = backend + ": "
		var m := make_map(gpu)
		await wait_ready(m)
		m.step_rate = 1.0
		m.snow_rate = 0.001 # 1 mm of snow per second at full snowfall.
		m.melt_rate = 0.0001
		m.infiltration = 0.0
		m.evaporation = 0.0
		m.flow = 0.0
		m.recover = 0.0
		# Slow snow: once the snow is 4 cm deep, a step of 0.01 mm is less than half a half-float step and would round
		# away. Work is spread over frames (like a game does) so that no frame queues more than a weak GPU survives.
		var slow := make_map(gpu)
		await wait_ready(slow)
		slow.step_rate = 1.0
		slow.temperature = -5.0
		slow.snowfall = 1.0
		slow.infiltration = 0.0
		slow.snow_rate = 0.001
		for i in 40:
			slow.advance(1.0)
		slow.snow_rate = 0.00001
		for i in 500:
			slow.advance(1.0)
			if i % 50 == 49:
				await get_tree().process_frame
		var sl := read(slow, 0)
		var total := 0.0
		for dx in 10:
			for dz in 10:
				total += at(slow, sl, 0, 0, 1.0 + dx * 0.04, 1.0 + dz * 0.04).a
		check(absf(total / 100.0 - 0.045) < 0.0004, tag + "slow snowfall keeps building in half floats (%.5f m, expected 0.045)" % (total / 100.0))
		# A catch-up that queues a lot of work in one frame is spread over frames, and a read-back still sees all of it.
		var burst := make_map(gpu)
		await wait_ready(burst)
		burst.step_rate = 1.0
		burst.temperature = -5.0
		burst.snowfall = 1.0
		burst.snow_rate = 0.001
		for i in 1000:
			burst.advance(1.0)
		var bi := burst.get_state_image(0, 0) # flush() inside runs the rest in slices
		var burst_depth := at(burst, [bi, bi], 0, 0, 0.5, 0.5).a
		check(absf(burst_depth - 1.0) < 0.02, tag + "a read-back after 1000 queued steps sees all of them (%.4f m of 1.0)" % burst_depth)
		check(burst.get_pending_steps() == 0, tag + "nothing is pending after the read-back")
		# Per frame only a slice is done, and the rest of the catch-up finishes over the next frames.
		var paced := make_map(gpu)
		await wait_ready(paced)
		paced.step_rate = 1.0
		paced.catch_up_steps = 16
		paced.temperature = -5.0
		paced.snowfall = 1.0
		paced.snow_rate = 0.001
		for i in 400:
			paced.advance(1.0)
		var queued := paced.get_pending_steps()
		await get_tree().process_frame
		var remaining := paced.get_pending_steps()
		check(queued > 700 and remaining > 0 and remaining >= queued - 16 * 4, tag + "a frame does only a slice of a 400 step catch-up (%d of %d steps still queued)" % [remaining, queued])
		var frames_needed := 0
		for i in 400:
			if paced.get_pending_steps() == 0:
				break
			await get_tree().process_frame
			frames_needed += 1
		check(paced.get_pending_steps() == 0 and frames_needed > 5, tag + "the catch-up finishes over the next frames (%d frames)" % frames_needed)
		var pi := read(paced, 0)
		check(absf(at(paced, pi, 0, 0, 0.5, 0.5).a - 0.4) < 0.01, tag + "and ends in the right state (%.4f m of 0.4)" % at(paced, pi, 0, 0, 0.5, 0.5).a)
		# A print and a compacted spot before it snows.
		m.stamp(Vector3(2, 0, 2), 0.0, 0.3, 0.3, 0.03, SurfaceStateMap.PATTERN_ELLIPSE, {"softness": 0.6, "compaction": 0.0})
		m.stamp(Vector3(-2, 0, 2), 0.0, 0.3, 0.3, 0.0005, SurfaceStateMap.PATTERN_ELLIPSE, {"softness": 0.6, "compaction": 1.0})
		var s0 := read(m, 0)
		var print_before := absf(at(m, s0, 0, 0, 2.0, 2.0).r)
		# Warm air: snow does not settle.
		m.temperature = 5.0
		m.snowfall = 1.0
		for i in 20:
			m.advance(1.0)
		var w := read(m, 0)
		check(at(m, w, 0, 0, 0.0, -2.0).a < 1e-4, tag + "no snow settles in warm air (got %.5f)" % at(m, w, 0, 0, 0.0, -2.0).a)
		# Cold air: 100 s at 1 mm/s.
		m.temperature = -5.0
		for i in 100:
			m.advance(1.0)
		var c := read(m, 0)
		var depth := at(m, c, 0, 0, 0.0, -2.0).a
		check(absf(depth - 0.1) < 0.004, tag + "snowfall builds up depth (%.4f m after 100 s, expected 0.1)" % depth)
		var print_after := absf(at(m, c, 0, 0, 2.0, 2.0).r)
		check(print_after < 0.25 * print_before, tag + "new snow softens a print in it (%.4f -> %.4f)" % [print_before, print_after])
		var packed := at(m, c, 0, 0, -2.0, 2.0).a
		check(packed < depth - 0.01, tag + "trodden snow takes less new snow (%.4f against %.4f)" % [packed, depth])
		# Melt: 10 degrees melt 1 mm/s, a quarter of it becomes water.
		m.snowfall = 0.0
		m.temperature = 10.0
		for i in 50:
			m.advance(1.0)
		var h := read(m, 0)
		var open_half := at(m, h, 0, 0, 0.0, -2.0).a
		var packed_half := at(m, h, 0, 0, -2.0, 2.0).a
		var melted_open := depth - open_half
		var melted_packed := packed - packed_half
		check(open_half > 0.045 and open_half < 0.055, tag + "melting takes 1 mm per second and degree-tenth (%.4f m left after 50 s)" % open_half)
		check(melted_packed < 0.8 * melted_open and melted_packed > 0.0, tag + "trodden snow melts more slowly (%.4f m melted against %.4f)" % [melted_packed, melted_open])
		for i in 60:
			m.advance(1.0)
		var done := read(m, 0)
		var left := at(m, done, 0, 0, 0.0, -2.0)
		check(left.a < 1e-4, tag + "the snow is gone after 110 s of melt (%.5f)" % left.a)
		check(absf(left.b - 0.025) < 0.003, tag + "melting snow leaves a quarter of its depth as water (%.4f m)" % left.b)
		check(left.g > 0.9, tag + "melt wets the ground (moisture %.2f)" % left.g)

		# Saving: no wait on the main thread, and the state comes back the same.
		m.snowfall = 0.7
		m.temperature = -3.0
		m.rain = 0.0
		for i in 30:
			m.advance(1.0)
		var before := read(m, 0)
		var res = await save_bytes(m)
		var bytes: PackedByteArray = res["bytes"]
		print(tag, "saved %d bytes, request call %.2f ms, %d frames until the bytes arrived" % [bytes.size(), res["call_ms"], res["frames"]])
		check(bytes.size() > 100 and res["call_ms"] < 30.0, tag + "request_state_bytes returns at once (%.2f ms)" % res["call_ms"])
		check(res["frames"] >= 1 or not gpu, tag + "the bytes arrive some frames later without a stall (%d frames)" % res["frames"])
		check(bytes.size() < 2_000_000, tag + "an empty-ish map packs small (%d bytes)" % bytes.size())
		var m2 := make_map(gpu)
		await wait_ready(m2)
		check(m2.restore_state_bytes(bytes) == OK, tag + "restore_state_bytes accepts the bytes")
		var after := read(m2, 0)
		var worst := 0.0
		for pos in [Vector2(2, 2), Vector2(-2, 2), Vector2(0, -2), Vector2(5, 5), Vector2(-7, 3)]:
			for layer in [0, 1]:
				var a := at(m, before, 0, layer, pos.x, pos.y)
				var b := at(m2, after, 0, layer, pos.x, pos.y)
				worst = maxf(worst, maxf(maxf(absf(a.r - b.r), absf(a.g - b.g)), maxf(absf(a.b - b.b), absf(a.a - b.a))))
		check(worst < 1e-3, tag + "restored state equals the saved one (worst %.6f)" % worst)
		check(absf(m2.snowfall - 0.7) < 1e-4 and absf(m2.temperature + 3.0) < 1e-4, tag + "snowfall and temperature come back")
		var bad := bytes.duplicate()
		bad[0] = 0
		seed_no_error_print()
		check(m2.restore_state_bytes(bad) != OK, tag + "wrong bytes are refused")
		check(m2.restore_state_bytes(PackedByteArray()) != OK, tag + "empty bytes are refused")
		var cut := bytes.slice(0, bytes.size() / 2)
		check(m2.restore_state_bytes(cut) != OK, tag + "cut bytes are refused")

	# Recorded events stay short and replay to the same snow.
	var lm := make_map(true, true)
	await wait_ready(lm)
	lm.step_rate = 1.0
	lm.snow_rate = 0.001
	lm.event_lifetime = 100.0
	lm.max_events = 60
	lm.temperature = -5.0
	lm.snowfall = 1.0
	for i in 200:
		lm.advance(1.0)
		if i % 10 == 0:
			lm.stamp(Vector3(float(i) * 0.05 - 5.0, 0, 0), 0.0, 0.1, 0.1, 0.01)
	var raw_count := lm.get_recorded_events().size()
	lm.compact_recorded_events()
	var ev := lm.get_recorded_events()
	var old_stamps := 0
	var stamps := 0
	for e in ev:
		if e["type"] == "stamp":
			stamps += 1
			if float(e["t"]) < 200.0 - 100.0 - 1.0:
				old_stamps += 1
	check(raw_count <= 60 + 15 and raw_count < 200, "frames are merged while recording (%d events for 200 frames and 20 prints)" % raw_count)
	check(old_stamps == 0 and stamps <= 11 and stamps >= 9, "prints older than the lifetime are dropped (%d kept, %d too old)" % [stamps, old_stamps])
	check(ev.size() <= 60, "the list stays under max_events (%d)" % ev.size())
	var lr := make_map(true)
	await wait_ready(lr)
	lr.step_rate = 1.0
	lr.snow_rate = 0.001
	for e in ev:
		lr.apply_event(e)
	var li := read(lm, 0)
	var ri := read(lr, 0)
	var da := at(lm, li, 0, 0, 3.0, 3.0).a
	var db := at(lr, ri, 0, 0, 3.0, 3.0).a
	check(absf(da - db) < 0.004 and da > 0.15, "replaying the compacted list gives the same snow (%.4f against %.4f)" % [da, db])
	# A hard limit: many prints, short list.
	var cap := make_map(true, true)
	await wait_ready(cap)
	cap.max_events = 30
	cap.event_lifetime = 0.0
	for i in 200:
		cap.stamp(Vector3(float(i) * 0.1, 0, 0), 0.0, 0.05, 0.05, 0.01)
		cap.advance(0.1)
	cap.compact_recorded_events()
	check(cap.get_recorded_events().size() <= 30, "max_events caps a long session (%d events)" % cap.get_recorded_events().size())

func seed_no_error_print() -> void:
	pass

const PLANE_SHADER := """
shader_type spatial;
#include "res://surface_state.gdshaderinc"
void fragment() {
	vec3 wp = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	SurfaceState s = sample_surface_state(wp);
	vec3 alb = vec3(0.42, 0.33, 0.24);
	float rough = 0.92;
	apply_surface_state(s, alb, rough);
	ALBEDO = alb;
	ROUGHNESS = rough;
	NORMAL = surface_state_normal(NORMAL, wp, s, VIEW_MATRIX);
}
"""

func picture(out_dir: String) -> void:
	DirAccess.make_dir_recursive_absolute(out_dir)
	SurfaceStateMap.save_shader_include("res://surface_state.gdshaderinc")
	await get_tree().process_frame
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.55, 0.65, 0.8)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.6, 0.7)
	env.ambient_light_energy = 0.6
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-24, 55, 0)
	sun.light_energy = 2.4
	add_child(sun)
	var plane := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(8, 8)
	plane.mesh = pm
	var sh := Shader.new()
	sh.code = PLANE_SHADER
	var mat := ShaderMaterial.new()
	mat.shader = sh
	plane.material_override = mat
	add_child(plane)
	var cam := Camera3D.new()
	cam.fov = 50
	add_child(cam)
	cam.current = true
	get_window().size = Vector2i(900, 560)
	for fine in [512, 0]:
		var m := make_map(true, false, fine)
		await wait_ready(m)
		# Boot prints, a few steps of a walker, and a tyre track with a turn.
		for i in 6:
			var side := 1.0 if i % 2 == 0 else -1.0
			m.stamp(Vector3(-0.6 + i * 0.45, 0, 0.18 * side), 0.1 * side, 0.14, 0.05, 0.012, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.6, "compaction": 0.7})
		m.stamp_line(Vector3(-1.2, 0, -0.6), Vector3(1.6, 0, -0.55), 0.16, 0.02, {"tread_period": 0.04, "tread_depth": 0.5})
		m.stamp_line(Vector3(-1.2, 0, -1.0), Vector3(1.6, 0, -0.95), 0.16, 0.02, {"tread_period": 0.04, "tread_depth": 0.5})
		m.wet(Vector3(0.9, 0, 0.9), 0.35, 1.0)
		m.stamp(Vector3(0.9, 0, 0.9), 0.5, 0.12, 0.05, 0.012, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.6, "mud": 1.0})
		m.flush()
		for i in 4:
			await get_tree().process_frame
		for view in [["wide", Vector3(0.6, 1.1, 1.9), Vector3(0.3, 0, -0.2)], ["near", Vector3(-0.1, 0.45, 0.75), Vector3(0.0, 0, 0.2)]]:
			cam.position = view[1]
			cam.look_at(view[2])
			for i in 4:
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			var img := get_viewport().get_texture().get_image()
			img.save_png(out_dir.path_join("%s_%s.png" % ["fine" if fine > 0 else "coarse", view[0]]))
		m.get_parent().queue_free()
		await get_tree().process_frame
	print("pictures written to ", out_dir)

func shot(cam: Camera3D, path: String) -> Image:
	for i in 4:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	var img := get_viewport().get_texture().get_image()
	img.save_png(path)
	return img

func image_diff(a: Image, b: Image) -> float:
	var worst := 0.0
	for y in range(0, a.get_height(), 3):
		for x in range(0, a.get_width(), 3):
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			worst = maxf(worst, absf(ca.r - cb.r) + absf(ca.g - cb.g) + absf(ca.b - cb.b))
	return worst

## SurfaceWeather together with a SurfaceStateMap: nothing changes without a map, with one the overlay shows the state.
func weather(out_dir: String) -> void:
	DirAccess.make_dir_recursive_absolute(out_dir)
	if not ClassDB.class_exists("SurfaceWeather"):
		check(false, "the weather module is part of this build")
		return
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.55, 0.65, 0.8)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.6, 0.7)
	env.ambient_light_energy = 0.6
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-24, 55, 0)
	sun.light_energy = 2.4
	add_child(sun)
	var level := Node3D.new()
	add_child(level)
	var plane := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(8, 8)
	plane.mesh = pm
	var base := StandardMaterial3D.new()
	base.albedo_color = Color(0.46, 0.4, 0.3)
	base.roughness = 0.9
	plane.material_override = base
	level.add_child(plane)
	var weather_node: Node = ClassDB.instantiate("SurfaceWeather")
	weather_node.set("target", NodePath(".."))
	level.add_child(weather_node)
	var cam := Camera3D.new()
	cam.fov = 50
	add_child(cam)
	cam.current = true
	cam.position = Vector3(-0.1, 0.5, 0.8)
	get_window().size = Vector2i(900, 560)
	await get_tree().process_frame
	cam.look_at(Vector3(0.0, 0, 0.15))
	# 1. No map: dry weather puts nothing on the mesh, wet weather uses the old shader.
	check(plane.material_overlay == null, "no map, dry: no overlay")
	weather_node.set("wetness", 0.6)
	# Still pictures: no animated ripples.
	weather_node.set("ripples", 0.0)
	await get_tree().process_frame
	var ov: ShaderMaterial = plane.material_overlay
	check(ov != null and not ov.shader.code.contains("surface_state"), "no map, wet: the original shader without map code")
	var no_map := await shot(cam, out_dir.path_join("weather_no_map.png"))
	# 2. A map in the scene, but switched off for the weather: the same picture.
	var holder := Node3D.new()
	level.add_child(holder)
	var m := SurfaceStateMap.new()
	m.auto_advance = false
	holder.add_child(m)
	check(await wait_ready(m), "map ready")
	weather_node.set("use_surface_state", false)
	var off := await shot(cam, out_dir.path_join("weather_map_off.png"))
	check(image_diff(no_map, off) < 0.001, "use_surface_state off: identical picture (diff %f)" % image_diff(no_map, off))
	# 3. Reading the map: prints, mud, water.
	weather_node.set("use_surface_state", true)
	await get_tree().process_frame
	ov = plane.material_overlay
	check(ov != null and ov.shader.code.contains("sample_surface_state"), "map in scene: overlay uses the state shader")
	for i in 6:
		var side := 1.0 if i % 2 == 0 else -1.0
		m.stamp(Vector3(-0.5 + i * 0.3, 0, 0.12 * side), 0.1 * side, 0.14, 0.05, 0.012, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.6, "compaction": 0.7})
	m.wet(Vector3(0.6, 0, 0.5), 0.3, 1.0)
	m.stamp(Vector3(0.6, 0, 0.5), 0.5, 0.12, 0.05, 0.012, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.6, "mud": 1.0})
	m.flush()
	var with_map := await shot(cam, out_dir.path_join("weather_prints_wet.png"))
	check(image_diff(no_map, with_map) > 0.15, "prints and mud change the picture (diff %f)" % image_diff(no_map, with_map))
	# 4. Dry weather: the overlay stays because of the map, prints still show.
	weather_node.set("wetness", 0.0)
	await get_tree().process_frame
	check(plane.material_overlay != null, "dry weather with a map: overlay stays")
	await shot(cam, out_dir.path_join("weather_prints_dry.png"))
	# 5. Rain goes into the map.
	weather_node.set("rain", 1.0)
	check(is_equal_approx(m.rain, 1.0), "rain of the weather reaches the map")
	weather_node.set("rain", 0.0)
	check(is_equal_approx(m.rain, 0.0), "rain stops again")
	check(is_equal_approx(m.temperature, 0.0), "a temperature never set on the weather leaves the map's alone")
	m.temperature = -4.0
	weather_node.set("snowfall", 0.5)
	check(is_equal_approx(m.snowfall, 0.5) and is_equal_approx(m.temperature, -4.0), "snowfall of the weather reaches the map, its temperature stays")
	weather_node.set("temperature", 3.0)
	check(is_equal_approx(m.temperature, 3.0), "temperature of the weather reaches the map")
	weather_node.set("snowfall", 0.0)
	weather_node.set("temperature", 0.0)
	m.temperature = 0.0
	check(is_equal_approx(m.snowfall, 0.0), "snowfall stops again")
	# 6. The map leaves: back to the original behaviour.
	holder.queue_free()
	await get_tree().process_frame
	await get_tree().process_frame
	check(plane.material_overlay == null, "map removed, dry: overlay gone again")
	weather_node.set("wetness", 0.6)
	await get_tree().process_frame
	ov = plane.material_overlay
	check(ov != null and not ov.shader.code.contains("surface_state"), "map removed, wet: original shader again")
	var back := await shot(cam, out_dir.path_join("weather_back.png"))
	check(image_diff(no_map, back) < 0.001, "map removed: identical to the first picture (diff %f)" % image_diff(no_map, back))
	print("SURFACE STATE WEATHER TESTS DONE, failures: %d" % failures)

const GROUND_SHADER := """
shader_type spatial;
#include "res://surface_state.gdshaderinc"
uniform sampler2D albedo_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D orm_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D height_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform float tile = 2.0;
void fragment() {
	vec3 wp = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec2 uv = wp.xz / tile;
	vec3 alb = texture(albedo_tex, uv).rgb;
	vec4 orm = texture(orm_tex, uv);
	vec3 nt = texture(normal_tex, uv).xyz * 2.0 - 1.0;
	// Tangent space (OpenGL) to world for ground that faces up: u along +x, image up along -z.
	vec3 nw = normalize(vec3(nt.x, nt.z, -nt.y));
	vec3 base = normalize((VIEW_MATRIX * vec4(nw, 0.0)).xyz);
	SurfaceState s = sample_surface_state(wp);
	float rough = orm.g;
	// The exported height is white = low: hollows are wetter.
	apply_surface_state(s, alb, rough, 1.0 - texture(height_tex, uv).r);
	ALBEDO = alb;
	ROUGHNESS = rough;
	SPECULAR = mix(0.5, 1.0, surface_state_water(s));
	AO = orm.r;
	NORMAL = surface_state_normal(base, wp, s, VIEW_MATRIX);
}
"""

func walk(m: SurfaceStateMap) -> void:
	# A walker (boots, a turn), two tyre tracks that cross, one deep step.
	var pos := Vector3(-1.6, 0, 0.5)
	var heading := 0.1
	for i in 11:
		var side := 1.0 if i % 2 == 0 else -1.0
		var dir := Vector2(cos(heading), sin(heading))
		var perp := Vector2(-dir.y, dir.x)
		var at := Vector2(pos.x, pos.z) + perp * 0.1 * side
		m.stamp(Vector3(at.x, 0, at.y), heading, 0.14, 0.055, 0.018, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.8, "compaction": 0.8})
		pos += Vector3(dir.x, 0, dir.y) * 0.34
		heading += 0.04
	m.stamp_line(Vector3(-2.0, 0, -0.7), Vector3(1.8, 0, -0.45), 0.17, 0.02, {"tread_period": 0.04, "tread_depth": 0.55})
	m.stamp_line(Vector3(-2.0, 0, -1.2), Vector3(1.8, 0, -0.95), 0.17, 0.02, {"tread_period": 0.04, "tread_depth": 0.55})
	m.stamp(Vector3(0.9, 0, 0.9), 0.4, 0.14, 0.05, 0.03, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.7, "compaction": 0.9})

func ground(out_dir: String, tex_dir: String, names: String) -> void:
	DirAccess.make_dir_recursive_absolute(out_dir)
	SurfaceStateMap.save_shader_include("res://surface_state.gdshaderinc")
	await get_tree().process_frame
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var sky_mat := ProceduralSkyMaterial.new()
	sky_mat.sky_top_color = Color(0.32, 0.5, 0.8)
	sky_mat.sky_horizon_color = Color(0.78, 0.84, 0.92)
	sky_mat.ground_horizon_color = Color(0.7, 0.68, 0.62)
	sky_mat.ground_bottom_color = Color(0.45, 0.4, 0.34)
	sky.sky_material = sky_mat
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-24, 55, 0)
	sun.light_energy = 2.2
	add_child(sun)
	var plane := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(10, 10)
	plane.mesh = pm
	add_child(plane)
	var cam := Camera3D.new()
	cam.fov = 50
	add_child(cam)
	cam.current = true
	get_window().size = Vector2i(900, 560)
	for name in names.split(","):
		var mat := ShaderMaterial.new()
		var sh := Shader.new()
		sh.code = GROUND_SHADER
		mat.shader = sh
		for k in ["albedo", "normal", "orm", "height"]:
			var im := Image.load_from_file(tex_dir.path_join("%s_%s.png" % [name, k]))
			im.generate_mipmaps(k == "normal")
			mat.set_shader_parameter(k + "_tex", ImageTexture.create_from_image(im))
		mat.set_shader_parameter("tile", 2.0)
		plane.material_override = mat
		for weather in ["dry", "wet"]:
			var m := make_map(true, false, 512)
			await wait_ready(m)
			if weather == "wet":
				m.wet(Vector3(0, 0, 0), 4.0, 1.0)
			walk(m)
			if weather == "wet":
				m.rain = 0.6
				for i in 45:
					m.advance(1.0)
				m.rain = 0.0
				for i in 30:
					m.advance(1.0)
			m.flush()
			for i in 4:
				await get_tree().process_frame
			for view in [["wide", Vector3(0.8, 1.5, 2.4), Vector3(0.0, 0, 0.0)], ["near", Vector3(-0.85, 0.42, 1.4), Vector3(-0.85, 0, 0.55)]]:
				cam.position = view[1]
				cam.look_at(view[2])
				await shot(cam, out_dir.path_join("%s_%s_%s.png" % [name, weather, view[0]]))
			m.get_parent().queue_free()
			await get_tree().process_frame
	print("ground pictures written to ", out_dir)

## The wind kit's trampled grass shader: grass lies down along a path of prints and a tyre track.
func grass(out_dir: String, wind_dir: String) -> void:
	DirAccess.make_dir_recursive_absolute(out_dir)
	SurfaceStateMap.save_shader_include("res://surface_state.gdshaderinc")
	DirAccess.make_dir_recursive_absolute("user://wk")
	for f in ["wind_global.gdshaderinc", "wind_grass_trampled.gdshader"]:
		var src := FileAccess.get_file_as_string(wind_dir.path_join(f))
		var dst := FileAccess.open("user://wk/" + f, FileAccess.WRITE)
		dst.store_string(src)
		dst.close()
	var gp := {"wind_direction": ["vec3", Vector3(1, 0, 0.2).normalized()], "wind_strength": ["float", 0.4], "wind_time": ["float", 3.0], "wind_turbulence": ["float", 0.3], "wind_gust_wavelength": ["float", 30.0], "wind_gust_speed": ["float", 6.0], "wind_gustiness": ["float", 0.4]}
	for k in gp:
		RenderingServer.global_shader_parameter_add(k, RenderingServer.GLOBAL_VAR_TYPE_VEC3 if gp[k][0] == "vec3" else RenderingServer.GLOBAL_VAR_TYPE_FLOAT, gp[k][1])
	await get_tree().process_frame
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	sky.sky_material = ProceduralSkyMaterial.new()
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35, 55, 0)
	add_child(sun)
	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(14, 14)
	ground.mesh = pm
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.25, 0.2, 0.12)
	ground.material_override = gm
	add_child(ground)
	# A tuft: three crossed blades, root at y = 0, tip at y = 0.6.
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for b in 3:
		var a := b * PI / 3.0
		var d := Vector3(cos(a), 0, sin(a)) * 0.05
		for v in [-d, d, Vector3(0, 0.6, 0)]:
			st.add_vertex(v)
	var tuft := st.commit()
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.mesh = tuft
	mm.instance_count = 14000
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for i in mm.instance_count:
		mm.set_instance_transform(i, Transform3D(Basis(Vector3.UP, rng.randf() * TAU), Vector3(rng.randf_range(-5, 5), 0, rng.randf_range(-5, 5))))
	var mmi := MultiMeshInstance3D.new()
	mmi.multimesh = mm
	var mat := ShaderMaterial.new()
	mat.shader = load("user://wk/wind_grass_trampled.gdshader")
	mmi.material_override = mat
	check(mat.shader.code.length() > 0, "the grass shader loaded")
	add_child(mmi)
	var cam := Camera3D.new()
	cam.fov = 50
	add_child(cam)
	cam.current = true
	get_window().size = Vector2i(900, 560)
	var m := make_map(true, false, 512)
	await wait_ready(m)
	cam.position = Vector3(-5.6, 1.7, -0.9)
	cam.look_at(Vector3(2.0, 0.0, -0.5))
	await shot(cam, out_dir.path_join("grass_untouched.png"))
	m.stamp_line(Vector3(-4.5, 0, -0.5), Vector3(4.5, 0, -0.5), 0.4, 0.02, {"tread_period": 0.04, "tread_depth": 0.5, "flatten": 1.0, "fade": 0.0})
	for i in 14:
		var side := 1.0 if i % 2 == 0 else -1.0
		m.stamp(Vector3(-4.0 + i * 0.6, 0, 0.9 + 0.12 * side), 0.0, 0.14, 0.055, 0.012, SurfaceStateMap.PATTERN_BOOT, {"flatten": 1.0})
	m.flush()
	await shot(cam, out_dir.path_join("grass_trampled.png"))
	cam.position = Vector3(-1.4, 2.6, 1.9)
	cam.look_at(Vector3(-1.4, 0.0, 0.2))
	await shot(cam, out_dir.path_join("grass_top.png"))
	check_stand(m)
	print("grass pictures written to ", out_dir)

func check_stand(m: SurfaceStateMap) -> void:
	var imgs := read(m, 1)
	var on_track := at(m, imgs, 1, 1, 0.0, -0.5)
	var edge := at(m, imgs, 1, 1, 0.0, -0.5 - 0.2).b
	var off := at(m, imgs, 1, 1, 0.0, 1.5).b
	check(on_track.b < 0.3 and off > 0.99, "plant stand: on the track %.2f, beside it %.2f" % [on_track.b, off])
	check(edge > 0.2 and edge < 0.9, "the edge of the lane is half bent (%.2f)" % edge)
	check(absf(on_track.a) < 0.1, "plants lie in the direction of the movement (%.2f rad)" % on_track.a)
	print("SURFACE STATE GRASS TESTS DONE, failures: %d" % failures)


## Snow in the map: a trodden field, more snow on it, then a thaw.
func snow_pictures(out_dir: String) -> void:
	DirAccess.make_dir_recursive_absolute(out_dir)
	if not ClassDB.class_exists("SurfaceWeather"):
		check(false, "the weather module is part of this build")
		return
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.6, 0.68, 0.8)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.6, 0.65, 0.75)
	env.ambient_light_energy = 0.55
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-24, 55, 0)
	sun.light_energy = 1.6
	add_child(sun)
	var level := Node3D.new()
	add_child(level)
	var plane := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(8, 8)
	plane.mesh = pm
	var base := StandardMaterial3D.new()
	base.albedo_color = Color(0.4, 0.33, 0.24)
	base.roughness = 0.9
	plane.material_override = base
	level.add_child(plane)
	var weather_node: Node = ClassDB.instantiate("SurfaceWeather")
	weather_node.set("target", NodePath(".."))
	weather_node.set("ripples", 0.0)
	level.add_child(weather_node)
	var holder := Node3D.new()
	level.add_child(holder)
	var m := SurfaceStateMap.new()
	m.auto_advance = false
	m.step_rate = 1.0
	m.snow_rate = 0.0005
	m.melt_rate = 0.00004
	m.infiltration = 0.0002
	holder.add_child(m)
	check(await wait_ready(m), "map ready")
	var cam := Camera3D.new()
	cam.fov = 50
	add_child(cam)
	cam.current = true
	cam.position = Vector3(-0.2, 1.3, 2.3)
	get_window().size = Vector2i(900, 560)
	await get_tree().process_frame
	cam.look_at(Vector3(0.0, 0, -0.2))
	m.temperature = -4.0
	m.snowfall = 1.0
	for i in 60:
		m.advance(1.0)
	m.snowfall = 0.0
	walk(m)
	m.flush()
	await shot(cam, out_dir.path_join("snow_1_trodden.png"))
	m.snowfall = 1.0
	for i in 20:
		m.advance(1.0)
	m.snowfall = 0.0
	m.flush()
	await shot(cam, out_dir.path_join("snow_2_more_snow.png"))
	m.temperature = 5.0
	for i in 100:
		m.advance(1.0)
	m.flush()
	await shot(cam, out_dir.path_join("snow_3_melting.png"))
	for i in 50:
		m.advance(1.0)
	m.flush()
	await shot(cam, out_dir.path_join("snow_4_thaw.png"))
	var im := read(m, 0)
	print("snow depth in the open %.3f m, in the lane %.3f m after the thaw" % [at(m, im, 0, 0, 2.5, 2.5).a, at(m, im, 0, 0, 0.0, -0.58).a])
	print("SURFACE STATE SNOW PICTURES DONE, failures: ", failures)


# Two pictures of the same scene can differ by a grey level or two between drivers (RADV on an AMD iGPU gives 2/255).
const PICTURE_NOISE := 0.01

func solid_texture(c: Color) -> ImageTexture:
	var img := Image.create_empty(8, 8, false, Image.FORMAT_RGBA8)
	img.fill(c)
	return ImageTexture.create_from_image(img)

## BBTerrain and BBTerrainFoliage with a map: prints, a trampled lane in the grass, wet ground and snow.
func terrain(out_dir: String, showcase := false) -> void:
	DirAccess.make_dir_recursive_absolute(out_dir)
	if not ClassDB.class_exists("BBTerrain") or not ClassDB.class_exists("BBTerrainFoliage"):
		check(false, "the terrain module is part of this build")
		return
	var env := Environment.new()
	if showcase:
		# A real sky: it lights the ground and is what wet ground and water mirror.
		var sky_material := PhysicalSkyMaterial.new()
		sky_material.rayleigh_coefficient = 2.0
		sky_material.mie_coefficient = 0.006
		sky_material.sun_disk_scale = 1.0
		sky_material.energy_multiplier = 1.0
		var sky := Sky.new()
		sky.sky_material = sky_material
		env.background_mode = Environment.BG_SKY
		env.sky = sky
		env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
		env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	else:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(0.6, 0.7, 0.85)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(0.6, 0.65, 0.75)
		env.ambient_light_energy = 0.55
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-32, 80, 0) if showcase else Vector3(-30, 55, 0)
	sun.light_energy = 1.3 if showcase else 1.7
	add_child(sun)
	var data: Object = ClassDB.instantiate("BBTerrainData")
	data.call("create", 129, 0.5, 0.0)
	data.call("fill_splat", 0)
	var ter: Node3D = ClassDB.instantiate("BBTerrain")
	ter.set("data", data)
	ter.position = Vector3(-32, 0, -32)
	ter.call("set_layer_albedo", 0, solid_texture(Color(0.4, 0.33, 0.24)))
	ter.call("set_layer_tile_size", 0, 4.0)
	ter.call("set_layer_roughness", 0, 0.9)
	ter.set("macro_variation", 0.0)
	add_child(ter)
	var fol: Node3D = ClassDB.instantiate("BBTerrainFoliage")
	var blade := QuadMesh.new()
	blade.size = Vector2(0.015, 0.3) if showcase else Vector2(0.04, 0.45)
	blade.center_offset = Vector3(0, 0.15, 0) if showcase else Vector3(0, 0.225, 0)
	fol.set("mesh", blade)
	fol.set("albedo_color", Color(0.25, 0.42, 0.12))
	fol.set("density", 7.0 if showcase else 14.0)
	fol.set("wind_enabled", true)
	fol.set("wind_strength", 0.0)
	fol.set("wind_height", 0.3 if showcase else 0.45)
	fol.set("draw_distance", 14.0)
	fol.set("near_distance", 14.0)
	fol.set("chunk_size", 8.0)
	fol.set("shadow_mode", 0)
	ter.add_child(fol)
	var cam := Camera3D.new()
	cam.fov = 50
	add_child(cam)
	cam.current = true
	cam.position = Vector3(-1.8, 1.3, -3.4) if showcase else Vector3(-1.6, 2.5, -2.6)
	get_window().size = Vector2i(900, 560)
	for i in 8:
		await get_tree().process_frame
	cam.look_at(Vector3(0.7, 0.0, 1.6) if showcase else Vector3(0.3, 0.0, 0.2))
	for i in 12:
		await get_tree().process_frame
	check(int(fol.call("get_instance_count")) > 1000, "the foliage grows (%d plants)" % int(fol.call("get_instance_count")))
	var no_map := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "no_map.png"))
	# A map without events: the picture does not change.
	var holder := Node3D.new()
	add_child(holder)
	var m := SurfaceStateMap.new()
	m.auto_advance = false
	m.step_rate = 1.0
	m.snow_rate = 0.0005
	m.infiltration = 0.0002
	holder.add_child(m)
	check(await wait_ready(m), "map ready")
	for i in 4:
		await get_tree().process_frame
	var empty_map := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "empty_map.png"))
	check(image_diff(no_map, empty_map) < PICTURE_NOISE, "an empty map changes nothing on the terrain and the plants (diff %f)" % image_diff(no_map, empty_map))
	# Prints, a tyre track and a lane through the plants.
	for i in 8:
		var side := 1.0 if i % 2 == 0 else -1.0
		m.stamp(Vector3(-1.2 + i * 0.34, 0, 1.0 + 0.1 * side), 0.0, 0.14, 0.055, 0.018, SurfaceStateMap.PATTERN_BOOT, {"tread_period": 0.02, "tread_depth": 0.8, "compaction": 0.8})
	m.stamp_line(Vector3(-2.0, 0, -0.6), Vector3(2.4, 0, -0.45), 0.17, 0.02, {"tread_period": 0.04, "tread_depth": 0.55})
	m.stamp_line(Vector3(-2.0, 0, 0.0), Vector3(2.4, 0, 0.15), 0.5, 0.01, {"flatten": 1.0, "fade": 0.0, "compaction": 0.3})
	m.flush()
	var prints := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "prints.png"))
	check(image_diff(empty_map, prints) > 0.03, "prints, tracks and the trampled lane change the picture (diff %f)" % image_diff(empty_map, prints))
	# Switched off on both nodes: the picture is the one without a map.
	ter.set("use_surface_state", false)
	fol.set("use_surface_state", false)
	for i in 4:
		await get_tree().process_frame
	var off := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "off.png"))
	check(image_diff(no_map, off) < PICTURE_NOISE, "use_surface_state off on both: the picture without a map (diff %f)" % image_diff(no_map, off))
	# Plants alone: the ground stays plain, only the plants lie down.
	fol.set("use_surface_state", true)
	for i in 4:
		await get_tree().process_frame
	var plants_only := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "plants_only.png"))
	check(image_diff(off, plants_only) > 0.005, "the plants alone lie down in the lane (diff %f)" % image_diff(off, plants_only))
	ter.set("use_surface_state", true)
	for i in 4:
		await get_tree().process_frame
	# Rain: wet ground and water in the prints.
	if showcase:
		# Shallow hollows in the ground: the rain that does not soak in collects in them.
		var pits := [Vector3(0.0, 0, 2.2), Vector3(1.8, 0, 1.4), Vector3(-1.4, 0, 1.0), Vector3(0.6, 0, 3.4), Vector3(2.8, 0, 2.8)]
		for k in pits.size():
			m.stamp(pits[k], 0.6 * k, 0.5 + 0.12 * (k % 3), 0.4 + 0.1 * (k % 2), 0.035, SurfaceStateMap.PATTERN_ELLIPSE, {"fade": 1.0})
		m.flush()
		m.infiltration = 0.0012
	m.rain = 0.6
	for i in (30 if showcase else 45):
		m.advance(1.0)
	m.rain = 0.0
	for i in (25 if showcase else 30):
		m.advance(1.0)
	m.flush()
	var wet := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "wet.png"))
	check(image_diff(prints, wet) > 0.03, "rain wets the terrain (diff %f)" % image_diff(prints, wet))
	# Snow.
	m.temperature = -4.0
	m.snowfall = 1.0
	for i in 80:
		m.advance(1.0)
	m.snowfall = 0.0
	m.flush()
	var snowy := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "snow.png"))
	check(image_diff(wet, snowy) > 0.1, "snow covers the terrain (diff %f)" % image_diff(wet, snowy))
	# The map goes: the terrain is the original again.
	m.get_parent().remove_child(m)
	m.free()
	for i in 6:
		await get_tree().process_frame
	var gone := await shot(cam, out_dir.path_join(("showcase_" if showcase else "terrain_") + "map_gone.png"))
	check(image_diff(no_map, gone) < PICTURE_NOISE, "map removed: the picture without a map (diff %f)" % image_diff(no_map, gone))
	print("SURFACE STATE TERRAIN TESTS DONE, failures: ", failures)
