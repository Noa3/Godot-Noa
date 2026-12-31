extends SceneTree
## Checks of the vowel detector: synthetic voices (a pulse train through formant filters) at several pitches and sample rates must give
## the right vowel, silence, noise, a pure tone and a very quiet voice must give none, a whole sound becomes a vowel file the lip track
## reads, the speaker can find vowels on a worker thread and the command line writes the file.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_vowels.gd
## (run `godot --headless --editor --quit` once before)
## The voices are made up (the formants of Japanese vowels): real voices are rougher; this catches broken code, not a poor ear.

const FORMANTS := {"a": [770.0, 1310.0, 2500.0], "i": [285.0, 2260.0, 3000.0], "u": [340.0, 1370.0, 2300.0], "e": [520.0, 1910.0, 2600.0], "o": [510.0, 900.0, 2400.0],
		"E": [650.0, 1850.0, 2500.0]} # E: the open e of "bed" (only the european profile finds it)

## Average formants of a male European voice as printed in phonetics textbooks (a, i, u, e as in "bed", o): not the ones of the
## detector's own tests, to see that it does not only know them.
const TEXTBOOK := {"a": [730.0, 1090.0, 2440.0], "i": [270.0, 2290.0, 3010.0], "u": [300.0, 870.0, 2240.0], "e": [530.0, 1840.0, 2480.0], "o": [570.0, 840.0, 2410.0]}

var failures := 0
var checks := 0
var dir := ""


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	dir = OS.get_temp_dir().path_join("puppeteer_vowel_test")
	OS.execute("rm", ["-rf", dir])
	DirAccess.make_dir_recursive_absolute(dir)
	test_level()
	test_vowels()
	test_profiles()
	test_rejects()
	test_textbook()
	test_hard_input()
	test_whole_sound()
	test_cli()
	await test_speaker()
	OS.execute("rm", ["-rf", dir])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(1 if failures > 0 else 0)


## A voiced sound: an impulse train at [param f0] through resonators at the formants (peak 0.5) with a little noise.
func voice(vowel: String, f0: float, rate: float, seconds: float, seed_ := 1, peak_level := 0.5, table := FORMANTS) -> PackedFloat32Array:
	var n := int(seconds * rate)
	var out := PackedFloat32Array()
	out.resize(n)
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_
	var freqs: Array = (table[vowel] as Array).duplicate()
	freqs.append(3600.0)
	var bandwidths := [70.0, 90.0, 140.0, 200.0]
	var y1 := [0.0, 0.0, 0.0, 0.0]
	var y2 := [0.0, 0.0, 0.0, 0.0]
	var a1 := []
	var a2 := []
	for k in 4:
		var r := exp(-PI * float(bandwidths[k]) / rate)
		a1.append(2.0 * r * cos(2.0 * PI * float(freqs[k]) / rate))
		a2.append(-r * r)
	var phase := 0.0
	for i in n:
		phase += f0 / rate
		var x := 0.0
		if phase >= 1.0:
			phase -= 1.0
			x = 1.0
		for k in 4:
			var y: float = x + float(a1[k]) * float(y1[k]) + float(a2[k]) * float(y2[k])
			y2[k] = y1[k]
			y1[k] = y
			x = y
		out[i] = x
	var top := 0.0
	for v in out:
		top = maxf(top, absf(v))
	for i in n:
		out[i] = out[i] / top * peak_level + rng.randfn(0.0, 0.003)
	return out


func frames_of(pcm: PackedFloat32Array, rate: float, profile := PuppeteerVowelDetector.JAPANESE) -> Dictionary:
	var d := PuppeteerVowelDetector.new(1.0, profile)
	var need := PuppeteerVowelDetector.window_size(rate)
	var counts := {}
	var pos := need
	while pos <= pcm.size():
		var r := d.analyze(pcm.slice(pos - need, pos), rate)
		counts[r["vowel"]] = int(counts.get(r["vowel"], 0)) + 1
		pos += int(rate / 50.0)
	return counts


