extends SceneTree
## Checks of the Thermal Kit without a window and without a phone:
##   godot --headless --path misc/noa/packages/thermal_kit -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.
##
## The Android part is checked with a fake PowerManager (the real calls into Android can only be tried on a phone),
## the Linux part with a fake /sys tree written to a temporary folder, the frame-time part with synthetic frame times.

var failures := 0
var checks := 0
var tmp_root := ""


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame  # let the root finish its setup
	await test_levels()
	await test_simulated_source()
	await test_android_source()
	await test_linux_source()
	await test_load_source()
	await test_rules_and_delays()
	await test_level_hysteresis()
	await test_reactions_resolution_fps()
	await test_game_changes_value_meanwhile()
	await test_two_rules_same_key()
	await test_property_and_group()
	await test_dynamic_resolution()
	await test_quality_cap()
	await test_event_reaction()
	await test_report_and_unavailable()
	await test_profile_resource_roundtrip()
	await test_merge_rules()
	await test_release_on_exit()
	print("%d checks" % checks)
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


# ---------- helpers ----------

func make_governor(profile: ThermalProfile) -> ThermalGovernor:
	var g := ThermalGovernor.new()
	g.profile = profile
	g.log_changes = false
	root.add_child(g)
	g.set_process(false)  # the tests step by hand
	return g


## Runs [param seconds] of whole seconds in one-second steps.
func run_for(g: ThermalGovernor, seconds: int) -> void:
	for i in seconds:
		g.step(1.0)


func rule(level: int, enter: float, exit: float, reactions: Array) -> ThermalRule:
	var r := ThermalRule.new()
	r.min_level = level
	r.enter_delay = enter
	r.exit_delay = exit
	for x in reactions:
		r.reactions.append(x)
	return r


func profile_with(rules: Array) -> ThermalProfile:
	var p := ThermalProfile.new()
	p.level_fall_delay = 5.0
	var list: Array[ThermalSource] = []  # no real sources: only the simulation drives the test
	list.append(ThermalSourceLoad.new())
	p.sources = list
	for r in rules:
		p.rules.append(r)
	return p


class FakePower:
	extends Object
	var status := 0
	var headroom := 0.2
	var calls := 0
	func getCurrentThermalStatus() -> int:
		calls += 1
		return status
	func getThermalHeadroom(_seconds: int) -> float:
		return headroom


# ---------- tests ----------

func test_levels() -> void:
	check(ThermalLevel.from_android_status(0) == 0, "android none -> normal")
	check(ThermalLevel.from_android_status(3) == 3, "android severe -> severe")
	check(ThermalLevel.from_android_status(5) == 4 and ThermalLevel.from_android_status(6) == 4, "android emergency/shutdown -> critical")
	check(ThermalLevel.from_android_status(-1) == 0, "negative status -> normal")
	var th := PackedFloat32Array([70.0, 80.0, 90.0, 100.0])
	check(ThermalLevel.from_temperature(50.0, th) == 0, "50 C normal")
	check(ThermalLevel.from_temperature(70.0, th) == 1, "70 C light (limit counts)")
	check(ThermalLevel.from_temperature(85.0, th) == 2, "85 C moderate")
	check(ThermalLevel.from_temperature(120.0, th) == 4, "120 C critical")
	check(ThermalLevel.from_temperature(NAN, th) == 0, "NaN normal")
	check(ThermalLevel.from_temperature(95.0, PackedFloat32Array([70.0])) == 1, "short thresholds do not crash")
	check(ThermalLevel.name_of(2) == "Moderate" and ThermalLevel.name_of(99) == "Critical", "names")


func test_simulated_source() -> void:
	var s := ThermalSourceSimulated.new()
	check(not s.is_active() and not s.poll().available, "simulation off by default")
	s.set_level(3, 91.5, 0.9)
	var r := s.poll()
	check(r.available and r.level == 3 and r.overrides and not r.real, "set_level reading")
	check(is_equal_approx(r.temperature_c, 91.5) and is_equal_approx(r.headroom, 0.9), "set_level temperature and headroom")
	s.stop()
	check(not s.is_active(), "stop")
	s.ramp_to(4, 10.0)
	check(s.poll().level == 0, "ramp starts at 0")
	s.frame(5.0)
	var mid := s.poll().level
	check(mid >= 1 and mid <= 3, "ramp is in between after half the time (%d)" % mid)
	s.frame(5.0)
	check(s.poll().level == 4 and s.is_active(), "ramp reaches 4 and then holds")
	s.ramp_to(0, 10.0)
	s.frame(10.0)
	check(s.poll().level == 0 and s.poll().available, "ramp down to 0 holds as simulated 0")


