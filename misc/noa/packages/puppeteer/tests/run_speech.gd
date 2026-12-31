extends SceneTree
## Checks of speaking figures: the lip track (vowel files, loudness from a sound, close marks, no lag), the cue files, the
## calm idle (bounded, frame-rate independent, rests while held), the figure's voice and idle, and the speaker node.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_speech.gd
## (run `godot --headless --editor --quit` once before so the demo figure is imported)

var failures := 0
var checks := 0


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_validation()
	test_loudness()
	test_vowels()
	test_close_marks()
	test_no_lag()
	test_wav()
	test_timeline_and_stream()
	test_cues()
	test_lip_hard()
	test_idle_hard()
	test_idle()
	await test_figure()
	await test_mouth_width()
	await test_speaker()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(0 if failures == 0 else 1)


# ---------------------------------------------------------------------------------------------------------------
# helpers

## A vowel file of [param blocks] = [[seconds, vowel index or -1 for silence], ...] at 50 frames per second.
func vowel_file(blocks: Array, close_at := []) -> Dictionary:
	var rate := 50.0
	var w := []
	var vol := []
	for b: Array in blocks:
		for i in int(float(b[0]) * rate):
			var f := [0.0, 0.0, 0.0, 0.0, 0.0]
			if int(b[1]) >= 0:
				f[int(b[1])] = 1.0
			w.append(f)
			vol.append(0.0 if int(b[1]) < 0 else 0.9)
	var out := {"version": 1, "rate": rate, "vowels": "aiueo", "w": w, "vol": vol}
	if not close_at.is_empty():
		var c := []
		c.resize(vol.size())
		c.fill(0)
		for m: int in close_at:
			c[m] = 1
		out["close"] = c
	return out


## 16 bit mono samples: [param blocks] = [[seconds, amplitude], ...], a 200 Hz sine.
func pcm_of(blocks: Array, rate := 16000) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	var k := 0
	for b: Array in blocks:
		for i in int(float(b[0]) * rate):
			out.append(float(b[1]) * sin(TAU * 200.0 * float(k) / float(rate)))
			k += 1
	return out


func wav_of(pcm: PackedFloat32Array, rate := 16000, stereo := false, bits16 := true) -> AudioStreamWAV:
	var w := AudioStreamWAV.new()
	w.mix_rate = rate
	w.stereo = stereo
	var bytes := PackedByteArray()
	for v in pcm:
		for c in (2 if stereo else 1):
			if bits16:
				var b := PackedByteArray()
				b.resize(2)
				b.encode_s16(0, int(clampf(v, -1.0, 1.0) * 32767.0))
				bytes.append_array(b)
			else:
				bytes.append(int(clampf(v, -1.0, 1.0) * 127.0) & 0xff)
	w.format = AudioStreamWAV.FORMAT_16_BITS if bits16 else AudioStreamWAV.FORMAT_8_BITS
	w.data = bytes
	return w


# ---------------------------------------------------------------------------------------------------------------

func test_validation() -> void:
	var good := vowel_file([[0.2, 0]])
	check(PuppeteerLipTrack.validate_timeline(good) == "", "a good vowel file is accepted")
	var bad := good.duplicate(true)
	bad["version"] = 2
	check(PuppeteerLipTrack.validate_timeline(bad).contains("version"), "version 2 is refused")
	bad = good.duplicate(true)
	bad["rate"] = 0
	check(PuppeteerLipTrack.validate_timeline(bad).contains("rate"), "rate 0 is refused")
	bad = good.duplicate(true)
	bad["vowels"] = "aeiou"
	check(PuppeteerLipTrack.validate_timeline(bad).contains("vowels"), "another vowel order is refused")
	bad = good.duplicate(true)
	(bad["w"] as Array).pop_back()
	check(PuppeteerLipTrack.validate_timeline(bad).contains("w must"), "weights of another length are refused")
	bad = good.duplicate(true)
	(bad["w"] as Array)[0] = [1, 0, 0]
	check(PuppeteerLipTrack.validate_timeline(bad).contains("w must"), "three weights in a frame are refused")
	bad = good.duplicate(true)
	bad["close"] = [0, 2]
	check(PuppeteerLipTrack.validate_timeline(bad).contains("close"), "close with another length or 2 is refused")
	bad = good.duplicate(true)
	bad["vol"] = []
	check(PuppeteerLipTrack.validate_timeline(bad).contains("vol"), "an empty vol is refused")
	var errors := []
	check(PuppeteerLipTrack.from_json("[1,2]", errors) == null and errors.size() == 1, "JSON that is not an object gives null and a reason")
	errors.clear()
	check(PuppeteerLipTrack.from_json(JSON.stringify(good), errors) != null and errors.is_empty(), "from_json reads a good file")
	check(PuppeteerLipTrack.from_file("res://does/not/exist.json", errors) == null, "a missing file gives null")


