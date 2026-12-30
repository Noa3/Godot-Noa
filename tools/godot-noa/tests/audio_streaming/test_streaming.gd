extends SceneTree

# Streamed-from-disk audio against the same audio in memory. Started by run.py, which imports the files
# (mem_* with Load Mode "In Memory", str_* with "Streamed From Disk") and passes --audio-driver Dummy.
# Prints "RESULT key=value" and "FAIL message" lines.

var failures := 0
var CHUNK := 4096


func fail(msg: String) -> void:
	failures += 1
	print("FAIL ", msg)


func result(key: String, value) -> void:
	print("RESULT ", key, "=", value)


func compare_play(a: AudioStream, b: AudioStream, label: String, max_frames := 0, seek_to := -1.0, start_from := 0.0) -> int:
	var pa := a.instantiate_playback()
	var pb := b.instantiate_playback()
	pa.start(start_from)
	pb.start(start_from)
	if seek_to >= 0.0:
		var warm_a := pa.mix_audio(1.0, 1000)
		var warm_b := pb.mix_audio(1.0, 1000)
		if warm_a != warm_b:
			fail("%s: warm-up differs" % label)
		pa.seek(seek_to)
		pb.seek(seek_to)
	var total := 0
	while pa.is_playing() or pb.is_playing():
		var fa := pa.mix_audio(1.0, CHUNK)
		var fb := pb.mix_audio(1.0, CHUNK)
		if fa != fb:
			var first := -1
			for i in fa.size():
				if fa[i] != fb[i]:
					first = i
					break
			fail("%s: frames differ at %d (+%d)" % [label, total, first])
			return total
		total += CHUNK
		if pa.is_playing() != pb.is_playing():
			fail("%s: one playback ended before the other (at %d)" % [label, total])
			return total
		if max_frames > 0 and total >= max_frames:
			break
	return total


func _initialize() -> void:
	for ext in ["mp3", "ogg"]:
		var mem: AudioStream = load("res://mem_music.%s" % ext)
		var strm: AudioStream = load("res://str_music.%s" % ext)
		if mem == null or strm == null:
			fail("%s: could not load" % ext)
			continue
		if mem.is_streamed():
			fail("%s: the in-memory stream says it is streamed" % ext)
		if not strm.is_streamed():
			fail("%s: the streamed stream says it is not streamed" % ext)
		if not is_equal_approx(mem.get_length(), strm.get_length()):
			fail("%s: length differs %f %f" % [ext, mem.get_length(), strm.get_length()])
		result(ext + "_length", "%.3f" % strm.get_length())

		# 1. Whole file from the start, bit for bit.
		var frames := compare_play(mem, strm, ext + " full")
		result(ext + "_full_frames", frames)

		# 2. Start somewhere, seek forward, back, and near the end.
		for t in [0.0, 0.01, 10.25, 30.0, 58.9]:
			compare_play(mem, strm, "%s seek %.2f" % [ext, t], 16384, t)
		compare_play(mem, strm, ext + " start at 20", 16384, -1.0, 20.0)

		# 3. Looping, with an offset; both loop counts must agree.
		mem.loop = true
		strm.loop = true
		mem.loop_offset = 5.0
		strm.loop_offset = 5.0
		var pa := mem.instantiate_playback()
		var pb := strm.instantiate_playback()
		pa.start(55.0)
		pb.start(55.0)
		for i in int(ceil(20.0 * 44100.0 / CHUNK)):
			var fa := pa.mix_audio(1.0, CHUNK)
			var fb := pb.mix_audio(1.0, CHUNK)
			if fa != fb:
				fail("%s loop: frames differ in block %d" % [ext, i])
				break
		if pa.get_loop_count() != pb.get_loop_count():
			fail("%s loop: loop count %d vs %d" % [ext, pa.get_loop_count(), pb.get_loop_count()])
		result(ext + "_loops", pb.get_loop_count())
		if pb.get_loop_count() < 1:
			fail("%s loop: did not loop" % ext)

		# 4. Turning the loop off at run time: the stream must then end, in memory and streamed alike.
		mem.loop = false
		strm.loop = false
		var ended := false
		for i in 3000:
			pa.mix_audio(1.0, CHUNK)
			pb.mix_audio(1.0, CHUNK)
			if not pb.is_playing():
				ended = true
				break
		if not ended or pa.is_playing() != pb.is_playing():
			fail("%s: looping=false did not end the stream" % ext)

	# 5. The worker counts what it did.
	var stats := AudioServer.get_disk_stream_stats()
	result("blocks_decoded", stats["blocks_decoded"])

	await real_time_phase()
	await memory_phase()
	print("DONE failures=", failures)
	quit(1 if failures > 0 else 0)


