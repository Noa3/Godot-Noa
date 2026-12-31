extends Node

# Class level: never touched by the option.
const CLASS_CONST = "class_level_constant"
var member_text = "member_level_text"
@export var exported_text = "exported_default_text"
@export_enum("OptionOne", "OptionTwo") var chosen = "OptionOne"
enum { ENUM_A, ENUM_B }
signal done(message)

var prop_text: String:
	get:
		return "getter_result_text"

func with_default(a = "default_argument_text") -> String:
	return "with_default:" + a

static func static_text() -> String:
	return "static_function_text"

func _thread_work() -> int:
	var total := 0
	for i in 20000:
		total += "thread_literal_text".length() + (&"thread_name_text").length()
	return total

# Names that look like locals but are not references to them (for the local-name option).
func shadow_cases() -> void:
	var x := 5
	var v := Vector2(1, 2)
	v.x += x
	line("attribute_not_local", v)
	var lua_key := 9
	var lua_dict := { lua_key = lua_key + 1 }
	line("lua_key_stays_a_name", lua_dict.keys())
	var lam := func(x: int) -> int: return x + 1
	line("lambda_param_shadows_local", lam.call(10))
	var get_class := "local_get_class_text"
	line("super_callee", super.get_class() + "|" + get_class)

func line(label: String, value) -> void:
	print(label, " = ", value)

func _ready() -> void:
	# --- plain values, formatting, comparison, non-ASCII, escapes ---
	var plain := "inferred_plain_text"
	var typed: String = "typed_plain_text"
	var as_name: StringName = "typed_string_name_text"
	line("plain", plain + "|" + typed + "|" + as_name)
	line("format", "Hello %s, you have %d points (%.2f%%)" % ["Noa", 5, 12.5])
	line("equal", "equal_probe_text" == plain)
	line("different", "inferred_plain_text" == plain)
	line("unicode", "Grüße, Welt ✓ 日本語 😀 done")
	line("escapes", "line1\nline2\ttab \"quoted\" \\ backslash")
	line("single_quotes", 'single quoted "text" here')
	line("raw", r"C:\raw\path\x")
	line("triple_one_line", """triple quoted one line""")
	line("triple_multi", """first line of many
second line of many""")
	line("string_methods", "a,b,c,d".split(",").size())
	line("method_on_literal", "length_of_this".length())
	line("in_operator", "needle" in "haystack with needle inside")
	var parts := PackedStringArray(["part_one", "part_two", "part_three"])
	line("join", ",".join(parts))

	# --- dictionaries ---
	var d := { "alpha_key": "alpha_value", "beta_key": 2, "gamma_key": [1, "nested_array_text"] }
	line("dict_index", d["alpha_key"])
	line("dict_get", d.get("beta_key"))
	line("dict_has", d.has("gamma_key") and "gamma_key" in d)
	var lua := { lua_key = "lua_value_text", other_key = 3 }
	line("lua_dict", lua["lua_key"])
	d["added_key_text"] = "added_value_text"
	var keys := d.keys()
	keys.sort()
	line("dict_keys", keys)

	# --- match: patterns need constants, bodies and guards do not ---
	for s in ["first_value", "second_value", "guard_text", "other"]:
		match s:
			"first_value":
				line("match", "matched_first_body")
			"second_value":
				line("match", "matched_second_body")
			var bound when bound == "guard_text":
				line("match_guard", "guard_body_text " + bound)
			_:
				line("match", "default_body_text")

	# --- node paths and names ---
	var child := get_node("Child")
	line("get_node", child.name)
	line("dollar", $Child.name)
	line("dollar_string", $"Child".name)
	var path := ^"Child"
	line("node_path", get_node(path).name)
	line("node_path_literal", ^"Child/Sub")
	line("string_name_literal", &"string_name_probe")
	line("has_node", has_node("Child"))

	# --- signals and calls by name ---
	done.connect(func(message): line("signal_lambda", message + "_lambda_suffix"))
	done.emit("emitted_payload_text")
	emit_signal("done", "emitted_by_name_text")
	line("call", call("with_default", "call_arg_text"))
	line("call_deferred_exists", has_method("with_default"))
	set("member_text", "set_by_name_text")
	line("get_set", get("member_text") == "set_by_name_text")
	line("autoload", Helper.greet("autoload_arg_text"))
	line("autoload_by_name", get_node("/root/Helper").secret_name())
	Helper.helper_signal.connect(func(t): line("helper_signal", t + "_received"))
	Helper.helper_signal.emit("helper_signal_text")

	# --- constants, defaults, getters, statics, lambdas ---
	const LOCAL_CONST = "local_constant_text"
	line("local_const", LOCAL_CONST)
	line("class_const", CLASS_CONST)
	line("member", member_text)
	line("exported", exported_text + "|" + chosen)
	line("getter", prop_text)
	line("default_arg", with_default() + "|" + with_default("explicit_argument_text"))
	line("static", static_text())
	var lam := func(x: String) -> String: return x + "_lambda_body_text"
	line("lambda", lam.call("lambda_arg"))
	@warning_ignore("unused_variable")
	var unused := "unused_variable_text"
	line("preload", preload("res://helper.gd") != null)
	var f := FileAccess.open("res://data.txt", FileAccess.READ)
	line("file", f.get_line() if f else "no file")
	line("tr", tr("TRANSLATION_KEY_TEXT"))
	var typed_array: Array[String] = ["typed_array_one", "typed_array_two"]
	line("typed_array", typed_array)

	shadow_cases()

	# --- a hot loop, to measure what a hidden literal costs (timing lines are not compared) ---
	var t0 := Time.get_ticks_usec()
	var acc := 0
	for i in 300000:
		if "hot_loop_literal_text" == "hot_loop_literal_text":
			acc += "hot_loop_literal_text".length() + i % 3
	line("hot_loop_result", acc)
	print("TIMING hot loop usec: ", Time.get_ticks_usec() - t0)

	# --- multi-threaded use of hidden literals ---
	var threads: Array[Thread] = []
	for n in 4:
		var th := Thread.new()
		th.start(_thread_work)
		threads.append(th)
	var thread_total := 0
	for th in threads:
		thread_total += th.wait_to_finish()
	line("threads", thread_total)

	get_tree().quit()