func test_loudness() -> void:
	var pcm := pcm_of([[1.0, 0.0], [1.0, 0.5], [1.0, 0.0]])
	var vol := PuppeteerLipTrack.loudness(pcm, 16000.0)
	check(vol.size() == 300, "loudness has 100 values per second (%d)" % vol.size())
	check(vol[50] < 0.01, "silence is 0")
	check(vol[150] > 0.95, "a steady sound is about 1 (%f)" % vol[150])
	check(vol[299] < 0.05, "the sound dies away after it stops (%f)" % vol[299])
	check(vol[101] < vol[100] + 0.001 or vol[101] > 0.3, "the rise takes a frame or two")
	var empty := PuppeteerLipTrack.loudness(PackedFloat32Array(), 16000.0)
	check(empty.is_empty(), "no sound, no loudness")
	var quiet := PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.002]]), 16000.0)
	check(quiet.size() == 100 and quiet[50] > 0.9, "a quiet sound is scaled up to the 95th percentile")


func test_vowels() -> void:
	var t := PuppeteerLipTrack.from_timeline(vowel_file([[0.3, -1], [0.5, 0], [0.5, 1], [0.5, 2], [0.5, 3], [0.5, 4], [0.3, -1]]))
	check(t != null and t.has_vowels, "a vowel track has vowels")
	check(absf(t.duration - 3.1) < 0.02, "duration from the frames (%f)" % t.duration)
	var s := t.sample(0.1)
	check(s.x < 0.01, "the mouth is shut in silence (%f)" % s.x)
	s = t.sample(0.55) # middle of a
	check(s.x > 0.8 and absf(s.y) < 0.1 and s.z < 0.1, "a: wide open, plain (%s)" % str(s))
	s = t.sample(1.05) # middle of i
	check(s.x > 0.2 and s.x < 0.45 and s.y > 0.85 and s.z < 0.1, "i: narrow, stretched (%s)" % str(s))
	s = t.sample(1.55) # u
	check(s.y < -0.85 and s.z > 0.85, "u: pursed and round (%s)" % str(s))
	s = t.sample(2.05) # e
	check(s.x > 0.45 and s.x < 0.65 and s.y > 0.45 and s.y < 0.7, "e: half open, a little stretched (%s)" % str(s))
	s = t.sample(2.55) # o
	check(s.x > 0.7 and s.y < -0.6 and s.z > 0.85, "o: open, round (%s)" % str(s))
	check(t.sample(-1.0) == Vector3.ZERO and t.sample(100.0) == Vector3.ZERO, "outside the sound the mouth is shut")
	var opt := PuppeteerLipTrack.from_timeline(vowel_file([[0.5, 1]]), [], {"vowels": false})
	check(not opt.has_vowels and opt.sample(0.25).x > 0.85 and absf(opt.sample(0.25).y) < 0.05, "vowels:false = loudness only, every sound opens the same mouth")
	var mix := vowel_file([[0.5, 0]])
	for f: Array in mix["w"]:
		f[2] = 0.5 # an a with some u: the contrast makes the a win
	var m := PuppeteerLipTrack.from_timeline(mix).sample(0.25)
	check(m.x > 0.8 and m.y > -0.2, "mixed weights: the stronger vowel wins by contrast (%s)" % str(m))


func test_close_marks() -> void:
	var file := vowel_file([[1.0, 0]], [25]) # mark at 0.5 s, one frame (20 ms)
	var shut := PuppeteerLipTrack.from_timeline(file)
	var open := PuppeteerLipTrack.from_timeline(vowel_file([[1.0, 0]]))
	check(shut.sample(0.5 - 0.02).x < open.sample(0.5 - 0.02).x, "the mouth shuts before the mark")
	check(shut.sample(0.5 - 0.02).x < 0.05, "a mark shuts the mouth at its time (%f)" % shut.sample(0.48).x)
	check(shut.sample(0.1).x > 0.8 and shut.sample(0.9).x > 0.8, "and it opens again after it")