func real_time_phase() -> void:
	# Several players, some on the same stream, playing in real time on the dummy audio driver.
	await process_frame
	var root_node := Node.new()
	root.add_child(root_node)
	await process_frame
	var players: Array[AudioStreamPlayer] = []
	var names := ["str_music.mp3", "str_music.ogg", "str_music.mp3", "str_music.mp3", "str_music.ogg", "str_music.ogg"]
	for i in 12:
		var p := AudioStreamPlayer.new()
		p.stream = load("res://" + names[i % names.size()])
		root_node.add_child(p)
		players.append(p)
	var before := AudioServer.get_disk_stream_stats()
	for p in players:
		p.play(float(players.find(p)) * 3.0)
	await create_timer(1.0).timeout
	var stats := AudioServer.get_disk_stream_stats()
	result("rt_streams", stats["streams"])
	if stats["streams"] < 12:
		fail("expected 12 streams, got %d" % stats["streams"])
	result("rt_buffer_kib", int(stats["buffer_bytes"]) / 1024)
	var pos_before: Array[float] = []
	for p in players:
		pos_before.append(p.get_playback_position())
	var t0 := Time.get_ticks_msec()
	await create_timer(6.0).timeout
	var elapsed := (Time.get_ticks_msec() - t0) / 1000.0
	var worst_error := 0.0
	for i in players.size():
		var advanced := players[i].get_playback_position() - pos_before[i]
		worst_error = max(worst_error, abs(advanced - elapsed))
		if not players[i].playing:
			fail("player %d stopped" % i)
	result("rt_position_error_s", "%.3f" % worst_error)
	if worst_error > 0.5:
		fail("a player did not advance in real time (error %.3f s)" % worst_error)
	# Seek while playing, several times quickly.
	for k in 20:
		for p in players:
			p.seek(fmod(k * 2.7, 55.0))
		await create_timer(0.05).timeout
	await create_timer(1.0).timeout
	stats = AudioServer.get_disk_stream_stats()
	result("rt_underruns", int(stats["underruns"]) - int(before["underruns"]))
	if int(stats["underruns"]) - int(before["underruns"]) > 0:
		fail("%d underruns" % (int(stats["underruns"]) - int(before["underruns"])))
	for p in players:
		p.stop()
	root_node.queue_free()
	await create_timer(0.5).timeout
	stats = AudioServer.get_disk_stream_stats()
	result("rt_streams_after_stop", stats["streams"])


func memory_phase() -> void:
	for ext in ["mp3", "ogg"]:
		var base := OS.get_static_memory_usage()
		var t0 := Time.get_ticks_usec()
		var mem: AudioStream = load("res://big_mem.%s" % ext)
		var load_mem_ms := (Time.get_ticks_usec() - t0) / 1000.0
		var pm := mem.instantiate_playback()
		pm.start(0.0)
		pm.mix_audio(1.0, 44100)
		var with_mem := OS.get_static_memory_usage() - base
		pm = null
		mem = null
		await create_timer(0.2).timeout
		base = OS.get_static_memory_usage()
		t0 = Time.get_ticks_usec()
		var strm: AudioStream = load("res://big_str.%s" % ext)
		var load_str_ms := (Time.get_ticks_usec() - t0) / 1000.0
		var ps := strm.instantiate_playback()
		ps.start(0.0)
		ps.mix_audio(1.0, 44100)
		await create_timer(0.3).timeout
		var with_str := OS.get_static_memory_usage() - base
		result(ext + "_memory_in_memory_kib", with_mem / 1024)
		result(ext + "_memory_streamed_kib", with_str / 1024)
		result(ext + "_load_in_memory_ms", "%.1f" % load_mem_ms)
		result(ext + "_load_streamed_ms", "%.1f" % load_str_ms)
		result(ext + "_length_s", "%.1f" % strm.get_length())
		# Play the long file to the end of its first minutes in real time, to see that a long stream keeps up.
		ps.seek(strm.get_length() - 2.0)
		var frames := 0
		while ps.is_playing() and frames < 44100 * 10:
			ps.mix_audio(1.0, CHUNK)
			frames += CHUNK
		result(ext + "_end_reached", not ps.is_playing())
		if ps.is_playing():
			fail("%s: long stream did not end after seeking near its end" % ext)
		ps = null
		strm = null
