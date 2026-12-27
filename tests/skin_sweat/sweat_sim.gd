extends RefCounted

# Prototype of the sweat simulation. Units: millimeters and seconds. State lives in the UV space of the mesh, so it follows the
# surface; gravity is the world's down turned into the surface's UV frame every step, so drops run downhill also when the
# object moves or tilts. Output: one RGBA8 map (see sweat_skin.gdshader) that raster and path tracing can read with one lookup.
#
#   beads  static droplets that grow (sweat rate); when one is big enough for its place it lets go and becomes a drop
#   drops  particles: they run along the tangential part of gravity if the pull beats the friction of the place, swallow the
#          beads they touch, leave a wet trail that dries, shrink on the way and stop when they get too small to move
#   catch  friction map (brows, beard, wrinkles): a drop that meets it stops, grows from what it collects and lets go again

var size := 1024
var mm_per_texel := 0.078
var time_window := 600.0
var P := PackedVector3Array()        # mesh positions in mm (object space)
var UV := PackedVector2Array()
var IDX := PackedInt32Array()
var tu := PackedVector3Array()       # d position / d u per triangle (mm per UV unit)
var tv := PackedVector3Array()
var tn := PackedVector3Array()
var grid := []
const G := 128

var catch_map := PackedByteArray()   # size*size, 0..255 friction
var rate_map := PackedByteArray()    # size*size, 0..255 sweat rate

# bead and drop state (texel coordinates, mass in mm^3; the footprint radius of a bead or drop is cbrt(mass) in mm)
var bpos := PackedVector2Array()
var bmass := PackedFloat32Array()
var bgland := PackedByteArray()      # 1 = sweat gland: keeps feeding its bead until it lets go; 0 = residual bead that only changes by merging
var dpos := PackedVector2Array()
var dmass := PackedFloat32Array()
var dphase := PackedFloat32Array()   # wobble phase of each drop (along its path), so that paths are not ruler straight
var ddir := PackedVector2Array()     # heading in texel space
var dvel := PackedFloat32Array()     # speed in mm/s (a running drop is long, with a heavy front and a thin tail)

var trail := PackedByteArray()       # RGBA8 persistent layer: A = wetness at deposit, B = time of deposit, RG neutral
var time := 0.0
var rng := RandomNumberGenerator.new()

# tunables
var amount := 0.7                    # 0 dry .. 1 very sweaty
var drop_radius_mm := 1.0            # footprint radius at which a gland bead lets go (about 2 mm across)
var max_radius_mm := 1.9             # a drop never gets bigger than this on a face: about 4 mm across
var friction_base := 0.12
var friction_catch := 1.3
var speed_per_radius := 12.0         # mm/s per mm of drop radius at full pull
var trail_loss := 0.012              # drop mass lost per mm run
var evaporation := 0.002             # mm^3 per second
var trail_film := 0.5
var gland_count := 140