func test_no_lag() -> void:
	# one burst of loudness 0.4 s .. 0.6 s: the mouth must be widest in the middle of it, minus the lead
	var file := vowel_file([[0.4, -1], [0.2, 0], [0.4, -1]])
	var t := PuppeteerLipTrack.from_timeline(file, [], {"lead": 0.0})
	var best_t := _centroid(t)
	check(absf(best_t - 0.5) < 0.02, "smoothing is centered: the opening is centered on the sound (%f)" % best_t)
	var lead := PuppeteerLipTrack.from_timeline(file, [], {"lead": 0.05})
	best_t = _centroid(lead)
	check(absf(best_t - 0.45) < 0.02, "a lead of 50 ms moves it 50 ms earlier (%f)" % best_t)


func _centroid(t: PuppeteerLipTrack) -> float:
	var sum := 0.0
	var moment := 0.0
	for i in 400:
		var v := t.sample(float(i) * 0.005).x
		sum += v
		moment += v * float(i) * 0.005
	return moment / sum


func test_wav() -> void:
	var pcm := pcm_of([[0.5, 0.0], [0.5, 0.6], [0.5, 0.0]])
	var errors := []
	var t := PuppeteerLipTrack.from_stream(wav_of(pcm), errors)
	check(t != null and not t.has_vowels, "a 16 bit WAV makes a loudness track")
	check(absf(t.duration - 1.5) < 0.02, "its duration (%f)" % t.duration)
	check(t.sample(0.2).x < 0.05 and t.sample(0.75).x > 0.85, "shut in silence, open in the sound (%f, %f)" % [t.sample(0.2).x, t.sample(0.75).x])
	var stereo := PuppeteerLipTrack.from_stream(wav_of(pcm, 16000, true), errors)
	check(stereo != null and absf(stereo.duration - 1.5) < 0.02 and stereo.sample(0.75).x > 0.85, "stereo works")
	var eight := PuppeteerLipTrack.from_stream(wav_of(pcm, 16000, false, false), errors)
	check(eight != null and eight.sample(0.75).x > 0.85 and eight.sample(0.2).x < 0.05, "8 bit works")
	var rated := PuppeteerLipTrack.from_stream(wav_of(pcm_of([[1.0, 0.5]], 44100), 44100), errors)
	check(rated != null and absf(rated.duration - 1.0) < 0.02, "another sample rate keeps the length")
	var adpcm := wav_of(pcm)
	adpcm.format = AudioStreamWAV.FORMAT_IMA_ADPCM
	errors.clear()
	check(PuppeteerLipTrack.from_stream(adpcm, errors) == null and errors.size() == 1, "a compressed WAV gives null and a reason")
	errors.clear()
	check(PuppeteerLipTrack.from_stream(AudioStreamGenerator.new(), errors) == null and errors.size() == 1, "another stream gives null and a reason")


func test_timeline_and_stream() -> void:
	var pcm := pcm_of([[0.4, 0.0], [0.4, 0.6], [0.4, 0.0]])
	var sound := wav_of(pcm)
	var file := vowel_file([[0.4, -1], [0.4, 1], [0.4, -1]])
	file.erase("vol") # a file with weights only: the loudness comes from the sound
	var t := PuppeteerLipTrack.from_timeline_and_stream(file, sound)
	check(t != null and t.has_vowels and t.warnings.is_empty(), "weights without vol: loudness from the sound (%s)" % str(t.warnings if t != null else ""))
	check(t.sample(0.6).y > 0.85 and t.sample(0.2).x < 0.05, "and the vowel shows where the sound is")
	var broken := vowel_file([[0.4, 0]])
	broken["rate"] = -3
	var f := PuppeteerLipTrack.from_timeline_and_stream(broken, sound)
	check(f != null and not f.has_vowels and f.warnings.size() == 1 and f.warnings[0].contains("loudness only"), "a broken file falls back to the loudness, with a warning")
	var none := PuppeteerLipTrack.from_timeline_and_stream(null, sound)
	check(none != null and not none.has_vowels and none.warnings.size() == 1, "no file falls back to the loudness")
	var long := PuppeteerLipTrack.from_timeline_and_stream(vowel_file([[3.0, 0]]), sound)
	check(long != null and long.has_vowels and long.warnings.size() == 1 and long.warnings[0].contains("longer"), "a much longer file warns")
	check(PuppeteerLipTrack.from_timeline_and_stream(null, null) == null, "no file and no sound: null")


