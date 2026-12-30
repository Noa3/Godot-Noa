extends SceneTree
## The Voice box of the Studio's Test step: open a WAV, find the vowels in the background, speak it with the figure, save and find the
## vowel file again, and the way it refuses files that cannot be used.
##   godot --headless --path misc/noa/packages/puppeteer -s tests/run_voice_box.gd
## (run `godot --headless --editor --quit` once before)

var failures := 0
var checks := 0
var dir := ""
var said := []


func check(ok: bool, what: String) -> void:
	checks += 1
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	dir = OS.get_temp_dir().path_join("puppeteer_voice_box_test")
	OS.execute("rm", ["-rf", dir])
	DirAccess.make_dir_recursive_absolute(dir)
	await test_box()
	await test_studio()
	OS.execute("rm", ["-rf", dir])
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures, " (%d checks)" % checks)
	quit(1 if failures > 0 else 0)


## Five vowels one after the other: an impulse train through formant filters, with pauses.
func make_voice(path: String) -> void:
	var rate := 16000.0
	var formants := [[770.0, 1310.0, 2500.0], [285.0, 2260.0, 3000.0], [340.0, 1370.0, 2300.0], [520.0, 1910.0, 2600.0], [510.0, 900.0, 2400.0]]
	var out := PackedFloat32Array()
	for fm: Array in formants:
		var n := int(0.4 * rate)
		var seg := PackedFloat32Array()
		seg.resize(n)
		var freqs := fm.duplicate()
		freqs.append(3600.0)
		var bw := [70.0, 90.0, 140.0, 200.0]
		var y1 := [0.0, 0.0, 0.0, 0.0]
		var y2 := [0.0, 0.0, 0.0, 0.0]
		var a1 := []
		var a2 := []
		for k in 4:
			var r := exp(-PI * float(bw[k]) / rate)
			a1.append(2.0 * r * cos(2.0 * PI * float(freqs[k]) / rate))
			a2.append(-r * r)
		var phase := 0.0
		var peak := 0.0
		for i in n:
			phase += 140.0 / rate
			var x := 0.0
			if phase >= 1.0:
				phase -= 1.0
				x = 1.0
			for k in 4:
				var y: float = x + float(a1[k]) * float(y1[k]) + float(a2[k]) * float(y2[k])
				y2[k] = y1[k]
				y1[k] = y
				x = y
			seg[i] = x
			peak = maxf(peak, absf(x))
		for i in n:
			seg[i] = seg[i] / peak * 0.5
		out.append_array(seg)
		var gap := PackedFloat32Array()
		gap.resize(int(0.12 * rate))
		out.append_array(gap)
	var bytes := PackedByteArray()
	bytes.resize(out.size() * 2)
	for i in out.size():
		bytes.encode_s16(i * 2, int(clampf(out[i], -1.0, 1.0) * 32767.0))
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = int(rate)
	wav.data = bytes
	wav.save_to_wav(path)