func setup(mesh: ArrayMesh, p_size: int, p_mm_per_texel: float, seed_: int) -> void:
	size = p_size
	mm_per_texel = p_mm_per_texel
	rng.seed = seed_
	var arr := mesh.surface_get_arrays(0)
	var v: PackedVector3Array = arr[Mesh.ARRAY_VERTEX]
	P.resize(v.size())
	for i in v.size():
		P[i] = v[i] * 1000.0
	UV = arr[Mesh.ARRAY_TEX_UV]
	IDX = arr[Mesh.ARRAY_INDEX]
	var nt := IDX.size() / 3
	tu.resize(nt)
	tv.resize(nt)
	tn.resize(nt)
	grid.resize(G * G)
	for i in grid.size():
		grid[i] = PackedInt32Array()
	for t in nt:
		var a := IDX[t * 3]
		var b := IDX[t * 3 + 1]
		var c := IDX[t * 3 + 2]
		var e1 := P[b] - P[a]
		var e2 := P[c] - P[a]
		var d1 := UV[b] - UV[a]
		var d2 := UV[c] - UV[a]
		var det := d1.x * d2.y - d1.y * d2.x
		if absf(det) < 1e-12:
			tu[t] = Vector3.ZERO
			tv[t] = Vector3.ZERO
			tn[t] = Vector3.UP
		else:
			# [e1 e2] = [Tu Tv] * [d1 d2]  ->  [Tu Tv] = [e1 e2] * inverse([d1 d2])
			tu[t] = (e1 * d2.y - e2 * d1.y) / det
			tv[t] = (e2 * d1.x - e1 * d2.x) / det
			tn[t] = e1.cross(e2).normalized()
		var lo := UV[a].min(UV[b]).min(UV[c])
		var hi := UV[a].max(UV[b]).max(UV[c])
		for gy in range(clampi(int(lo.y * G), 0, G - 1), clampi(int(hi.y * G), 0, G - 1) + 1):
			for gx in range(clampi(int(lo.x * G), 0, G - 1), clampi(int(hi.x * G), 0, G - 1) + 1):
				grid[gy * G + gx].append(t)
	trail.resize(size * size * 4)
	for i in range(0, trail.size(), 4):
		trail[i] = 128
		trail[i + 1] = 128
	catch_map.resize(size * size)
	rate_map.resize(size * size)
	rate_map.fill(255)

func find_tri(uv: Vector2) -> int:
	if uv.x < 0.0 or uv.y < 0.0 or uv.x >= 1.0 or uv.y >= 1.0:
		return -1
	for t in grid[int(uv.y * G) * G + int(uv.x * G)]:
		var a := UV[IDX[t * 3]]
		var b := UV[IDX[t * 3 + 1]]
		var c := UV[IDX[t * 3 + 2]]
		var v0 := b - a
		var v1 := c - a
		var v2 := uv - a
		var d := v0.x * v1.y - v1.x * v0.y
		if absf(d) < 1e-14:
			continue
		var w1 := (v2.x * v1.y - v1.x * v2.y) / d
		var w2 := (v0.x * v2.y - v2.x * v0.y) / d
		if w1 >= -1e-5 and w2 >= -1e-5 and w1 + w2 <= 1.00001:
			return t
	return -1

# Unit vector in UV space for "downhill" and the strength of the tangential gravity (0..1) at a triangle.
func downhill(t: int, down_obj: Vector3) -> Vector3:
	var n := tn[t]
	var gt := down_obj - n * n.dot(down_obj)
	var gl := gt.length()
	if gl < 1e-4:
		return Vector3.ZERO
	var a00 := tu[t].dot(tu[t])
	var a01 := tu[t].dot(tv[t])
	var a11 := tv[t].dot(tv[t])
	var b0 := tu[t].dot(gt)
	var b1 := tv[t].dot(gt)
	var det := a00 * a11 - a01 * a01
	if absf(det) < 1e-12:
		return Vector3.ZERO
	var gu := (b0 * a11 - b1 * a01) / det
	var gv := (a00 * b1 - a01 * b0) / det
	return Vector3(gu / gl, gv / gl, gl)    # uv per mm of travel, and |g_tangential|

func _lookup(map: PackedByteArray, p: Vector2) -> float:
	var x := clampi(int(p.x), 0, size - 1)
	var y := clampi(int(p.y), 0, size - 1)
	return map[y * size + x] / 255.0

func add_beads(count: int) -> void:
	# Residual beads: many very small ones, a few bigger; denser where the rate map is high, clumped by the rate map's unevenness.
	var tries := 0
	var added := 0
	while added < count and tries < count * 6:
		tries += 1
		var p := Vector2(rng.randf_range(8.0, size - 8.0), rng.randf_range(8.0, size - 8.0))
		if rng.randf() > _lookup(rate_map, p):
			continue
		bpos.append(p)
		bmass.append(pow(0.06 + 0.42 * pow(rng.randf(), 3.0), 3.0))
		bgland.append(0)
		added += 1