func test_cues() -> void:
	var known_e := PackedStringArray(["smile", "sad"])
	var known_m := PackedStringArray(["nod"])
	var input := [
		{"t": 2.0, "expression": "sad"},
		{"t": 0.5, "expression": "smile", "motion": "nod"},
		{"t": 1.0, "expression": "neutral"},
		{"t": 3.0, "expression": "angry"},
		{"t": 3.5, "motion": "dance"},
		{"t": -1.0, "expression": "smile"},
		{"expression": "smile"},
		{"t": 4.0},
		"junk",
		{"t": 5.0, "expression": 7},
		{"t": 6.0, "expression": "angry", "motion": "nod"},
	]
	var c := PuppeteerSpeechCues.parse(input, known_e, known_m)
	check(c.expressions.size() == 3, "three expression cues are kept (%d)" % c.expressions.size())
	check(float((c.expressions[0] as Dictionary)["t"]) == 0.5 and float((c.expressions[2] as Dictionary)["t"]) == 2.0, "they are sorted by time")
	check(c.motions.size() == 2 and float((c.motions[0] as Dictionary)["t"]) == 0.5, "two motion cues, from entries with both parts too (%d)" % c.motions.size())
	check(c.warnings.size() == 8, "every bad entry or part gives one warning (%d: %s)" % [c.warnings.size(), str(c.warnings)])
	check(c.expression_at(0.0) == "" and c.expression_at(0.6) == "smile" and c.expression_at(1.5) == "" and c.expression_at(9.0) == "sad", "expression_at follows the cues, neutral takes it away")
	var open := PuppeteerSpeechCues.parse([{"t": 1.0, "expression": "whatever"}])
	check(open.expressions.size() == 1 and open.warnings.is_empty(), "without a list of known names nothing is checked")
	var notlist := PuppeteerSpeechCues.parse({"t": 1})
	check(notlist.expressions.is_empty() and notlist.warnings.size() == 1, "not a list: ignored with a warning")
	check(PuppeteerSpeechCues.from_file("res://nope.json").warnings.size() == 1, "a missing cue file warns")
	test_cues_hard()


func test_cues_hard() -> void:
	# cues at the same time keep the order of the file, the last one counts
	var ties := PuppeteerSpeechCues.parse([{"t": 1.0, "expression": "a"}, {"t": 1.0, "expression": "b"}, {"t": 0.0, "expression": "c"}])
	check(ties.expression_at(1.0) == "b" and ties.expression_at(0.5) == "c" and ties.expression_at(-3.0) == "", "ties keep the file order; before the first cue there is none")
	# null takes the expression away, a number as time may be an int, NAN and INF are refused
	var odd := PuppeteerSpeechCues.parse([{"t": 1, "expression": "a"}, {"t": 2, "expression": null}, {"t": NAN, "expression": "x"}, {"t": INF, "motion": "x"}, {"t": "1", "motion": "x"}, {"t": 3, "motion": ""}, {"t": 4, "motion": null}])
	check(odd.expression_at(1.5) == "a" and odd.expression_at(2.5) == "" and odd.motions.is_empty() and odd.warnings.size() == 5, "null is neutral; NAN, INF, a text as time and empty motion names are dropped (%s)" % str(odd.warnings))
	# a list of known names can be a PackedStringArray, an Array or a Dictionary
	var names := PuppeteerSpeechCues.parse([{"t": 0, "expression": "a"}, {"t": 0, "motion": "m"}], ["a"], {"m": 1})
	check(names.warnings.is_empty() and names.expressions.size() == 1 and names.motions.size() == 1, "known names as an Array and as a Dictionary")
	var wrong := PuppeteerSpeechCues.parse([{"t": 0, "expression": "a"}], 5, 5)
	check(wrong.expressions.is_empty() and wrong.warnings.size() == 1, "known names of an odd type accept nothing")
	# very long lists are cut with one warning, and a thousand cues still sort and search
	var many := []
	for i in 30000:
		many.append({"t": float(30000 - i), "expression": "e%d" % i})
	var cut := PuppeteerSpeechCues.parse(many)
	check(cut.expressions.size() == PuppeteerSpeechCues.MAX_ENTRIES and cut.warnings.size() == 1, "a list over the limit is cut")
	check(float((cut.expressions[0] as Dictionary)["t"]) <= float((cut.expressions[1] as Dictionary)["t"]), "and sorted")
	# files: bad JSON and a file over the limit
	var path := "user://_cues_test.json"
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string("[{\"t\": 1,")
	f.close()
	var broken := PuppeteerSpeechCues.from_file(path)
	check(broken.expressions.is_empty() and broken.warnings.size() == 1, "a file that is not JSON warns once")
	f = FileAccess.open(path, FileAccess.WRITE)
	f.store_string("[{\"t\": 1, \"expression\": \"a\"}]")
	f.close()
	check(PuppeteerSpeechCues.from_file(path).expression_at(2.0) == "a", "a good file is read")
	f = FileAccess.open(path, FileAccess.WRITE)
	f.store_buffer(PackedByteArray([32]).duplicate())
	f.seek(PuppeteerSpeechCues.MAX_FILE_BYTES + 1)
	f.store_8(32)
	f.close()
	check(PuppeteerSpeechCues.from_file(path).warnings.size() == 1, "a file over the size limit is ignored")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))


