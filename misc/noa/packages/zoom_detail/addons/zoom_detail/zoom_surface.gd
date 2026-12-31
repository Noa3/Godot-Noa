class_name ZoomSurface
extends MeshInstance3D
## A mesh with a zoom material (fabric or skin) that keeps the material's precise coordinates up to date.
##
## The shader works from the UV of the mesh down to cells of a few micrometers. Below that, 32-bit floats are not
## enough, so every frame this node finds the point of the mesh under the middle of the screen, in 64-bit, and hands
## the shader that "focus" point as a cell index plus a local position, together with where it lies relative to the
## camera. The shader then only adds the offset of each pixel's ray to that point, which stays exact down to
## nanometers.
##
## Use: add a ZoomSurface, give it a mesh with UVs and tangents (the primitive meshes have both), pick the kind. For the
## camera, see [method plan_zoom]: very close distances are better reached with a narrower field of view.

enum Kind { FABRIC, SKIN }

const SHADERS := {
	Kind.FABRIC: "res://addons/zoom_detail/shaders/zoom_fabric.gdshader",
	Kind.SKIN: "res://addons/zoom_detail/shaders/zoom_skin.gdshader",
}
## Size of band 0 for each kind (the same number is in the shader).
const BAND0 := {Kind.FABRIC: 0.002, Kind.SKIN: 0.03}
## The smallest pixel size (meters per pixel) at which each kind still looks convincing. Below it the shader keeps
## working (and the numbers stay exact) but no new structure comes: fabric ends with single fibres (about 1 micrometer
## per pixel), skin with cell plates and their relief (about 100 nanometers per pixel).
const MIN_PIXEL_SIZE := {Kind.FABRIC: 1.0e-6, Kind.SKIN: 1.0e-7}

@export var kind: Kind = Kind.FABRIC:
	set(value):
		kind = value
		_make_material()
## Surface meters per UV unit. For a flat swatch with UV 0..1 this is its size in meters.
@export var uv_scale_m: float = 0.4:
	set(value):
		uv_scale_m = value
		if _material:
			_material.set_shader_parameter("zoom_uv_scale_m", value)
## Skin only: use the renderer's screen-space subsurface scattering. It is the largest part of the skin's base cost (a
## blur pass over the whole screen as soon as a material writes SSS_STRENGTH, whatever the value). Off gives a cheaper
## skin that keeps the backlight at the furrow edges but no blur; on by default.
@export var screen_space_scattering := true:
	set(value):
		screen_space_scattering = value
		_make_material()
## Keep the anchored coordinates up to date every frame from the current camera.
@export var auto_update := true
## Pixel size (meters) under which the shader uses the anchored coordinate. 0.00000005 = 50 nanometers.
@export var anchored_below_m: float = 5.0e-8:
	set(value):
		anchored_below_m = value
		if _material:
			_material.set_shader_parameter("zoom_anchor_below", value)

var _material: ShaderMaterial
var _verts := PackedVector3Array()
var _uvs := PackedVector2Array()
var _normals := PackedVector3Array()
var _indices := PackedInt32Array()
var _last_triangle := 0
## The focus point on the surface, 64-bit (GDScript floats are 64-bit, vectors are not).
var focus_uv_x := 0.5
var focus_uv_y := 0.5
var has_focus := false
## The same focus in object space (32-bit): the point, the object-space tangents dP/du and dP/dv, the surface normal,
## and the distance from the camera. ZoomStrands uses them to put real geometry on the surface.
var focus_point := Vector3.ZERO
var focus_pu := Vector3.RIGHT
var focus_pv := Vector3.BACK
var focus_normal := Vector3.UP
var focus_distance := 1.0


func _ready() -> void:
	if _material == null:
		_make_material()
	_cache_mesh()


func _process(_delta: float) -> void:
	if auto_update:
		update_from_camera(get_viewport().get_camera_3d())


func get_zoom_material() -> ShaderMaterial:
	if _material == null:
		_make_material()
	return _material


func _make_material() -> void:
	var shader := load(SHADERS[kind]) as Shader
	if kind == Kind.SKIN and not screen_space_scattering:
		# The shader leaves out the SSS_STRENGTH statements when ZOOM_NO_SSS is defined: a compile-time switch, because
		# the renderer only skips its blur pass when no material writes that output at all.
		var code := shader.code.replace("#include \"zoom_common.gdshaderinc\"", "#include \"res://addons/zoom_detail/shaders/zoom_common.gdshaderinc\"")
		shader = Shader.new()
		shader.code = "#define ZOOM_NO_SSS\n" + code
	_material = ShaderMaterial.new()
	_material.shader = shader
	_material.set_shader_parameter("zoom_uv_scale_m", uv_scale_m)
	_material.set_shader_parameter("zoom_anchor_below", anchored_below_m)
	material_override = _material