func test_android_source() -> void:
	var s := ThermalSourceAndroid.new()
	var r := s.poll()
	check(not r.available and r.note != "", "android source reports why it is unavailable off Android: '%s'" % r.note)
	var fake := FakePower.new()
	s.set_power_manager(fake)
	fake.status = 2
	fake.headroom = 0.75
	r = s.poll()
	check(r.available and r.real and r.level == 2, "android status 2 -> moderate")
	check(is_equal_approx(r.headroom, 0.75), "android headroom read")
	fake.status = 6
	fake.headroom = NAN
	r = s.poll()
	check(r.level == 4 and is_nan(r.headroom), "android shutdown -> critical, NaN headroom ignored")
	fake.headroom = -1.0
	check(is_nan(s.poll().headroom), "negative headroom ignored")
	fake.free()
	# an object without the methods: the source says so instead of crashing
	var s2 := ThermalSourceAndroid.new()
	var plain := Object.new()
	s2.set_power_manager(plain)
	r = s2.poll()
	check(not r.available and r.note.contains("Android 10"), "old Android without thermal status: unavailable with reason")
	plain.free()


func write_file(path: String, text: String) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func test_linux_source() -> void:
	tmp_root = OS.get_cache_dir().path_join("thermal_kit_test_%d" % OS.get_process_id())
	var sys := tmp_root.path_join("sys")
	write_file(sys.path_join("class/thermal/thermal_zone0/type"), "x86_pkg_temp\n")
	write_file(sys.path_join("class/thermal/thermal_zone0/temp"), "83500\n")
	write_file(sys.path_join("class/thermal/thermal_zone1/type"), "acpitz\n")
	write_file(sys.path_join("class/thermal/thermal_zone1/temp"), "99000\n")  # ignored sensor, would be hotter
	write_file(sys.path_join("class/hwmon/hwmon3/name"), "amdgpu\n")
	write_file(sys.path_join("class/hwmon/hwmon3/temp1_input"), "91000\n")
	write_file(sys.path_join("class/hwmon/hwmon3/temp1_label"), "junction\n")
	write_file(sys.path_join("class/hwmon/hwmon4/name"), "nvme\n")
	write_file(sys.path_join("class/hwmon/hwmon4/temp1_input"), "99000\n")  # ignored
	write_file(sys.path_join("class/hwmon/hwmon5/name"), "broken\n")
	write_file(sys.path_join("class/hwmon/hwmon5/temp1_input"), "-273150\n")  # unplugged sensor, skipped
	var linux := OS.get_name() == "Linux"
	if linux:
		# A sensor that is not connected: every read fails (ENODATA / EIO) and the end of the file is never reported.
		# /proc/self/mem does the same for a read at offset 0. The file is linked into the fake tree like a sensor.
		write_file(sys.path_join("class/hwmon/hwmon6/name"), "unplugged\n")
		OS.execute("ln", ["-s", "/proc/self/mem", sys.path_join("class/hwmon/hwmon6/temp1_input")])
	var s := ThermalSourceLinux.new()
	s.sys_root = sys
	s.threaded = false  # the checks below read inside poll(); the threaded source has its own test at the end
	if linux:
		var started := Time.get_ticks_msec()
		check(s._read_text("/proc/self/mem") == "", "a file that fails every read gives an empty text and does not hang")
		check(Time.get_ticks_msec() - started < 2000, "reading a file that never ends is quick")
	# Real files of /proc and /sys report a wrong size (0 or 4096): they must be read line by line.
	if OS.get_name() == "Linux" and FileAccess.file_exists("/proc/self/status"):
		check(s._read_text("/proc/self/status").contains("Name:"), "a file of /proc is read completely")
	var r := s.poll()
	check(r.available and r.real, "linux source reads the fake tree: " + r.note)
	check(is_equal_approx(r.temperature_c, 91.0), "hottest wanted sensor is the gpu at 91 C (got %s)" % r.temperature_c)
	check(r.level == 2, "91 C with default thresholds [80,88,95,100] is moderate (got %d)" % r.level)
	check(str(r.extra.get("hottest_sensor", "")).contains("amdgpu"), "hottest sensor named")
	check(r.extra.get("sensors_read", 0) == 2, "2 sensors counted (ignored and impossible ones skipped), got %s" % r.extra.get("sensors_read"))
	if linux:
		# The unplugged sensor is paused after three failed polls, so it is not asked on every poll.
		s.poll()
		s.poll()
		var dead_pause := 0
		for sensor in s._sensors:
			if str(sensor["name"]).contains("unplugged"):
				dead_pause = int(sensor["retry_at"])
		check(dead_pause > 0, "a sensor that fails three polls in a row is paused")
		check(s.poll().available, "the other sensors keep working next to a failing one")
	# only_names narrows to the cpu
	s.only_names = PackedStringArray(["x86_pkg"])
	s.rescan()
	r = s.poll()
	check(is_equal_approx(r.temperature_c, 83.5) and r.level == 1, "only_names picks the cpu sensor")
	# throttle counters
	s.only_names = PackedStringArray()
	s.rescan()
	write_file(sys.path_join("devices/system/cpu/cpu0/thermal_throttle/core_throttle_count"), "5\n")
	write_file(sys.path_join("devices/system/cpu/cpu1/thermal_throttle/core_throttle_count"), "0\n")
	s.set_clock_msec(1000)
	s.rescan()
	s.poll()  # first poll only remembers the counters
	write_file(sys.path_join("class/hwmon/hwmon3/temp1_input"), "60000\n")
	write_file(sys.path_join("class/thermal/thermal_zone0/temp"), "60000\n")
	r = s.poll()
	check(r.level == 0 and not r.extra["cpu_throttling"], "cool and no new throttle events: normal")
	write_file(sys.path_join("devices/system/cpu/cpu1/thermal_throttle/core_throttle_count"), "2\n")
	s.set_clock_msec(2000)
	r = s.poll()
	check(r.extra["cpu_throttling"] and r.level == ThermalLevel.MODERATE, "a grown throttle counter forces at least moderate")
	s.set_clock_msec(2000 + 20000)
	check(s.poll().level == ThermalLevel.MODERATE, "still held after 20 s")
	s.set_clock_msec(2000 + 31000)
	check(s.poll().level == 0, "released after the hold time")
	# empty or missing tree
	var empty := ThermalSourceLinux.new()
	empty.threaded = false
	empty.sys_root = tmp_root.path_join("does_not_exist")
	var er := empty.poll()
	check(not er.available and er.note.contains("no readable sensors"), "missing /sys is reported: " + er.note)
	# unreadable values
	write_file(sys.path_join("class/hwmon/hwmon3/temp1_input"), "garbage\n")
	write_file(sys.path_join("class/thermal/thermal_zone0/temp"), "\n")
	s.rescan()
	var ur := s.poll()
	check(ur.available and is_nan(ur.temperature_c) or not ur.available, "garbage values do not crash")
	test_linux_threaded()
	_remove_dir(tmp_root)