func test_lip_hard() -> void:
	# a sound with NAN and INF in it, or only silence, or a single sample
	var bad := pcm_of([[0.5, 0.5]])
	bad[100] = NAN
	bad[200] = INF
	var vol := PuppeteerLipTrack.loudness(bad, 16000.0)
	var finite := true
	for v in vol:
		finite = finite and is_finite(v) and v >= 0.0 and v <= 1.0
	check(vol.size() == 50 and finite, "NAN and INF in the sound leave a sane loudness")
	check(PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.0]]), 16000.0).size() == 100 and PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.0]]), 16000.0)[50] == 0.0, "only silence gives zeros")
	check(PuppeteerLipTrack.loudness(PackedFloat32Array([0.5]), 16000.0).size() == 1, "one sample is one value")
	check(PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.5]]), 0.0).is_empty() and PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.5]]), NAN).is_empty(), "a rate that is no rate gives nothing")
	# the same speech at another volume gives the same loudness
	var quiet := PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.05]]), 16000.0)
	var loud := PuppeteerLipTrack.loudness(pcm_of([[1.0, 0.9]]), 16000.0)
	check(absf(quiet[50] - loud[50]) < 0.02, "loudness does not depend on the volume of the recording")
	# a very fast or very long vowel file is refused, odd weights are tolerated
	var fast := vowel_file([[0.2, 0]])
	fast["rate"] = 1.0e9
	check(PuppeteerLipTrack.validate_timeline(fast).contains("rate"), "an absurd rate is refused")
	var odd := vowel_file([[0.5, 0]])
	(odd["w"] as Array)[3] = [-5.0, 1.0e9, 0.0, 0.0, 0.0]
	var t := PuppeteerLipTrack.from_timeline(odd)
	var m := t.sample(0.3)
	check(t != null and is_finite(m.x) and m.x >= 0.0 and m.x <= 1.0 and absf(m.y) <= 1.0 and m.z >= 0.0 and m.z <= 1.0, "negative and huge weights keep the mouth in range")
	check(t.sample(NAN) == Vector3.ZERO, "NAN time: shut mouth")
	# no smoothing: the mouth follows the file step by step, and a negative window counts as none
	var hard := PuppeteerLipTrack.from_timeline(vowel_file([[0.4, -1], [0.4, 0], [0.4, -1]]), [], {"smooth": -1.0, "lead": 0.0})
	check(hard.sample(0.37).x < 0.01 and hard.sample(0.43).x > 0.8 and hard.sample(0.43).x - hard.sample(0.37).x > 0.7, "smooth 0 gives sharp edges")
	# a vowel file keeps its length while the loudness fades out after a sound (the fade is undone)
	var fading := vowel_file([[0.4, 0], [0.4, -1]])
	var vols: Array = fading["vol"]
	for i in range(20, 40):
		vols[i] = 0.9 * pow(0.78, i - 19)
	var faded := PuppeteerLipTrack.from_timeline(fading, [], {"lead": 0.0})
	check(faded.sample(0.6).x < 0.05, "the tail of a fading loudness does not hold the mouth open (%f)" % faded.sample(0.6).x)
	# a WAV that stops in the middle of a sample frame, and one with no data
	var cut := wav_of(pcm_of([[0.2, 0.5]]), 16000, true)
	cut.data = cut.data.slice(0, cut.data.size() - 1)
	var errors := []
	check(PuppeteerLipTrack.decode_wav(cut, errors).size() == 3199, "a cut-off last frame is dropped")
	var none := AudioStreamWAV.new()
	errors.clear()
	check(PuppeteerLipTrack.decode_wav(none, errors).is_empty() and errors.size() == 1, "a WAV without samples says so")
	# a vowel file that is far too short for the sound warns
	var sound := wav_of(pcm_of([[3.0, 0.5]]))
	var short := PuppeteerLipTrack.from_timeline_and_stream(vowel_file([[0.5, 0]]), sound)
	check(short != null and short.warnings.size() == 1 and short.warnings[0].contains("shorter"), "a much shorter file warns")


