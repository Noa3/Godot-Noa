@tool
class_name Destructible3D
extends RigidBody3D
## Something that breaks: a wall, a pillar, a crate, a window, a vase.
##
## You prepare the pieces once in the editor (press Fracture). At run time nothing is cut; the thing
## stays one mesh with one collision shape until it is hit, so a level full of intact walls costs as
## much as a level of plain walls. A hit ([method damage], an explosion, or a heavy contact) weakens
## the bonds between the pieces near it. A bond breaks when the hit's impulse exceeds the bond's
## strength times its area. Pieces that are no longer connected to the anchored part fall off as
## loose rigid bodies; the rest stays standing.
##
## The number of loose pieces is limited (see [DestructionSettings]): the oldest and smallest fade
## away first, pieces that came to rest freeze, tiny pieces turn to dust on lower quality levels.

## Something was hit hard enough to count. [param point] is in the world.
signal damaged(point: Vector3, impulse: float)
## Pieces came loose. [param loose] is the number of pieces that left this body in this break.
signal broke(loose: int)
## A tiny piece was dropped as dust at [param point] (world) instead of becoming a piece. Spawn a puff of
## particles here if you like.
signal piece_dust(point: Vector3, size: float)
## Every piece has come loose and nothing is left standing.
signal collapsed

enum Strength { GLASS, WOOD, BRICK, CONCRETE, STONE, CUSTOM }
enum Anchor { NONE, BOTTOM, TOP }
enum Pattern { EVEN, CLUSTERED }

## Bond strength in kilogram metres per second per square metre of bond, for each [enum Strength].
const STRENGTHS := [40.0, 200.0, 450.0, 900.0, 1600.0]

@export_group("Pieces")
## The intact mesh. The editor cuts this one.
@export var source_mesh: Mesh:
	set(value):
		source_mesh = value
		_rebuild_view()
## The pieces made by Fracture. Save it as a .res file to share it between copies.
@export var fracture_data: FractureData:
	set(value):
		fracture_data = value
		_built = false
		_rebuild_view()
		if value != null and is_inside_tree() and not Engine.is_editor_hint():
			_prepare_runtime()
## Material for the cut faces (the inside of the pieces).
@export var inner_material: Material
## Collision shape of the intact thing. Empty = the convex hull of the source mesh. For a concave
## shape (an arch) give a shape of your own.
@export var intact_shape: Shape3D
@export_range(2, 400, 1) var piece_count := 24
@export var fracture_seed := 1
@export var pattern := Pattern.EVEN
## Where the pieces are smallest with Pattern CLUSTERED (in the mesh's space).
@export var focus := Vector3.ZERO
@export_tool_button("Fracture", "Mesh") var _fracture_button := fracture_in_editor
## Moves the pieces apart in the editor to see them. 0 = intact.
@export_range(0.0, 1.0, 0.01) var preview_spread := 0.0:
	set(value):
		preview_spread = value
		_update_preview()

@export_group("Strength")
@export var strength := Strength.BRICK:
	set(value):
		strength = value
		if value != Strength.CUSTOM:
			bond_strength = STRENGTHS[value]
## Impulse per square metre of bond that holds two pieces together. Set by Strength unless it is CUSTOM.
@export var bond_strength := 450.0
## Hits with a smaller impulse do nothing. A thrown ball is a few; a car is hundreds.
@export var impact_threshold := 3.0
## Which pieces are held by the world: those at the bottom (a wall), the top (a hanging sign) or none.
@export var anchor := Anchor.BOTTOM
## How far from the bottom or top (in metres, in the mesh's space) a piece counts as anchored.
@export_range(0.0, 5.0, 0.01, "suffix:m") var anchor_depth := 0.05
## Break by itself when something hits it hard enough (needs Contact Monitor, which is switched on).
@export var break_on_contact := true

@export_group("Debris")
## Seconds before loose pieces fade. 0 = from the quality level.
@export_range(0.0, 600.0, 0.5, "suffix:s") var debris_lifetime := 0.0
## Pieces smaller than this fraction of the average piece are "small": they collide with the world only
## and may become dust on lower quality levels.
@export_range(0.0, 1.0, 0.01) var small_fraction := 0.35

## Mass of the whole thing before it broke.
var intact_mass := 1.0