## The sensors are read by a worker thread: poll() itself must stay far below a millisecond (a real machine needs 5 to
## 60 ms for the files) and still deliver the values of the finished read.
func test_linux_threaded() -> void:
	var sys := tmp_root.path_join("sys_threaded")
	for i in 60:
		write_file(sys.path_join("class/hwmon/hwmon%d/name" % i), "chip%d\n" % i)
		write_file(sys.path_join("class/hwmon/hwmon%d/temp1_input" % i), "%d\n" % (40000 + i * 100))
		write_file(sys.path_join("class/hwmon/hwmon%d/temp1_label" % i), "core\n")
	write_file(sys.path_join("class/hwmon/hwmon7/temp1_input"), "77000\n")  # the hottest of 40.0 ... 45.9 C
	var s := ThermalSourceLinux.new()
	s.sys_root = sys
	s.only_names = PackedStringArray(["chip7", "chip8"])
	s.start(null)
	var got := false
	var begin := Time.get_ticks_msec()
	var first := s.poll()
	check(first.available or first.note != "", "the first poll answers at once, with values or with the reason: " + first.note)
	var times: Array[int] = []
	var last: ThermalReading = first
	for i in 40:
		var t0 := Time.get_ticks_usec()
		last = s.poll()
		times.append(Time.get_ticks_usec() - t0)
		if last.available:
			got = true
		OS.delay_msec(5)
	times.sort()
	check(got and is_equal_approx(last.temperature_c, 77.0), "the threaded source delivers the values of a finished read (%s)" % last.note)
	check(times[times.size() / 2] < 300, "poll() itself takes far less than a millisecond (median %d us, worst %d us)" % [times[times.size() / 2], times[times.size() - 1]])
	s.wait_for_read()
	# The same work done inside the call, for comparison: all 60 sensors, a few files each.
	var sync := ThermalSourceLinux.new()
	sync.sys_root = sys
	sync.threaded = false
	var t1 := Time.get_ticks_usec()
	sync.poll()
	var sync_us := Time.get_ticks_usec() - t1
	print("note: reading 60 fake sensors inside poll(): %d us; threaded poll(), median: %d us" % [sync_us, times[times.size() / 2]])


func _remove_dir(path: String) -> void:
	for d in DirAccess.get_directories_at(path):
		_remove_dir(path.path_join(d))
	for f in DirAccess.get_files_at(path):
		DirAccess.remove_absolute(path.path_join(f))
	DirAccess.remove_absolute(path)


func test_load_source() -> void:
	var s := ThermalSourceLoad.new()
	s.target_fps = 60.0
	s.warmup_seconds = 2.0
	s.window_seconds = 10.0
	s.start(null)
	check(not s.poll().available, "load source warms up first")
	for i in 240:  # 4 s at 60 fps: 2 s warm-up, then 2 s of good frames
		s.frame(1.0 / 60.0)
	var r := s.poll()
	check(r.available and not r.real and r.level == 0, "steady 60 fps: normal, and marked as a guess")
	# now 30 fps for 10 s: all frames slow
	for i in 300:
		s.frame(1.0 / 30.0)
	r = s.poll()
	check(r.level == 4 and not r.real, "all frames slow: critical (share %.2f)" % r.extra["slow_share"])
	# back to 60 fps for 10 s: the window forgets
	for i in 600:
		s.frame(1.0 / 60.0)
	check(s.poll().level == 0, "window forgets old slow frames")
	# 3 of 10 frames slow -> moderate? shares: 0.3 -> light (>= .2, < .4)
	var s2 := ThermalSourceLoad.new()
	s2.target_fps = 60.0
	s2.warmup_seconds = 0.0
	s2.window_seconds = 120.0
	s2.start(null)
	for i in 100:
		s2.frame(1.0 / 20.0 if i % 10 < 3 else 1.0 / 60.0)
	r = s2.poll()
	check(is_equal_approx(r.extra["slow_share"], 0.3) and r.level == 1, "30 percent slow frames is light (got %s, %d)" % [r.extra["slow_share"], r.level])
	# the ring buffer survives more frames than its capacity
	for i in 10000:
		s2.frame(1.0 / 60.0)
	check(s2.poll().available, "ring buffer wraps without trouble")