func test_idle_hard() -> void:
	# a step starts on time whatever the frame rate: 30 and 144 fps agree closely
	var worst := 0.0
	var a := PuppeteerCalmIdle.new(99)
	var b := PuppeteerCalmIdle.new(99)
	for k in 600: # every sixth of a second both have run the same time
		for i in 5:
			a.step(1.0 / 30.0)
		for i in 24:
			b.step(1.0 / 144.0)
		worst = maxf(worst, maxf(absf(a.gaze_x - b.gaze_x), absf(a.head_z - b.head_z)))
	check(worst < 0.02, "30 and 144 fps agree at the same moments (%f)" % worst)
	# nothing moves while it is at rest, something moves while an action plays, and bad frame times are ignored
	var idle := PuppeteerCalmIdle.new(3)
	idle.step(NAN)
	idle.step(-1.0)
	idle.step(INF)
	check(idle.is_at_rest() and idle.gaze_x == 0.0, "bad frame times change nothing")
	var seen_motion := false
	var seen_rest_after := false
	for i in 3000:
		idle.step(0.02)
		if not idle.is_at_rest():
			seen_motion = true
		elif seen_motion:
			seen_rest_after = true
	check(seen_motion and seen_rest_after, "it moves and comes to rest again")
	# without gestures the nod axis never moves
	var plain := PuppeteerCalmIdle.new(11)
	plain.gestures = false
	var nod := 0.0
	var turn := 0.0
	for i in 6000:
		plain.step(0.02)
		nod = maxf(nod, absf(plain.head_y))
		turn = maxf(turn, absf(plain.head_x))
	check(nod == 0.0 and turn > 0.05, "no gestures: glances only (nod %f, turn %f)" % [nod, turn])
	# with gestures all three kinds turn up over a long time
	var full := PuppeteerCalmIdle.new(11)
	var tilt_seen := false
	var nod_seen := false
	for i in 30000:
		full.step(0.02)
		nod_seen = nod_seen or absf(full.head_y) > 0.1
		tilt_seen = tilt_seen or absf(full.head_z) > 0.2
	check(nod_seen and tilt_seen, "gestures happen between the glances")
	# a half amount stays within half
	var half := PuppeteerCalmIdle.new(11)
	half.amount = 0.5
	var biggest := 0.0
	for i in 6000:
		half.step(0.02)
		biggest = maxf(biggest, maxf(absf(half.gaze_x), absf(half.head_x)))
	check(biggest <= 0.5, "amount 0.5 keeps the values within 0.5 (%f)" % biggest)
	# swapped ranges and zero ranges do not hang
	var odd := PuppeteerCalmIdle.new(2)
	odd.rest = Vector2(0.0, 0.0)
	odd.hold = Vector2(5.0, 1.0)
	for i in 3000:
		odd.step(0.02)
	check(is_finite(odd.gaze_x), "swapped and empty ranges are fine")


func test_idle() -> void:
	var curves := {}
	for fps in [30, 60, 144]:
		var idle := PuppeteerCalmIdle.new(12345)
		var series := []
		var dt := 1.0 / float(fps)
		var biggest := 0.0
		var nan := false
		var gaze_first := -1.0
		var head_first := -1.0
		for i in int(120.0 * float(fps)):
			idle.step(dt)
			var t := float(i + 1) * dt
			for v in [idle.gaze_x, idle.gaze_y, idle.head_x, idle.head_y, idle.head_z]:
				biggest = maxf(biggest, absf(v))
				nan = nan or is_nan(v)
			if gaze_first < 0.0 and absf(idle.gaze_x) > 0.1:
				gaze_first = t
			if head_first < 0.0 and absf(idle.head_x) > 0.04:
				head_first = t
			if i % fps == 0:
				series.append(idle.gaze_x)
		curves[fps] = series
		check(not nan, "no NaN at %d fps" % fps)
		check(biggest <= 1.0 and biggest > 0.3, "values stay within -1..1 and the idle does move (%f) at %d fps" % [biggest, fps])
		if gaze_first > 0.0 and head_first > 0.0:
			check(gaze_first <= head_first, "the eyes lead, the head follows (%f / %f) at %d fps" % [gaze_first, head_first, fps])
	var worst := 0.0
	for i in mini((curves[30] as Array).size(), (curves[144] as Array).size()):
		worst = maxf(worst, absf(float(curves[30][i]) - float(curves[144][i])))
	check(worst < 0.3, "30 and 144 fps give the same motion (worst %f)" % worst)
	var a := PuppeteerCalmIdle.new(7)
	var b := PuppeteerCalmIdle.new(7)
	var same := true
	for i in 3000:
		a.step(0.02)
		b.step(0.02)
		same = same and a.gaze_x == b.gaze_x and a.head_z == b.head_z
	check(same, "the same seed gives the same idle")
	# a long frame does not blow up
	var idle := PuppeteerCalmIdle.new(5)
	for i in 400:
		idle.step(0.016)
	idle.step(5.0)
	idle.step(1000.0)
	check(absf(idle.gaze_x) <= 1.0 and absf(idle.head_x) <= 1.0 and not is_nan(idle.head_z), "a very long frame stays in range")
	# held: back to the center and no new action
	idle = PuppeteerCalmIdle.new(5)
	for i in 1200:
		idle.step(0.02)
	for i in 400:
		idle.step(0.02, true)
	var moved := absf(idle.gaze_x) + absf(idle.gaze_y) + absf(idle.head_x) + absf(idle.head_y) + absf(idle.head_z)
	check(moved < 0.01 and idle.is_at_rest(), "held: everything returns to the center (%f)" % moved)
	for i in 50: # RESUME is 1.5 s: nothing starts in the first second after letting go
		idle.step(0.02)
	check(idle.is_at_rest(), "after letting go the idle waits first")
	var small := PuppeteerCalmIdle.new(5)
	small.amount = 0.0
	for i in 2000:
		small.step(0.02)
	check(small.gaze_x == 0.0 and small.head_x == 0.0, "amount 0 = no movement")