func _cache_mesh() -> void:
	_verts = PackedVector3Array()
	_uvs = PackedVector2Array()
	_normals = PackedVector3Array()
	_indices = PackedInt32Array()
	if mesh == null:
		return
	var arrays := mesh.surface_get_arrays(0)
	_verts = arrays[Mesh.ARRAY_VERTEX]
	_uvs = arrays[Mesh.ARRAY_TEX_UV]
	_normals = arrays[Mesh.ARRAY_NORMAL]
	if arrays[Mesh.ARRAY_INDEX] != null:
		_indices = arrays[Mesh.ARRAY_INDEX]
	else:
		_indices.resize(_verts.size())
		for i in _verts.size():
			_indices[i] = i


## Places this surface so that the point with the UV coordinate (u, v) is [param distance] meters in front of the
## camera, on its optical axis, tilted by [param tilt_deg] away from facing the camera head-on. The camera should stay
## near the origin of the world (that is where 32-bit positions are exact); the mesh moves instead.
func frame_focus(camera: Camera3D, u: float, v: float, distance: float, tilt_deg := 0.0, roll_deg := 0.0) -> bool:
	if _verts.is_empty():
		_cache_mesh()
	var hit := _point_for_uv(u, v)
	if hit.is_empty():
		return false
	var n: Vector3 = hit["normal"]
	var p: Vector3 = hit["point"]
	var cam: Transform3D = camera.global_transform
	# Turn the surface so that its normal faces the camera, then tilt.
	var want := cam.basis.z # points from the scene to the camera
	var b := Basis(Quaternion(n, want))
	b = Basis(Quaternion(cam.basis.x, deg_to_rad(tilt_deg))) * b
	b = Basis(Quaternion(want, deg_to_rad(roll_deg))) * b
	b = b * Basis.from_scale(scale) # keep the node's own (uniform) scale
	var rp := b * p
	var origin := cam.origin - cam.basis.z * distance - rp
	global_transform = Transform3D(b, origin)
	focus_uv_x = u
	focus_uv_y = v
	return true


func _point_for_uv(u: float, v: float) -> Dictionary:
	for t in range(_indices.size() / 3):
		var i0 := _indices[t * 3]
		var i1 := _indices[t * 3 + 1]
		var i2 := _indices[t * 3 + 2]
		var a := _uvs[i0]
		var b := _uvs[i1]
		var c := _uvs[i2]
		var den := (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y)
		if absf(den) < 1.0e-30:
			continue
		var l1 := ((b.y - c.y) * (u - c.x) + (c.x - b.x) * (v - c.y)) / den
		var l2 := ((c.y - a.y) * (u - c.x) + (a.x - c.x) * (v - c.y)) / den
		var l3 := 1.0 - l1 - l2
		if l1 >= -1e-9 and l2 >= -1e-9 and l3 >= -1e-9:
			var p: Vector3 = _verts[i0] * l1 + _verts[i1] * l2 + _verts[i2] * l3
			var nrm := (_verts[i1] - _verts[i0]).cross(_verts[i2] - _verts[i0]).normalized()
			if nrm.dot(_normals[i0] * l1 + _normals[i1] * l2 + _normals[i2] * l3) < 0.0:
				nrm = -nrm
			return {"point": p, "normal": nrm, "triangle": t}
	return {}


## Finds the mesh point under the middle of the screen (64-bit) and sends the anchored coordinates to the shader.
func update_from_camera(camera: Camera3D) -> void:
	if camera == null or _material == null:
		return
	if _verts.is_empty():
		_cache_mesh()
		if _verts.is_empty():
			return
	var cam: Transform3D = camera.global_transform
	var me: Transform3D = global_transform
	# Ray through the middle of the screen, in object space.
	var inv := me.affine_inverse()
	var o_local: Vector3 = inv * cam.origin
	var d_local: Vector3 = inv.basis * (-cam.basis.z)
	var found := _intersect(o_local, d_local)
	if found.is_empty():
		has_focus = false
		return
	has_focus = true
	_send(found, cam, me)


