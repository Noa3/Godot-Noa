class_name SoftSolver
extends RefCounted
## The solver behind a soft region: extended position based dynamics (XPBD) on the particles of a
## [SoftLattice], in small steps. It works on plain arrays so that it can run on a worker thread and
## be tested without a scene.
##
## Each particle is pulled towards the place the skeleton would carry it (the target) by a spring
## whose softness is painted. Between the particles, edge constraints keep the lattice together and
## tetrahedron constraints keep the volume of every cell, so that a dent pushes material to the sides
## and the tissue returns to its shape. Colliders (hands, a chair, the ground) push particles out.

const COLLIDER_SPHERE := 0
const COLLIDER_CAPSULE := 1
const COLLIDER_PLANE := 2

# Lattice data (does not change after setup).
var count := 0
var edges := PackedInt32Array()
var edge_inv_rest := PackedFloat32Array()
var tets := PackedInt32Array()
var tet_rest := PackedFloat32Array()
var inv_mass := PackedFloat32Array()
## Attachment compliance (1 / spring stiffness) per particle in metres per newton.
var attach_compliance := PackedFloat32Array()

# State.
var x := PackedVector3Array()
var v := PackedVector3Array()
var target_prev := PackedVector3Array()
var target := PackedVector3Array()

# Parameters (set by the region before stepping).
var edge_compliance := 0.002
var volume_compliance := 0.0004
## Acceleration per particle in metres per second squared (gravity relative to the rest pose).
var particle_acceleration := PackedVector3Array()
## Share of velocity relative to the pose that is lost per second.
var damping := 3.5
## Extra acceleration (wind, a push) in metres per second squared.
var external_acceleration := Vector3.ZERO
## How far a particle may be from its target, in metres.
var max_offset := 0.06
## Radius of a particle for collisions, in metres.
var particle_radius := 0.02
var friction := 0.3

# Colliders in world space (see set_colliders).
var col_kind := PackedInt32Array()
var col_a := PackedVector3Array()
var col_b := PackedVector3Array()
var col_r := PackedFloat32Array()

## Largest |x - target| of the last step and the sum of squared speeds relative to the pose, for sleeping.
var last_offset := 0.0
var last_speed := 0.0


## Sets the lattice. [param mass_per_particle] is in kilograms, [param frequency] the Hz at which a
## free particle swings on its spring when softness is 1; held particles (softness below the
## threshold) do not move.
func setup(lattice: SoftLattice, mass_per_particle: float, frequency: float, edge_frequency := 7.0, volume_frequency := 16.0) -> void:
	count = lattice.particle_count()
	var cell := lattice.cell
	# Compliance of a relative constraint with the stiffness of a spring of this frequency.
	var omega_edge := TAU * edge_frequency
	var omega_volume := TAU * volume_frequency
	edge_compliance = 1.0 / (mass_per_particle * omega_edge * omega_edge * cell * cell)
	volume_compliance = 1.0 / (mass_per_particle * omega_volume * omega_volume * cell * cell)
	inv_mass.resize(count)
	attach_compliance.resize(count)
	for i in count:
		var s := lattice.softness[i]
		if s < SoftLattice.FREE_THRESHOLD:
			inv_mass[i] = 0.0
			attach_compliance[i] = 0.0
		else:
			inv_mass[i] = 1.0 / mass_per_particle
			# A softer particle swings slower: frequency from 1.8 x (barely soft) down to 1 x (fully soft).
			var f := frequency * lerpf(1.8, 1.0, clampf(s, 0.0, 1.0))
			var omega := TAU * f
			attach_compliance[i] = 1.0 / (mass_per_particle * omega * omega)
	# Constraints between held particles do nothing: leave them out.
	var kept_edges := PackedInt32Array()
	edge_inv_rest = PackedFloat32Array()
	for e in lattice.edge_rest.size():
		var i0 := lattice.edges[e * 2]
		var i1 := lattice.edges[e * 2 + 1]
		if inv_mass[i0] + inv_mass[i1] > 0.0:
			kept_edges.append(i0)
			kept_edges.append(i1)
			edge_inv_rest.append(1.0 / maxf(lattice.edge_rest[e], 1e-6))
	edges = kept_edges
	tets = PackedInt32Array()
	tet_rest = PackedFloat32Array()
	for t in lattice.tet_rest.size():
		var sum := 0.0
		for j in 4:
			sum += inv_mass[lattice.tets[t * 4 + j]]
		if sum > 0.0:
			for j in 4:
				tets.append(lattice.tets[t * 4 + j])
			tet_rest.append(lattice.tet_rest[t])
	x.resize(count)
	v.resize(count)
	target.resize(count)
	target_prev.resize(count)
	particle_acceleration.resize(count)


