extends Node3D
## Draws every worm: body segments in one MultiMesh, plus a head, a rider and a
## name tag per worm.

const Models = preload("res://models.gd")
const Worm = preload("res://worm.gd")
const Fx = preload("res://fx.gd")

const MAX_INST := 1800
const FLOATS := 20
const DRAW_DISTANCE := 330.0

var mm: MultiMesh
var mmi: MultiMeshInstance3D
var buf := PackedFloat32Array()
var head_mesh: ArrayMesh
var head_shader: Shader
var views := {}
var show_names := true


func setup() -> void:
	buf.resize(MAX_INST * FLOATS)
	var seg := SphereMesh.new()
	seg.radius = 1.0
	seg.height = 2.0
	seg.radial_segments = 12
	seg.rings = 6
	mm = MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.use_custom_data = true
	mm.mesh = seg
	mm.instance_count = MAX_INST
	mm.visible_instance_count = 0
	mmi = MultiMeshInstance3D.new()
	mmi.multimesh = mm
	var mat := ShaderMaterial.new()
	mat.shader = load("res://shaders/worm_body.gdshader")
	mmi.material_override = mat
	mmi.custom_aabb = AABB(Vector3(-800, -60, -800), Vector3(1600, 300, 1600))
	add_child(mmi)
	head_mesh = Models.build_head()
	head_shader = load("res://shaders/worm_head.gdshader")


func _make_view(w: Worm) -> Dictionary:
	var root := Node3D.new()
	add_child(root)
	var head := MeshInstance3D.new()
	head.mesh = head_mesh
	var hm := ShaderMaterial.new()
	hm.shader = head_shader
	hm.set_shader_parameter("tint", Vector3(w.color.r, w.color.g, w.color.b))
	head.material_override = hm
	root.add_child(head)
	var rider := MeshInstance3D.new()
	rider.mesh = Models.build_rider(w.accent)
	var rm := StandardMaterial3D.new()
	rm.vertex_color_use_as_albedo = true
	rm.roughness = 0.85
	rider.material_override = rm
	root.add_child(rider)
	var dust := Fx.make_dust(56 if w.is_player else 28)
	add_child(dust)
	var label := Label3D.new()
	label.text = w.wname
	label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	label.fixed_size = true
	label.pixel_size = 0.0011
	label.font_size = 36
	label.outline_size = 10
	label.outline_modulate = Color(0.1, 0.07, 0.05, 0.9)
	label.modulate = Color(1.0, 0.9, 0.7)
	label.no_depth_test = true
	label.render_priority = 5
	label.visible = false
	add_child(label)
	return {"root": root, "head": head, "rider": rider, "label": label, "name": w.wname, "dust": dust}


func forget(w: Worm) -> void:
	if views.has(w.id):
		var v: Dictionary = views[w.id]
		v.root.queue_free()
		v.label.queue_free()
		v.dust.queue_free()
		views.erase(w.id)


func update(worms: Array, cam_pos: Vector3, time: float) -> void:
	var idx := 0
	for w: Worm in worms:
		var v: Dictionary
		if views.has(w.id):
			v = views[w.id]
		else:
			v = _make_view(w)
			views[w.id] = v
		var visible_w: bool = w.alive and Vector2(w.pos.x - cam_pos.x, w.pos.z - cam_pos.z).length() < DRAW_DISTANCE
		v.root.visible = visible_w
		var label: Label3D = v.label
		var dust: GPUParticles3D = v.dust
		if not visible_w or w.seg_n < 2:
			label.visible = false
			dust.emitting = false
			continue
		if v.name != w.wname:
			v.name = w.wname
			label.text = w.wname
		# body
		var n: int = mini(w.seg_n, MAX_INST - idx)
		var col: Color = w.color
		for k in range(n - 1, 0, -1):
			var p: Vector3 = w.seg_pos[k]
			var rad: float = w.seg_rad[k]
			var f: Vector3 = w.seg_fwd[k]
			var right := f.cross(Vector3.UP).normalized()
			var up := right.cross(f)
			var rx := rad
			var ry := rad * 0.96
			var rz := rad * 0.95 + w.spacing() * 0.35
			var o := idx * FLOATS
			buf[o] = right.x * rx
			buf[o + 1] = up.x * ry
			buf[o + 2] = -f.x * rz
			buf[o + 3] = p.x
			buf[o + 4] = right.y * rx
			buf[o + 5] = up.y * ry
			buf[o + 6] = -f.y * rz
			buf[o + 7] = p.y
			buf[o + 8] = right.z * rx
			buf[o + 9] = up.z * ry
			buf[o + 10] = -f.z * rz
			buf[o + 11] = p.z
			var t := float(k) / float(n)
			var shade := 1.0 - 0.18 * t
			buf[o + 12] = col.r * shade
			buf[o + 13] = col.g * shade
			buf[o + 14] = col.b * shade
			buf[o + 15] = 1.0
			buf[o + 16] = float(k)
			buf[o + 17] = float(w.id)
			buf[o + 18] = 0.0
			buf[o + 19] = 0.0
			idx += 1
		# head
		var hp: Vector3 = w.seg_pos[0]
		var hf: Vector3 = w.seg_fwd[0]
		var hs: float = w.seg_rad[0] * 1.15
		var hr := hf.cross(Vector3.UP).normalized()
		var hu := hr.cross(hf)
		var head: MeshInstance3D = v.head
		head.global_transform = Transform3D(Basis(hr * hs, hu * hs, -hf * hs), hp + hf * hs * 0.35)
		# sand spray
		var intensity := clampf((w.speed - 9.0) / 12.0, 0.0, 1.0) * (1.0 - w.dive_amt * 0.4)
		if w.is_diving():
			intensity = 1.0
		dust.emitting = intensity > 0.05
		dust.amount_ratio = clampf(intensity, 0.05, 1.0)
		dust.global_transform = Transform3D(Basis(hr, hu, -hf), hp - hf * hs * 0.2 + Vector3(0, -hs * 0.2, 0))
		# rider
		var rk: int = mini(3, w.seg_n - 1)
		var rp: Vector3 = w.seg_pos[rk]
		var rf: Vector3 = w.seg_fwd[rk]
		var rr := rf.cross(Vector3.UP).normalized()
		var ru := rr.cross(rf)
		var rs := clampf(w.seg_rad[rk] / 1.9, 0.9, 1.8) * 1.6
		var lean := -w.tilt * 0.28
		var rb := Basis(rr, ru, -rf)
		rb = rb * Basis(Vector3(0, 0, 1), lean)
		rb = rb.scaled_local(Vector3(rs, rs, rs))
		var rider: MeshInstance3D = v.rider
		rider.global_transform = Transform3D(rb, rp + ru * (w.seg_rad[rk] * 0.92 + sin(time * 5.0 + float(w.id)) * 0.03 * rs))
		# name tag
		var show: bool = show_names and not w.is_player
		label.visible = show
		if show:
			label.global_position = hp + Vector3(0, hs * 2.2 + 3.0, 0)
	mm.visible_instance_count = idx
	mm.buffer = buf
