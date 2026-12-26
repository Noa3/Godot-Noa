extends SceneTree
func _init():
	SaveSystem.save_directory = "user://quit_saves"
	var big := PackedByteArray()
	big.resize(30 * 1024 * 1024)
	var rng := RandomNumberGenerator.new()
	rng.seed = 1
	for i in range(0, big.size(), 4096):
		big.encode_u32(i, rng.randi())   # mostly zero, some entropy
	var world := {}
	for i in 20000:
		world["tile_%d" % i] = {"hp": i, "pos": Vector3(i, i * 2, 0), "name": "tile number %d" % i}
	var data := {"blob": big, "world": world}
	var t0 := Time.get_ticks_usec()
	var err := SaveSystem.save_slot_async("big", data, {"display_name": "Big"})
	var t1 := Time.get_ticks_usec()
	print("async call (main thread): ", (t1 - t0) / 1000.0, " ms err=", err)
	var t2 := Time.get_ticks_usec()
	SaveSystem.flush()
	print("flush wait: ", (Time.get_ticks_usec() - t2) / 1000.0, " ms")
	var t3 := Time.get_ticks_usec()
	var r := SaveSystem.load_slot("big")
	print("load: ", (Time.get_ticks_usec() - t3) / 1000.0, " ms ok=", r.is_ok(), " size=", r.info.size_bytes)
	# Queue and quit right away: the write must still finish.
	SaveSystem.save_slot_async("onquit", {"n": 42, "blob": big})
	quit(0)