func test_rules_and_delays() -> void:
	var r_light := rule(1, 5.0, 10.0, [])
	var p := profile_with([r_light])
	var g := make_governor(p)
	var started: Array[int] = [0]
	var ended: Array[int] = [0]
	g.rule_activated.connect(func(_r: ThermalRule) -> void: started[0] += 1)
	g.rule_deactivated.connect(func(_r: ThermalRule) -> void: ended[0] += 1)
	run_for(g, 3)
	check(g.active_rules.is_empty() and g.level == 0, "nothing happens while cool")
	g.simulate(1)
	run_for(g, 4)
	check(g.level == 1, "level follows at once (rise delay 0)")
	check(g.active_rules.is_empty(), "rule waits for its enter delay (4 s of 5 s)")
	run_for(g, 2)
	check(g.active_rules.size() == 1 and started[0] == 1, "rule starts after 5 s")
	# a short dip shorter than the exit delay does not end the rule
	g.simulate(0)
	run_for(g, 8)  # level falls after 5 s, rule exit needs 10 s of the condition being gone
	check(g.level == 0, "level fell after the fall delay")
	g.simulate(1)
	run_for(g, 2)
	check(g.active_rules.size() == 1 and ended[0] == 0, "a short dip does not end the rule")
	g.simulate(0)
	run_for(g, 5 + 11)
	check(g.active_rules.is_empty() and ended[0] == 1, "rule ends after the exit delay")
	# a rule without any limit never starts
	var never := rule(0, 0.0, 0.0, [])
	check(not never.has_condition(), "a rule with all limits at 0 has no condition")
	# temperature and headroom limits with margins
	var rt := ThermalRule.new()
	rt.temperature_above_c = 80.0
	rt.temperature_exit_margin_c = 5.0
	check(not rt.is_met(0, 79.9, NAN, false), "below the temperature limit")
	check(rt.is_met(0, 80.0, NAN, false), "at the temperature limit")
	check(rt.is_met(0, 76.0, NAN, true), "still met inside the exit margin when active")
	check(not rt.is_met(0, 74.0, NAN, true), "ended below the margin")
	check(not rt.is_met(0, NAN, NAN, false), "unknown temperature never triggers")
	var rh := ThermalRule.new()
	rh.headroom_above = 0.8
	check(rh.is_met(0, NAN, 0.85, false) and not rh.is_met(0, NAN, 0.7, true) and rh.is_met(0, NAN, 0.75, true), "headroom limit and margin")
	g.queue_free()
	await process_frame


func test_level_hysteresis() -> void:
	var p := profile_with([])
	p.level_rise_delay = 3.0
	p.level_fall_delay = 8.0
	var g := make_governor(p)
	var changes: Array[int] = []
	g.level_changed.connect(func(l: int, _b: int) -> void: changes.append(l))
	g.simulate(3)
	run_for(g, 2)
	check(g.level == 0, "rise delay holds the level back")
	run_for(g, 2)
	check(g.level == 3, "level rises after the rise delay")
	# a flicker: down for 5 s, up again: the level never fell
	g.simulate(1)
	run_for(g, 5)
	g.simulate(3)
	run_for(g, 3)
	check(g.level == 3 and changes == [3], "a short dip never changes the level (changes: %s)" % [changes])
	g.simulate(1)
	run_for(g, 9)
	check(g.level == 1, "falls after the fall delay")
	g.queue_free()
	await process_frame


func test_reactions_resolution_fps() -> void:
	root.scaling_3d_scale = 1.0
	Engine.max_fps = 0
	var res := ThermalReactionResolution.new()
	res.factor = 0.8
	var fps := ThermalReactionMaxFps.new()
	fps.max_fps = 45
	var p := profile_with([rule(2, 1.0, 2.0, [res, fps])])
	var g := make_governor(p)
	run_for(g, 3)
	check(is_equal_approx(root.scaling_3d_scale, 1.0) and Engine.max_fps == 0, "nothing changes while cool")
	g.simulate(2)
	run_for(g, 3)
	check(g.active_rules.size() == 1, "rule active")
	check(is_equal_approx(root.scaling_3d_scale, 0.8), "resolution scaled to 0.8 (is %f)" % root.scaling_3d_scale)
	check(Engine.max_fps == 45, "frame cap 45 (is %d)" % Engine.max_fps)
	g.simulate(0)
	run_for(g, 5 + 3)
	check(g.active_rules.is_empty(), "rule ended")
	check(is_equal_approx(root.scaling_3d_scale, 1.0) and Engine.max_fps == 0, "values given back (%f, %d)" % [root.scaling_3d_scale, Engine.max_fps])
	# a game cap lower than ours stays, and the minimum scale holds
	Engine.max_fps = 30
	root.scaling_3d_scale = 0.55
	g.simulate(2)
	run_for(g, 3)
	check(Engine.max_fps == 30, "a lower cap of the game stays")
	check(is_equal_approx(root.scaling_3d_scale, 0.5), "minimum scale 0.5 holds (0.55 * 0.8 -> 0.5), is %f" % root.scaling_3d_scale)
	g.simulate(0)
	run_for(g, 10)
	check(Engine.max_fps == 30 and is_equal_approx(root.scaling_3d_scale, 0.55), "restored to the game's own values")
	Engine.max_fps = 0
	root.scaling_3d_scale = 1.0
	g.queue_free()
	await process_frame


