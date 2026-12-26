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


## Points that lie on top of their predecessor are dropped. Input: points, one full width per point and one
## color (r, g, b, a) per point, as floats. Missing widths are 1, missing colors white.
## Returns 8 floats per kept point: x, y, z, width, r, g, b, a.
@native
static func prepare(points: PackedVector3Array, widths: PackedFloat32Array, colors: PackedFloat32Array, loop: bool) -> PackedFloat32Array:
	var count := points.size()
	var width_count := widths.size()
	var color_count := colors.size() / 4
	var out := PackedFloat32Array()
	out.resize(count * 8)
	var kept := 0
	for i in count:
		var p := points[i]
		if kept > 0:
			var q := Vector3(out[(kept - 1) * 8], out[(kept - 1) * 8 + 1], out[(kept - 1) * 8 + 2])
			var d := p - q
			if d.length_squared() < 1e-10:
				continue
		var o := kept * 8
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
		var a := Vector3(out[0], out[1], out[2])
		var b := Vector3(out[(kept - 1) * 8], out[(kept - 1) * 8 + 1], out[(kept - 1) * 8 + 2])
		var ab := a - b
		if ab.length_squared() < 1e-10:
			kept -= 1
	out.resize(kept * 8)
	return out


## The vertices and triangles of the ribbon (see the layout above). [param prepared] comes from [method prepare]
## and has at least two points (three for a loop).
@native
static func vertices(prepared: PackedFloat32Array, settings: PackedFloat32Array) -> PackedFloat32Array:
	var n := prepared.size() / 8
	var loop := settings[0] > 0.5
	var corners := int(settings[1])
	var caps := int(settings[2])
	var view_aligned := settings[3] > 0.5
	var flat_normal := Vector3(settings[4], settings[5], settings[6])
	var texture_mode := int(settings[7])
	var tex_x := settings[8]
	var tex_y := settings[9]
	var miter_limit := settings[10]
	var scale_v := texture_mode != 0
	var rounded := corners > 0
	var arc_steps := corners + 1
	var cap_steps := caps + 1
	var segments := n if loop else n - 1

	# Directions and distances of the segments.
	var direction := PackedVector3Array()
	direction.resize(segments)
	var distance := PackedFloat32Array()
	distance.resize(segments + 1)
	for i in segments:
		var pa := Vector3(prepared[i * 8], prepared[i * 8 + 1], prepared[i * 8 + 2])
		var j := (i + 1) % n
		var pb := Vector3(prepared[j * 8], prepared[j * 8 + 1], prepared[j * 8 + 2])
		var d := pb - pa
		var length := sqrt(d.length_squared())
		direction[i] = d / length
		distance[i + 1] = distance[i] + length
	var total_length := distance[segments]

	# Which joints get a corner fan, and how many vertices and triangles there are.
	var first_joint := 0 if loop else 1
	var last_joint := n if loop else n - 1
	var fan := PackedInt32Array()
	fan.resize(n)
	var vertex_count := segments * 4
	var triangle_count := segments * 2
	if rounded:
		for i in range(first_joint, last_joint):
			var t0 := direction[((i - 1) % segments + segments) % segments]
			var t1 := direction[i % segments]
			if t0.dot(t1) > 0.99999:
				continue
			fan[i] = 1
			vertex_count += 2 * (arc_steps + 2)
			triangle_count += 2 * arc_steps
	var with_caps := caps > 0 and not loop
	if with_caps:
		vertex_count += 2 * (cap_steps + 2)
		triangle_count += 2 * cap_steps

	# Pass 1: the recipe of every vertex (13 floats) and the triangles.
	# Recipe: point, sigma, t0 (3), t1 (3), s, kind, u, v, width scale.
	var recipe := PackedFloat32Array()
	recipe.resize(vertex_count * 13)
	var tri := PackedInt32Array()
	tri.resize(triangle_count * 3)
	var rv := 0
	var tv := 0
	for i in segments:
		var d := direction[i]
		var t_before := d
		if loop or i > 0:
			t_before = direction[((i - 1) % segments + segments) % segments]
		var t_after := d
		if loop or i < segments - 1:
			t_after = direction[((i + 1) % segments + segments) % segments]
		var kind_a := 1.0 if (rounded and (loop or i > 0)) else 0.0
		var kind_b := 1.0 if (rounded and (loop or i < segments - 1)) else 0.0
		var u_a := 0.0
		var u_b := 0.0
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
		var next_point := (i + 1) % n
		# The vertices ls, rs, le, re: left and right side at the start, left and right side at the end.
		for k in 4:
			var o := rv * 13
			var at_end := k >= 2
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
		var ls := rv - 4
		tri[tv] = ls
		tri[tv + 1] = ls + 3
		tri[tv + 2] = ls + 2
		tri[tv + 3] = ls
		tri[tv + 4] = ls + 1
		tri[tv + 5] = ls + 3
		tv += 6

	# Corner fans: at every joint the outer side follows an arc around the point. The fan is pinned to the
	# opposite side's mitered corner vertex, so that it closes the gap between the two segments' slanted end
	# edges. On the inner side the arc collapses into one point and the triangles are empty.
	if rounded:
		for i in range(first_joint, last_joint):
			if fan[i] == 0:
				continue
			var t0 := direction[((i - 1) % segments + segments) % segments]
			var seg := i % segments
			var t1 := direction[seg]
			var u := 0.0
			if texture_mode == 0:
				u = distance[seg] / total_length
			elif texture_mode == 1:
				u = distance[seg] * tex_x
			elif texture_mode == 2:
				u = float(seg) / float(segments)
			for side in 2:
				var sigma := 1.0 if side == 0 else -1.0
				var v_edge := 0.0 if side == 0 else 1.0
				# Vertex 0 is the pivot, vertex 1 the start of the arc, then one vertex per arc step.
				for k in arc_steps + 2:
					var o := rv * 13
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
				var pivot := rv - (arc_steps + 2)
				for k in range(1, arc_steps + 1):
					tri[tv] = pivot
					tri[tv + 1] = pivot + 1 + k
					tri[tv + 2] = pivot + k
					tv += 3

	# End caps: a half circle around the first and the last point.
	if with_caps:
		for end in 2:
			var point := n - 1 if end == 1 else 0
			var t := direction[segments - 1] if end == 1 else direction[0]
			var forward := t if end == 1 else Vector3(0.0, 0.0, 0.0) - t
			var cap_point := segments if end == 1 else 0
			var u := 0.0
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
				var o := rv * 13
				var s := 0.0 if k < 2 else float(k - 1) / float(cap_steps)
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
			var center := rv - (cap_steps + 2)
			for k in range(1, cap_steps + 1):
				tri[tv] = center
				tri[tv + 1] = center + 1 + k
				tri[tv + 2] = center + k
				tv += 3

	# Pass 2: the vertices from their recipes.
	var o_normal := 4 + vertex_count * 3
	var o_uv := o_normal + vertex_count * 3
	var o_uv2 := o_uv + vertex_count * 2
	var o_color := o_uv2 + vertex_count * 2
	var o_custom0 := o_color + vertex_count * 4
	var o_custom1 := o_custom0 + vertex_count * 4
	var o_tri := o_custom0
	if view_aligned:
		o_tri = o_custom1 + vertex_count * 4
	var out := PackedFloat32Array()
	out.resize(o_tri + triangle_count * 3)
	out[0] = float(vertex_count)
	out[1] = float(triangle_count)
	out[2] = total_length
	var view := Vector3(0.0, 0.0, 0.0) - flat_normal
	for vi in vertex_count:
		var o := vi * 13
		var point := int(recipe[o])
		var sigma := recipe[o + 1]
		var t0x := recipe[o + 2]
		var t0y := recipe[o + 3]
		var t0z := recipe[o + 4]
		var t1x := recipe[o + 5]
		var t1y := recipe[o + 6]
		var t1z := recipe[o + 7]
		var s := recipe[o + 8]
		var kind := recipe[o + 9]
		var half := prepared[point * 8 + 3] * 0.5 * recipe[o + 12]
		var px := prepared[point * 8]
		var py := prepared[point * 8 + 1]
		var pz := prepared[point * 8 + 2]
		var nx := 0.0
		var ny := 0.0
		var nz := 1.0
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
			var c0x := view.y * t0z - view.z * t0y
			var c0y := view.z * t0x - view.x * t0z
			var c0z := view.x * t0y - view.y * t0x
			var l0 := c0x * c0x + c0y * c0y + c0z * c0z
			var b0x := 0.0
			var b0y := 0.0
			var b0z := 0.0
			if l0 > 0.0:
				var k0 := sigma / sqrt(l0)
				b0x = c0x * k0
				b0y = c0y * k0
				b0z = c0z * k0
			var ox := 0.0
			var oy := 0.0
			var oz := 0.0
			if kind > 1.5:
				var cs := cos(3.141592653589793 * s)
				var sn := sin(3.141592653589793 * s)
				ox = half * (cs * b0x + sn * t1x)
				oy = half * (cs * b0y + sn * t1y)
				oz = half * (cs * b0z + sn * t1z)
			else:
				var c1x := view.y * t1z - view.z * t1y
				var c1y := view.z * t1x - view.x * t1z
				var c1z := view.x * t1y - view.y * t1x
				var l1 := c1x * c1x + c1y * c1y + c1z * c1z
				var b1x := 0.0
				var b1y := 0.0
				var b1z := 0.0
				if l1 > 0.0:
					var k1 := sigma / sqrt(l1)
					b1x = c1x * k1
					b1y = c1y * k1
					b1z = c1z * k1
				var c := b0x * b1x + b0y * b1y + b0z * b1z
				var miter_scale := 1.0 / maxf(1.0 + c, 0.0001)
				var mx := (b0x + b1x) * miter_scale
				var my := (b0y + b1y) * miter_scale
				var mz := (b0z + b1z) * miter_scale
				var miter_length := sqrt(mx * mx + my * my + mz * mz)
				if miter_length > miter_limit:
					var shrink := miter_limit / miter_length
					mx *= shrink
					my *= shrink
					mz *= shrink
				if kind < 0.5 or b0x * t1x + b0y * t1y + b0z * t1z > 0.0:
					ox = half * mx
					oy = half * my
					oz = half * mz
				else:
					var angle := acos(clampf(c, -1.0, 1.0))
					if angle < 0.0001:
						ox = half * b0x
						oy = half * b0y
						oz = half * b0z
					elif angle > 3.1405:
						var cs := cos(3.141592653589793 * s)
						var sn := sin(3.141592653589793 * s)
						ox = half * (cs * b0x + sn * t0x)
						oy = half * (cs * b0y + sn * t0y)
						oz = half * (cs * b0z + sn * t0z)
					else:
						var wa := sin((1.0 - s) * angle) / sin(angle)
						var wb := sin(s * angle) / sin(angle)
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
		out[o_tri + ti] = float(tri[ti])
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