func test_level() -> void:
	check(PuppeteerVowelDetector.audio_level(PackedFloat32Array()) == 0.0, "no samples: level 0")
	var quiet := PackedFloat32Array()
	quiet.resize(100)
	quiet.fill(0.005)
	check(PuppeteerVowelDetector.audio_level(quiet) == 0.0, "below the noise gate: level 0")
	var loud := PackedFloat32Array()
	loud.resize(100)
	loud.fill(0.1)
	check(is_equal_approx(PuppeteerVowelDetector.audio_level(loud), (0.1 - 0.008) * 5.0), "level = (rms - 0.008) x 5")
	check(PuppeteerVowelDetector.audio_level(loud, 100.0) == 1.0, "level is at most 1")


func test_vowels() -> void:
	for rate: float in [16000.0, 44100.0, 48000.0]:
		for f0: float in [100.0, 140.0, 200.0, 260.0]:
			for v in "aiueo":
				var counts := frames_of(voice(v, f0, rate, 0.4), rate)
				var total := 0
				for k in counts:
					total += int(counts[k])
				var right := int(counts.get(v, 0))
				check(total > 0 and float(right) / float(total) >= 0.9, "%s at %d Hz, pitch %d: %s" % [v, rate, f0, str(counts)])


func test_profiles() -> void:
	for rate: float in [16000.0, 44100.0]:
		for f0: float in [100.0, 140.0, 200.0, 260.0]:
			var counts := frames_of(voice("E", f0, rate, 0.4), rate, PuppeteerVowelDetector.EUROPEAN)
			var total := 0
			for k in counts:
				total += int(counts[k])
			check(total > 0 and float(counts.get("e", 0)) / float(total) >= 0.9, "european: the open e is found at %d Hz, pitch %d: %s" % [rate, f0, str(counts)])
			# the five vowels are still found with the european profile
			for v in "aiueo":
				var c2 := frames_of(voice(v, f0, rate, 0.4), rate, PuppeteerVowelDetector.EUROPEAN)
				var t2 := 0
				for k in c2:
					t2 += int(c2[k])
				check(t2 > 0 and float(c2.get(v, 0)) / float(t2) >= 0.9, "european: %s at %d Hz, pitch %d: %s" % [v, rate, f0, str(c2)])
	var t := PuppeteerVowelDetector.analyze_pcm(voice("E", 150.0, 22050.0, 0.5), 22050.0, {"profile": "european"})
	var votes := 0
	for row: Array in t["w"]:
		if float(row[3]) > 0.0:
			votes += 1
	check(votes > 15, "analyze_pcm takes the profile option (%d frames of e)" % votes)


func test_rejects() -> void:
	var rate := 44100.0
	var n := int(0.4 * rate)
	var silence := PackedFloat32Array()
	silence.resize(n)
	check(frames_of(silence, rate).get("", 0) > 0 and frames_of(silence, rate).size() == 1, "silence has no vowel")
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var noise := PackedFloat32Array()
	noise.resize(n)
	for i in n:
		noise[i] = rng.randfn(0.0, 0.2)
	var counts := frames_of(noise, rate)
	check(counts.size() == 1 and counts.has(""), "white noise has no vowel: %s" % str(counts))
	var tone := PackedFloat32Array()
	tone.resize(n)
	for i in n:
		tone[i] = 0.4 * sin(2.0 * PI * 440.0 * float(i) / rate)
	counts = frames_of(tone, rate)
	check(counts.size() == 1 and counts.has(""), "a pure tone has no vowel: %s" % str(counts))
	var faint := voice("a", 140.0, rate, 0.4, 1, 0.004)
	counts = frames_of(faint, rate)
	check(counts.size() == 1 and counts.has(""), "a voice below the noise gate has no vowel: %s" % str(counts))
	var d := PuppeteerVowelDetector.new()
	var r := d.analyze(voice("a", 140.0, rate, 0.4).slice(0, 200), rate)
	check(r["vowel"] == "", "a buffer that is too short gives no vowel")
	r = d.analyze(voice("a", 140.0, 4000.0, 0.4), 4000.0)
	check(r["vowel"] == "", "a sample rate under 8 kHz gives no vowel")
	# the same frame twice gives the same answer
	var pcm := voice("o", 150.0, rate, 0.4)
	var need := PuppeteerVowelDetector.window_size(rate)
	var d2 := PuppeteerVowelDetector.new()
	var first := d2.analyze(pcm.slice(0, need), rate)
	d2.reset()
	var second := d2.analyze(pcm.slice(0, need), rate)
	check(first == second, "after reset the same frame gives the same answer")


