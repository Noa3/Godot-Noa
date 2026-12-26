class_name DestructionManager
extends Node
## Keeps the loose pieces under control. Every loose body that a [Destructible3D] creates is
## registered here. Four times a second the manager lets old pieces fade away (after the lifetime of
## the quality level), freezes pieces that came to rest, and when there are more loose pieces than
## the limit allows, it removes the oldest and smallest first.
##
## One manager is created by the first breakable thing that breaks. Games need not touch it.

const TICK_SECONDS := 0.25
const FADE_SECONDS := 0.6
## A loose body that sleeps for this long is frozen: it stays as a solid prop and costs nothing.
const FREEZE_AFTER := 1.5

static var instance: DestructionManager

class Debris extends RefCounted:
	var body: RigidBody3D
	var pieces := 1
	var age := 0.0
	var asleep_for := 0.0
	var small := false
	var fading := -1.0  # seconds since the fade began, -1 = not fading
	var visuals: Array[Node3D] = []


var records: Array[Debris] = []
var _timer := 0.0


static func ensure(tree: SceneTree) -> DestructionManager:
	if instance != null and is_instance_valid(instance):
		return instance
	instance = DestructionManager.new()
	instance.name = "DestructionManager"
	tree.root.add_child.call_deferred(instance)
	return instance


## Takes over a loose body made of [param pieces] pieces.
func register(body: RigidBody3D, pieces: int, small: bool, visuals: Array[Node3D]) -> void:
	var record := Debris.new()
	record.body = body
	record.pieces = pieces
	record.small = small
	record.visuals = visuals
	records.append(record)
	enforce_limits()


func _exit_tree() -> void:
	if instance == self:
		instance = null


func _process(delta: float) -> void:
	_timer += delta
	if _timer >= TICK_SECONDS:
		update(_timer)
		_timer = 0.0


## One round: ageing, fading, freezing. Public so that tests and games with their own timing can call it.
func update(delta: float) -> void:
	var lifetime := DestructionSettings.get_lifetime()
	var survivors: Array[Debris] = []
	for record in records:
		if not is_instance_valid(record.body):
			continue
		record.age += delta
		if record.fading >= 0.0:
			record.fading += delta
			var k := clampf(1.0 - record.fading / FADE_SECONDS, 0.0, 1.0)
			for node in record.visuals:
				if is_instance_valid(node):
					node.scale = Vector3.ONE * k
			if k <= 0.0:
				record.body.queue_free()
				continue
		else:
			if record.age > lifetime * (0.5 if record.small else 1.0):
				_begin_fade(record)
			elif record.body.sleeping and not record.body.freeze:
				record.asleep_for += delta
				if record.asleep_for >= FREEZE_AFTER:
					record.body.freeze_mode = RigidBody3D.FREEZE_MODE_STATIC
					record.body.freeze = true
			else:
				record.asleep_for = 0.0
		survivors.append(record)
	records = survivors
	enforce_limits()


## Removes the oldest, smallest loose pieces while there are more than the limit.
func enforce_limits() -> void:
	var limit := DestructionSettings.get_max_pieces()
	var total := get_loose_piece_count()
	if total <= limit:
		return
	var candidates: Array[Debris] = []
	for record in records:
		if record.fading < 0.0 and is_instance_valid(record.body):
			candidates.append(record)
	candidates.sort_custom(func(a: Debris, b: Debris) -> bool:
		if a.small != b.small:
			return a.small
		return a.age > b.age)
	for record in candidates:
		if total <= limit:
			break
		_begin_fade(record)
		total -= record.pieces


## Number of loose pieces that are not fading out.
func get_loose_piece_count() -> int:
	var total := 0
	for record in records:
		if record.fading < 0.0 and is_instance_valid(record.body):
			total += record.pieces
	return total


func get_body_count() -> int:
	var total := 0
	for record in records:
		if is_instance_valid(record.body):
			total += 1
	return total


func _begin_fade(record: Debris) -> void:
	record.fading = 0.0
	# A fading piece no longer collides, so that nothing snags on a shrinking piece.
	record.body.collision_layer = 0
	record.body.collision_mask = 0
	record.body.freeze_mode = RigidBody3D.FREEZE_MODE_STATIC
	record.body.freeze = true