func pomi_figure() -> PuppeteerFigure:
	var f := PuppeteerFigure.new()
	var errors := []
	f.data = PuppeteerFigureData.from_file("res://addons/puppeteer/demo/pomi.puppet", errors)
	f.look_at_mouse = false
	f.auto_blink = false
	f.auto_breath = false
	return f


func run_frames(f: PuppeteerFigure, n: int, dt := 1.0 / 60.0) -> void:
	for i in n:
		f._process(dt)


func test_mouth_width() -> void:
	var doc := PuppeteerDocument.load_file("res://addons/puppeteer/demo/pomi.puppet")
	doc.add_parameter("mouth_wide", "Mouth width", "Mouth", -1.0, 1.0, 0.0)
	doc.document["standard"]["mouth_width"] = "mouth_wide"
	var f := PuppeteerFigure.new()
	f.data = doc.make_figure_data()
	f.look_at_mouse = false
	f.auto_blink = false
	f.auto_breath = false
	var holder := Node2D.new()
	root.add_child(holder)
	holder.add_child(f)
	await process_frame
	f.set_voice(0.3, 1.0, 0.0)
	run_frames(f, 2)
	check(is_equal_approx(f.get_parameter("mouth_wide"), 1.0), "a wide vowel drives the standard mouth_width slider")
	f.set_voice(0.3, -0.5, 0.0)
	run_frames(f, 2)
	check(is_equal_approx(f.get_parameter("mouth_wide"), -0.5), "a pursed one the other way")
	f.clear_voice()
	check(is_equal_approx(f.get_parameter("mouth_wide"), 0.0), "clear_voice gives the width back")
	holder.queue_free()