func test_game_changes_value_meanwhile() -> void:
	root.scaling_3d_scale = 1.0
	var res := ThermalReactionResolution.new()
	res.factor = 0.8
	var p := profile_with([rule(1, 0.0, 0.0, [res])])
	var g := make_governor(p)
	g.simulate(1)
	run_for(g, 3)
	check(is_equal_approx(root.scaling_3d_scale, 0.8), "applied")
	root.scaling_3d_scale = 0.9  # the player picks 0.9 in the menu
	run_for(g, 2)
	check(is_equal_approx(root.scaling_3d_scale, 0.72), "the new value is the new normal: 0.9 * 0.8 = 0.72 (is %f)" % root.scaling_3d_scale)
	g.simulate(0)
	run_for(g, 10)
	check(is_equal_approx(root.scaling_3d_scale, 0.9), "ends at the player's 0.9, not at the old 1.0 (is %f)" % root.scaling_3d_scale)
	# the game sets a value after the rule ended and before... and a changed value at release time is left alone
	g.simulate(1)
	run_for(g, 3)
	root.scaling_3d_scale = 0.6
	g.release_all()
	check(is_equal_approx(root.scaling_3d_scale, 0.6), "release_all leaves a value the game changed since")
	root.scaling_3d_scale = 1.0
	g.queue_free()
	await process_frame


func test_two_rules_same_key() -> void:
	root.scaling_3d_scale = 1.0
	var a := ThermalReactionResolution.new()
	a.factor = 0.9
	var b := ThermalReactionResolution.new()
	b.factor = 0.7
	var p := profile_with([rule(1, 0.0, 0.0, [a]), rule(3, 0.0, 0.0, [b])])
	var g := make_governor(p)
	g.simulate(1)
	run_for(g, 2)
	check(is_equal_approx(root.scaling_3d_scale, 0.9), "light rule: 0.9 (is %f)" % root.scaling_3d_scale)
	g.simulate(3)
	run_for(g, 2)
	check(is_equal_approx(root.scaling_3d_scale, 0.7), "severe rule wins on the same key: 0.7 (is %f, not 0.63)" % root.scaling_3d_scale)
	g.simulate(1)
	run_for(g, 8)
	check(is_equal_approx(root.scaling_3d_scale, 0.9), "back to the light rule's value after the severe rule ends (is %f)" % root.scaling_3d_scale)
	g.simulate(0)
	run_for(g, 8)
	check(is_equal_approx(root.scaling_3d_scale, 1.0), "all given back (is %f)" % root.scaling_3d_scale)
	g.queue_free()
	await process_frame