var _intact_view: MeshInstance3D
var _intact_collision: CollisionShape3D
var _preview_root: Node3D
var _built := false
var _piece_nodes: Array[MeshInstance3D] = []
var _piece_collisions: Array[CollisionShape3D] = []
var _alive := PackedByteArray()          # 1 while the piece is still on this body
var _bond_alive := PackedByteArray()
var _bond_damage := PackedFloat32Array()
var _bond_centres := PackedVector3Array()
var _bond_lists: Array = []              # per piece: the bonds it is in
var _anchored := PackedByteArray()
var _queue: Array = []                   # components waiting for their body
var _rng := RandomNumberGenerator.new()
var _small_threshold := 0.0
var _total_volume := 1.0
var _loose_total := 0


func _ready() -> void:
	_rebuild_view()
	if Engine.is_editor_hint():
		return
	intact_mass = mass
	_rng.randomize()
	if fracture_data != null:
		_prepare_runtime()


func _physics_process(_delta: float) -> void:
	if Engine.is_editor_hint() or _queue.is_empty():
		return
	for i in mini(DestructionSettings.get_spawn_per_frame(), _queue.size()):
		_spawn_component(_queue.pop_front())


func _integrate_forces(state: PhysicsDirectBodyState3D) -> void:
	if Engine.is_editor_hint() or not break_on_contact or fracture_data == null:
		return
	for i in state.get_contact_count():
		var impulse := state.get_contact_impulse(i).length()
		if impulse > impact_threshold:
			damage(state.get_contact_local_position(i), impulse)


func _get_configuration_warnings() -> PackedStringArray:
	var warnings := PackedStringArray()
	if source_mesh == null:
		warnings.append(tr("Set Source Mesh, then press Fracture."))
	elif fracture_data == null:
		warnings.append(tr("Press Fracture to cut the mesh into pieces."))
	return warnings


# ---- hits -------------------------------------------------------------------------------------------

## Hits the thing at a point of the world with [param impulse] (kilogram metres per second: the mass of
## the hitter times its speed). [param radius] is how far the hit reaches in metres; 0 = from the
## impulse. Returns the number of pieces that came loose.
func damage(world_point: Vector3, impulse: float, radius := 0.0) -> int:
	if fracture_data == null or impulse < impact_threshold:
		return 0
	_ensure_built()
	var local := to_local(world_point)
	if radius <= 0.0:
		radius = clampf(sqrt(impulse) * 0.12, 0.15, fracture_data.bounds.size.length())
	damaged.emit(world_point, impulse)
	var broken_bonds := false
	for b in fracture_data.get_bond_count():
		if _bond_alive[b] == 0:
			continue
		var distance := _bond_centres[b].distance_to(local)
		if distance > radius:
			continue
		var falloff := 1.0 - pow(distance / radius, 2.0)
		_bond_damage[b] += impulse * falloff
		if _bond_damage[b] >= bond_strength * fracture_data.bond_areas[b]:
			_bond_alive[b] = 0
			broken_bonds = true
	if not broken_bonds:
		return 0
	return _release(local, impulse)


## Blows the thing up from [param world_origin]: [param strength_impulse] at the centre, falling off
## to nothing at [param radius] metres.
func explode(world_origin: Vector3, strength_impulse: float, radius: float) -> int:
	return damage(world_origin, strength_impulse, radius)


## Breaks the bonds of every piece that is within [param radius] of the point at once.
func shatter_at(world_point: Vector3, radius: float) -> int:
	return damage(world_point, bond_strength * 100.0, radius)


## Number of pieces that are still on this body (the standing part).
func get_standing_piece_count() -> int:
	if not _built:
		return fracture_data.get_piece_count() if fracture_data != null else 0
	var count := 0
	for a in _alive:
		count += a
	return count


## True once the thing broke at least once.
func is_broken() -> bool:
	return _built


## Cuts [member source_mesh] into pieces and keeps them in [member fracture_data].
func fracture_in_editor() -> void:
	if source_mesh == null:
		push_warning("Destructible3D: set Source Mesh first.")
		return
	var data := FractureTool.fracture(source_mesh, piece_count, fracture_seed, pattern as FractureTool.Pattern, focus)
	for warning in FractureTool.last_warnings.slice(0, 5):
		push_warning("Destructible3D: " + warning)
	if data == null:
		return
	fracture_data = data
	update_configuration_warnings()
	notify_property_list_changed()


# ---- building the standing thing -----------------------------------------------------------------------

