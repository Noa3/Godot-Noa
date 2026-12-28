@tool
class_name SoftRegion3D
extends Node
## One soft part of a character: a belly, a layer of fat on an arm, a muscle, a cheek. It belongs to
## a [SoftBodyRig3D] (put it under the rig as a child). Where and how strongly it is soft is painted
## on the mesh with the paint tool ([member mask]); how it feels is a material ([member tissue]) and a
## few sliders.
##
## The region is simulated as a small lattice of particles inside the painted skin. The skeleton
## carries the lattice along, a spring pulls each particle back to the pose, the lattice keeps its
## volume, and colliders (hands, a chair, the floor) push it aside. The mesh follows the particles.

enum Cost { LOW, MEDIUM, HIGH }

## The painted weights: for every vertex how much it belongs to this region.
@export var mask: SoftRegionMask
## The material the region is made of. It sets the speed of the wobble, how fast it settles, how stiff
## the lattice is and how far parts may move.
@export var tissue := SoftTissue.Kind.FAT_SOFT
@export var enabled := true
## Regions with a higher priority keep simulating when there is a budget shortage (the main character: 10).
@export var priority := 0

@export_group("Feel")
## Faster or slower wobble (1 = the material's own speed).
@export_range(0.25, 4.0, 0.05) var wobble_speed := 1.0
## How quickly the wobble dies out (1 = the material's own damping, 0 = never).
@export_range(0.0, 4.0, 0.05) var settling := 1.0
## Stiffness of the tissue against stretching and squeezing (below 1 it dents and bulges more).
@export_range(0.25, 4.0, 0.05) var firmness := 1.0
## How far a part may leave the pose, relative to the material's own limit.
@export_range(0.0, 3.0, 0.05) var reach := 1.0
## How strongly gravity pulls when the body turns (lying down, bending over). 0 = not at all.
@export_range(0.0, 2.0, 0.05) var gravity_effect := 1.0
## How much of the simulated movement shows on the mesh (a master fader for the region).
@export_range(0.0, 1.0, 0.01) var strength := 1.0

@export_group("Lattice")
## Cell size relative to the quality level (below 1 = finer and slower, above 1 = coarser and faster).
@export_range(0.5, 3.0, 0.05) var cell_scale := 1.0
## Layers of cells behind and in front of the painted surface. 0 = a thin shell; 1 gives the tissue
## more volume to push around (a little slower).
@export_range(0, 2, 1) var depth_layers := 0
## Radius of a particle for collisions, in cells.
@export_range(0.0, 2.0, 0.05) var contact_size := 0.6

# --- Runtime state, set up by the rig. ---
var lattice: SoftLattice
var solver: SoftSolver
## Offset (in texels) of this region in the rig's displacement atlas.
var atlas_offset := 0
## Grid position (x, y, z) of every particle in the atlas, 3 ints per particle.
var particle_texel := PackedInt32Array()
## For every particle four slots into [member job_mats] (-1 = none).
var slots := PackedInt32Array()
## The skin bind indices that the region needs (slot i = skin bind index slot_binds[i]).
var slot_binds := PackedInt32Array()
## Names of the skeleton bones that hold the region (for ignoring their own colliders).
var bone_names := PackedStringArray()
## Result of the last job: displacement of every particle in the vertex space of the mesh.
var displacement := PackedVector3Array()

# Job input, filled by the rig on the main thread before the task starts.
var job_mats: Array[Transform3D] = []
var job_to_out := Basis.IDENTITY
var job_dt := 1.0 / 60.0
var job_substeps := 4
var job_gravity := Vector3(0.0, -9.8, 0.0)
var job_external := Vector3.ZERO
var job_impulses: Array = []
## Colliders for this job: [kinds, a, b, radii] (see SoftSolver.set_colliders).
var job_colliders: Array = []
var last_job_usec := 0
var job_first := true

## Set by the job when the displacement changed (the rig then uploads the atlas).
var changed := false
## Name of the gravity direction in the rest space of the mesh (unit vector).
var rest_gravity := Vector3.DOWN
var awake := true
var _settled_frames := 0
var _gravity_share := 1.0
var _teleport_distance := 0.6


## Builds the lattice and the solver. Called by the rig. [param data] has the mesh data, [param cell]
## the cell size for this quality level, [param max_particles] the budget.
func build(data: SoftMeshData, cell: float, max_particles: int, gravity_dir_in_rest_space: Vector3) -> bool:
	lattice = null
	solver = null
	if mask == null or not mask.matches(data.counts):
		return false
	var weights := PackedFloat32Array()
	for s in data.counts.size():
		weights.append_array(mask.get_weights(s))
	var cell_size := cell * cell_scale
	lattice = SoftLattice.build(data.all_positions, weights, data.all_bones, data.all_bone_weights, data.bones_per_vertex,
			cell_size, 0.02, max_particles, depth_layers)
	if not lattice.is_valid():
		lattice = null
		return false
	var params := SoftTissue.get_parameters(tissue)
	var mass: float = float(params["density"]) * pow(lattice.cell, 3.0)
	solver = SoftSolver.new()
	solver.setup(lattice, mass, float(params["frequency"]) * wobble_speed,
			float(params["edge_frequency"]) * firmness, float(params["volume_frequency"]) * firmness)
	solver.damping = float(params["damping"]) * settling
	solver.max_offset = float(params["max_offset"]) * lattice.cell * reach
	solver.particle_radius = lattice.cell * contact_size
	_gravity_share = float(params["gravity"]) * gravity_effect
	_teleport_distance = maxf(0.5, lattice.cell * 12.0)
	rest_gravity = gravity_dir_in_rest_space.normalized()
	# Slots: the skin bones that the particles use.
	var slot_of := {}
	slot_binds = PackedInt32Array()
	slots.resize(lattice.particle_count() * 4)
	slots.fill(-1)
	for k in lattice.particle_count():
		for j in 4:
			var bind := lattice.skin_bones[k * 4 + j]
			if bind < 0 or lattice.skin_weights[k * 4 + j] <= 0.0:
				continue
			if not slot_of.has(bind):
				slot_of[bind] = slot_binds.size()
				slot_binds.append(bind)
			slots[k * 4 + j] = slot_of[bind]
	particle_texel.resize(lattice.particle_count() * 3)
	for k in lattice.particle_count():
		var g := lattice.to_grid(lattice.rest[k]).round()
		particle_texel[k * 3] = int(g.x)
		particle_texel[k * 3 + 1] = int(g.y)
		particle_texel[k * 3 + 2] = int(g.z)
	displacement.resize(lattice.particle_count())
	displacement.fill(Vector3.ZERO)
	job_first = true
	_settled_frames = 0
	return true


