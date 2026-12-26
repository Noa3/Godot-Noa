class_name FluidSolverCPU
extends FluidSolver
## The same simulation as the GPU solver, in GDScript. For a few hundred to a few thousand particles, for the
## Compatibility renderer (which has no compute shaders), for servers and as the reference the GPU solver is tested against.

var pos := PackedVector3Array()
var vel := PackedVector3Array()
var pred := PackedVector3Array()
var dpos := PackedVector3Array()
var lambda := PackedFloat32Array()
var vtmp := PackedVector3Array()
var alive := PackedByteArray()
var counts := PackedInt32Array()
var items := PackedInt32Array()
var forces := PackedFloat32Array()
var impulse_acc := PackedFloat32Array()
var high_water := 0


func configure(p_settings: FluidSettings, p_dim: int, p_bmin: Vector3, p_bmax: Vector3, p_capacity: int, p_gravity: Vector3) -> void:
	super.configure(p_settings, p_dim, p_bmin, p_bmax, p_capacity, p_gravity)
	pos.resize(capacity)
	vel.resize(capacity)
	pred.resize(capacity)
	dpos.resize(capacity)
	lambda.resize(capacity)
	vtmp.resize(capacity)
	alive.resize(capacity)
	alive.fill(0)
	counts.resize(cell_count())
	items.resize(cell_count() * cell_cap)


func spawn(positions: PackedVector3Array, velocities: PackedVector3Array) -> void:
	for i in positions.size():
		var slot := next_slot
		next_slot = (next_slot + 1) % capacity
		pos[slot] = positions[i]
		if dim == 2:
			pos[slot].z = bmin.z
		vel[slot] = velocities[i] if i < velocities.size() else Vector3.ZERO
		alive[slot] = 1
		high_water = maxi(high_water, slot + 1)
	spawned_total += positions.size()


func _cell_of(p: Vector3) -> Vector3i:
	var q := (p - grid_origin) / h
	return Vector3i(clampi(int(floor(q.x)), 0, grid_dim.x - 1), clampi(int(floor(q.y)), 0, grid_dim.y - 1), clampi(int(floor(q.z)), 0, grid_dim.z - 1))


func _build_grid(src: PackedVector3Array) -> void:
	counts.fill(0)
	for i in high_water:
		if alive[i] == 0:
			continue
		var c := _cell_of(src[i])
		var cid := c.x + grid_dim.x * (c.y + grid_dim.y * c.z)
		var slot := counts[cid]
		counts[cid] = slot + 1
		if slot < cell_cap:
			items[cid * cell_cap + slot] = i


func step(delta: float) -> void:
	var dt := delta / float(substeps)
	var n_values := maxi(1, colliders.size()) * 6
	if impulse_acc.size() != n_values:
		impulse_acc.resize(n_values)
		impulse_acc.fill(0.0)
	for s in substeps:
		_substep(dt, impulse_acc)