func test_textbook() -> void:
	var right := 0
	var total := 0
	for f0: float in [110.0, 180.0, 240.0]:
		for v in "aiueo":
			var counts := frames_of(voice(v, f0, 16000.0, 0.5, 1, 0.4, TEXTBOOK), 16000.0, PuppeteerVowelDetector.EUROPEAN)
			for k in counts:
				total += int(counts[k])
			right += int(counts.get(v, 0))
	check(total > 0 and float(right) / float(total) >= 0.75, "voices with textbook formants: %d of %d frames right" % [right, total])


func test_hard_input() -> void:
	var rate := 16000.0
	var need := PuppeteerVowelDetector.window_size(rate)
	var d := PuppeteerVowelDetector.new()
	var bad := voice("a", 140.0, rate, 0.4).slice(0, need)
	bad[100] = NAN
	bad[200] = INF
	var r := d.analyze(bad, rate)
	check(r.has("vowel") and (r["vowel"] == "" or "aiueo".contains(r["vowel"])), "NAN and INF in a frame do not crash it")
	var clipped := voice("o", 140.0, rate, 0.4, 1, 3.0).slice(0, need)
	for i in clipped.size():
		clipped[i] = clampf(clipped[i], -1.0, 1.0)
	r = d.analyze(clipped, rate)
	check(r["vowel"] == "o" or r["vowel"] == "", "a clipped voice is not taken for another vowel (%s)" % r["vowel"])
	check(d.analyze(PackedFloat32Array(), rate)["vowel"] == "" and d.analyze(voice("a", 140.0, rate, 0.4), 0.0)["vowel"] == "" and d.analyze(voice("a", 140.0, rate, 0.4), NAN)["vowel"] == "", "no samples, rate 0 and rate NAN give no vowel")
	# a long sound with a vowel after silence and a pause in the middle comes out in order, and the hold bridges only a short gap
	var out := PackedFloat32Array()
	out.append_array(voice("a", 150.0, rate, 0.3))
	var pause := PackedFloat32Array()
	pause.resize(int(0.04 * rate))
	out.append_array(pause)
	out.append_array(voice("a", 150.0, rate, 0.3, 2))
	var t := PuppeteerVowelDetector.analyze_pcm(out, rate)
	var gaps := 0
	for row: Array in t["w"]:
		if float(row[0]) == 0.0:
			gaps += 1
	check(gaps <= 3, "a short pause inside a vowel is bridged (%d frames without)" % gaps)
	var long_pause := PackedFloat32Array()
	long_pause.append_array(voice("a", 150.0, rate, 0.3))
	var gap := PackedFloat32Array()
	gap.resize(int(0.12 * rate))
	long_pause.append_array(gap)
	long_pause.append_array(voice("a", 150.0, rate, 0.3, 2))
	var short_hold := _empty_rows(PuppeteerVowelDetector.analyze_pcm(long_pause, rate, {"hold": 0.0}))
	var default_hold := _empty_rows(PuppeteerVowelDetector.analyze_pcm(long_pause, rate))
	var old_hold := _empty_rows(PuppeteerVowelDetector.analyze_pcm(long_pause, rate, {"hold": PuppeteerVowelDetector.LEGACY_HOLD}))
	check(short_hold > default_hold and default_hold > old_hold, "the hold option sets how long a vowel is kept (%d, %d, %d frames without)" % [short_hold, default_hold, old_hold])
	check(PuppeteerVowelDetector.analyze_pcm(long_pause, rate, {"hold": NAN}).hash() == PuppeteerVowelDetector.analyze_pcm(long_pause, rate).hash() and PuppeteerVowelDetector.analyze_pcm(long_pause, rate, {"hold": "x"}).hash() == PuppeteerVowelDetector.analyze_pcm(long_pause, rate).hash(), "a hold that is not a number is ignored")
	check(PuppeteerVowelDetector.analyze_pcm(PackedFloat32Array(), rate).is_empty() and PuppeteerVowelDetector.analyze_pcm(out, 4000.0).is_empty(), "no sound or a rate under 8 kHz gives an empty result")
	var odd_fps := PuppeteerVowelDetector.analyze_pcm(out, rate, {"fps": 1.0e9})
	check((odd_fps["w"] as Array).size() <= int(ceil(float(out.size()) / rate * 200.0)) , "an absurd fps is limited")


