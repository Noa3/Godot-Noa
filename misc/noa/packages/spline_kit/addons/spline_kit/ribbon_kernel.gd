class_name RibbonKernel
extends RefCounted
## The number crunching of [RibbonGeometry], written as three plain functions of numbers and packed arrays,
## so that an export can translate them to native code ([code]@native[/code], see docs/godot-noa/NATIVE_FUNCTIONS.md).
## Without native code (the editor, macOS, Android, Web) the same functions run in the script VM and give the
## same result.
##
## Because a native function cannot call other functions, every function is one flat piece of code, and the
## results travel in one PackedFloat32Array that [RibbonGeometry] cuts into the mesh arrays.
##
## Settings of [method vertices] (one float each): 0 loop, 1 corner_vertices, 2 end_cap_vertices, 3 view_aligned,
## 4..6 normal of a flat ribbon, 7 texture_mode, 8..9 texture_scale, 10 miter_limit.
##
## Layout of the result of [method vertices] (V vertices, T triangles): [V, T, length, 0], then the planes
## position (3 V), normal (3 V), uv (2 V), uv2 (2 V), color (4 V), and for a view aligned ribbon custom0 (4 V)
## and custom1 (4 V), then the triangles (3 T vertex numbers).


static var _native := -1


## True when the functions of this class run as native code (an export for Linux or Windows). Found out once, by timing a
## small calculation: native code does it about 25 times faster than the script VM (40 microseconds against a millisecond). Callers use it to pick the plain script
## version where the kernel would be slower than that.
static func is_native() -> bool:
	if _native < 0:
		var start := Time.get_ticks_usec()
		_probe(40000)
		_native = 1 if Time.get_ticks_usec() - start < 200 else 0
	return _native == 1


@native
static func _probe(n: int) -> float:
	var total := 0.0
	for i in n:
		total += maxf(float(i) * 0.5, 1.0)
	# The functions the kernel needs: an engine whose translator lacks one fails here, so the script path is used.
	total += acos(clampf(0.5, 0.0, 1.0))
	return total


## Points that lie on top of their predecessor are dropped. Input: points, one full width per point and one
## color (r, g, b, a) per point, as floats. Missing widths are 1, missing colors white.
## Returns 8 floats per kept point: x, y, z, width, r, g, b, a.
@native
static func prepare(points: PackedVector3Array, widths: PackedFloat32Array, colors: PackedFloat32Array, loop: bool) -> PackedFloat32Array:
	# All locals are declared first: the translator needs one type per stack slot.
	var count := points.size()
	var width_count := widths.size()
	var color_count := colors.size() / 4
	var out := PackedFloat32Array()
	var kept := 0
	var p := Vector3(0.0, 0.0, 0.0)
	var q := Vector3(0.0, 0.0, 0.0)
	var d := Vector3(0.0, 0.0, 0.0)
	var o := 0
	var a := Vector3(0.0, 0.0, 0.0)
	var b := Vector3(0.0, 0.0, 0.0)
	var ab := Vector3(0.0, 0.0, 0.0)
	out.resize(count * 8)
	for i in count:
		p = points[i]
		if kept > 0:
			q = Vector3(out[(kept - 1) * 8], out[(kept - 1) * 8 + 1], out[(kept - 1) * 8 + 2])
			d = p - q
			if d.length_squared() < 1e-10:
				continue
		o = kept * 8
		out[o] = p.x
		out[o + 1] = p.y
		out[o + 2] = p.z
		out[o + 3] = widths[i] if i < width_count else 1.0
		if i < color_count:
			out[o + 4] = colors[i * 4]
			out[o + 5] = colors[i * 4 + 1]
			out[o + 6] = colors[i * 4 + 2]
			out[o + 7] = colors[i * 4 + 3]
		else:
			out[o + 4] = 1.0
			out[o + 5] = 1.0
			out[o + 6] = 1.0
			out[o + 7] = 1.0
		kept += 1
	if loop and kept > 1:
		a = Vector3(out[0], out[1], out[2])
		b = Vector3(out[(kept - 1) * 8], out[(kept - 1) * 8 + 1], out[(kept - 1) * 8 + 2])
		ab = a - b
		if ab.length_squared() < 1e-10:
			kept -= 1
	out.resize(kept * 8)
	return out


