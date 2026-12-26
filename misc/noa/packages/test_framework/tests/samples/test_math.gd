extends TestCase

var calls := PackedStringArray()


func before_all() -> void:
	calls.append("before_all")


func before_each() -> void:
	calls.append("before_each")


func test_add() -> void:
	assert_eq(1 + 1, 2)
	assert_almost_eq(0.1 + 0.2, 0.3)
	assert_almost_eq(Vector3(1, 2, 3), Vector3(1, 2, 3.0000001))


func test_failing() -> void:
	assert_eq(1, 2, "one is not two")
	assert_true(false)
	assert_has([1, 2], 3)


func test_skipped() -> void:
	skip("not now")
	assert_true(false)


func test_async() -> void:
	await get_tree().process_frame
	assert_not_null(get_tree())


func test_signal() -> void:
	var n: Node = autofree(Node.new())
	n.add_user_signal("hit")
	watch_signal(n, "hit")
	assert_signal_not_emitted(n, "hit")
	n.emit_signal("hit")
	assert_signal_emitted(n, "hit")


func not_a_test() -> void:
	assert_true(false)
