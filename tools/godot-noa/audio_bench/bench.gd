extends Node3D

var n := 100
var mode := "near"
var unit_size := 10.0
var max_dist := 0.0

func _cpu() -> Dictionary:
	var out := {}
	var dir := DirAccess.open("/proc/self/task")
	for t in dir.get_directories():
		var f := FileAccess.open("/proc/self/task/%s/stat" % t, FileAccess.READ)
		if f == null: continue
		var s := f.get_line()
		var rp := s.rfind(")")
		var name := s.substr(s.find("(") + 1, rp - s.find("(") - 1)
		var parts := s.substr(rp + 2).split(" ")
		var ticks := int(parts[11]) + int(parts[12])
		out[t + ":" + name] = ticks
	return out

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("n="): n = int(a.substr(2))
		if a.begins_with("mode="): mode = a.substr(5)
		if a.begins_with("max="): max_dist = float(a.substr(4))
	Engine.max_fps = 60
	var cam := Camera3D.new()
	add_child(cam)
	var wav := AudioStreamWAV.new()
	wav.format = AudioStreamWAV.FORMAT_16_BITS
	wav.mix_rate = 44100
	wav.loop_mode = AudioStreamWAV.LOOP_FORWARD
	var data := PackedByteArray()
	var count := 44100
	data.resize(count * 2)
	for i in count:
		var v := int(sin(i * 0.05) * 8000.0 + randf_range(-2000, 2000))
		data.encode_s16(i * 2, v)
	wav.data = data
	wav.loop_end = count
	for i in n:
		var p := AudioStreamPlayer3D.new()
		p.stream = wav
		p.unit_size = unit_size
		p.max_distance = max_dist
		match mode:
			"near": p.position = Vector3(randf_range(-20, 20), 0, randf_range(-20, 20))
			"far": p.position = Vector3(randf_range(300, 400), 0, randf_range(300, 400))
			"silent": p.position = Vector3(randf_range(-20, 20), 0, randf_range(-20, 20)); p.volume_db = -80
		add_child(p)
		p.play()
	await get_tree().create_timer(3.0).timeout
	var a := _cpu()
	var t0 := Time.get_ticks_msec()
	await get_tree().create_timer(8.0).timeout
	var b := _cpu()
	var secs := (Time.get_ticks_msec() - t0) / 1000.0
	var total := 0.0
	var line := ""
	for k in b:
		var d: float = (b[k] - a.get(k, 0)) / 100.0 / secs * 100.0
		if d >= 0.5:
			line += " %s=%.1f%%" % [k, d]
		total += d
	print("RESULT n=%d mode=%s max=%.0f total=%.1f%% |%s" % [n, mode, max_dist, total, line])
	get_tree().quit()