func _substep(dt: float, force_acc: PackedFloat32Array) -> void:
	var h2 := h * h
	var n := high_water
	for i in n:
		if alive[i] == 0:
			continue
		var v := vel[i] + gravity * dt
		var sp := v.length()
		if sp > max_speed:
			v *= max_speed / sp
		if dim == 2:
			v.z = 0.0
		vel[i] = v
		pred[i] = pos[i] + v * dt
	_build_grid(pred)
	var m_over_rho := mass / rho0
	for it in iterations:
		# Lagrange multipliers.
		for i in n:
			if alive[i] == 0:
				continue
			var pi := pred[i]
			var c := _cell_of(pi)
			var rho := 0.0
			var grad_i := Vector3.ZERO
			var sum_g2 := 0.0
			for dz in range(-1 if dim == 3 else 0, 2 if dim == 3 else 1):
				for dy in range(-1, 2):
					for dx in range(-1, 2):
						var cx := c.x + dx
						var cy := c.y + dy
						var cz := c.z + dz
						if cx < 0 or cy < 0 or cz < 0 or cx >= grid_dim.x or cy >= grid_dim.y or cz >= grid_dim.z:
							continue
						var cid := cx + grid_dim.x * (cy + grid_dim.y * cz)
						var cnt := mini(counts[cid], cell_cap)
						var base := cid * cell_cap
						for k in cnt:
							var j := items[base + k]
							if alive[j] == 0:
								continue
							var r := pi - pred[j]
							var r2 := r.length_squared()
							if r2 >= h2:
								continue
							rho += mass * FluidMath.poly6(r2, h, poly6_coef)
							if j != i:
								var rr := sqrt(r2)
								if rr > 1e-7:
									var d := h - rr
									var g := r * (m_over_rho * spiky_coef * d * d / rr)
									grad_i += g
									sum_g2 += g.length_squared()
			sum_g2 += grad_i.length_squared()
			var cons := maxf(rho / rho0 - 1.0, 0.0)
			lambda[i] = -cons / (sum_g2 + relax_eps)
		# Position corrections.
		for i in n:
			if alive[i] == 0:
				dpos[i] = Vector3.ZERO
				continue
			var pi := pred[i]
			var c := _cell_of(pi)
			var dp := Vector3.ZERO
			var li := lambda[i]
			for dz in range(-1 if dim == 3 else 0, 2 if dim == 3 else 1):
				for dy in range(-1, 2):
					for dx in range(-1, 2):
						var cx := c.x + dx
						var cy := c.y + dy
						var cz := c.z + dz
						if cx < 0 or cy < 0 or cz < 0 or cx >= grid_dim.x or cy >= grid_dim.y or cz >= grid_dim.z:
							continue
						var cid := cx + grid_dim.x * (cy + grid_dim.y * cz)
						var cnt := mini(counts[cid], cell_cap)
						var base := cid * cell_cap
						for k in cnt:
							var j := items[base + k]
							if j == i or alive[j] == 0:
								continue
							var r := pi - pred[j]
							var r2 := r.length_squared()
							if r2 >= h2:
								continue
							var rr := sqrt(r2)
							if rr < 1e-7:
								continue
							var ratio := FluidMath.poly6(r2, h, poly6_coef) / tensile_ref
							var scorr := -tensile_k * ratio * ratio * ratio * ratio
							var d := h - rr
							dp += r * ((li + lambda[j] + scorr) * spiky_coef * d * d / rr)
			dp *= m_over_rho * 1.0
			var lim := spacing * 0.5
			var len := dp.length()
			if len > lim:
				dp *= lim / len
			if dim == 2:
				dp.z = 0.0
			dpos[i] = dp
		# Apply and collide.
		for i in n:
			if alive[i] == 0:
				continue
			_apply(i, dt, force_acc)
	# New velocities.
	for i in n:
		if alive[i] == 0:
			continue
		var v := (pred[i] - pos[i]) / dt
		var sp := v.length()
		if sp > max_speed:
			v *= max_speed / sp
		vtmp[i] = v
		pos[i] = pred[i]
	_build_grid(pos)
	var visc := settings.viscosity
	var coh := settings.cohesion
	var damp := settings.damping
	for i in n:
		if alive[i] == 0:
			continue
		var pi := pos[i]
		var v := vtmp[i]
		var c := _cell_of(pi)
		var sv := Vector3.ZERO
		var sc := Vector3.ZERO
		for dz in range(-1 if dim == 3 else 0, 2 if dim == 3 else 1):
			for dy in range(-1, 2):
				for dx in range(-1, 2):
					var cx := c.x + dx
					var cy := c.y + dy
					var cz := c.z + dz
					if cx < 0 or cy < 0 or cz < 0 or cx >= grid_dim.x or cy >= grid_dim.y or cz >= grid_dim.z:
						continue
					var cid := cx + grid_dim.x * (cy + grid_dim.y * cz)
					var cnt := mini(counts[cid], cell_cap)
					var base := cid * cell_cap
					for k in cnt:
						var j := items[base + k]
						if j == i or alive[j] == 0:
							continue
						var r := pi - pos[j]
						var r2 := r.length_squared()
						if r2 >= h2 or r2 < 1e-12:
							continue
						var rr := sqrt(r2)
						sv += (vtmp[j] - v) * (m_over_rho * FluidMath.poly6(r2, h, poly6_coef))
						var s := rr / h
						sc -= (r / rr) * (4.0 * s * (1.0 - s))
		v += sv * visc
		v += sc * (coh / maxf(float(neighbours_at_rest), 1.0)) * dt
		v /= 1.0 + damp * dt
		if dim == 2:
			v.z = 0.0
		vel[i] = v