func add_glands() -> void:
	var tries := 0
	var added := 0
	var n := int(gland_count * amount)
	while added < n and tries < n * 20:
		tries += 1
		var p := Vector2(rng.randf_range(8.0, size - 8.0), rng.randf_range(8.0, size - 8.0))
		if rng.randf() > _lookup(rate_map, p) * _lookup(rate_map, p):
			continue
		bpos.append(p)
		bmass.append(pow(rng.randf_range(0.15, 0.9), 3.0))
		bgland.append(1)
		added += 1

func _vnoise(x: float, y: float) -> float:
	var ix := int(floor(x))
	var iy := int(floor(y))
	var fx := x - ix
	var fy := y - iy
	fx = fx * fx * (3.0 - 2.0 * fx)
	fy = fy * fy * (3.0 - 2.0 * fy)
	return lerpf(lerpf(_hash(ix, iy), _hash(ix + 1, iy), fx), lerpf(_hash(ix, iy + 1), _hash(ix + 1, iy + 1), fx), fy)

func _hash(x: int, y: int) -> float:
	var h := (x * 374761393 + y * 668265263) & 0x7fffffff
	h = ((h ^ (h >> 13)) * 1274126177) & 0x7fffffff
	return float(h & 0xffff) / 65535.0

func _stamp_trail(p: Vector2, rpx: float) -> void:
	var tb := clampi(int(time / time_window * 255.0), 0, 255)
	var x0 := maxi(int(p.x - rpx), 0)
	var x1 := mini(int(p.x + rpx), size - 1)
	var y0 := maxi(int(p.y - rpx), 0)
	var y1 := mini(int(p.y + rpx), size - 1)
	for y in range(y0, y1 + 1):
		for x in range(x0, x1 + 1):
			var d2 := (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y)
			if d2 <= rpx * rpx:
				var o := (y * size + x) * 4
				# A film is never even: break it up with a fixed pattern.
				var a := int(255.0 * trail_film * (0.4 + 0.6 * _vnoise(x * 0.31, y * 0.31)))
				if trail[o + 3] < a:
					trail[o + 3] = a
					trail[o + 2] = tb

func _merge_beads() -> void:
	# Beads that touch run into one: grid of 10 texel cells.
	var cells := {}
	for i in bpos.size():
		var key := Vector2i(int(bpos[i].x / 10.0), int(bpos[i].y / 10.0))
		if not cells.has(key):
			cells[key] = PackedInt32Array()
		cells[key].append(i)
	var dead := {}
	for i in bpos.size():
		if dead.has(i):
			continue
		var ri := pow(bmass[i], 1.0 / 3.0) / mm_per_texel
		var ci := Vector2i(int(bpos[i].x / 10.0), int(bpos[i].y / 10.0))
		for gy in range(ci.y - 1, ci.y + 2):
			for gx in range(ci.x - 1, ci.x + 2):
				var key := Vector2i(gx, gy)
				if not cells.has(key):
					continue
				for j in cells[key]:
					if j <= i or dead.has(j):
						continue
					var rj := pow(bmass[j], 1.0 / 3.0) / mm_per_texel
					if bpos[i].distance_to(bpos[j]) < (ri + rj) * 0.75:
						var mi := bmass[i]
						var mj := bmass[j]
						var keep_j := bgland[j] == 1 and bgland[i] == 0
						var pos := (bpos[i] * mi + bpos[j] * mj) / (mi + mj)
						if bgland[i] == 1:
							pos = bpos[i]
						elif keep_j:
							pos = bpos[j]
						bpos[i] = pos
						bmass[i] = mi + mj
						bgland[i] = 1 if (bgland[i] == 1 or bgland[j] == 1) else 0
						dead[j] = true
						ri = pow(bmass[i], 1.0 / 3.0) / mm_per_texel
	if dead.size() > 0:
		var np := PackedVector2Array()
		var nm := PackedFloat32Array()
		var ng := PackedByteArray()
		for i in bpos.size():
			if not dead.has(i):
				np.append(bpos[i])
				nm.append(bmass[i])
				ng.append(bgland[i])
		bpos = np
		bmass = nm
		bgland = ng