func test_box() -> void:
	var holder := Node.new()
	root.add_child(holder)
	var speaker := PuppeteerSpeaker.new()
	holder.add_child(speaker)
	var box := PuppeteerVoiceBox.new()
	box.speaker = speaker
	box.status = func(t: String) -> void: said.append(t)
	holder.add_child(box)
	await process_frame
	check(box._speak_btn.disabled and box._find_btn.disabled and box._save_btn.disabled, "nothing can be done before a voice is open")
	check(not box.start_analysis() and not box.speak() and box.save_vowel_file() == "", "analyzing, speaking and saving need a voice")
	# a file that cannot be used
	var junk := dir.path_join("junk.wav")
	var f := FileAccess.open(junk, FileAccess.WRITE)
	f.store_string("this is not a sound")
	f.close()
	check(not box.load_voice(junk) and box.stream == null and String(said.back()).contains("not a WAV"), "a file that is not a WAV is refused with a reason: %s" % str(said.back()))
	check(not box.load_voice(dir.path_join("nope.wav")) and String(said.back()).contains("cannot be read"), "a missing file is refused: %s" % str(said.back()))
	# a voice
	var wav := dir.path_join("hello.wav")
	make_voice(wav)
	check(box.load_voice(wav) and box.stream != null and box.path == wav, "a WAV opens")
	check(box.timeline.is_empty() and not box._find_btn.disabled and not box._speak_btn.disabled and box._save_btn.disabled, "a voice without a vowel file: find and speak are on, save is off")
	check(box._file_label.text.contains("hello.wav") and box._file_label.text.contains("not found yet"), "the label names the file and its state: %s" % box._file_label.text)
	check(box.profile == PuppeteerVowelDetector.EUROPEAN, "the default profile is the european one")
	box._profile_option.select(1)
	box._on_profile_selected(1)
	check(box.profile == PuppeteerVowelDetector.JAPANESE, "the Japanese profile can be chosen")
	box._profile_option.select(0)
	box._on_profile_selected(0)
	# the analysis runs in the background
	check(box.start_analysis() and box.is_analysing(), "the analysis starts")
	check(not box.start_analysis(), "it does not start twice")
	check(box._find_btn.disabled and box._open_btn.disabled and box._progress.visible, "while it runs the buttons are off and the bar shows")
	var guard := 0
	while box.is_analysing() and guard < 1500:
		await process_frame
		OS.delay_msec(10)
		guard += 1
	check(not box.is_analysing() and not box.timeline.is_empty(), "the vowels are found (%d frames)" % guard)
	check(not box._progress.visible and not box._save_btn.disabled, "afterwards the bar is gone and save is on")
	var frames := (box.timeline["w"] as Array).size()
	check(frames > 80 and int(box.timeline["rate"]) == 50, "a vowel file with a frame per 20 ms (%d)" % frames)
	var letters := ""
	var last := ""
	for row: Array in box.timeline["w"]:
		for k in 5:
			if float(row[k]) > 0.0 and "aiueo"[k] != last:
				last = "aiueo"[k]
				letters += last
	check(letters == "aiueo", "the five vowels come in order: %s" % letters)
	# speak with the vowels
	check(box.speak() and speaker.is_speaking() and speaker._track != null and speaker._track.has_vowels, "speaking uses the vowels")
	check(box.speak() and not speaker.is_speaking(), "pressing again stops")
	# save, and the file is found again
	var saved := box.save_vowel_file()
	check(saved == dir.path_join("hello.vowels.json") and FileAccess.file_exists(saved), "the vowel file is written beside the sound")
	var again := PuppeteerVoiceBox.new()
	holder.add_child(again)
	check(again.load_voice(wav) and not again.timeline.is_empty() and again._file_label.text.contains("vowels found"), "opening the voice again finds the vowel file")
	# a broken vowel file beside a voice is ignored, not trusted
	var other := dir.path_join("other.wav")
	make_voice(other)
	f = FileAccess.open(dir.path_join("other.vowels.json"), FileAccess.WRITE)
	f.store_string('{"version": 1, "rate": 50}')
	f.close()
	check(again.load_voice(other) and again.timeline.is_empty(), "a vowel file that is not usable is ignored")
	# stop in the middle
	check(box.start_analysis(), "a second analysis starts")
	box.free()
	check(true, "freeing the box while it runs does not hang")
	again.free()
	speaker.stop()
	holder.free()


func test_studio() -> void:
	PuppeteerStudio.advanced_fallback = false
	var studio := PuppeteerStudio.new()
	studio.size = Vector2(1280, 720)
	root.add_child(studio)
	studio._timer.stop()
	await process_frame
	check(studio.voice_box != null and studio.voice_box._speak_btn.disabled, "the Studio has the voice box, off without a figure")
	check(studio.open_figure("res://addons/puppeteer/demo/hana/hana.puppet"), "Hana opens")
	await process_frame
	check(studio.voice_box.speaker == studio._speaker, "the voice box plays through the Studio's speaker")
	var wav := dir.path_join("studio.wav")
	make_voice(wav)
	check(studio.voice_box.load_voice(wav) and not studio.voice_box._speak_btn.disabled, "with a figure the voice can be spoken")
	check(studio.voice_box.speak() and studio._speaker.is_speaking() and studio._speaker.figure == studio.view.figure, "the figure on screen speaks")
	studio._speaker.stop()
	check(String(studio._status.text) != "", "the status bar says something")
	studio.queue_free()
	await process_frame