func _rebuild_view() -> void:
	if not is_inside_tree():
		return
	if _intact_view != null:
		_intact_view.queue_free()
		_intact_view = null
	if _intact_collision != null:
		_intact_collision.queue_free()
		_intact_collision = null
	if _built or source_mesh == null:
		return
	_intact_view = MeshInstance3D.new()
	_intact_view.name = "IntactMesh"
	_intact_view.mesh = source_mesh
	add_child(_intact_view, false, Node.INTERNAL_MODE_BACK)
	_intact_collision = CollisionShape3D.new()
	_intact_collision.name = "IntactShape"
	_intact_collision.shape = intact_shape if intact_shape != null else source_mesh.create_convex_shape(true, true)
	add_child(_intact_collision, false, Node.INTERNAL_MODE_BACK)
	_update_preview()


func _update_preview() -> void:
	if not Engine.is_editor_hint() or not is_inside_tree():
		return
	if _preview_root != null:
		_preview_root.queue_free()
		_preview_root = null
	if preview_spread <= 0.0 or fracture_data == null:
		if _intact_view != null:
			_intact_view.visible = true
		return
	if _intact_view != null:
		_intact_view.visible = false
	_preview_root = Node3D.new()
	add_child(_preview_root, false, Node.INTERNAL_MODE_BACK)
	var centre := fracture_data.bounds.get_center()
	for i in fracture_data.get_piece_count():
		var node := _make_piece_node(i)
		node.position = fracture_data.piece_origins[i] + (fracture_data.piece_origins[i] - centre) * preview_spread * 1.5
		_preview_root.add_child(node)


func _make_piece_node(i: int) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	var mesh := fracture_data.piece_meshes[i]
	node.mesh = mesh
	var sources := fracture_data.piece_surface_sources[i]
	for s in mesh.get_surface_count():
		var source := sources[s]
		if source < 0:
			if inner_material != null:
				node.set_surface_override_material(s, inner_material)
			elif source_mesh != null and source_mesh.surface_get_material(0) != null:
				node.set_surface_override_material(s, source_mesh.surface_get_material(0))
		elif source < fracture_data.outer_materials.size() and fracture_data.outer_materials[source] != null:
			node.set_surface_override_material(s, fracture_data.outer_materials[source])
	node.position = fracture_data.piece_origins[i]
	return node


func _prepare_runtime() -> void:
	var data := fracture_data
	_alive.resize(data.get_piece_count())
	_alive.fill(1)
	_bond_alive.resize(data.get_bond_count())
	_bond_alive.fill(1)
	_bond_damage.resize(data.get_bond_count())
	_bond_damage.fill(0.0)
	_bond_centres.resize(data.get_bond_count())
	_bond_lists.clear()
	for i in data.get_piece_count():
		_bond_lists.append(PackedInt32Array())
	for b in data.get_bond_count():
		_bond_centres[b] = (data.piece_origins[data.bond_a[b]] + data.piece_origins[data.bond_b[b]]) * 0.5
		_bond_lists[data.bond_a[b]].append(b)
		_bond_lists[data.bond_b[b]].append(b)
	_total_volume = maxf(data.get_total_volume(), 1e-9)
	_small_threshold = small_fraction * _total_volume / maxf(data.get_piece_count(), 1)
	_anchored.resize(data.get_piece_count())
	_anchored.fill(0)
	if anchor != Anchor.NONE:
		for i in data.get_piece_count():
			var piece_bounds := data.piece_bounds[i]
			if anchor == Anchor.BOTTOM and piece_bounds.position.y <= data.bounds.position.y + anchor_depth:
				_anchored[i] = 1
			elif anchor == Anchor.TOP and piece_bounds.end.y >= data.bounds.end.y - anchor_depth:
				_anchored[i] = 1
		# An anchored thing does not move: the body is frozen until it is needed.
		freeze_mode = RigidBody3D.FREEZE_MODE_KINEMATIC
		freeze = true
	contact_monitor = break_on_contact
	max_contacts_reported = maxi(max_contacts_reported, 8)
	custom_integrator = false


## Replaces the intact mesh by the pieces, once, at the first hit.
func _ensure_built() -> void:
	if _built:
		return
	_built = true
	if _intact_view != null:
		_intact_view.queue_free()
		_intact_view = null
	if _intact_collision != null:
		_intact_collision.queue_free()
		_intact_collision = null
	_piece_nodes.clear()
	_piece_collisions.clear()
	for i in fracture_data.get_piece_count():
		var node := _make_piece_node(i)
		add_child(node)
		_piece_nodes.append(node)
		var collision := CollisionShape3D.new()
		collision.shape = fracture_data.piece_shapes[i]
		collision.position = fracture_data.piece_origins[i]
		add_child(collision)
		_piece_collisions.append(collision)
	_loose_total = 0


# ---- breaking ------------------------------------------------------------------------------------------