## The vertices and triangles of the ribbon (see the layout above). [param prepared] comes from [method prepare]
## and has at least two points (three for a loop).
@native
static func vertices(prepared: PackedFloat32Array, settings: PackedFloat32Array) -> PackedFloat32Array:
	# All locals are declared first: the translator needs one type per stack slot.
	var n := 0
	var loop := false
	var corners := 0
	var caps := 0
	var view_aligned := false
	var flat_normal := Vector3(0.0, 0.0, 0.0)
	var texture_mode := 0
	var tex_x := 0.0
	var tex_y := 0.0
	var miter_limit := 0.0
	var scale_v := false
	var rounded := false
	var arc_steps := 0
	var cap_steps := 0
	var segments := 0
	var direction := PackedFloat32Array()
	var distance := PackedFloat32Array()
	var pa := Vector3(0.0, 0.0, 0.0)
	var j := 0
	var pb := Vector3(0.0, 0.0, 0.0)
	var d := Vector3(0.0, 0.0, 0.0)
	var length := 0.0
	var total_length := 0.0
	var first_joint := 0
	var last_joint := 0
	var fan := PackedFloat32Array()
	var vertex_count := 0
	var triangle_count := 0
	var t0 := Vector3(0.0, 0.0, 0.0)
	var t1 := Vector3(0.0, 0.0, 0.0)
	var with_caps := false
	var recipe := PackedFloat32Array()
	var tri := PackedFloat32Array()
	var rv := 0
	var tv := 0
	var t_before := Vector3(0.0, 0.0, 0.0)
	var t_after := Vector3(0.0, 0.0, 0.0)
	var kind_a := 0.0
	var kind_b := 0.0
	var u_a := 0.0
	var u_b := 0.0
	var next_point := 0
	var o := 0
	var at_end := false
	var ls := 0
	var seg := 0
	var u := 0.0
	var sigma := 0.0
	var v_edge := 0.0
	var pivot := 0
	var point := 0
	var t := Vector3(0.0, 0.0, 0.0)
	var forward := Vector3(0.0, 0.0, 0.0)
	var cap_point := 0
	var s := 0.0
	var center := 0
	var o_normal := 0
	var o_uv := 0
	var o_uv2 := 0
	var o_color := 0
	var o_custom0 := 0
	var o_custom1 := 0
	var o_tri := 0
	var out := PackedFloat32Array()
	var view := Vector3(0.0, 0.0, 0.0)
	var t0x := 0.0
	var t0y := 0.0
	var t0z := 0.0
	var t1x := 0.0
	var t1y := 0.0
	var t1z := 0.0
	var kind := 0.0
	var half := 0.0
	var px := 0.0
	var py := 0.0
	var pz := 0.0
	var nx := 0.0
	var ny := 0.0
	var nz := 0.0
	var c0x := 0.0
	var c0y := 0.0
	var c0z := 0.0
	var l0 := 0.0
	var b0x := 0.0
	var b0y := 0.0
	var b0z := 0.0
	var k0 := 0.0
	var ox := 0.0
	var oy := 0.0
	var oz := 0.0
	var cs := 0.0
	var sn := 0.0
	var c1x := 0.0
	var c1y := 0.0
	var c1z := 0.0
	var l1 := 0.0
	var b1x := 0.0
	var b1y := 0.0
	var b1z := 0.0
	var k1 := 0.0
	var c := 0.0
	var miter_scale := 0.0
	var mx := 0.0
	var my := 0.0
	var mz := 0.0
	var miter_length := 0.0
	var shrink := 0.0
	var angle := 0.0
	var wa := 0.0
	var wb := 0.0
	n = prepared.size() / 8
	loop = settings[0] > 0.5
	corners = int(settings[1])
	caps = int(settings[2])
	view_aligned = settings[3] > 0.5
	flat_normal = Vector3(settings[4], settings[5], settings[6])
	texture_mode = int(settings[7])
	tex_x = settings[8]
	tex_y = settings[9]
	miter_limit = settings[10]
	scale_v = texture_mode != 0
	rounded = corners > 0
	arc_steps = corners + 1
	cap_steps = caps + 1
	segments = n if loop else n - 1

	# Directions and distances of the segments.
	direction = PackedFloat32Array()
	direction.resize(segments * 3)
	distance = PackedFloat32Array()
	distance.resize(segments + 1)
	for i in segments:
		pa = Vector3(prepared[i * 8], prepared[i * 8 + 1], prepared[i * 8 + 2])
		j = (i + 1) % n
		pb = Vector3(prepared[j * 8], prepared[j * 8 + 1], prepared[j * 8 + 2])
		d = pb - pa
		length = sqrt(d.length_squared())
		d = d / length
		direction[i * 3] = d.x
		direction[i * 3 + 1] = d.y
		direction[i * 3 + 2] = d.z
		distance[i + 1] = distance[i] + length
	total_length = distance[segments]

	# Which joints get a corner fan, and how many vertices and triangles there are.
	first_joint = 0 if loop else 1
	last_joint = n if loop else n - 1
	fan = PackedFloat32Array()
	fan.resize(n)
	vertex_count = segments * 4
	triangle_count = segments * 2
	if rounded:
		for i in range(first_joint, last_joint):
			t0 = Vector3(direction[(((i - 1) % segments + segments) % segments) * 3], direction[(((i - 1) % segments + segments) % segments) * 3 + 1], direction[(((i - 1) % segments + segments) % segments) * 3 + 2])
			t1 = Vector3(direction[(i % segments) * 3], direction[(i % segments) * 3 + 1], direction[(i % segments) * 3 + 2])
			if t0.dot(t1) > 0.99999:
				continue
			fan[i] = 1.0
			vertex_count += 2 * (arc_steps + 2)
			triangle_count += 2 * arc_steps
	with_caps = caps > 0 and not loop
	if with_caps:
		vertex_count += 2 * (cap_steps + 2)
		triangle_count += 2 * cap_steps

	# Pass 1: the recipe of every vertex (13 floats) and the triangles.
	# Recipe: point, sigma, t0 (3), t1 (3), s, kind, u, v, width scale.
	recipe = PackedFloat32Array()
	recipe.resize(vertex_count * 13)
	tri = PackedFloat32Array()
	tri.resize(triangle_count * 3)
	rv = 0
	tv = 0
	for i in segments:
		d = Vector3(direction[(i) * 3], direction[(i) * 3 + 1], direction[(i) * 3 + 2])
		t_before = d
		if loop or i > 0:
			t_before = Vector3(direction[(((i - 1) % segments + segments) % segments) * 3], direction[(((i - 1) % segments + segments) % segments) * 3 + 1], direction[(((i - 1) % segments + segments) % segments) * 3 + 2])
		t_after = d
		if loop or i < segments - 1:
			t_after = Vector3(direction[(((i + 1) % segments + segments) % segments) * 3], direction[(((i + 1) % segments + segments) % segments) * 3 + 1], direction[(((i + 1) % segments + segments) % segments) * 3 + 2])
		kind_a = 1.0 if (rounded and (loop or i > 0)) else 0.0
		kind_b = 1.0 if (rounded and (loop or i < segments - 1)) else 0.0
		u_a = 0.0
		u_b = 0.0
		if texture_mode == 0:
			u_a = distance[i] / total_length
			u_b = distance[i + 1] / total_length
		elif texture_mode == 1:
			u_a = distance[i] * tex_x
			u_b = distance[i + 1] * tex_x
		elif texture_mode == 2:
			u_a = float(i) / float(segments)
			u_b = float(i + 1) / float(segments)
		else:
			u_b = tex_x
		next_point = (i + 1) % n
		# The vertices ls, rs, le, re: left and right side at the start, left and right side at the end.
		for k in 4:
			o = rv * 13
			at_end = k >= 2
			recipe[o] = float(next_point if at_end else i)
			recipe[o + 1] = 1.0 if k % 2 == 0 else -1.0
			if at_end:
				recipe[o + 2] = d.x
				recipe[o + 3] = d.y
				recipe[o + 4] = d.z
				recipe[o + 5] = t_after.x
				recipe[o + 6] = t_after.y
				recipe[o + 7] = t_after.z
				recipe[o + 8] = 0.0
				recipe[o + 9] = kind_b
				recipe[o + 10] = u_b
			else:
				recipe[o + 2] = t_before.x
				recipe[o + 3] = t_before.y
				recipe[o + 4] = t_before.z
				recipe[o + 5] = d.x
				recipe[o + 6] = d.y
				recipe[o + 7] = d.z
				recipe[o + 8] = 1.0
				recipe[o + 9] = kind_a
				recipe[o + 10] = u_a
			recipe[o + 11] = 0.0 if k % 2 == 0 else 1.0
			recipe[o + 12] = 1.0
			rv += 1
		ls = rv - 4
		tri[tv] = float(ls)
		tri[tv + 1] = float(ls + 3)
		tri[tv + 2] = float(ls + 2)
		tri[tv + 3] = float(ls)
		tri[tv + 4] = float(ls + 1)
		tri[tv + 5] = float(ls + 3)
		tv += 6

	# Corner fans: at every joint the outer side follows an arc around the point. The fan is pinned to the
	# opposite side's mitered corner vertex, so that it closes the gap between the two segments' slanted end
	# edges. On the inner side the arc collapses into one point and the triangles are empty.
	if rounded:
		for i in range(first_joint, last_joint):
			if fan[i] < 0.5:
				continue
			t0 = Vector3(direction[(((i - 1) % segments + segments) % segments) * 3], direction[(((i - 1) % segments + segments) % segments) * 3 + 1], direction[(((i - 1) % segments + segments) % segments) * 3 + 2])
			seg = i % segments
			t1 = Vector3(direction[(seg) * 3], direction[(seg) * 3 + 1], direction[(seg) * 3 + 2])
			u = 0.0
			if texture_mode == 0:
				u = distance[seg] / total_length
			elif texture_mode == 1:
				u = distance[seg] * tex_x
			elif texture_mode == 2:
				u = float(seg) / float(segments)
			for side in 2:
				sigma = 1.0 if side == 0 else -1.0
				v_edge = 0.0 if side == 0 else 1.0
				# Vertex 0 is the pivot, vertex 1 the start of the arc, then one vertex per arc step.
				for k in arc_steps + 2:
					o = rv * 13
					recipe[o] = float(i)
					recipe[o + 1] = -sigma if k == 0 else sigma
					recipe[o + 2] = t0.x
					recipe[o + 3] = t0.y
					recipe[o + 4] = t0.z
					recipe[o + 5] = t1.x
					recipe[o + 6] = t1.y
					recipe[o + 7] = t1.z
					recipe[o + 8] = 0.0 if k < 2 else float(k - 1) / float(arc_steps)
					recipe[o + 9] = 1.0
					recipe[o + 10] = u
					recipe[o + 11] = 1.0 - v_edge if k == 0 else v_edge
					recipe[o + 12] = 1.0
					rv += 1
				pivot = rv - (arc_steps + 2)
				for k in range(1, arc_steps + 1):
					tri[tv] = float(pivot)
					tri[tv + 1] = float(pivot + 1 + k)
					tri[tv + 2] = float(pivot + k)
					tv += 3

	# End caps: a half circle around the first and the last point.
	if with_caps:
		for end in 2:
			point = n - 1 if end == 1 else 0
			t = Vector3(direction[(segments - 1) * 3], direction[(segments - 1) * 3 + 1], direction[(segments - 1) * 3 + 2]) if end == 1 else Vector3(direction[(0) * 3], direction[(0) * 3 + 1], direction[(0) * 3 + 2])
			forward = t if end == 1 else Vector3(0.0, 0.0, 0.0) - t
			cap_point = segments if end == 1 else 0
			u = 0.0
			if texture_mode == 0:
				u = distance[cap_point] / total_length
			elif texture_mode == 1:
				u = distance[cap_point] * tex_x
			elif texture_mode == 2:
				u = float(cap_point) / float(segments)
			elif end == 1:
				u = tex_x
			# Vertex 0 is the center, vertex 1 the start of the half circle, then one vertex per step.
			for k in cap_steps + 2:
				o = rv * 13
				s = 0.0 if k < 2 else float(k - 1) / float(cap_steps)
				recipe[o] = float(point)
				recipe[o + 1] = 1.0
				recipe[o + 2] = t.x
				recipe[o + 3] = t.y
				recipe[o + 4] = t.z
				recipe[o + 5] = forward.x
				recipe[o + 6] = forward.y
				recipe[o + 7] = forward.z
				recipe[o + 8] = s
				recipe[o + 9] = 2.0
				recipe[o + 10] = u
				if k == 0:
					recipe[o + 11] = 0.5
					recipe[o + 12] = 0.0
				elif k == 1:
					recipe[o + 11] = 0.0
					recipe[o + 12] = 1.0
				else:
					recipe[o + 11] = 0.5 - 0.5 * cos(3.141592653589793 * s)
					recipe[o + 12] = 1.0
				rv += 1
			center = rv - (cap_steps + 2)
			for k in range(1, cap_steps + 1):
				tri[tv] = float(center)
				tri[tv + 1] = float(center + 1 + k)
				tri[tv + 2] = float(center + k)
				tv += 3

	# Pass 2: the vertices from their recipes.
	o_normal = 4 + vertex_count * 3
	o_uv = o_normal + vertex_count * 3
	o_uv2 = o_uv + vertex_count * 2
	o_color = o_uv2 + vertex_count * 2
	o_custom0 = o_color + vertex_count * 4
	o_custom1 = o_custom0 + vertex_count * 4
	o_tri = o_custom0
	if view_aligned:
		o_tri = o_custom1 + vertex_count * 4
	out = PackedFloat32Array()
	out.resize(o_tri + triangle_count * 3)
	out[0] = float(vertex_count)
	out[1] = float(triangle_count)
	out[2] = total_length
	view = Vector3(0.0, 0.0, 0.0) - flat_normal
	for vi in vertex_count:
		o = vi * 13
		point = int(recipe[o])
		sigma = recipe[o + 1]
		t0x = recipe[o + 2]
		t0y = recipe[o + 3]
		t0z = recipe[o + 4]
		t1x = recipe[o + 5]
		t1y = recipe[o + 6]
		t1z = recipe[o + 7]
		s = recipe[o + 8]
		kind = recipe[o + 9]
		half = prepared[point * 8 + 3] * 0.5 * recipe[o + 12]
		px = prepared[point * 8]
		py = prepared[point * 8 + 1]
		pz = prepared[point * 8 + 2]
		nx = 0.0
		ny = 0.0
		nz = 1.0
		if view_aligned:
			# The vertex shader builds the offset from this recipe.
			out[o_custom0 + vi * 4] = t0x
			out[o_custom0 + vi * 4 + 1] = t0y
			out[o_custom0 + vi * 4 + 2] = t0z
			out[o_custom0 + vi * 4 + 3] = half * sigma
			out[o_custom1 + vi * 4] = t1x
			out[o_custom1 + vi * 4 + 1] = t1y
			out[o_custom1 + vi * 4 + 2] = t1z
			out[o_custom1 + vi * 4 + 3] = s
		else:
			nx = flat_normal.x
			ny = flat_normal.y
			nz = flat_normal.z
			# The offset of the vertex, the same calculation as RibbonGeometry.offset().
			# b0 = normalized(view x t0) * sigma
			c0x = view.y * t0z - view.z * t0y
			c0y = view.z * t0x - view.x * t0z
			c0z = view.x * t0y - view.y * t0x
			l0 = c0x * c0x + c0y * c0y + c0z * c0z
			b0x = 0.0
			b0y = 0.0
			b0z = 0.0
			if l0 > 0.0:
				k0 = sigma / sqrt(l0)
				b0x = c0x * k0
				b0y = c0y * k0
				b0z = c0z * k0
			ox = 0.0
			oy = 0.0
			oz = 0.0
			if kind > 1.5:
				cs = cos(3.141592653589793 * s)
				sn = sin(3.141592653589793 * s)
				ox = half * (cs * b0x + sn * t1x)
				oy = half * (cs * b0y + sn * t1y)
				oz = half * (cs * b0z + sn * t1z)
			else:
				c1x = view.y * t1z - view.z * t1y
				c1y = view.z * t1x - view.x * t1z
				c1z = view.x * t1y - view.y * t1x
				l1 = c1x * c1x + c1y * c1y + c1z * c1z
				b1x = 0.0
				b1y = 0.0
				b1z = 0.0
				if l1 > 0.0:
					k1 = sigma / sqrt(l1)
					b1x = c1x * k1
					b1y = c1y * k1
					b1z = c1z * k1
				c = b0x * b1x + b0y * b1y + b0z * b1z
				miter_scale = 1.0 / maxf(1.0 + c, 0.0001)
				mx = (b0x + b1x) * miter_scale
				my = (b0y + b1y) * miter_scale
				mz = (b0z + b1z) * miter_scale
				miter_length = sqrt(mx * mx + my * my + mz * mz)
				if miter_length > miter_limit:
					shrink = miter_limit / miter_length
					mx *= shrink
					my *= shrink
					mz *= shrink
				if kind < 0.5 or b0x * t1x + b0y * t1y + b0z * t1z > 0.0:
					ox = half * mx
					oy = half * my
					oz = half * mz
				else:
					angle = acos(clampf(c, -1.0, 1.0))
					if angle < 0.0001:
						ox = half * b0x
						oy = half * b0y
						oz = half * b0z
					elif angle > 3.1405:
						cs = cos(3.141592653589793 * s)
						sn = sin(3.141592653589793 * s)
						ox = half * (cs * b0x + sn * t0x)
						oy = half * (cs * b0y + sn * t0y)
						oz = half * (cs * b0z + sn * t0z)
					else:
						wa = sin((1.0 - s) * angle) / sin(angle)
						wb = sin(s * angle) / sin(angle)
						ox = half * (wa * b0x + wb * b1x)
						oy = half * (wa * b0y + wb * b1y)
						oz = half * (wa * b0z + wb * b1z)
			px += ox
			py += oy
			pz += oz
		out[4 + vi * 3] = px
		out[4 + vi * 3 + 1] = py
		out[4 + vi * 3 + 2] = pz
		out[o_normal + vi * 3] = nx
		out[o_normal + vi * 3 + 1] = ny
		out[o_normal + vi * 3 + 2] = nz
		out[o_uv + vi * 2] = recipe[o + 10]
		out[o_uv + vi * 2 + 1] = recipe[o + 11] * tex_y if scale_v else recipe[o + 11]
		out[o_uv2 + vi * 2] = kind
		out[o_uv2 + vi * 2 + 1] = 0.0
		out[o_color + vi * 4] = prepared[point * 8 + 4]
		out[o_color + vi * 4 + 1] = prepared[point * 8 + 5]
		out[o_color + vi * 4 + 2] = prepared[point * 8 + 6]
		out[o_color + vi * 4 + 3] = prepared[point * 8 + 7]
	for ti in triangle_count * 3:
		out[o_tri + ti] = tri[ti]
	return out