func test_property_and_group() -> void:
	var holder := Node.new()
	holder.name = "Holder"
	root.add_child(holder)
	var light := DirectionalLight3D.new()
	light.name = "Sun"
	holder.add_child(light)
	var set_shadow := ThermalReactionProperty.new()
	set_shadow.target = NodePath("/root/Holder/Sun")
	set_shadow.property = "shadow_enabled"
	set_shadow.mode = ThermalReactionProperty.Mode.SET
	set_shadow.value = false
	light.shadow_enabled = true
	# group
	for i in 3:
		var n := GPUParticles3D.new()
		n.amount_ratio = 1.0
		n.add_to_group(&"heavy")
		holder.add_child(n)
	var grp := ThermalReactionGroup.new()
	grp.group = &"heavy"
	grp.property = "amount_ratio"
	grp.mode = ThermalReactionProperty.Mode.SCALE
	grp.value = 0.5
	# a node that does not exist
	var missing := ThermalReactionProperty.new()
	missing.target = NodePath("/root/Nothing")
	missing.property = "visible"
	var p := profile_with([rule(1, 0.0, 0.0, [set_shadow, grp, missing])])
	var g := make_governor(p)
	g.simulate(1)
	run_for(g, 2)
	check(not light.shadow_enabled, "property reaction switched the shadow off")
	var all_half := true
	for n in get_nodes_in_group(&"heavy"):
		all_half = all_half and is_equal_approx(n.amount_ratio, 0.5)
	check(all_half, "group reaction halved all three")
	# a node joining later
	var late := GPUParticles3D.new()
	late.amount_ratio = 0.8
	late.add_to_group(&"heavy")
	holder.add_child(late)
	run_for(g, 2)
	check(is_equal_approx(late.amount_ratio, 0.4), "a node that joins the group later is reduced at the next poll (is %f)" % late.amount_ratio)
	var rep := g.get_report()
	check(rep["problems"].size() == 1, "the missing target is reported as a problem: %s" % [rep["problems"]])
	g.simulate(0)
	run_for(g, 10)
	check(light.shadow_enabled, "shadow back on")
	check(is_equal_approx(late.amount_ratio, 0.8), "the late node got its own value back (is %f)" % late.amount_ratio)
	var all_one := true
	for n in get_nodes_in_group(&"heavy"):
		if n != late:
			all_one = all_one and is_equal_approx(n.amount_ratio, 1.0)
	check(all_one, "the others are back at 1.0")
	# a property of an engine singleton, and the same key as the max fps reaction (they must not fight)
	var single := ThermalReactionProperty.new()
	single.singleton = &"Engine"
	single.property = "max_fps"
	single.mode = ThermalReactionProperty.Mode.LIMIT_MAX
	single.value = 20
	check(single.get_key() == ThermalReactionMaxFps.new().get_key(), "singleton property and the fps reaction share one key")
	Engine.max_fps = 0
	var g3 := make_governor(profile_with([rule(1, 0.0, 0.0, [single])]))
	g3.simulate(1)
	run_for(g3, 2)
	check(Engine.max_fps == 0 or Engine.max_fps == 20, "limit max on unlimited (0) stays 0 for a generic property: is %d" % Engine.max_fps)
	Engine.max_fps = 60
	run_for(g3, 2)
	check(Engine.max_fps == 20, "singleton property reaction limits Engine.max_fps to 20 (is %d)" % Engine.max_fps)
	g3.simulate(0)
	run_for(g3, 10)
	check(Engine.max_fps == 60, "and gives 60 back (is %d)" % Engine.max_fps)
	Engine.max_fps = 0
	var missing_single := ThermalReactionProperty.new()
	missing_single.singleton = &"NoSuchSingleton"
	missing_single.property = "x"
	check(missing_single.problem(root) != "" and missing_single.read(root) == null, "an unknown singleton is a reported problem")
	g3.queue_free()
	# apply_mode arithmetic
	check(ThermalReactionProperty.apply_mode(ThermalReactionProperty.Mode.SCALE, 10, 0.55) == 6 or ThermalReactionProperty.apply_mode(ThermalReactionProperty.Mode.SCALE, 10, 0.55) == 5, "integers are rounded when scaled")
	check(ThermalReactionProperty.apply_mode(ThermalReactionProperty.Mode.LIMIT_MAX, 100, 40) == 40, "limit max")
	check(ThermalReactionProperty.apply_mode(ThermalReactionProperty.Mode.LIMIT_MIN, 10, 40) == 40, "limit min")
	check(ThermalReactionProperty.apply_mode(ThermalReactionProperty.Mode.SCALE, Vector2(2, 4), 0.5) == Vector2(1, 2), "vectors scale")
	check(ThermalReactionProperty.apply_mode(ThermalReactionProperty.Mode.SCALE, "text", 0.5) == "text", "non-numbers stay")
	g.queue_free()
	holder.queue_free()
	await process_frame


func test_quality_cap() -> void:
	var cap := ThermalReactionQualityCap.new()
	cap.max_level = 2
	if not Engine.has_singleton("RenderQuality"):
		check(cap.problem(root) != "" and cap.read(root) == null, "without the module the cap reports it and does nothing")
		print("note: no RenderQuality module in this build, skipping the level tests")
		return
	var rq := Engine.get_singleton("RenderQuality")
	rq.set("level", 4)
	var p := profile_with([rule(3, 0.0, 0.0, [cap])])
	var g := make_governor(p)
	g.simulate(3)
	run_for(g, 2)
	check(int(rq.get("level")) == 2, "ultra capped at medium (is %d)" % int(rq.get("level")))
	g.simulate(0)
	run_for(g, 10)
	check(int(rq.get("level")) == 4, "ultra back (is %d)" % int(rq.get("level")))
	rq.set("level", 1)
	g.simulate(3)
	run_for(g, 2)
	check(int(rq.get("level")) == 1, "a cap never raises a lower level")
	g.simulate(0)
	run_for(g, 10)
	rq.set("level", 0)
	g.simulate(3)
	run_for(g, 2)
	check(int(rq.get("level")) == 0, "Custom stays Custom without apply_when_custom")
	check(g.get_report()["problems"].size() == 1, "and the report says why")
	check(g.get_report()["applied"].is_empty(), "and it is not listed as a change, because nothing changed")
	cap.apply_when_custom = true
	run_for(g, 2)
	check(int(rq.get("level")) == 2, "with apply_when_custom Custom becomes the cap")
	g.simulate(0)
	run_for(g, 10)
	check(int(rq.get("level")) == 0, "and goes back to Custom")
	rq.set("level", 0)
	g.queue_free()
	await process_frame