## After bonds broke: the pieces that are no longer connected to the anchored part (or, without an
## anchor, to the biggest part) leave this body. Returns how many pieces left.
func _release(local_point: Vector3, impulse: float) -> int:
	var data := fracture_data
	var count := data.get_piece_count()
	# Connected components of the standing pieces over the bonds that are left.
	var component := PackedInt32Array()
	component.resize(count)
	component.fill(-1)
	var components: Array = []  # each: Array of piece indices
	for start in count:
		if _alive[start] == 0 or component[start] >= 0:
			continue
		var members: Array = []
		var stack := [start]
		component[start] = components.size()
		while not stack.is_empty():
			var piece: int = stack.pop_back()
			members.append(piece)
			for b in _bond_lists[piece]:
				if _bond_alive[b] == 0:
					continue
				var other: int = data.bond_b[b] if data.bond_a[b] == piece else data.bond_a[b]
				if _alive[other] == 1 and component[other] < 0:
					component[other] = components.size()
					stack.append(other)
		components.append(members)
	# Which component stays on this body.
	var keep := -1
	if anchor != Anchor.NONE:
		# Anchored pieces hold their component; several anchored components all stay.
		pass
	else:
		var best := -1.0
		for k in components.size():
			var volume := 0.0
			for piece in components[k]:
				volume += data.piece_volumes[piece]
			if volume > best:
				best = volume
				keep = k
	var released := 0
	for k in components.size():
		var members: Array = components[k]
		var held := k == keep
		if anchor != Anchor.NONE:
			held = false
			for piece in members:
				if _anchored[piece] == 1:
					held = true
					break
		if held:
			continue
		for piece in members:
			_alive[piece] = 0
		_queue.append({"pieces": members, "point": local_point, "impulse": impulse})
		released += members.size()
	if released > 0:
		broke.emit(released)
		_update_body_mass()
		if get_standing_piece_count() == 0:
			collapsed.emit()
	return released


func _update_body_mass() -> void:
	var volume := 0.0
	for i in _alive.size():
		if _alive[i] == 1:
			volume += fracture_data.piece_volumes[i]
	if anchor == Anchor.NONE:
		mass = maxf(intact_mass * volume / _total_volume, 0.001)


## Makes the loose body of one component: the pieces move over from this body.
func _spawn_component(entry: Dictionary) -> void:
	if not is_inside_tree():
		return
	var data := fracture_data
	var members: Array = entry["pieces"]
	var volume := 0.0
	var centre := Vector3.ZERO
	for piece in members:
		volume += data.piece_volumes[piece]
		centre += data.piece_origins[piece] * data.piece_volumes[piece]
	centre /= maxf(volume, 1e-12)
	var is_small := members.size() == 1 and volume < _small_threshold
	# Dust: on lower quality levels a share of the small pieces just vanishes.
	if is_small and _rng.randf() > DestructionSettings.get_keep_small():
		for piece in members:
			_piece_nodes[piece].queue_free()
			_piece_collisions[piece].queue_free()
		piece_dust.emit(to_global(centre), pow(volume, 1.0 / 3.0))
		return
	var body := RigidBody3D.new()
	body.name = "Debris"
	body.top_level = true
	body.collision_layer = DestructionSettings.DEBRIS_LAYER if is_small else (collision_layer | DestructionSettings.DEBRIS_LAYER)
	body.collision_mask = (collision_mask & ~DestructionSettings.DEBRIS_LAYER) if is_small else (collision_mask | DestructionSettings.DEBRIS_LAYER)
	body.mass = maxf(intact_mass * volume / _total_volume, 0.001)
	get_parent().add_child(body)
	body.global_transform = global_transform
	var visuals: Array[Node3D] = []
	for piece in members:
		_piece_nodes[piece].reparent(body, false)
		_piece_collisions[piece].reparent(body, false)
		visuals.append(_piece_nodes[piece])
	# Start with the velocity of this body, plus a push away from the hit.
	body.linear_velocity = linear_velocity
	body.angular_velocity = angular_velocity
	var away: Vector3 = centre - (entry["point"] as Vector3)
	away = away.normalized() if away.length() > 0.001 else Vector3.UP
	var push := minf(float(entry["impulse"]) * 0.4 / maxf(body.mass, 0.05), 10.0)
	body.linear_velocity += global_transform.basis * away * push
	body.angular_velocity += Vector3(_rng.randf_range(-1, 1), _rng.randf_range(-1, 1), _rng.randf_range(-1, 1)) * minf(push * 0.3, 4.0)
	DestructionManager.ensure(get_tree()).register(body, members.size(), is_small, visuals)
	_loose_total += members.size()
