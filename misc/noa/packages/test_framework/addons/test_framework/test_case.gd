class_name TestCase
extends Node
## Base class of a test script. Methods whose name starts with test_ are the tests; they may use await.
##
##   extends TestCase
##   func before_each(): ...          # before every test (before_all / after_all: once per script)
##   func test_addition(): assert_eq(1 + 1, 2)
##
## Assertions do not stop the test, every failure is recorded with its message.

var _failures: PackedStringArray = PackedStringArray()
var _skipped := false
var _skip_reason := ""
var _autofree: Array[Object] = []
var _asserts := 0


func before_all() -> void:
	pass


func before_each() -> void:
	pass


func after_each() -> void:
	pass


func after_all() -> void:
	pass


## Marks the running test as skipped (call it first and return).
func skip(reason := "") -> void:
	_skipped = true
	_skip_reason = reason


## Frees the object after the current test. Returns it, so it can be used inline: var n = autofree(Node.new()).
func autofree(object: Object) -> Object:
	_autofree.append(object)
	return object


## Adds a node as a child of this test (which is in the scene tree while it runs) and frees it after the test.
func add_child_autofree(node: Node) -> Node:
	add_child(node)
	_autofree.append(node)
	return node


func fail(message := "failed") -> void:
	_asserts += 1
	_failures.append(message)


func _check(ok: bool, message: String, custom: String) -> void:
	_asserts += 1
	if not ok:
		_failures.append(message if custom.is_empty() else "%s (%s)" % [custom, message])


func assert_true(value: Variant, message := "") -> void:
	_check(value is bool and value, "expected true, got %s" % [value], message)


func assert_false(value: Variant, message := "") -> void:
	_check(value is bool and not value, "expected false, got %s" % [value], message)


func assert_eq(actual: Variant, expected: Variant, message := "") -> void:
	_check(typeof(actual) == typeof(expected) and actual == expected, "expected %s, got %s" % [var_to_str(expected), var_to_str(actual)], message)


func assert_ne(actual: Variant, unexpected: Variant, message := "") -> void:
	_check(not (typeof(actual) == typeof(unexpected) and actual == unexpected), "expected a value other than %s" % var_to_str(unexpected), message)


## Numbers (and vectors, colors) that are equal within a tolerance.
func assert_almost_eq(actual: Variant, expected: Variant, tolerance: float = 0.00001, message := "") -> void:
	var ok := false
	if (actual is float or actual is int) and (expected is float or expected is int):
		ok = absf(float(actual) - float(expected)) <= tolerance
	elif typeof(actual) == typeof(expected) and (actual is Vector2 or actual is Vector3 or actual is Vector4 or actual is Color or actual is Quaternion):
		ok = actual.is_equal_approx(expected)
	_check(ok, "expected %s within %s of %s" % [var_to_str(actual), tolerance, var_to_str(expected)], message)


func assert_null(value: Variant, message := "") -> void:
	_check(value == null, "expected null, got %s" % [value], message)


func assert_not_null(value: Variant, message := "") -> void:
	_check(value != null, "expected a value, got null", message)


func assert_gt(actual: Variant, other: Variant, message := "") -> void:
	_check(actual > other, "expected %s > %s" % [actual, other], message)


func assert_lt(actual: Variant, other: Variant, message := "") -> void:
	_check(actual < other, "expected %s < %s" % [actual, other], message)


func assert_has(container: Variant, item: Variant, message := "") -> void:
	_check(item in container, "expected %s to contain %s" % [var_to_str(container), var_to_str(item)], message)


func assert_between(value: float, low: float, high: float, message := "") -> void:
	_check(value >= low and value <= high, "expected %s between %s and %s" % [value, low, high], message)


## True if the object has the signal and it was emitted since watch_signals(); see watch_signal().
func watch_signal(object: Object, signal_name: StringName) -> void:
	var counter := [0]
	object.connect(signal_name, func(..._args): counter[0] += 1)
	set_meta("watched_%s_%s" % [object.get_instance_id(), signal_name], counter)


func assert_signal_emitted(object: Object, signal_name: StringName, message := "") -> void:
	var key := "watched_%s_%s" % [object.get_instance_id(), signal_name]
	_check(has_meta(key) and get_meta(key)[0] > 0, "expected signal %s to be emitted (call watch_signal first)" % signal_name, message)


func assert_signal_not_emitted(object: Object, signal_name: StringName, message := "") -> void:
	var key := "watched_%s_%s" % [object.get_instance_id(), signal_name]
	_check(has_meta(key) and get_meta(key)[0] == 0, "expected signal %s not to be emitted (call watch_signal first)" % signal_name, message)