func step(dt: float, down_world: Vector3, node: Node3D) -> void:
	time += dt
	var down_obj := (node.global_transform.basis.inverse() * down_world).normalized()
	# glands feed their beads; a bead that is big enough lets go as a drop and the gland starts again
	var feed := dt * (0.02 + 0.5 * amount * amount)
	for i in bpos.size():
		if bgland[i] == 0:
			continue
		var rate := _lookup(rate_map, bpos[i])
		bmass[i] += feed * rate * (0.4 + float(i % 5) / 5.0)
		var c := _lookup(catch_map, bpos[i])
		if pow(bmass[i], 1.0 / 3.0) > drop_radius_mm * (1.0 + 0.5 * c):
			dpos.append(bpos[i])
			dmass.append(bmass[i])
			dphase.append(rng.randf() * TAU)
			ddir.append(Vector2(0, 1))
			dvel.append(0.0)
			bmass[i] = pow(rng.randf_range(0.04, 0.1), 3.0)
	_merge_beads()
	# drops run
	var d := 0
	while d < dpos.size():
		var p := dpos[d]
		var m := dmass[d]
		var r := pow(m, 1.0 / 3.0)
		var uv := p / float(size)
		var t := find_tri(uv)
		var s := 0.0
		var vel := 0.0
		if t >= 0:
			var dh := downhill(t, down_obj)
			var gl := dh.z
			var pull := m * gl
			var resist := friction_base + friction_catch * _lookup(catch_map, p)
			if r > max_radius_mm:
				resist = 0.0   # too heavy for the skin: it runs whatever is in the way
			if pull > resist and gl > 0.02:
				vel = speed_per_radius * minf(r, 1.5) * (1.0 - resist / pull)
				s = vel * dt
				dphase[d] += s * 0.7
				var duv := Vector2(dh.x, dh.y).rotated(0.18 * sin(dphase[d]))
				ddir[d] = duv.normalized()
				var np := p + duv * s * float(size)
				if find_tri(np / float(size)) < 0:
					dmass[d] = 0.0   # ran off the patch (a real head has continuous skin; here the drop just leaves)
					d += 1
					continue
				var trail_r := clampf(0.3 * r, 0.1, 0.45) / mm_per_texel
				var steps := maxi(int(p.distance_to(np) / maxf(trail_r * 0.5, 0.5)), 1)
				for q in steps:
					var sp := p.lerp(np, (q + 1.0) / steps)
					_stamp_trail(sp, trail_r)
					# a drop leaves tiny beads at the edge of its path
					if rng.randf() < 0.08 * trail_r * mm_per_texel * 3.0:
						var side := Vector2(-ddir[d].y, ddir[d].x) * rng.randf_range(-1.6, 1.6) * trail_r
						bpos.append(sp + side)
						bmass.append(pow(rng.randf_range(0.05, 0.14), 3.0))
						bgland.append(0)
				dpos[d] = np
				m -= trail_loss * s
		dvel[d] = lerpf(dvel[d], vel, 0.5)
		# swallow beads under the drop (also when it is stuck: that is how it grows in front of a brow), but not once it is full
		var q := dpos[d]
		if r < max_radius_mm * 0.95:
			var reach := (r * 1.05 + 0.1) / mm_per_texel
			var j := 0
			while j < bpos.size():
				if bgland[j] == 0 and bpos[j].distance_squared_to(q) < reach * reach:
					m += bmass[j]
					bpos[j] = bpos[bpos.size() - 1]
					bmass[j] = bmass[bmass.size() - 1]
					bgland[j] = bgland[bgland.size() - 1]
					bpos.resize(bpos.size() - 1)
					bmass.resize(bmass.size() - 1)
					bgland.resize(bgland.size() - 1)
				else:
					j += 1
		# merge with other drops it touches
		for e in range(d + 1, dpos.size()):
			var re := pow(dmass[e], 1.0 / 3.0)
			if dmass[e] > 0.0 and dpos[e].distance_to(q) < (r + re) * 0.8 / mm_per_texel:
				m += dmass[e]
				dmass[e] = 0.0
		m -= evaporation * dt
		dmass[d] = m
		d += 1
	# remove dead drops
	d = 0
	while d < dpos.size():
		if dmass[d] < 0.03:
			var last := dpos.size() - 1
			dpos[d] = dpos[last]
			dmass[d] = dmass[last]
			dphase[d] = dphase[last]
			ddir[d] = ddir[last]
			dvel[d] = dvel[last]
			dpos.resize(last)
			dmass.resize(last)
			dphase.resize(last)
			ddir.resize(last)
			dvel.resize(last)
		else:
			d += 1