# Möller–Trumbore in 64-bit. The triangle the last frame hit is tried first, so a camera that moves little does not
# search the whole mesh. (TriangleMesh.intersect_ray is not used: it rejects triangles smaller than a few millimeters
# because of an absolute epsilon.)
func _intersect(o: Vector3, d: Vector3) -> Dictionary:
	var count := _indices.size() / 3
	if count == 0:
		return {}
	if _last_triangle < count:
		var r := _hit_triangle(_last_triangle, o, d)
		if not r.is_empty():
			return r
	var best := {}
	var best_t := INF
	for tri in count:
		var r := _hit_triangle(tri, o, d)
		if not r.is_empty() and r["t"] < best_t:
			best_t = r["t"]
			best = r
			_last_triangle = tri
	return best


func _hit_triangle(tri: int, o: Vector3, d: Vector3) -> Dictionary:
	var i0 := _indices[tri * 3]
	var i1 := _indices[tri * 3 + 1]
	var i2 := _indices[tri * 3 + 2]
	var v0 := _verts[i0]
	var v1 := _verts[i1]
	var v2 := _verts[i2]
	var ox := o.x; var oy := o.y; var oz := o.z
	var dx := d.x; var dy := d.y; var dz := d.z
	var e1x := float(v1.x) - float(v0.x); var e1y := float(v1.y) - float(v0.y); var e1z := float(v1.z) - float(v0.z)
	var e2x := float(v2.x) - float(v0.x); var e2y := float(v2.y) - float(v0.y); var e2z := float(v2.z) - float(v0.z)
	var px := dy * e2z - dz * e2y
	var py := dz * e2x - dx * e2z
	var pz := dx * e2y - dy * e2x
	var det := e1x * px + e1y * py + e1z * pz
	if absf(det) < 1e-30:
		return {}
	var inv_det := 1.0 / det
	var tx := ox - float(v0.x); var ty := oy - float(v0.y); var tz := oz - float(v0.z)
	var bary_u := (tx * px + ty * py + tz * pz) * inv_det
	if bary_u < -1e-9 or bary_u > 1.0 + 1e-9:
		return {}
	var qx := ty * e1z - tz * e1y
	var qy := tz * e1x - tx * e1z
	var qz := tx * e1y - ty * e1x
	var bary_v := (dx * qx + dy * qy + dz * qz) * inv_det
	if bary_v < -1e-9 or bary_u + bary_v > 1.0 + 1e-9:
		return {}
	var t := (e2x * qx + e2y * qy + e2z * qz) * inv_det
	if t < 0.0:
		return {}
	bary_u = clampf(bary_u, 0.0, 1.0)
	bary_v = clampf(bary_v, 0.0, 1.0 - bary_u)
	var bw := 1.0 - bary_u - bary_v
	var px0 := float(v0.x) * bw + float(v1.x) * bary_u + float(v2.x) * bary_v
	var py0 := float(v0.y) * bw + float(v1.y) * bary_u + float(v2.y) * bary_v
	var pz0 := float(v0.z) * bw + float(v1.z) * bary_u + float(v2.z) * bary_v
	var uvu := float(_uvs[i0].x) * bw + float(_uvs[i1].x) * bary_u + float(_uvs[i2].x) * bary_v
	var uvv := float(_uvs[i0].y) * bw + float(_uvs[i1].y) * bary_u + float(_uvs[i2].y) * bary_v
	# dP/du, dP/dv from the triangle's UV edges
	var a1 := float(_uvs[i1].x) - float(_uvs[i0].x); var b1 := float(_uvs[i1].y) - float(_uvs[i0].y)
	var a2 := float(_uvs[i2].x) - float(_uvs[i0].x); var b2 := float(_uvs[i2].y) - float(_uvs[i0].y)
	var duv := a1 * b2 - a2 * b1
	if absf(duv) < 1e-30:
		return {}
	var pu := Vector3(e1x * b2 - e2x * b1, e1y * b2 - e2y * b1, e1z * b2 - e2z * b1) / duv
	var pv := Vector3(e2x * a1 - e1x * a2, e2y * a1 - e1y * a2, e2z * a1 - e1z * a2) / duv
	var nrm := _normals[i0] * bw + _normals[i1] * bary_u + _normals[i2] * bary_v
	return {"p": [px0, py0, pz0], "uv": [uvu, uvv], "pu": pu, "pv": pv, "normal": nrm.normalized(), "t": t}


