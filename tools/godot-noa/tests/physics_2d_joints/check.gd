extends SceneTree

const LINKS := 30
const LINK_LEN := 50.0
const TOP := -4000.0

var _frames := 0
var _links: Array = []
var _worst := 0.0


func _initialize() -> void:
	if "defaults" in OS.get_cmdline_user_args():
		ProjectSettings.set_setting("physics/2d/solver/substeps", 1)
		ProjectSettings.set_setting("physics/2d/solver/joint_split_impulse", false)
	var anchor := StaticBody2D.new()
	anchor.position = Vector2(0, TOP)
	root.add_child(anchor)
	var prev: PhysicsBody2D = anchor
	for i in LINKS:
		var b := RigidBody2D.new()
		var cs := CollisionShape2D.new()
		var s := CapsuleShape2D.new()
		s.radius = 8.0
		s.height = LINK_LEN + 16.0
		cs.shape = s
		b.add_child(cs)
		b.mass = 1.0 if i < LINKS - 1 else 20.0
		b.position = Vector2(0, TOP + LINK_LEN * (i + 0.5))
		root.add_child(b)
		var j := PinJoint2D.new()
		j.position = Vector2(0, TOP + LINK_LEN * i)
		root.add_child(j)
		j.node_a = j.get_path_to(prev)
		j.node_b = j.get_path_to(b)
		_links.append(b)
		prev = b


func _process(_delta: float) -> bool:
	_frames += 1
	if _frames > 300:
		for k in range(1, _links.size()):
			var a: RigidBody2D = _links[k - 1]
			var b: RigidBody2D = _links[k]
			var gap: float = (a.global_transform * Vector2(0, LINK_LEN * 0.5)).distance_to(b.global_transform * Vector2(0, -LINK_LEN * 0.5))
			_worst = maxf(_worst, gap)
	if _frames < 900:
		return false
	var end_y: float = _links[_links.size() - 1].position.y - TOP
	var ok := _worst < 2.0 and absf(end_y - LINK_LEN * (LINKS - 0.5)) < 20.0
	print("max joint gap %.2f px, end %.1f px below the anchor (expected %.0f)" % [_worst, end_y, LINK_LEN * (LINKS - 0.5)])
	print("RESULT: ", "PASS" if ok else "FAIL")
	quit(0 if ok else 1)
	return true