func _empty_rows(timeline: Dictionary) -> int:
	var n := 0
	for row: Array in timeline["w"]:
		if float(row[0]) + float(row[1]) + float(row[2]) + float(row[3]) + float(row[4]) == 0.0:
			n += 1
	return n


func sequence(rate: float) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	var seed_ := 10
	for v in "aiueo":
		out.append_array(voice(v, 150.0, rate, 0.4, seed_))
		var gap := PackedFloat32Array()
		gap.resize(int(0.15 * rate))
		out.append_array(gap)
		seed_ += 1
	return out


func test_whole_sound() -> void:
	var rate := 22050.0
	var pcm := sequence(rate)
	var t := PuppeteerVowelDetector.analyze_pcm(pcm, rate)
	var frames := (t["w"] as Array).size()
	check(t["version"] == 1 and t["vowels"] == "aiueo" and int(t["rate"]) == 50 and (t["vol"] as Array).size() == frames, "a vowel file in the format of the lip track")
	check(frames == int(ceil(float(pcm.size()) / rate * 50.0)), "one entry per frame (%d)" % frames)
	var right := 0
	var tried := 0
	for k in 5:
		var mid := int((0.2 + 0.55 * float(k)) * 50.0)
		var row: Array = t["w"][mid]
		tried += 1
		if float(row[k]) > 0.0:
			right += 1
		else:
			print("  segment %s: weights %s" % ["aiueo"[k], str(row)])
	check(right == 5, "the middle of each of the five sounds has its vowel (%d of 5)" % right)
	var gap_row: Array = t["w"][25] # 0.51 s: the window holds only the gap
	var gap_total := 0.0
	for x in gap_row:
		gap_total += float(x)
	check(gap_total == 0.0, "the gap between two sounds has no vowel")
	var errors := []
	var track := PuppeteerLipTrack.from_timeline(t, errors)
	check(track != null and errors.is_empty(), "the lip track accepts the file (%s)" % str(errors))
	var from_sound := PuppeteerLipTrack.from_pcm_vowels(pcm, rate)
	check(from_sound != null and from_sound.has_vowels and not from_sound.warnings.is_empty(), "from_pcm_vowels makes a track with vowels and says they are estimated")
	if from_sound != null:
		var open_a := from_sound.sample(0.2)
		var shape_i := from_sound.sample(0.55 + 0.2)
		var shape_u := from_sound.sample(1.1 + 0.2)
		check(open_a.x > shape_i.x + 0.2, "the mouth is wider open for a than for i (%.2f, %.2f)" % [open_a.x, shape_i.x])
		check(shape_i.y > 0.3 and shape_u.y < -0.3, "i is stretched, u is pursed (%.2f, %.2f)" % [shape_i.y, shape_u.y])
		check(shape_u.z > 0.5, "u is round (%.2f)" % shape_u.z)
	var stopped := PuppeteerVowelDetector.analyze_pcm(pcm, rate, {"progress": func(_p: float) -> bool: return true})
	check(stopped.is_empty(), "the progress callable can stop the analysis")
	check(PuppeteerLipTrack.from_pcm_vowels(pcm, rate, {"progress": func(_p: float) -> bool: return true}) == null, "a stopped analysis gives no track")
	var slow := PuppeteerVowelDetector.analyze_pcm(pcm, rate, {"fps": 25})
	check(int(slow["rate"]) == 25 and (slow["w"] as Array).size() == int(ceil(float(pcm.size()) / rate * 25.0)), "fps is respected")


