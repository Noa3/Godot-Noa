extends Node
const N := 1000000
var results := {}

var only := ""
func bench(name: String, f: Callable) -> void:
	if only != "" and not name.begins_with(only):
		return
	var t := Time.get_ticks_usec()
	f.call()
	var dt := Time.get_ticks_usec() - t
	results[name] = snappedf(dt * 1000.0 / N, 0.1)

func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		only = args[0]
	var tgt = load("res://target.gd").new()   # untyped Variant holding a script object
	var tgt_t: Node2D = tgt
	var nd := Node2D.new()
	var nd_v = nd
	add_child(tgt)
	tgt.ping.connect(tgt.on_ping)
	var cb := Callable(tgt, "method0")
	var empty_ns := 0.0
	bench("empty_loop", func(): for i in N: pass)
	bench("typed_native_call get_child_count", func(): for i in N: tgt_t.get_child_count())
	bench("untyped_native_call get_child_count", func(): for i in N: nd_v.get_child_count())
	bench("untyped_script_method0", func(): for i in N: tgt.method0())
	bench("untyped_script_method1", func(): for i in N: tgt.method1(i))
	bench("call_by_name tgt.call('method0')", func(): for i in N: tgt.call("method0"))
	bench("callable.call()", func(): for i in N: cb.call())
	bench("untyped_get position", func(): for i in N: var p = nd_v.position)
	bench("typed_get position", func(): for i in N: var p = nd.position)
	bench("untyped_set position", func(): for i in N: nd_v.position = Vector2(1, 2))
	bench("typed_set position", func(): for i in N: nd.position = Vector2(1, 2))
	bench("untyped_get script var", func(): for i in N: var c = tgt.counter)
	bench("untyped_set script var", func(): for i in N: tgt.counter = i)
	bench("get() by name", func(): for i in N: var c = tgt.get("counter"))
	bench("set() by name", func(): for i in N: tgt.set("counter", i))
	bench("signal emit (1 connection)", func(): for i in N: tgt.ping.emit(1))
	bench("emit_signal by name", func(): for i in N: tgt.emit_signal("ping", 1))
	bench("has_method", func(): for i in N: tgt.has_method("method0"))
	bench("is_in_group", func(): for i in N: tgt.is_in_group("x"))
	bench("get_node path", func(): for i in N: get_node("../M"))
	for k in results:
		print("RESULT %-42s %8.1f ns" % [k, results[k]])
	get_tree().quit()