func test_figure() -> void:
	var holder := Node2D.new()
	root.add_child(holder)
	var plain := pomi_figure()
	holder.add_child(plain)
	await process_frame
	check(plain.get_backend() != null, "the demo figure builds")
	var before := plain.get_parameter("head_angle_x")
	run_frames(plain, 1800)
	check(not plain.calm_idle and plain.get_parameter("head_angle_x") == before and plain.get_parameter("eye_ball_x") == plain.get_parameter("eye_ball_x"), "calm_idle is off by default: the head does not move by itself")
	check(is_equal_approx(plain.get_parameter("head_angle_x"), before) and is_equal_approx(plain.get_parameter("head_angle_z"), 0.0), "existing figures are unchanged")
	plain.queue_free()
	var f := pomi_figure()
	f.calm_idle = true
	holder.add_child(f)
	await process_frame
	var moved := false
	var eyes := false
	var biggest_x := 0.0
	for i in 3600:
		f._process(1.0 / 60.0)
		biggest_x = maxf(biggest_x, absf(f.get_parameter("head_angle_x")))
		moved = moved or absf(f.get_parameter("head_angle_z")) > 0.5 or absf(f.get_parameter("head_angle_y")) > 0.5 or absf(f.get_parameter("head_angle_x")) > 0.5
		eyes = eyes or absf(f.get_parameter("eye_ball_x")) > 0.1
	check(moved and eyes, "with calm_idle the head and eyes move by themselves (%f)" % biggest_x)
	var p := f._find_parameter("head_angle_x")
	check(biggest_x <= p.max_value + 0.001, "and stay inside the range of the slider")
	f.calm_idle = false
	check(absf(f.get_parameter("head_angle_x")) < 0.001 and absf(f.get_parameter("eye_ball_x")) < 0.001 and absf(f.get_parameter("head_angle_z")) < 0.001, "switching the idle off takes back what it added")
	# the idle adds to a slider that someone set, and takes only its own share back
	f.set_parameter("head_angle_z", 5.0)
	f.calm_idle = true
	run_frames(f, 3000)
	f.calm_idle = false
	check(absf(f.get_parameter("head_angle_z") - 5.0) < 0.001, "a value set by hand survives the idle (%f)" % f.get_parameter("head_angle_z"))
	f.set_parameter("head_angle_z", 0.0)
	# voice
	f.set_voice(0.6, 1.0, 0.5)
	run_frames(f, 2)
	check(is_equal_approx(f.get_parameter("mouth_open"), 0.6), "set_voice drives mouth_open (%f)" % f.get_parameter("mouth_open"))
	var smile := f._find_parameter("mouth_smile")
	check(is_equal_approx(f.get_parameter("mouth_smile"), smile.max_value), "a wide mouth is the top of the smile slider")
	check(f.is_speaking(), "is_speaking")
	f.set_voice(0.2, -1.0, 0.0)
	run_frames(f, 1)
	check(is_equal_approx(f.get_parameter("mouth_smile"), smile.min_value), "a pursed mouth is the bottom of it")
	f.clear_voice()
	check(not f.is_speaking() and is_equal_approx(f.get_parameter("mouth_open"), 0.0) and is_equal_approx(f.get_parameter("mouth_smile"), smile.default_value), "clear_voice gives the mouth back")
	# a loud frame, 144 fps and a long frame
	f.calm_idle = true
	for i in 600:
		f._process(1.0 / 144.0)
	f._process(3.0)
	check(absf(f.get_parameter("head_angle_x")) <= p.max_value + 0.001, "a long frame does not throw the head")
	holder.queue_free()
	await process_frame


func test_speaker() -> void:
	var holder := Node2D.new()
	root.add_child(holder)
	var f := pomi_figure()
	holder.add_child(f)
	var speaker := PuppeteerSpeaker.new()
	speaker.figure = f
	holder.add_child(speaker)
	await process_frame
	var pcm := pcm_of([[0.2, 0.0], [0.5, 0.6], [0.2, 0.0]], 22050)
	var sound := wav_of(pcm, 22050)
	var warnings := []
	speaker.warning.connect(func(t: String) -> void: warnings.append(t))
	var started := [0]
	var finished := [0]
	speaker.started.connect(func() -> void: started[0] += 1)
	speaker.finished.connect(func() -> void: finished[0] += 1)
	var cues := [{"t": 0.1, "expression": "happy"}, {"t": 0.3, "motion": "nod"}, {"t": 0.5, "expression": "bogus"}]
	check(speaker.speak(sound, "", cues), "speak starts")
	check(started[0] == 1 and speaker.is_speaking() and f.get_expressions().has("happy"), "it reports the start")
	check(warnings.size() == 1 and String(warnings[0]).contains("bogus"), "the bad cue warns once (%s)" % str(warnings))
	var peak := 0.0
	var seen_happy := false
	var played := false
	var guard := 0
	while speaker.is_speaking() and guard < 400:
		await process_frame
		guard += 1
		peak = maxf(peak, f.get_parameter("mouth_open"))
		seen_happy = seen_happy or f.expression == "happy"
		played = played or f.get_backend().is_motion_playing()
	check(not speaker.is_speaking(), "the line ends (%d frames)" % guard)
	check(finished[0] == 1, "finished is sent once")
	check(peak > 0.6, "the mouth opened with the sound (%f)" % peak)
	check(seen_happy, "the expression cue showed")
	check(played, "the motion cue played")
	check(f.expression == "" and not f.is_speaking() and is_equal_approx(f.get_parameter("mouth_open"), 0.0), "afterwards the face is as before and the mouth is shut")
	# stop in the middle
	check(speaker.speak(sound), "a second line starts")
	await process_frame
	speaker.stop()
	check(not speaker.is_speaking() and not f.is_speaking(), "stop ends it at once")
	check(finished[0] == 1, "stop does not send finished")
	check(not speaker.speak(null), "nothing to play: false")
	holder.queue_free()
	await process_frame