## The indices of the result of [method vertices]. A flat ribbon faces the side of [param flat_normal] (Godot's front
## faces are clockwise) and loses its empty triangles; a view aligned ribbon keeps the order as built.
@native
static func indices(built: PackedFloat32Array, view_aligned: bool, flat_normal: Vector3) -> PackedInt32Array:
	var vertex_count := int(built[0])
	var triangle_count := int(built[1])
	var o_tri := 4 + vertex_count * 14
	if view_aligned:
		o_tri += vertex_count * 8
	var out := PackedInt32Array()
	out.resize(triangle_count * 3)
	var kept := 0
	for t in triangle_count:
		var ia := int(built[o_tri + t * 3])
		var ib := int(built[o_tri + t * 3 + 1])
		var ic := int(built[o_tri + t * 3 + 2])
		if view_aligned:
			out[kept] = ia
			out[kept + 1] = ib
			out[kept + 2] = ic
			kept += 3
			continue
		var a := Vector3(built[4 + ia * 3], built[4 + ia * 3 + 1], built[4 + ia * 3 + 2])
		var b := Vector3(built[4 + ib * 3], built[4 + ib * 3 + 1], built[4 + ib * 3 + 2])
		var c := Vector3(built[4 + ic * 3], built[4 + ic * 3 + 1], built[4 + ic * 3 + 2])
		var e1 := b - a
		var e2 := c - a
		var fx := e1.y * e2.z - e1.z * e2.y
		var fy := e1.z * e2.x - e1.x * e2.z
		var fz := e1.x * e2.y - e1.y * e2.x
		if fx * fx + fy * fy + fz * fz < 1e-14:
			continue
		out[kept] = ia
		if fx * flat_normal.x + fy * flat_normal.y + fz * flat_normal.z > 0.0:
			out[kept + 1] = ic
			out[kept + 2] = ib
		else:
			out[kept + 1] = ib
			out[kept + 2] = ic
		kept += 3
	out.resize(kept)
	return out