## Puts the particles on [param positions] without speed (start, teleport).
func snap(positions: PackedVector3Array) -> void:
	for i in count:
		x[i] = positions[i]
		v[i] = Vector3.ZERO
		target[i] = positions[i]
		target_prev[i] = positions[i]


func set_colliders(kinds: PackedInt32Array, a: PackedVector3Array, b: PackedVector3Array, radii: PackedFloat32Array) -> void:
	col_kind = kinds
	col_a = a
	col_b = b
	col_r = radii


## Moves the target to [param new_target] (the old one becomes the previous one).
func set_target(new_target: PackedVector3Array) -> void:
	target_prev = target
	target = new_target


## One frame of [param dt] seconds in [param substeps] small steps.
func step(dt: float, substeps: int) -> void:
	if count == 0 or dt <= 0.0:
		return
	var n := count
	var h := dt / float(substeps)
	var inv_h2 := 1.0 / (h * h)
	var edge_alpha := edge_compliance * inv_h2
	var volume_alpha := volume_compliance * inv_h2
	var keep := exp(-damping * h)
	var external := external_acceleration
	var px := x
	var pv := v
	var p := PackedVector3Array()
	p.resize(n)
	var tb := PackedVector3Array()
	tb.resize(n)
	var edge_count := edges.size() / 2
	var tet_count := tets.size() / 4
	var collide := col_kind.size() > 0
	var radius := particle_radius
	var limit2 := max_offset * max_offset
	var offset_peak := 0.0
	var speed_sum := 0.0
	for s in substeps:
		var f0 := float(s) / substeps
		var f1 := float(s + 1) / substeps
		# Predict.
		for i in n:
			var t_new := target_prev[i].lerp(target[i], f1)
			tb[i] = t_new
			var w := inv_mass[i]
			if w == 0.0:
				p[i] = t_new
			else:
				var t_old := target_prev[i].lerp(target[i], f0)
				var vt := (t_new - t_old) / h
				var vel := pv[i] + (particle_acceleration[i] + external) * h
				vel = vt + (vel - vt) * keep
				p[i] = px[i] + vel * h
		# Spring to the pose.
		for i in n:
			var w := inv_mass[i]
			if w > 0.0:
				var c := p[i] - tb[i]
				p[i] -= c * (w / (w + attach_compliance[i] * inv_h2))
		# Edges (relative stretch).
		for e in edge_count:
			var i0 := edges[e * 2]
			var i1 := edges[e * 2 + 1]
			var w0 := inv_mass[i0]
			var w1 := inv_mass[i1]
			var wsum := w0 + w1
			if wsum == 0.0:
				continue
			var d := p[i0] - p[i1]
			var len := d.length()
			if len < 1e-9:
				continue
			var inv_rest := edge_inv_rest[e]
			var cval := (len - 1.0 / inv_rest) * inv_rest
			var lambda := -cval / (wsum * inv_rest * inv_rest + edge_alpha)
			var corr := d / len * (lambda * inv_rest)
			p[i0] += corr * w0
			p[i1] -= corr * w1
		# Volume of every tetrahedron (relative).
		for t in tet_count:
			var i0 := tets[t * 4]
			var i1 := tets[t * 4 + 1]
			var i2 := tets[t * 4 + 2]
			var i3 := tets[t * 4 + 3]
			var w0 := inv_mass[i0]
			var w1 := inv_mass[i1]
			var w2 := inv_mass[i2]
			var w3 := inv_mass[i3]
			if w0 + w1 + w2 + w3 == 0.0:
				continue
			var p0 := p[i0]
			var e1 := p[i1] - p0
			var e2 := p[i2] - p0
			var e3 := p[i3] - p0
			var g1 := e2.cross(e3) * (1.0 / 6.0)
			var g2 := e3.cross(e1) * (1.0 / 6.0)
			var g3 := e1.cross(e2) * (1.0 / 6.0)
			var g0 := -(g1 + g2 + g3)
			var vol := e1.dot(g1)
			var rest := tet_rest[t]
			var inv_v := 1.0 / rest
			var cval := (vol - rest) * inv_v
			var denom := (w0 * g0.length_squared() + w1 * g1.length_squared() + w2 * g2.length_squared() + w3 * g3.length_squared()) * inv_v * inv_v
			var lambda := -cval / (denom + volume_alpha)
			var k := lambda * inv_v
			p[i0] += g0 * (w0 * k)
			p[i1] += g1 * (w1 * k)
			p[i2] += g2 * (w2 * k)
			p[i3] += g3 * (w3 * k)
		# Colliders and the distance limit, then the new velocity.
		for i in n:
			if inv_mass[i] == 0.0:
				continue
			var pos := p[i]
			if collide:
				pos = _push_out(pos, px[i], radius)
			var off := pos - tb[i]
			var off2 := off.length_squared()
			if off2 > limit2:
				pos = tb[i] + off * (max_offset / sqrt(off2))
			p[i] = pos
		for i in n:
			pv[i] = (p[i] - px[i]) / h
			px[i] = p[i]
	x = px
	v = pv
	for i in n:
		if inv_mass[i] > 0.0:
			offset_peak = maxf(offset_peak, (x[i] - target[i]).length())
			var vt := (target[i] - target_prev[i]) / dt
			speed_sum += (v[i] - vt).length_squared()
	last_offset = offset_peak
	last_speed = speed_sum