func _send(found: Dictionary, cam: Transform3D, me: Transform3D) -> void:
	var p: Array = found["p"]
	var uvf: Array = found["uv"]
	var pu: Vector3 = found["pu"]
	var pv: Vector3 = found["pv"]
	focus_uv_x = uvf[0]
	focus_uv_y = uvf[1]
	focus_point = Vector3(p[0], p[1], p[2])
	focus_pu = pu
	focus_pv = pv
	focus_normal = found["normal"]
	# Focus relative to the camera in view space, in 64-bit: view = Bc^T * (Bo * p + (to - tc)).
	var bo := me.basis
	var bc := cam.basis
	var wx: float = float(bo.x.x) * p[0] + float(bo.y.x) * p[1] + float(bo.z.x) * p[2] + (float(me.origin.x) - float(cam.origin.x))
	var wy: float = float(bo.x.y) * p[0] + float(bo.y.y) * p[1] + float(bo.z.y) * p[2] + (float(me.origin.y) - float(cam.origin.y))
	var wz: float = float(bo.x.z) * p[0] + float(bo.y.z) * p[1] + float(bo.z.z) * p[2] + (float(me.origin.z) - float(cam.origin.z))
	var fvx: float = float(bc.x.x) * wx + float(bc.x.y) * wy + float(bc.x.z) * wz
	var fvy: float = float(bc.y.x) * wx + float(bc.y.y) * wy + float(bc.y.z) * wz
	var fvz: float = float(bc.z.x) * wx + float(bc.z.y) * wy + float(bc.z.z) * wz
	var focus_view := Vector3(fvx, fvy, fvz)
	focus_distance = focus_view.length()
	# Pseudo-inverse of [pu pv] (object space) -> (du, dv); then to view space.
	var g00 := pu.dot(pu)
	var g01 := pu.dot(pv)
	var g11 := pv.dot(pv)
	var gd := g00 * g11 - g01 * g01
	if absf(gd) < 1e-30:
		return
	var ru := (pu * g11 - pv * g01) / gd   # object-space vector r with r . dP = du
	var rv := (pv * g00 - pu * g01) / gd
	var bo_inv := bo.inverse()
	var to_view := bc.transposed()
	# du = ru . (bo^-1 * bc * dview) = (bc^T * bo^-T * ru) . dview
	var row_s: Vector3 = to_view * (bo_inv.transposed() * ru) * uv_scale_m
	var row_t: Vector3 = to_view * (bo_inv.transposed() * rv) * uv_scale_m
	var nrm_obj: Vector3 = found["normal"]
	var nrm_view: Vector3 = (to_view * (bo_inv.transposed() * nrm_obj)).normalized()
	var es := row_s.normalized()
	var et := row_t.normalized()
	var t_sign := 1.0 if nrm_view.cross(es).dot(et) >= 0.0 else -1.0
	var t0: float = BAND0[kind]
	var ax: float = focus_uv_x * uv_scale_m / t0
	var ay: float = focus_uv_y * uv_scale_m / t0
	var cx := floorf(ax)
	var cy := floorf(ay)
	var wrap := 524288.0 # same as ZOOM_WRAP in the shader
	var extent := 1.0
	if mesh:
		extent = mesh.get_aabb().get_longest_axis_size() * maxf(absf(me.basis.x.length()), 1.0)
	_material.set_shader_parameter("zoom_anchor", Vector4(fposmod(cx, wrap), fposmod(cy, wrap), ax - cx, ay - cy))
	_material.set_shader_parameter("zoom_focus_view", focus_view)
	_material.set_shader_parameter("zoom_row_s", row_s)
	_material.set_shader_parameter("zoom_row_t", row_t)
	_material.set_shader_parameter("zoom_focus_normal", nrm_view)
	_material.set_shader_parameter("zoom_t_sign", t_sign)
	_material.set_shader_parameter("zoom_vertex_noise", 6.0e-8 * (focus_view.length() + extent))


## How to reach a pixel size [param f] (meters per screen pixel on the surface): returns the camera distance and field
## of view in degrees. The camera dollies in until [param min_distance], then the lens narrows (a telephoto), because very
## small distances are limited by 32-bit positions, depth precision and the near plane, while a long lens is not.
static func plan_zoom(f: float, viewport_height_px: float, base_fov_deg := 40.0, min_distance := 0.05, max_distance := 1.5) -> Vector2:
	var half := tan(deg_to_rad(base_fov_deg * 0.5))
	var d := f * viewport_height_px / (2.0 * half)
	d = clampf(d, min_distance, max_distance)
	# f = 2 d tan(fov/2) / H  ->  tan(fov/2) = f H / (2 d)
	var t := f * viewport_height_px / (2.0 * d)
	return Vector2(d, rad_to_deg(2.0 * atan(t)))