func wav_of(pcm: PackedFloat32Array, rate: int) -> AudioStreamWAV:
	var bytes := PackedByteArray()
	bytes.resize(pcm.size() * 2)
	for i in pcm.size():
		bytes.encode_s16(i * 2, int(clampf(pcm[i], -1.0, 1.0) * 32767.0))
	var s := AudioStreamWAV.new()
	s.format = AudioStreamWAV.FORMAT_16_BITS
	s.mix_rate = rate
	s.stereo = false
	s.data = bytes
	return s


func test_cli() -> void:
	var rate := 22050
	var sound := wav_of(sequence(float(rate)), rate)
	var path := dir.path_join("say.wav")
	sound.save_to_wav(path)
	var out := []
	var all := ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--", "vowels", path]
	var code := OS.execute(OS.get_executable_path(), all, out, true)
	var text := String(out[0]) if not out.is_empty() else ""
	check(code == 0 and text.contains("OK: wrote"), "the vowels command works (%d: %s)" % [code, text.substr(0, 200)])
	var file := dir.path_join("say.vowels.json")
	check(FileAccess.file_exists(file), "the file is written beside the sound")
	var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(file))
	check(parsed is Dictionary and PuppeteerLipTrack.from_timeline(parsed, []) != null, "the lip track reads it")
	all = ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--", "vowels", path, dir.path_join("eu.json"), "--profile", "european", "--fps", "25"]
	out = []
	code = OS.execute(OS.get_executable_path(), all, out, true)
	var eu: Variant = JSON.parse_string(FileAccess.get_file_as_string(dir.path_join("eu.json")))
	check(code == 0 and eu is Dictionary and int(eu["rate"]) == 25, "--profile and --fps are accepted")
	all = ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--", "vowels", path, "--profile", "klingon"]
	out = []
	code = OS.execute(OS.get_executable_path(), all, out, true)
	check(code == 2, "an unknown profile is refused with exit 2")
	all = ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://addons/puppeteer/editor/puppet_cli.gd", "--", "vowels", dir.path_join("nope.wav")]
	out = []
	code = OS.execute(OS.get_executable_path(), all, out, true)
	check(code == 1, "a missing sound is an error with exit 1")


func test_speaker() -> void:
	var rate := 22050
	var holder := Node2D.new()
	root.add_child(holder)
	var speaker := PuppeteerSpeaker.new()
	speaker.detect_vowels = true
	speaker.vowel_profile = "european"
	holder.add_child(speaker)
	await process_frame
	var sound := wav_of(sequence(float(rate)), rate)
	check(speaker.speak(sound), "speak starts")
	check(speaker._track != null and not speaker._track.has_vowels, "at first the mouth follows the loudness")
	var guard := 0
	while speaker._track != null and not speaker._track.has_vowels and guard < 400 and speaker.is_speaking():
		await process_frame
		OS.delay_msec(20)
		guard += 1
	check(speaker._track != null and speaker._track.has_vowels, "the vowels arrive from the worker thread (%d frames)" % guard)
	speaker.stop()
	# a second line stopped at once leaves no task behind
	check(speaker.speak(sound), "a second line starts")
	speaker.stop()
	check(speaker._vowel_task == -1, "stop ends the analysis")
	speaker.detect_vowels = false
	check(speaker.speak(sound) and speaker._vowel_task == -1, "off: no analysis")
	speaker.stop()
	holder.queue_free()
	await process_frame