class FakeDynamicResolution:
	extends Object
	var enabled := false
	var scale_cap := 0.0
	var user_scale := 1.0
	func get_user_scale() -> float:
		return user_scale


func test_dynamic_resolution() -> void:
	# With the real DynamicResolution module the test uses it; without it a fake stands in with the same three members.
	var fake: FakeDynamicResolution = null
	var dr: Object
	if Engine.has_singleton("DynamicResolution"):
		dr = Engine.get_singleton("DynamicResolution")
	else:
		fake = FakeDynamicResolution.new()
		Engine.register_singleton(&"DynamicResolution", fake)
		dr = fake
	var res := ThermalReactionResolution.new()
	res.factor = 0.8
	check(res.get_key() == "viewport::scaling_3d_scale", "dynamic resolution off: the reaction scales the viewport itself")
	root.scaling_3d_scale = 0.9
	dr.set("enabled", true)
	if fake != null:
		fake.user_scale = 0.9
	check(res.get_key() == "DynamicResolution::scale_cap", "dynamic resolution on: the reaction uses its scale cap")
	var user: float = dr.call("get_user_scale")
	var g := make_governor(profile_with([rule(1, 0.0, 0.0, [res])]))
	g.simulate(1)
	run_for(g, 3)
	check(is_equal_approx(float(dr.get("scale_cap")), user * 0.8), "scale_cap = player's scale %.2f x 0.8 (is %f)" % [user, float(dr.get("scale_cap"))])
	if fake != null:
		check(is_equal_approx(root.scaling_3d_scale, 0.9), "the viewport scale is not written by the reaction")
		fake.user_scale = 1.0  # the player picks 1.0 in the menu: the cap follows at the next poll
		run_for(g, 2)
		check(is_equal_approx(fake.scale_cap, 0.8), "the cap follows a changed player scale (is %f)" % fake.scale_cap)
		fake.user_scale = 0.9
		run_for(g, 2)
	# a floor
	res.minimum_scale = 0.8
	res.factor = 0.5
	run_for(g, 2)
	check(is_equal_approx(float(dr.get("scale_cap")), maxf(0.8, user * 0.5) if user >= 0.8 else user), "minimum_scale holds for the cap too (is %f)" % float(dr.get("scale_cap")))
	res.minimum_scale = 0.5
	res.factor = 0.8
	run_for(g, 2)
	# switching the dynamic resolution off while the rule is active: the cap is given back, the viewport is scaled instead
	dr.set("enabled", false)
	run_for(g, 3)
	check(is_equal_approx(float(dr.get("scale_cap")), 0.0), "cap given back when dynamic resolution goes off (is %f)" % float(dr.get("scale_cap")))
	var vp_now: float = root.scaling_3d_scale
	check(is_equal_approx(vp_now, 0.9 * 0.8), "and the viewport takes over: 0.9 x 0.8 (is %f)" % vp_now)
	dr.set("enabled", true)
	run_for(g, 3)  # the viewport is given back; the cap waits until the dynamic resolution has seen the player's scale
	check(is_equal_approx(root.scaling_3d_scale, 0.9), "switched on again: the viewport scale is given back (is %f)" % root.scaling_3d_scale)
	await process_frame  # the dynamic resolution takes the new viewport scale as the player's scale
	await process_frame
	run_for(g, 3)
	check(is_equal_approx(float(dr.call("get_user_scale")), 0.9), "the dynamic resolution knows the player's scale 0.9 (is %f)" % float(dr.call("get_user_scale")))
	check(is_equal_approx(float(dr.get("scale_cap")), 0.9 * 0.8), "and the cap is 0.9 x 0.8 again (is %f)" % float(dr.get("scale_cap")))
	g.simulate(0)
	run_for(g, 10)
	check(is_equal_approx(float(dr.get("scale_cap")), 0.0), "cap back to 0 when the rule ends (is %f)" % float(dr.get("scale_cap")))
	# somebody else's lower cap stays
	dr.set("scale_cap", 0.6)
	g.simulate(1)
	run_for(g, 3)
	check(is_equal_approx(float(dr.get("scale_cap")), 0.6), "a lower cap of another system stays (is %f)" % float(dr.get("scale_cap")))
	g.simulate(0)
	run_for(g, 10)
	check(is_equal_approx(float(dr.get("scale_cap")), 0.6), "and is given back as it was")
	dr.set("scale_cap", 0.0)
	dr.set("enabled", false)
	g.queue_free()
	await process_frame
	if fake != null:
		Engine.unregister_singleton(&"DynamicResolution")
		fake.free()
	root.scaling_3d_scale = 1.0


class CountingReaction:
	extends ThermalReaction
	var applied := 0
	var ticks := 0
	var restored := 0
	func apply(_g: Node) -> void:
		applied += 1
	func tick(_g: Node) -> void:
		ticks += 1
	func restore(_g: Node) -> void:
		restored += 1