func _push_out(pos: Vector3, previous: Vector3, radius: float) -> Vector3:
	for c in col_kind.size():
		var kind := col_kind[c]
		var reach := col_r[c] + radius
		if kind == COLLIDER_SPHERE:
			var d := pos - col_a[c]
			var d2 := d.length_squared()
			if d2 < reach * reach:
				var len := sqrt(d2)
				var normal := d / len if len > 1e-9 else Vector3.UP
				pos = _contact(previous, col_a[c] + normal * reach, normal)
		elif kind == COLLIDER_CAPSULE:
			var a := col_a[c]
			var ab := col_b[c] - a
			var l2 := ab.length_squared()
			var t := clampf((pos - a).dot(ab) / l2, 0.0, 1.0) if l2 > 1e-12 else 0.0
			var closest := a + ab * t
			var d := pos - closest
			var d2 := d.length_squared()
			if d2 < reach * reach:
				var len := sqrt(d2)
				var normal := d / len if len > 1e-9 else Vector3.UP
				pos = _contact(previous, closest + normal * reach, normal)
		else:
			var normal := col_b[c]
			var dist := (pos - col_a[c]).dot(normal) - radius
			if dist < 0.0:
				pos = _contact(previous, pos - normal * dist, normal)
	return pos


## Moves the particle to [param surface_point] and removes part of its sliding along the surface.
func _contact(previous: Vector3, surface_point: Vector3, normal: Vector3) -> Vector3:
	var slide := (surface_point - previous)
	slide -= normal * slide.dot(normal)
	return surface_point - slide * friction * 0.5