func _apply(i: int, dt: float, force_acc: PackedFloat32Array) -> void:
	var p := pred[i] + dpos[i]
	var old := pos[i]
	var rad := spacing * 0.5
	var dead := false
	for k in colliders.size():
		var c: Dictionary = colliders[k]
		var d := collider_sdf(c, p)
		var inverted := (int(c["flags"]) & FLAG_INVERTED) != 0
		var drain := (int(c["flags"]) & FLAG_DRAIN) != 0
		if inverted:
			d = -d
		if drain:
			if d < 0.0:
				dead = true
			continue
		d -= rad
		if d < 0.0:
			var n := _normal(c, p, inverted)
			var corr := -n * d
			p += corr
			var center: Vector3 = c["center"]
			var vcol: Vector3 = (c["lin_vel"] as Vector3) + (c["ang_vel"] as Vector3).cross(p - center)
			var rel := (p - old) - vcol * dt
			var tang := rel - n * rel.dot(n)
			var fr := tang * settings.wall_friction
			p -= fr
			var imp := -mass * (corr - fr) / dt
			var tq := (p - center).cross(imp)
			var fb := k * 6
			force_acc[fb] += imp.x
			force_acc[fb + 1] += imp.y
			force_acc[fb + 2] += imp.z
			force_acc[fb + 3] += tq.x
			force_acc[fb + 4] += tq.y
			force_acc[fb + 5] += tq.z
	var lo := bmin + Vector3.ONE * rad
	var hi := bmax - Vector3.ONE * rad
	if dim == 2:
		lo.z = bmin.z
		hi.z = bmin.z
	if kill_below:
		if p.y < bmin.y:
			dead = true
		lo.y = -1e30
	p = p.clamp(lo, hi)
	if dead:
		alive[i] = 0
	pred[i] = p


func _normal(c: Dictionary, p: Vector3, inverted: bool) -> Vector3:
	var e := 0.02 * h
	var s := -1.0 if inverted else 1.0
	var n := Vector3(
		collider_sdf(c, p + Vector3(e, 0, 0)) - collider_sdf(c, p - Vector3(e, 0, 0)),
		collider_sdf(c, p + Vector3(0, e, 0)) - collider_sdf(c, p - Vector3(0, e, 0)),
		collider_sdf(c, p + Vector3(0, 0, e)) - collider_sdf(c, p - Vector3(0, 0, e))) * s
	var len := n.length()
	return n / len if len > 1e-9 else Vector3.UP


func take_collider_forces(tick_delta: float) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	out.resize(impulse_acc.size())
	for k in out.size():
		out[k] = impulse_acc[k] / maxf(tick_delta, 1e-6)
	impulse_acc.fill(0.0)
	return out


func read_positions() -> PackedVector3Array:
	var out := PackedVector3Array()
	for i in high_water:
		if alive[i] != 0:
			out.append(pos[i])
	return out


func read_velocities() -> PackedVector3Array:
	var out := PackedVector3Array()
	for i in high_water:
		if alive[i] != 0:
			out.append(vel[i])
	return out