func test_event_reaction() -> void:
	var c := CountingReaction.new()
	var p := profile_with([rule(2, 0.0, 0.0, [c])])
	var g := make_governor(p)
	g.simulate(2)
	run_for(g, 4)
	check(c.applied == 1 and c.ticks >= 2, "own reaction: applied once, ticked at every poll (applied %d, ticks %d)" % [c.applied, c.ticks])
	g.simulate(0)
	run_for(g, 10)
	check(c.restored == 1 and c.applied == 1, "own reaction restored once")
	g.queue_free()
	await process_frame


func test_report_and_unavailable() -> void:
	var p := ThermalProfile.new()  # default sources: none of them works in the test (no sensors, not Android... may have Linux ones)
	var g := make_governor(p)
	run_for(g, 3)
	var rep := g.get_report()
	check(rep.has("level") and rep.has("sources") and rep.has("platform"), "report has its parts")
	var text := g.format_report()
	check(text.contains("Thermal Kit on"), "report text")
	print(text)
	check(g.active_rules.is_empty(), "a governor without rules never reacts")
	g.queue_free()
	await process_frame
	# only an unavailable source: the report says so
	var p2 := ThermalProfile.new()
	var only_android: Array[ThermalSource] = [ThermalSourceAndroid.new()]
	p2.sources = only_android
	var g2 := make_governor(p2)
	run_for(g2, 2)
	var rep2 := g2.get_report()
	check(not rep2["has_heat_information"] and not rep2["real_sensor"], "no heat information is stated openly")
	check(g2.format_report().contains("No source reports"), "report text says that no source reports a heat state")
	g2.queue_free()
	await process_frame


func test_profile_resource_roundtrip() -> void:
	var p := ThermalProfile.make_example()
	var list: Array[ThermalSource] = [ThermalSourceAndroid.new(), ThermalSourceLinux.new()]
	p.sources = list
	var path := OS.get_cache_dir().path_join("thermal_profile_%d.tres" % OS.get_process_id())
	var err := ResourceSaver.save(p, path)
	check(err == OK, "profile saves as .tres")
	var back := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE) as ThermalProfile
	check(back != null and back.rules.size() == 3 and back.sources.size() == 2, "profile loads with rules and sources")
	if back != null and back.rules.size() == 3:
		check(back.rules[2].reactions.size() == 3, "severe rule keeps its three reactions")
		var res := back.rules[1].reactions[0] as ThermalReactionResolution
		check(res != null and is_equal_approx(res.factor, 0.8), "reaction values survive")
		check(back.rules[2].reactions[2] is ThermalReactionQualityCap, "reaction types survive")
	DirAccess.remove_absolute(path)


func test_merge_rules() -> void:
	# real source beats the guess; the guess alone stands in; a simulation beats both
	var g := make_governor(ThermalProfile.new())
	var real := ThermalReading.new()
	real.source = "a"
	real.level = 1
	real.temperature_c = 70.0
	var guess := ThermalReading.new()
	guess.source = "frame_time"
	guess.real = false
	guess.level = 3
	var list: Array[ThermalReading] = [real, guess]
	var m := g._merge(list)
	check(m.level == 1 and m.real and m.source == "a", "a real sensor beats the frame-time guess")
	var only_guess: Array[ThermalReading] = [guess]
	m = g._merge(only_guess)
	check(m.available and m.level == 3 and not m.real, "the guess stands in when no real sensor works")
	var down := ThermalReading.unavailable("a", "gone")
	var with_down: Array[ThermalReading] = [down, guess]
	m = g._merge(with_down)
	check(m.level == 3 and not m.real, "an unavailable real source does not block the guess")
	g.profile.frame_time_always = true
	m = g._merge(list)
	check(m.level == 3 and m.source == "frame_time", "frame_time_always lets the higher one win")
	g.profile.frame_time_always = false
	var sim := ThermalReading.new()
	sim.source = "simulated"
	sim.overrides = true
	sim.level = 0
	var with_sim: Array[ThermalReading] = [real, guess, sim]
	m = g._merge(with_sim)
	check(m.level == 0 and m.source == "simulated", "a simulation replaces everything, even with level 0")
	var nothing: Array[ThermalReading] = [down]
	m = g._merge(nothing)
	check(not m.available, "nothing available -> merged reading is unavailable")
	g.queue_free()
	await process_frame


func test_release_on_exit() -> void:
	root.scaling_3d_scale = 1.0
	var res := ThermalReactionResolution.new()
	res.factor = 0.7
	var g := make_governor(profile_with([rule(1, 0.0, 0.0, [res])]))
	g.simulate(1)
	run_for(g, 2)
	check(is_equal_approx(root.scaling_3d_scale, 0.7), "applied before leaving")
	g.free()  # leaves the tree
	check(is_equal_approx(root.scaling_3d_scale, 1.0), "leaving the tree gives the values back (is %f)" % root.scaling_3d_scale)
	# inactive governor releases
	var g2 := make_governor(profile_with([rule(1, 0.0, 0.0, [res])]))
	g2.simulate(1)
	run_for(g2, 2)
	g2.active = false
	g2.step(1.0)
	check(is_equal_approx(root.scaling_3d_scale, 1.0), "active=false gives the values back")
	g2.free()
