class_name FluidSolver
extends RefCounted
## Common part of the CPU and the GPU solver: the numbers of the simulation (kernel radius, mass, rest density,
## grid) and the description of colliders. A solver simulates particles with position based fluids:
## every step the particles move with gravity, are pushed apart where the liquid would be compressed and are
## pushed out of colliders; the new velocity is the distance they really moved. 2D and 3D use the same code
## (2D keeps every particle at z = 0).

const COLLIDER_SPHERE := 0
const COLLIDER_BOX := 1
const COLLIDER_CAPSULE := 2
const COLLIDER_PLANE := 3
const COLLIDER_CYLINDER := 4
const FLAG_INVERTED := 1
const FLAG_DRAIN := 2
const MAX_COLLIDERS := 64
const FLAG_KILL_BELOW := 1

var settings: FluidSettings
var dim := 3
var bmin := Vector3.ZERO
var bmax := Vector3.ONE
var capacity := 0
var substeps := 2
var iterations := 3

var spacing := 0.02
var h := 0.04
var mass := 0.001
var rho0 := 1000.0
var poly6_coef := 0.0
var spiky_coef := 0.0
var neighbours_at_rest := 30
var tensile_k := 0.0
var tensile_ref := 1.0
var relax_eps := 1.0
var cell_cap := 32
var grid_origin := Vector3.ZERO
var grid_dim := Vector3i.ONE
var gravity := Vector3(0.0, -9.81, 0.0)
var max_speed := 25.0
var kill_below := false
var force_scale := 1.0
var colliders: Array = []
## Number of particles that were placed so far (ring position).
var spawned_total := 0
var next_slot := 0


## Fixes all numbers. spacing_override > 0 replaces the spacing of the settings.
func configure(p_settings: FluidSettings, p_dim: int, p_bmin: Vector3, p_bmax: Vector3, p_capacity: int, p_gravity: Vector3) -> void:
	settings = p_settings
	dim = p_dim
	bmin = p_bmin
	bmax = p_bmax
	if dim == 2:
		bmax.z = bmin.z
	capacity = p_capacity
	gravity = p_gravity * settings.gravity_scale
	spacing = settings.particle_spacing if dim == 3 else settings.particle_spacing_2d
	h = spacing * (2.0 if dim == 3 else 2.5)
	cell_cap = 32 if dim == 3 else 24
	poly6_coef = FluidMath.poly6_coef(h, dim)
	spiky_coef = FluidMath.spiky_coef(h, dim)
	var phys := settings.density if dim == 3 else settings.density_2d
	mass = phys * pow(spacing, dim)
	rho0 = mass * FluidMath.lattice_sum(spacing, h, dim)
	neighbours_at_rest = FluidMath.lattice_neighbours(spacing, h, dim)
	relax_eps = 1.5 / (h * h)
	tensile_k = 0.0001
	tensile_ref = FluidMath.poly6(pow(0.2 * h, 2.0), h, poly6_coef)
	max_speed = settings.max_speed if dim == 3 else settings.max_speed_2d
	# Impulses of one frame are summed as integers on the GPU: scale so that one particle's push is about 1000 counts.
	var typical := mass * spacing * 0.1 / (1.0 / 120.0)
	force_scale = 1000.0 / typical
	grid_origin = bmin
	var size := bmax - bmin
	grid_dim = Vector3i(maxi(1, ceili(size.x / h)), maxi(1, ceili(size.y / h)), 1 if dim == 2 else maxi(1, ceili(size.z / h)))


func cell_count() -> int:
	return grid_dim.x * grid_dim.y * grid_dim.z


## Number of particles a block of the given size holds at rest.
func particles_for_volume(volume: float) -> int:
	return int(volume / pow(spacing, dim))


## Description of a collider as understood by both solvers (see fluid_colliders.glslinc).
static func make_collider(type: int, flags: int, center: Vector3, basis: Basis, radius: float, extents: Vector3, lin_vel := Vector3.ZERO, ang_vel := Vector3.ZERO) -> Dictionary:
	return {
		"type": type,
		"flags": flags,
		"center": center,
		"basis": basis.orthonormalized(),
		"radius": radius,
		"extents": extents,
		"lin_vel": lin_vel,
		"ang_vel": ang_vel,
	}