## Pushes the particles near [param world_point] (within [param radius]) with a change of speed in
## metres per second. For a poke, a hit or a slap; the region wobbles and settles by itself.
func add_impulse(world_point: Vector3, velocity_change: Vector3, radius := 0.08) -> void:
	job_impulses.append([world_point, velocity_change, radius])
	_settled_frames = 0


## Where particle [param index] is in the world now (as of the last job).
func get_particle_position(index: int) -> Vector3:
	if solver == null or index < 0 or index >= solver.count:
		return Vector3.ZERO
	return solver.x[index]


func get_particle_count() -> int:
	return 0 if solver == null else solver.count


## The largest distance in metres of any particle from the pose the skeleton gives it, as of the last job.
func get_peak_offset() -> float:
	return 0.0 if solver == null else solver.last_offset


## Runs the job and measures how long it took (the task that the rig starts).
func run_timed() -> void:
	var start := Time.get_ticks_usec()
	run_job()
	last_job_usec = Time.get_ticks_usec() - start


## Runs on a worker thread (or inline): computes the targets from the skeleton snapshot, steps the
## solver and writes [member displacement]. Touches nothing but the region's own arrays.
func run_job() -> void:
	var n := lattice.particle_count()
	var tgt := PackedVector3Array()
	tgt.resize(n)
	var accel := solver.particle_acceleration
	var mats := job_mats
	var fallback := mats[0] if mats.size() > 0 else Transform3D.IDENTITY
	var g_len := job_gravity.length() * _gravity_share
	var g_dir := job_gravity.normalized() if job_gravity.length() > 0.0 else Vector3.DOWN
	var rest_g := rest_gravity
	var rest_pos := lattice.rest
	var weights := lattice.skin_weights
	for k in n:
		var pos := Vector3.ZERO
		var gb := Vector3.ZERO
		var wsum := 0.0
		for j in 4:
			var slot := slots[k * 4 + j]
			if slot < 0:
				continue
			var w := weights[k * 4 + j]
			var m := mats[slot]
			pos += (m * rest_pos[k]) * w
			gb += (m.basis * rest_g) * w
			wsum += w
		if wsum <= 0.0:
			pos = fallback * rest_pos[k]
			gb = fallback.basis * rest_g
		tgt[k] = pos
		# Gravity relative to the rest pose: zero while the body stands as it was made.
		var along := gb.normalized() if gb.length_squared() > 1e-12 else g_dir
		accel[k] = (g_dir - along) * g_len
	solver.particle_acceleration = accel
	var teleport := job_first
	if not teleport:
		var biggest := 0.0
		var move := 0.0
		for k in n:
			biggest = maxf(biggest, tgt[k].distance_squared_to(solver.target[k]))
		move = sqrt(biggest)
		if move > _teleport_distance:
			teleport = true
		elif move < 0.0002 and solver.last_speed < 1e-6 and solver.last_offset < 0.0003 and job_impulses.is_empty() and not _has_colliders():
			_settled_frames += 1
		else:
			_settled_frames = 0
	if teleport:
		solver.snap(tgt)
		job_first = false
		_settled_frames = 0
		changed = true
	elif _settled_frames > 8:
		# Nothing moves: keep the pose and do not upload.
		solver.set_target(tgt)
		changed = false
		return
	else:
		solver.set_target(tgt)
		for impulse: Array in job_impulses:
			_apply_impulse(impulse[0], impulse[1], impulse[2])
		job_impulses.clear()
		solver.external_acceleration = job_external
		if job_colliders.size() == 4:
			solver.set_colliders(job_colliders[0], job_colliders[1], job_colliders[2], job_colliders[3])
		solver.step(job_dt, job_substeps)
		changed = true
	var out_basis := job_to_out
	var px := solver.x
	for k in n:
		displacement[k] = out_basis * (px[k] - tgt[k])


## True when a collider is close enough to matter (a region with one near it does not go to sleep).
func _has_colliders() -> bool:
	return job_colliders.size() == 4 and not (job_colliders[0] as PackedInt32Array).is_empty()


func _apply_impulse(world_point: Vector3, velocity_change: Vector3, radius: float) -> void:
	for k in solver.count:
		if solver.inv_mass[k] == 0.0:
			continue
		var d := solver.x[k].distance_to(world_point)
		if d < radius:
			solver.v[k] += velocity_change * (1.0 - d / radius)
