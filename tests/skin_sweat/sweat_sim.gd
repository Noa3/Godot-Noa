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

# bead and drop state (texel coordinates, mass in mm^3 with r = cbrt(m) in mm)
var bpos := PackedVector2Array()
var bmass := PackedFloat32Array()
var dpos := PackedVector2Array()
var dmass := PackedFloat32Array()
var dphase := PackedFloat32Array()   # wobble phase of each drop (along its path), so that paths are not ruler straight

var trail := PackedByteArray()       # RGBA8 persistent layer: A = wetness at deposit, B = time of deposit, RG neutral
var time := 0.0
var rng := RandomNumberGenerator.new()

# tunables
var amount := 0.7                    # 0 dry .. 1 very sweaty
var drop_radius_mm := 1.15           # bead radius at which a bead lets go
var friction_base := 0.18
var friction_catch := 1.6
var speed_per_radius := 14.0         # mm/s per mm of drop radius at full pull
var trail_loss := 0.010              # drop mass lost per mm run
var evaporation := 0.004             # mm^3 per second
var trail_film := 0.6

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
	for i in count:
		var p := Vector2(rng.randf_range(8.0, size - 8.0), rng.randf_range(8.0, size - 8.0))
		if _lookup(rate_map, p) < 0.1:
			continue
		bpos.append(p)
		bmass.append(pow(rng.randf_range(0.18, 0.55), 3.0))

func _stamp_trail(p: Vector2, rpx: float) -> void:
	var tb := clampi(int(time / time_window * 255.0), 0, 255)
	var x0 := maxi(int(p.x - rpx), 0)
	var x1 := mini(int(p.x + rpx), size - 1)
	var y0 := maxi(int(p.y - rpx), 0)
	var y1 := mini(int(p.y + rpx), size - 1)
	var a := int(255.0 * trail_film)
	for y in range(y0, y1 + 1):
		for x in range(x0, x1 + 1):
			var d2 := (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y)
			if d2 <= rpx * rpx:
				var o := (y * size + x) * 4
				trail[o + 2] = tb
				if trail[o + 3] < a:
					trail[o + 3] = a

func step(dt: float, down_world: Vector3, node: Node3D) -> void:
	time += dt
	var down_obj := (node.global_transform.basis.inverse() * down_world).normalized()
	# beads grow; big ones let go
	var grow := dt * (0.02 + 0.45 * amount * amount)
	var i := 0
	while i < bpos.size():
		var rate := _lookup(rate_map, bpos[i])
		bmass[i] += grow * rate * (0.5 + float(i % 7) / 7.0)
		var c := _lookup(catch_map, bpos[i])
		var r := pow(bmass[i], 1.0 / 3.0)
		if r > drop_radius_mm * (1.0 + 0.7 * c):
			dpos.append(bpos[i])
			dmass.append(bmass[i])
			dphase.append(rng.randf() * TAU)
			bpos[i] = bpos[bpos.size() - 1]
			bmass[i] = bmass[bmass.size() - 1]
			bpos.resize(bpos.size() - 1)
			bmass.resize(bmass.size() - 1)
			continue
		i += 1
	# drops run
	var d := 0
	while d < dpos.size():
		var p := dpos[d]
		var m := dmass[d]
		var r := pow(m, 1.0 / 3.0)
		var uv := p / float(size)
		var t := find_tri(uv)
		var s := 0.0
		if t >= 0:
			var dh := downhill(t, down_obj)
			var gl := dh.z
			var pull := m * gl
			var resist := friction_base + friction_catch * _lookup(catch_map, p)
			if pull > resist and gl > 0.02:
				s = speed_per_radius * r * (1.0 - resist / pull) * dt
				dphase[d] += s * 0.7
				var dir_uv := Vector2(dh.x, dh.y).rotated(0.18 * sin(dphase[d])) * s
				var np := p + dir_uv * float(size)
				if find_tri(np / float(size)) < 0:
					dmass[d] = 0.0   # ran off the patch (a real head has continuous skin; here the drop just leaves)
					d += 1
					continue
				var trail_r := clampf(0.32 * r, 0.12, 0.5) / mm_per_texel
				var steps := maxi(int(p.distance_to(np) / maxf(trail_r * 0.5, 0.5)), 1)
				for q in steps:
					_stamp_trail(p.lerp(np, (q + 1.0) / steps), trail_r)
				dpos[d] = np
				m -= trail_loss * s
		# swallow beads under the drop (also when it is stuck: that is how it grows in front of a brow)
		var reach := (minf(r, 2.0) * 1.1 + 0.15) / mm_per_texel
		var q := dpos[d]
		var j := 0
		while j < bpos.size():
			if bpos[j].distance_squared_to(q) < reach * reach:
				m += bmass[j]
				bpos[j] = bpos[bpos.size() - 1]
				bmass[j] = bmass[bmass.size() - 1]
				bpos.resize(bpos.size() - 1)
				bmass.resize(bmass.size() - 1)
			else:
				j += 1
		# merge with other drops it touches
		for e in range(d + 1, dpos.size()):
			var re := pow(dmass[e], 1.0 / 3.0)
			if dpos[e].distance_to(q) < (r + re) * 0.8 / mm_per_texel:
				m += dmass[e]
				dmass[e] = 0.0
		m -= evaporation * dt
		dmass[d] = m
		d += 1
	# remove dead drops
	d = 0
	while d < dpos.size():
		if dmass[d] < 0.05:
			dpos[d] = dpos[dpos.size() - 1]
			dmass[d] = dmass[dmass.size() - 1]
			dphase[d] = dphase[dphase.size() - 1]
			dpos.resize(dpos.size() - 1)
			dmass.resize(dmass.size() - 1)
			dphase.resize(dphase.size() - 1)
		else:
			d += 1
	# beads grow back where the skin is wet and free
	if bpos.size() < int(2600.0 * amount):
		add_beads(int(40.0 * dt * 30.0 * amount) + 1)

func _dome(buf: PackedByteArray, p: Vector2, rpx: float, tb: int) -> void:
	var x0 := maxi(int(p.x - rpx), 0)
	var x1 := mini(int(p.x + rpx), size - 1)
	var y0 := maxi(int(p.y - rpx), 0)
	var y1 := mini(int(p.y + rpx), size - 1)
	var inv := 1.0 / rpx
	for y in range(y0, y1 + 1):
		var dy := (y + 0.5) - p.y
		for x in range(x0, x1 + 1):
			var dx := (x + 0.5) - p.x
			var rho2 := (dx * dx + dy * dy) * inv * inv
			if rho2 < 1.0:
				var o := (y * size + x) * 4
				# Normal of a spherical cap (contact angle about 60 degrees); image y points down, the normal map's +Y is up.
				buf[o] = clampi(buf[o] + int(dx * inv * 0.9 * 127.0), 0, 255)
				buf[o + 1] = clampi(buf[o + 1] - int(dy * inv * 0.9 * 127.0), 0, 255)
				buf[o + 2] = tb
				buf[o + 3] = 255

func compose() -> PackedByteArray:
	var buf := trail.duplicate()
	var tb := clampi(int(time / time_window * 255.0), 0, 255)
	for k in bpos.size():
		_dome(buf, bpos[k], maxf(pow(bmass[k], 1.0 / 3.0) / mm_per_texel, 1.5), tb)
	for k in dpos.size():
		_dome(buf, dpos[k], maxf(pow(dmass[k], 1.0 / 3.0) / mm_per_texel, 2.0), tb)
	return buf
