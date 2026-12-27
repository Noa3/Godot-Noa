@tool
class_name DistanceJoint2D
extends Node2D
## Keeps two bodies at a fixed distance, like Unity's DistanceJoint2D (a rigid rod).
##
## Godot's built-in 2D joints have no rigid distance constraint, so this node builds one from
## what exists: a very light rod body that is pinned to both bodies. It works best with the
## project setting physics/2d/solver/stable_joints switched on.
##
## Put the node where the rod should start; set [member node_a] and [member node_b] to the two
## bodies. [member anchor_a] and [member anchor_b] are points in the bodies' local space.

## First body.
@export var node_a: NodePath
## Second body. Empty = fixed to the world at [member world_anchor_b].
@export var node_b: NodePath
## Attachment point on body A, in its local space.
@export var anchor_a := Vector2.ZERO
## Attachment point on body B, in its local space (or the world point when node_b is empty).
@export var anchor_b := Vector2.ZERO
## Distance in pixels. 0 = the distance the anchors have when the joint starts.
@export_range(0.0, 100000.0, 0.1, "or_greater", "suffix:px") var distance := 0.0
## Mass of the rod relative to the lighter body (smaller = stiffer, but more demanding for the solver).
@export_range(0.001, 1.0, 0.001) var rod_mass_ratio := 0.05
## Let the two bodies collide with each other.
@export var collide_connected := false

var _rod: RigidBody2D
var _pin_a: PinJoint2D
var _pin_b: PinJoint2D


func _ready() -> void:
	if Engine.is_editor_hint():
		return
	# Wait one frame so that the bodies have their final transforms.
	_build.call_deferred()


func _build() -> void:
	var a := get_node_or_null(node_a) as PhysicsBody2D
	var b := get_node_or_null(node_b) as PhysicsBody2D
	if a == null:
		push_warning("DistanceJoint2D '%s': node_a is not a physics body." % name)
		return
	var pa := a.to_global(anchor_a)
	var pb := b.to_global(anchor_b) if b != null else anchor_b
	var length := distance if distance > 0.0 else pa.distance_to(pb)
	if length < 1.0:
		push_warning("DistanceJoint2D '%s': the anchors are on top of each other." % name)
		return
	var direction := (pb - pa).normalized() if pa != pb else Vector2.RIGHT
	var mass_a := _body_mass(a)
	var mass_b := _body_mass(b) if b != null else mass_a
	_rod = RigidBody2D.new()
	_rod.name = "Rod"
	_rod.mass = maxf(minf(mass_a, mass_b) * rod_mass_ratio, 0.0001)
	_rod.collision_layer = 0
	_rod.collision_mask = 0
	var shape := CollisionShape2D.new()
	# A thin bar of the rod's length gives the rod a realistic moment of inertia.
	var bar := RectangleShape2D.new()
	bar.size = Vector2(length, 2.0)
	shape.shape = bar
	_rod.add_child(shape)
	_rod.top_level = true
	_rod.global_position = pa + direction * length * 0.5
	_rod.global_rotation = direction.angle()
	add_child(_rod)
	_pin_a = _make_pin("PinA", a, _rod, pa)
	_pin_b = _make_pin("PinB", b, _rod, pa + direction * length)


func _make_pin(pin_name: String, first: PhysicsBody2D, second: PhysicsBody2D, at: Vector2) -> PinJoint2D:
	var pin := PinJoint2D.new()
	pin.name = pin_name
	pin.top_level = true
	pin.global_position = at
	pin.disable_collision = not collide_connected
	add_child(pin)
	if first != null:
		pin.node_a = pin.get_path_to(first)
		pin.node_b = pin.get_path_to(second)
	else:
		# World anchor: the pin connects only the rod.
		pin.node_a = pin.get_path_to(second)
	return pin


static func _body_mass(body: PhysicsBody2D) -> float:
	var rigid := body as RigidBody2D
	return rigid.mass if rigid != null else 1.0


## The rod body (null before the joint was built).
func get_rod() -> RigidBody2D:
	return _rod
