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
var alive := PackedInt32Array()
var counts := PackedInt32Array()
var items := PackedInt32Array()
var forces := PackedFloat32Array()
var impulse_acc := PackedFloat32Array()
var high_water := 0
## For tests and measurements: -1 automatic, 0 script, 1 native kernel.
static var version := -1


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
	return Vector3i(clampi(int(q.x), 0, grid_dim.x - 1), clampi(int(q.y), 0, grid_dim.y - 1), clampi(int(q.z), 0, grid_dim.z - 1))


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
	if high_water > 0 and _use_kernel():
		_step_kernel(delta)
		return
	var dt := delta / float(substeps)
	var n_values := maxi(1, colliders.size()) * 6
	if impulse_acc.size() != n_values:
		impulse_acc.resize(n_values)
		impulse_acc.fill(0.0)
	for s in substeps:
		_substep(dt, impulse_acc)


## The frame as one native function (see [method _frame]); the result is the same as the script's up to float rounding.
func _step_kernel(delta: float) -> void:
	var n := high_water
	var n_values := maxi(1, colliders.size()) * 6
	if impulse_acc.size() != n_values:
		impulse_acc.resize(n_values)
		impulse_acc.fill(0.0)
	var out := _frame(pos.slice(0, n).to_byte_array().to_float32_array(), vel.slice(0, n).to_byte_array().to_float32_array(), alive, _frame_params(delta), encode_colliders(colliders))
	var new_pos := out.slice(0, n * 3).to_byte_array().to_vector3_array()
	new_pos.resize(capacity)
	pos = new_pos
	var new_vel := out.slice(n * 3, n * 6).to_byte_array().to_vector3_array()
	new_vel.resize(capacity)
	vel = new_vel
	for k in n_values:
		impulse_acc[k] += out[n * 7 + k]
	if out[n * 7 + n_values] > 0.5:
		for i in n:
			alive[i] = int(out[n * 6 + i])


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


# --- the native kernel -----------------------------------------------------------------------------------

## True when [method _frame] runs as native code (an exported game on Linux or Windows). Found out once by timing a
## small calculation (native code does it about 25 times faster than the script VM). Where it is false the script
## version of the step is used, which is faster than the flat kernel in the VM.
static func is_native() -> bool:
	if _native < 0:
		var start := Time.get_ticks_usec()
		_probe(40000)
		_native = 1 if Time.get_ticks_usec() - start < 200 else 0
	return _native == 1


static var _native := -1


@native
static func _probe(n: int) -> float:
	var total := 0.0
	for i in n:
		# maxf, clampi and mini are used by the kernel: an engine whose translator lacks one fails here.
		total += maxf(float(i) * 0.5, 1.0)
	total += float(clampi(int(total), 0, 3) + mini(2, 3))
	return total


func _use_kernel() -> bool:
	if version >= 0:
		return version == 1
	return is_native()


## The settings of one frame for [method _frame], as floats (the layout is read there).
func _frame_params(delta: float) -> PackedFloat32Array:
	var q := PackedFloat32Array()
	q.resize(36)
	q[0] = float(dim)
	q[1] = float(substeps)
	q[2] = float(iterations)
	q[3] = float(high_water)
	q[4] = delta
	q[5] = h
	q[6] = spacing
	q[7] = mass
	q[8] = rho0
	q[9] = poly6_coef
	q[10] = spiky_coef
	q[11] = mass / rho0
	q[12] = relax_eps
	q[13] = tensile_k
	q[14] = tensile_ref
	q[15] = max_speed
	q[16] = gravity.x
	q[17] = gravity.y
	q[18] = gravity.z
	q[19] = bmin.x
	q[20] = bmin.y
	q[21] = bmin.z
	q[22] = bmax.x
	q[23] = bmax.y
	q[24] = bmax.z
	q[25] = float(grid_dim.x)
	q[26] = float(grid_dim.y)
	q[27] = float(grid_dim.z)
	q[28] = float(cell_cap)
	q[29] = 1.0 if kill_below else 0.0
	q[30] = settings.wall_friction
	q[31] = settings.viscosity
	q[32] = settings.cohesion
	q[33] = settings.damping
	q[34] = float(neighbours_at_rest)
	q[35] = float(colliders.size())
	return q


