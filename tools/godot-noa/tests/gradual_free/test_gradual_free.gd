extends SceneTree

# Run: godot --headless --path tools/godot-noa/tests/gradual_free -s test_gradual_free.gd
# Prints "ALL PASSED" and exits 0, or the failed checks and exits 1.

class Tracked extends Node:
	static var log: Array = []
	var tag := ""
	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			log.append(tag)

class Pooled extends Node:
	var acquired := 0
	var released := 0
	func _pool_acquire() -> void:
		acquired += 1
	func _pool_release() -> void:
		released += 1

var failures: Array[String] = []
var step := 0
var frames := 0
var finished_count := 0
var detached_root: Node
var in_tree_root: Node
var holder: Node

func check(cond: bool, what: String) -> void:
	if not cond:
		failures.append(what)

func make_tree(n: int, tag: String) -> Tracked:
	var r := Tracked.new()
	r.tag = tag + ":root"
	for i in n:
		var c := Tracked.new()
		c.tag = tag + ":child"
		r.add_child(c)
		var g := Tracked.new()
		g.tag = tag + ":grand"
		c.add_child(g)
	return r

func _process(_delta: float) -> bool:
	frames += 1
	match step:
		0:
			set_gradual_free_budget_ms(0.1)
			gradual_free_finished.connect(func(): finished_count += 1)
			holder = Node.new()
			root.add_child(holder)
			detached_root = make_tree(3000, "a")
			holder.add_child(detached_root)
			free_gradually(detached_root)
			check(not detached_root.is_inside_tree(), "leave_tree_now: node is out of the tree at once")
			check(get_gradual_free_pending_count() == 1, "one pending tree")
			check(is_instance_valid(detached_root), "node stays valid until freed")
			step = 1
		1:
			if get_gradual_free_pending_count() == 0:
				check(frames > 3, "freeing took several frames with a tiny budget (%d)" % frames)
				check(finished_count == 1, "gradual_free_finished emitted once")
				check(Tracked.log.size() == 6001, "all nodes freed (%d)" % Tracked.log.size())
				# Children and grandchildren before the root.
				check(Tracked.log[-1] == "a:root", "root is freed last")
				var root_pos := Tracked.log.find("a:root")
				check(root_pos == Tracked.log.size() - 1, "no child after the root")
				Tracked.log.clear()
				step = 2
		2:
			in_tree_root = make_tree(2000, "b")
			holder.add_child(in_tree_root)
			free_gradually(in_tree_root, false)
			check(in_tree_root.is_inside_tree(), "in-tree mode: still in the tree")
			check(in_tree_root.process_mode == Node.PROCESS_MODE_DISABLED, "in-tree mode: processing disabled")
			step = 3
		3:
			if get_gradual_free_pending_count() == 0:
				check(Tracked.log.size() == 4001, "in-tree mode: all nodes freed (%d)" % Tracked.log.size())
				check(holder.get_child_count() == 0, "in-tree mode: nothing left under the parent")
				Tracked.log.clear()
				step = 4
		4:
			# Freed from a script while pending: must not crash or hang.
			var t := make_tree(500, "c")
			holder.add_child(t)
			free_gradually(t)
			t.free()
			var t2 := make_tree(500, "d")
			holder.add_child(t2)
			free_gradually(t2)
			flush_gradual_free()
			check(get_gradual_free_pending_count() == 0, "flush empties the queue")
			Tracked.log.clear()
			step = 5
		5:
			var pool := NodePool.new()
			pool.max_idle = 2
			pool.scene = load("res://pooled.tscn")
			pool.prewarm(5)
			check(pool.get_idle_count() == 2, "prewarm stops at max_idle (%d)" % pool.get_idle_count())
			var a = pool.acquire(holder)
			check(a.get_parent() == holder, "acquire adds the node to the parent")
			check(a.acquired == 1, "_pool_acquire called")
			var b = pool.acquire(holder)
			var c = pool.acquire(holder)   # pool is empty now: new instance
			check(pool.get_created_count() == 3, "created 3 (%d)" % pool.get_created_count())
			check(pool.get_reused_count() == 2, "reused 2 (%d)" % pool.get_reused_count())
			pool.release(a)
			check(a.released == 1 and a.get_parent() == null, "_pool_release called, node out of the tree")
			check(pool.get_idle_count() == 1, "one idle")
			var again = pool.acquire()
			check(again == a and a.acquired == 2, "released node is handed out again")
			pool.release(a)
			pool.release(b)
			pool.release(c)   # max_idle is 2, so the third one is freed
			check(pool.get_idle_count() == 2, "idle capped at max_idle")
			check(not is_instance_valid(c), "node over max_idle is freed")
			check(is_instance_valid(a) and is_instance_valid(b), "idle nodes stay valid")
			pool = null   # frees the idle nodes
			check(not is_instance_valid(a) and not is_instance_valid(b), "freeing the pool frees idle nodes")
			step = 6
		6:
			finish()
	return false

func finish() -> void:
	if failures.is_empty():
		print("ALL PASSED")
		quit(0)
	else:
		for f in failures:
			printerr("FAILED: ", f)
		quit(1)
