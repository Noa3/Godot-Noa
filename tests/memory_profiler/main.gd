extends Node

# Takes snapshots with MemoryProfiler while a "leak" grows and is freed again, and checks that the
# comparison finds it. Prints "RESULT: PASS" or "RESULT: FAIL <reason>" and exits with code 0 or 1.
# Run with a rendering driver (not --headless) so GPU memory can be checked.
# User arguments (after "--"):  --dump  print the comparison entries

class Blob:
	extends Resource
	@export var data := PackedByteArray()

var failures: PackedStringArray = []
var dump := false
var keep: Array = []
var step := 0
var snap_a := {}
var snap_b := {}
var snap_c := {}
var leak: Array = []
var orphans: Array = []
var texture: ImageTexture


func _check(cond: bool, message: String) -> void:
	if not cond:
		failures.append(message)


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a == "--dump":
			dump = true
	if not ClassDB.class_exists("MemoryProfiler"):
		_finish("MemoryProfiler is not available in this build")
		return
	# Keep a texture alive from the start so the baseline already has GPU data.
	var img := Image.create(64, 64, false, Image.FORMAT_RGBA8)
	img.fill(Color.RED)
	keep.append(ImageTexture.create_from_image(img))


func _find(entries: Array, kind: String, type: String) -> Dictionary:
	for e in entries:
		if e.kind == kind and e.type == type:
			return e
	return {}


func _process(_delta: float) -> void:
	step += 1
	if step == 3:
		snap_a = MemoryProfiler.take_snapshot()
		# 20 blobs of 100000 bytes, one 256x256 texture and 50 nodes that are in no tree.
		for i in 20:
			var b := Blob.new()
			b.data.resize(100000)
			leak.append(b)
		var img := Image.create(256, 256, false, Image.FORMAT_RGBA8)
		img.fill(Color.GREEN)
		texture = ImageTexture.create_from_image(img)
		for i in 50:
			orphans.append(Node3D.new())
	elif step == 6:
		snap_b = MemoryProfiler.take_snapshot()
		var up := MemoryProfiler.compare_snapshots(snap_a, snap_b)
		if dump:
			for e in up:
				print(e)
		if dump:
			print(snap_a.totals)
			print(snap_b.totals)
		var blob_entries := 0
		for e in up:
			if e.type.begins_with("Resource ("):
				blob_entries += 1
		_check(blob_entries == 20, "expected 20 entries of type 'Resource (<script>)', got %d" % blob_entries)
		var cpu_growth := 0
		for e in up:
			if e.kind == "resource" or e.kind == "resource_group":
				cpu_growth += e.cpu_after - e.cpu_before
		_check(cpu_growth >= 20 * 100000, "resources grew by %d bytes of main memory, expected at least 2000000" % cpu_growth)
		_check(cpu_growth < 20 * 100000 + 1000000, "resources grew by %d bytes, suspiciously much" % cpu_growth)
		var node_entry := _find(up, "orphan_nodes", "Node3D")
		_check(not node_entry.is_empty(), "no orphan Node3D entry")
		if not node_entry.is_empty():
			_check(node_entry.count_after - node_entry.count_before == 50, "orphan Node3D count grew by %d, expected 50" % (node_entry.count_after - node_entry.count_before))
		var gpu_growth := 0
		for e in up:
			gpu_growth += e.gpu_after - e.gpu_before
		if RenderingServer.get_rendering_device() != null:
			_check(gpu_growth >= 256 * 256 * 4, "GPU memory grew by only %d bytes, expected at least 262144" % gpu_growth)
		_check(snap_b.totals.static_memory > snap_a.totals.static_memory, "static memory did not grow")
		_check(snap_b.totals.orphan_nodes - snap_a.totals.orphan_nodes == 50, "orphan node total wrong")
		# Biggest growth must come first.
		for i in range(1, up.size()):
			_check(up[i - 1].delta >= up[i].delta, "comparison is not sorted")
			if failures.size() > 0:
				break
		# Free it all again.
		leak.clear()
		texture = null
		for n in orphans:
			n.free()
		orphans.clear()
	elif step == 9:
		snap_c = MemoryProfiler.take_snapshot()
		var down := MemoryProfiler.compare_snapshots(snap_b, snap_c)
		var freed := 0
		for e in down:
			if e.kind == "resource" or e.kind == "resource_group":
				freed += e.cpu_before - e.cpu_after
		_check(freed >= 20 * 100000, "freed only %d bytes of main memory, expected at least 2000000" % freed)
		var node_entry := _find(down, "orphan_nodes", "Node3D")
		_check(node_entry.is_empty() or node_entry.count_after == 0, "orphan nodes are still there")
		# Back to the start: the leak is gone, so the baseline comparison shows no big growth.
		var back := MemoryProfiler.compare_snapshots(snap_a, snap_c)
		var growth := 0
		for e in back:
			if e.kind == "resource" or e.kind == "resource_group":
				growth += e.cpu_after - e.cpu_before
		_check(growth < 100000, "resources are still %d bytes above the baseline after freeing" % growth)
		_finish("")


func _finish(reason: String) -> void:
	if reason != "":
		failures.append(reason)
	if failures.is_empty():
		print("RESULT: PASS")
	else:
		print("RESULT: FAIL ", ", ".join(failures))
	get_tree().quit(1 if not failures.is_empty() else 0)