## One frame (all substeps) of the same simulation as [method _substep], flat, in one function so that an export can
## translate it to native code. Particles come as floats (x, y, z per particle). The result is one array: the new
## positions (3 n), the new velocities (3 n), 1 or 0 for alive (n), the impulses on the colliders (6 per collider, at
## least 6) and the number of particles that died.
## All locals are declared first: the translator needs one type per stack slot (and one packed array type in a function).
@native
static func _frame(pos: PackedFloat32Array, vel: PackedFloat32Array, alive: PackedInt32Array, params: PackedFloat32Array, colliders: PackedFloat32Array) -> PackedFloat32Array:
	var dim := int(params[0])
	var substeps := int(params[1])
	var iterations := int(params[2])
	var n := int(params[3])
	var dt := params[4] / float(substeps)
	var h := params[5]
	var h2 := h * h
	var spacing := params[6]
	var mass := params[7]
	var rho0 := params[8]
	var poly6_coef := params[9]
	var spiky_coef := params[10]
	var m_over_rho := params[11]
	var relax_eps := params[12]
	var tensile_k := params[13]
	var tensile_ref := params[14]
	var max_speed := params[15]
	var gx := params[16]
	var gy := params[17]
	var gz := params[18]
	var bminx := params[19]
	var bminy := params[20]
	var bminz := params[21]
	var bmaxx := params[22]
	var bmaxy := params[23]
	var bmaxz := params[24]
	var gdx := int(params[25])
	var gdy := int(params[26])
	var gdz := int(params[27])
	var cell_cap := int(params[28])
	var kill_below := params[29] > 0.5
	var wall_friction := params[30]
	var visc := params[31]
	var coh := params[32]
	var damp := params[33]
	var neighbours := params[34]
	var ncol := int(params[35])
	var forces_count := maxi(ncol, 1) * 6
	var vo := n * 3
	var ao := n * 6
	var fo := n * 7
	var dz_lo := -1
	var dz_hi := 2
	if dim == 2:
		dz_lo = 0
		dz_hi = 1
	var out := PackedFloat32Array()
	var pred := PackedFloat32Array()
	var dpos := PackedFloat32Array()
	var lam := PackedFloat32Array()
	var vtmp := PackedFloat32Array()
	var counts := PackedFloat32Array()
	var items := PackedFloat32Array()
	var samples := PackedFloat32Array()
	var j := 0
	var slot := 0
	var cells := 0
	var cid := 0
	var cnt := 0
	var base := 0
	var cx := 0
	var cy := 0
	var cz := 0
	var qx := 0.0
	var qy := 0.0
	var qz := 0.0
	var vx := 0.0
	var vy := 0.0
	var vz := 0.0
	var sp := 0.0
	var f := 0.0
	var px := 0.0
	var py := 0.0
	var pz := 0.0
	var rx := 0.0
	var ry := 0.0
	var rz := 0.0
	var r2 := 0.0
	var rr := 0.0
	var d := 0.0
	var rho := 0.0
	var gix := 0.0
	var giy := 0.0
	var giz := 0.0
	var sum_g2 := 0.0
	var gcoef := 0.0
	var cons := 0.0
	var dpx := 0.0
	var dpy := 0.0
	var dpz := 0.0
	var li := 0.0
	var ratio := 0.0
	var scorr := 0.0
	var lim := 0.0
	var ln := 0.0
	var svx := 0.0
	var svy := 0.0
	var svz := 0.0
	var scx := 0.0
	var scy := 0.0
	var scz := 0.0
	var s := 0.0
	var w := 0.0
	var ox := 0.0
	var oy := 0.0
	var oz := 0.0
	var rad := 0.0
	var dead := false
	var hit := false
	var inverted := false
	var drain := false
	var ctype := 0
	var flags := 0
	var co := 0
	var e := 0.0
	var sx := 0.0
	var sy := 0.0
	var sz := 0.0
	var lx := 0.0
	var ly := 0.0
	var lz := 0.0
	var sd := 0.0
	var nx := 0.0
	var ny := 0.0
	var nz := 0.0
	var sgn := 0.0
	var corr_x := 0.0
	var corr_y := 0.0
	var corr_z := 0.0
	var vcx := 0.0
	var vcy := 0.0
	var vcz := 0.0
	var relx := 0.0
	var rely := 0.0
	var relz := 0.0
	var tx := 0.0
	var ty := 0.0
	var tz := 0.0
	var dotn := 0.0
	var impx := 0.0
	var impy := 0.0
	var impz := 0.0
	var cxp := 0.0
	var cyp := 0.0
	var czp := 0.0
	var lox := 0.0
	var loy := 0.0
	var loz := 0.0
	var hix := 0.0
	var hiy := 0.0
	var hiz := 0.0
	var killed := 0.0
	var qyy := 0.0
	var qxx := 0.0
	var yy := 0.0
	var bx := 0.0
	var by := 0.0
	var bz := 0.0
	out.resize(fo + forces_count + 1)
	pred.resize(n * 3)
	dpos.resize(n * 3)
	lam.resize(n)
	vtmp.resize(n * 3)
	cells = gdx * gdy * gdz
	counts.resize(cells)
	items.resize(gdx * gdy * gdz * cell_cap)
	samples.resize(7)
	for i in n * 3:
		out[i] = pos[i]
		out[vo + i] = vel[i]
	for i in n:
		out[ao + i] = float(alive[i])
	for step in substeps:
		# Gravity, speed limit and the predicted positions.
		for i in n:
			if out[ao + i] < 0.5:
				continue
			vx = out[vo + i * 3] + gx * dt
			vy = out[vo + i * 3 + 1] + gy * dt
			vz = out[vo + i * 3 + 2] + gz * dt
			sp = sqrt(vx * vx + vy * vy + vz * vz)
			if sp > max_speed:
				f = max_speed / sp
				vx *= f
				vy *= f
				vz *= f
			if dim == 2:
				vz = 0.0
			out[vo + i * 3] = vx
			out[vo + i * 3 + 1] = vy
			out[vo + i * 3 + 2] = vz
			pred[i * 3] = out[i * 3] + vx * dt
			pred[i * 3 + 1] = out[i * 3 + 1] + vy * dt
			pred[i * 3 + 2] = out[i * 3 + 2] + vz * dt
		# The grid of the predicted positions.
		for gc in cells:
			counts[gc] = 0.0
		for i in n:
			if out[ao + i] < 0.5:
				continue
			cx = clampi(int((pred[i * 3] - bminx) / h), 0, gdx - 1)
			cy = clampi(int((pred[i * 3 + 1] - bminy) / h), 0, gdy - 1)
			cz = clampi(int((pred[i * 3 + 2] - bminz) / h), 0, gdz - 1)
			cid = cx + gdx * (cy + gdy * cz)
			slot = int(counts[cid])
			counts[cid] = float(slot + 1)
			if slot < cell_cap:
				items[cid * cell_cap + slot] = float(i)
		for it in iterations:
			# Lagrange multipliers.
			for i in n:
				if out[ao + i] < 0.5:
					continue
				px = pred[i * 3]
				py = pred[i * 3 + 1]
				pz = pred[i * 3 + 2]
				cx = clampi(int((px - bminx) / h), 0, gdx - 1)
				cy = clampi(int((py - bminy) / h), 0, gdy - 1)
				cz = clampi(int((pz - bminz) / h), 0, gdz - 1)
				rho = 0.0
				gix = 0.0
				giy = 0.0
				giz = 0.0
				sum_g2 = 0.0
				for dz in range(dz_lo, dz_hi):
					for dy in range(-1, 2):
						for dx in range(-1, 2):
							if cx + dx < 0 or cy + dy < 0 or cz + dz < 0 or cx + dx >= gdx or cy + dy >= gdy or cz + dz >= gdz:
								continue
							cid = (cx + dx) + gdx * ((cy + dy) + gdy * (cz + dz))
							cnt = mini(int(counts[cid]), cell_cap)
							base = cid * cell_cap
							for kk in cnt:
								j = int(items[base + kk])
								if out[ao + j] < 0.5:
									continue
								rx = px - pred[j * 3]
								ry = py - pred[j * 3 + 1]
								rz = pz - pred[j * 3 + 2]
								r2 = rx * rx + ry * ry + rz * rz
								if r2 >= h2:
									continue
								d = h2 - r2
								rho += mass * (poly6_coef * d * d * d)
								if j != i:
									rr = sqrt(r2)
									if rr > 1e-7:
										d = h - rr
										gcoef = m_over_rho * spiky_coef * d * d / rr
										gix += rx * gcoef
										giy += ry * gcoef
										giz += rz * gcoef
										sum_g2 += (rx * gcoef) * (rx * gcoef) + (ry * gcoef) * (ry * gcoef) + (rz * gcoef) * (rz * gcoef)
				sum_g2 += gix * gix + giy * giy + giz * giz
				cons = maxf(rho / rho0 - 1.0, 0.0)
				lam[i] = -cons / (sum_g2 + relax_eps)
			# Position corrections.
			for i in n:
				if out[ao + i] < 0.5:
					dpos[i * 3] = 0.0
					dpos[i * 3 + 1] = 0.0
					dpos[i * 3 + 2] = 0.0
					continue
				px = pred[i * 3]
				py = pred[i * 3 + 1]
				pz = pred[i * 3 + 2]
				cx = clampi(int((px - bminx) / h), 0, gdx - 1)
				cy = clampi(int((py - bminy) / h), 0, gdy - 1)
				cz = clampi(int((pz - bminz) / h), 0, gdz - 1)
				dpx = 0.0
				dpy = 0.0
				dpz = 0.0
				li = lam[i]
				for dz in range(dz_lo, dz_hi):
					for dy in range(-1, 2):
						for dx in range(-1, 2):
							if cx + dx < 0 or cy + dy < 0 or cz + dz < 0 or cx + dx >= gdx or cy + dy >= gdy or cz + dz >= gdz:
								continue
							cid = (cx + dx) + gdx * ((cy + dy) + gdy * (cz + dz))
							cnt = mini(int(counts[cid]), cell_cap)
							base = cid * cell_cap
							for kk in cnt:
								j = int(items[base + kk])
								if j == i or out[ao + j] < 0.5:
									continue
								rx = px - pred[j * 3]
								ry = py - pred[j * 3 + 1]
								rz = pz - pred[j * 3 + 2]
								r2 = rx * rx + ry * ry + rz * rz
								if r2 >= h2:
									continue
								rr = sqrt(r2)
								if rr < 1e-7:
									continue
								d = h2 - r2
								ratio = (poly6_coef * d * d * d) / tensile_ref
								scorr = -tensile_k * ratio * ratio * ratio * ratio
								d = h - rr
								gcoef = (li + lam[j] + scorr) * spiky_coef * d * d / rr
								dpx += rx * gcoef
								dpy += ry * gcoef
								dpz += rz * gcoef
				dpx *= m_over_rho
				dpy *= m_over_rho
				dpz *= m_over_rho
				lim = spacing * 0.5
				ln = sqrt(dpx * dpx + dpy * dpy + dpz * dpz)
				if ln > lim:
					f = lim / ln
					dpx *= f
					dpy *= f
					dpz *= f
				if dim == 2:
					dpz = 0.0
				dpos[i * 3] = dpx
				dpos[i * 3 + 1] = dpy
				dpos[i * 3 + 2] = dpz
			# Apply the corrections and collide.
			rad = spacing * 0.5
			for i in n:
				if out[ao + i] < 0.5:
					continue
				px = pred[i * 3] + dpos[i * 3]
				py = pred[i * 3 + 1] + dpos[i * 3 + 1]
				pz = pred[i * 3 + 2] + dpos[i * 3 + 2]
				ox = out[i * 3]
				oy = out[i * 3 + 1]
				oz = out[i * 3 + 2]
				dead = false
				for kk in ncol:
					co = kk * 32
					ctype = int(colliders[co])
					flags = int(colliders[co + 1])
					inverted = flags % 2 == 1
					drain = (flags / 2) % 2 == 1
					e = 0.02 * h
					hit = false
					for qq in 7:
						sx = px
						sy = py
						sz = pz
						if qq == 1:
							sx = px + e
						elif qq == 2:
							sx = px - e
						elif qq == 3:
							sy = py + e
						elif qq == 4:
							sy = py - e
						elif qq == 5:
							sz = pz + e
						elif qq == 6:
							sz = pz - e
						# The signed distance of the collider at (sx, sy, sz).
						if ctype == 3:
							sd = sx * colliders[co + 8] + sy * colliders[co + 9] + sz * colliders[co + 10] - colliders[co + 11]
						else:
							rx = sx - colliders[co + 4]
							ry = sy - colliders[co + 5]
							rz = sz - colliders[co + 6]
							lx = colliders[co + 12] * rx + colliders[co + 13] * ry + colliders[co + 14] * rz
							ly = colliders[co + 16] * rx + colliders[co + 17] * ry + colliders[co + 18] * rz
							lz = colliders[co + 20] * rx + colliders[co + 21] * ry + colliders[co + 22] * rz
							if ctype == 0:
								sd = sqrt(lx * lx + ly * ly + lz * lz) - colliders[co + 7]
							elif ctype == 1:
								qx = absf(lx) - colliders[co + 8]
								qy = absf(ly) - colliders[co + 9]
								qz = absf(lz) - colliders[co + 10]
								sd = sqrt(maxf(qx, 0.0) * maxf(qx, 0.0) + maxf(qy, 0.0) * maxf(qy, 0.0) + maxf(qz, 0.0) * maxf(qz, 0.0)) + minf(maxf(qx, maxf(qy, qz)), 0.0)
							elif ctype == 2:
								yy = clampf(ly, -colliders[co + 8], colliders[co + 8])
								sd = sqrt(lx * lx + (ly - yy) * (ly - yy) + lz * lz) - colliders[co + 7]
							else:
								qxx = sqrt(lx * lx + lz * lz) - colliders[co + 7]
								qyy = absf(ly) - colliders[co + 8]
								sd = minf(maxf(qxx, qyy), 0.0) + sqrt(maxf(qxx, 0.0) * maxf(qxx, 0.0) + maxf(qyy, 0.0) * maxf(qyy, 0.0))
						samples[qq] = sd
						if qq == 0:
							d = sd
							if inverted:
								d = -d
							if drain:
								if d < 0.0:
									dead = true
								break
							d -= rad
							if d >= 0.0:
								break
							hit = true
					if hit:
						sgn = 1.0
						if inverted:
							sgn = -1.0
						nx = (samples[1] - samples[2]) * sgn
						ny = (samples[3] - samples[4]) * sgn
						nz = (samples[5] - samples[6]) * sgn
						ln = sqrt(nx * nx + ny * ny + nz * nz)
						if ln > 1e-9:
							nx /= ln
							ny /= ln
							nz /= ln
						else:
							nx = 0.0
							ny = 1.0
							nz = 0.0
						corr_x = -nx * d
						corr_y = -ny * d
						corr_z = -nz * d
						px += corr_x
						py += corr_y
						pz += corr_z
						cxp = px - colliders[co + 4]
						cyp = py - colliders[co + 5]
						czp = pz - colliders[co + 6]
						vcx = colliders[co + 24] + (colliders[co + 29] * czp - colliders[co + 30] * cyp)
						vcy = colliders[co + 25] + (colliders[co + 30] * cxp - colliders[co + 28] * czp)
						vcz = colliders[co + 26] + (colliders[co + 28] * cyp - colliders[co + 29] * cxp)
						relx = (px - ox) - vcx * dt
						rely = (py - oy) - vcy * dt
						relz = (pz - oz) - vcz * dt
						dotn = relx * nx + rely * ny + relz * nz
						tx = (relx - nx * dotn) * wall_friction
						ty = (rely - ny * dotn) * wall_friction
						tz = (relz - nz * dotn) * wall_friction
						px -= tx
						py -= ty
						pz -= tz
						impx = -mass * (corr_x - tx) / dt
						impy = -mass * (corr_y - ty) / dt
						impz = -mass * (corr_z - tz) / dt
						cxp = px - colliders[co + 4]
						cyp = py - colliders[co + 5]
						czp = pz - colliders[co + 6]
						out[fo + kk * 6] += impx
						out[fo + kk * 6 + 1] += impy
						out[fo + kk * 6 + 2] += impz
						out[fo + kk * 6 + 3] += cyp * impz - czp * impy
						out[fo + kk * 6 + 4] += czp * impx - cxp * impz
						out[fo + kk * 6 + 5] += cxp * impy - cyp * impx
				lox = bminx + rad
				loy = bminy + rad
				loz = bminz + rad
				hix = bmaxx - rad
				hiy = bmaxy - rad
				hiz = bmaxz - rad
				if dim == 2:
					loz = bminz
					hiz = bminz
				if kill_below:
					if py < bminy:
						dead = true
					loy = -1.0e30
				px = clampf(px, lox, hix)
				py = clampf(py, loy, hiy)
				pz = clampf(pz, loz, hiz)
				if dead:
					out[ao + i] = 0.0
				pred[i * 3] = px
				pred[i * 3 + 1] = py
				pred[i * 3 + 2] = pz
		# New velocities.
		for i in n:
			if out[ao + i] < 0.5:
				continue
			vx = (pred[i * 3] - out[i * 3]) / dt
			vy = (pred[i * 3 + 1] - out[i * 3 + 1]) / dt
			vz = (pred[i * 3 + 2] - out[i * 3 + 2]) / dt
			sp = sqrt(vx * vx + vy * vy + vz * vz)
			if sp > max_speed:
				f = max_speed / sp
				vx *= f
				vy *= f
				vz *= f
			vtmp[i * 3] = vx
			vtmp[i * 3 + 1] = vy
			vtmp[i * 3 + 2] = vz
			out[i * 3] = pred[i * 3]
			out[i * 3 + 1] = pred[i * 3 + 1]
			out[i * 3 + 2] = pred[i * 3 + 2]
		# The grid of the new positions.
		for gc in cells:
			counts[gc] = 0.0
		for i in n:
			if out[ao + i] < 0.5:
				continue
			cx = clampi(int((out[i * 3] - bminx) / h), 0, gdx - 1)
			cy = clampi(int((out[i * 3 + 1] - bminy) / h), 0, gdy - 1)
			cz = clampi(int((out[i * 3 + 2] - bminz) / h), 0, gdz - 1)
			cid = cx + gdx * (cy + gdy * cz)
			slot = int(counts[cid])
			counts[cid] = float(slot + 1)
			if slot < cell_cap:
				items[cid * cell_cap + slot] = float(i)
		# Viscosity and cohesion.
		for i in n:
			if out[ao + i] < 0.5:
				continue
			px = out[i * 3]
			py = out[i * 3 + 1]
			pz = out[i * 3 + 2]
			vx = vtmp[i * 3]
			vy = vtmp[i * 3 + 1]
			vz = vtmp[i * 3 + 2]
			cx = clampi(int((px - bminx) / h), 0, gdx - 1)
			cy = clampi(int((py - bminy) / h), 0, gdy - 1)
			cz = clampi(int((pz - bminz) / h), 0, gdz - 1)
			svx = 0.0
			svy = 0.0
			svz = 0.0
			scx = 0.0
			scy = 0.0
			scz = 0.0
			for dz in range(dz_lo, dz_hi):
				for dy in range(-1, 2):
					for dx in range(-1, 2):
						if cx + dx < 0 or cy + dy < 0 or cz + dz < 0 or cx + dx >= gdx or cy + dy >= gdy or cz + dz >= gdz:
							continue
						cid = (cx + dx) + gdx * ((cy + dy) + gdy * (cz + dz))
						cnt = mini(int(counts[cid]), cell_cap)
						base = cid * cell_cap
						for kk in cnt:
							j = int(items[base + kk])
							if j == i or out[ao + j] < 0.5:
								continue
							rx = px - out[j * 3]
							ry = py - out[j * 3 + 1]
							rz = pz - out[j * 3 + 2]
							r2 = rx * rx + ry * ry + rz * rz
							if r2 >= h2 or r2 < 1e-12:
								continue
							rr = sqrt(r2)
							d = h2 - r2
							w = m_over_rho * (poly6_coef * d * d * d)
							svx += (vtmp[j * 3] - vx) * w
							svy += (vtmp[j * 3 + 1] - vy) * w
							svz += (vtmp[j * 3 + 2] - vz) * w
							s = rr / h
							f = 4.0 * s * (1.0 - s)
							scx -= (rx / rr) * f
							scy -= (ry / rr) * f
							scz -= (rz / rr) * f
			vx += svx * visc
			vy += svy * visc
			vz += svz * visc
			f = coh / maxf(neighbours, 1.0) * dt
			vx += scx * f
			vy += scy * f
			vz += scz * f
			f = 1.0 + damp * dt
			vx /= f
			vy /= f
			vz /= f
			if dim == 2:
				vz = 0.0
			out[vo + i * 3] = vx
			out[vo + i * 3 + 1] = vy
			out[vo + i * 3 + 2] = vz
	for i in n:
		if out[ao + i] < 0.5 and alive[i] != 0:
			killed += 1.0
	out[fo + forces_count] = killed
	return out