static func make_plane(normal: Vector3, offset: float) -> Dictionary:
	var n := normal.normalized()
	var d := make_collider(COLLIDER_PLANE, 0, n * offset, Basis.IDENTITY, 0.0, n)
	d["offset"] = offset
	return d


static func encode_colliders(list: Array) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(maxi(1, list.size()) * 32)
	out.fill(0.0)
	for k in list.size():
		var c: Dictionary = list[k]
		var o := k * 32
		out[o] = float(c["type"])
		out[o + 1] = float(c["flags"])
		var center: Vector3 = c["center"]
		out[o + 4] = center.x
		out[o + 5] = center.y
		out[o + 6] = center.z
		out[o + 7] = c["radius"]
		var e: Vector3 = c["extents"]
		out[o + 8] = e.x
		out[o + 9] = e.y
		out[o + 10] = e.z
		if int(c["type"]) == COLLIDER_PLANE:
			var pn: Vector3 = c["extents"]
			out[o + 11] = c["offset"]
			out[o + 8] = pn.x
			out[o + 9] = pn.y
			out[o + 10] = pn.z
		elif int(c["type"]) == COLLIDER_CAPSULE or int(c["type"]) == COLLIDER_CYLINDER:
			out[o + 8] = e.x
		var b: Basis = c["basis"]
		# Rows of the world-to-local rotation are the columns of the local-to-world rotation.
		out[o + 12] = b.x.x
		out[o + 13] = b.x.y
		out[o + 14] = b.x.z
		out[o + 16] = b.y.x
		out[o + 17] = b.y.y
		out[o + 18] = b.y.z
		out[o + 20] = b.z.x
		out[o + 21] = b.z.y
		out[o + 22] = b.z.z
		var lv: Vector3 = c["lin_vel"]
		out[o + 24] = lv.x
		out[o + 25] = lv.y
		out[o + 26] = lv.z
		var av: Vector3 = c["ang_vel"]
		out[o + 28] = av.x
		out[o + 29] = av.y
		out[o + 30] = av.z
	return out


## Signed distance of a collider description at a point (the CPU solver uses it; the GPU kernel has the same function).
static func collider_sdf(c: Dictionary, p: Vector3) -> float:
	var type: int = c["type"]
	if type == COLLIDER_PLANE:
		var n: Vector3 = c["extents"]
		return p.dot(n) - float(c["offset"])
	var b: Basis = c["basis"]
	var d: Vector3 = p - (c["center"] as Vector3)
	var l := Vector3(b.x.dot(d), b.y.dot(d), b.z.dot(d))
	var r: float = c["radius"]
	var e: Vector3 = c["extents"]
	match type:
		COLLIDER_SPHERE:
			return l.length() - r
		COLLIDER_BOX:
			var q := l.abs() - e
			return Vector3(maxf(q.x, 0.0), maxf(q.y, 0.0), maxf(q.z, 0.0)).length() + minf(maxf(q.x, maxf(q.y, q.z)), 0.0)
		COLLIDER_CAPSULE:
			var y := clampf(l.y, -e.x, e.x)
			return (l - Vector3(0.0, y, 0.0)).length() - r
		_:
			var qx := Vector2(l.x, l.z).length() - r
			var qy := absf(l.y) - e.x
			return minf(maxf(qx, qy), 0.0) + Vector2(maxf(qx, 0.0), maxf(qy, 0.0)).length()


func set_colliders(list: Array) -> void:
	colliders = list


## Places new particles (ring buffer: when the budget is full the oldest are replaced).
func spawn(_positions: PackedVector3Array, _velocities: PackedVector3Array) -> void:
	pass


func step(_delta: float) -> void:
	pass


## Impulse the liquid gave to the colliders since the last call, as an average force over tick_delta:
## for each collider force (xyz, N) and torque (xyz, N·m) about its center. The GPU solver reads the numbers back
## one or two frames late; no impulse is lost, it arrives with the next call.
func take_collider_forces(_tick_delta: float) -> PackedFloat32Array:
	return PackedFloat32Array()


## Debug and tests: positions of the living particles (waits for the GPU).
func read_positions() -> PackedVector3Array:
	return PackedVector3Array()


func read_velocities() -> PackedVector3Array:
	return PackedVector3Array()


func free_resources() -> void:
	pass


func is_gpu() -> bool:
	return false