# A shallow cap (contact angle about 25 to 30 degrees) with an irregular outline; a running drop is longer, heavy at the front.
func _cap(buf: PackedByteArray, p: Vector2, r_px: float, dir: Vector2, tail: float, seed_: float, k: float, tb: int) -> void:
	var a_front := r_px * (1.0 + 0.1 * tail)
	var a_back := r_px * (1.0 + 2.4 * tail)
	var b := r_px * (1.0 - 0.22 * tail)
	var ph1 := seed_ * 6.2831
	var ph2 := seed_ * 17.0
	var ext := a_back * 1.2 + 2.0
	var x0 := maxi(int(p.x - ext), 0)
	var x1 := mini(int(p.x + ext), size - 1)
	var y0 := maxi(int(p.y - ext), 0)
	var y1 := mini(int(p.y + ext), size - 1)
	var irregular := clampf(0.2 - 0.02 * r_px, 0.04, 0.2)
	for y in range(y0, y1 + 1):
		var dy := (y + 0.5) - p.y
		for x in range(x0, x1 + 1):
			var dx := (x + 0.5) - p.x
			var sa := dx * dir.x + dy * dir.y
			var ta := -dx * dir.y + dy * dir.x
			var a := a_front if sa >= 0.0 else a_back
			var phi := atan2(ta, sa)
			var wob := 1.0 + irregular * sin(3.0 * phi + ph1) + 0.5 * irregular * sin(5.0 * phi + ph2)
			var u := sa / (a * wob)
			var v := ta / (b * wob)
			var rho2 := u * u + v * v
			if rho2 < 1.0:
				var q := k / sqrt(1.0 - rho2 * k * k)
				var ns := u * q
				var nt := v * q
				var nx := ns * dir.x - nt * dir.y
				var ny := ns * dir.y + nt * dir.x
				var o := (y * size + x) * 4
				buf[o] = clampi(buf[o] + int(nx * 127.0), 0, 255)
				buf[o + 1] = clampi(buf[o + 1] - int(ny * 127.0), 0, 255)
				buf[o + 2] = tb
				buf[o + 3] = 255

func compose() -> PackedByteArray:
	var buf := trail.duplicate()
	var tb := clampi(int(time / time_window * 255.0), 0, 255)
	for k in bpos.size():
		var rpx := maxf(pow(bmass[k], 1.0 / 3.0) / mm_per_texel, 1.2)
		_cap(buf, bpos[k], rpx, Vector2(0, 1), 0.0, fposmod(bpos[k].x * 0.137 + bpos[k].y * 0.071, 1.0), 0.42, tb)
	for k in dpos.size():
		var rpx := maxf(pow(dmass[k], 1.0 / 3.0) / mm_per_texel, 2.0)
		var tail := clampf(dvel[k] / 7.0, 0.0, 1.0)
		_cap(buf, dpos[k], rpx, ddir[k], tail, fposmod(dpos[k].x * 0.137 + dpos[k].y * 0.071, 1.0), 0.5, tb)
	return buf
