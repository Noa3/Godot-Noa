@tool
class_name PuppeteerRigCheck
extends RefCounted
## "Check deformation": poses a figure into its stress poses (every slider at its ends, sliders that move the same layer together,
## the corners of the head angles) and into the frames of its motions, and measures what happens to every mesh: triangles that turn
## inside out, that are stretched or crushed, how far a vertex travels and how much it jitters. The result is a report with plain
## findings ("lock_l turns 12 triangles inside out at head_angle_x=30"), for the person at the Studio and for an AI agent that
## builds figures (it reads the text and fixes the rig).
##
## The idea and the kinds of measurement follow the quality report of the MIT-licensed mesh-avatar-studio by Yuki Shindo (see
## THIRD_PARTY_NOTICES.md); the code is written for Puppeteer's own figures.
##
## Editor code: it is not part of an exported game.

## Limits used for the findings. Pass a dictionary with some of these keys as [code]options["limits"][/code] to change them.
const DEFAULT_LIMITS := {
	"flipped_error": 1, # this many triangles turned inside out in one pose is an error (0 would also flag a single sliver)
	"stretch_warn": 3.0, # a triangle drawn 3 times longer in its longest direction than it was drawn
	"stretch_error": 8.0,
	"area_warn": 0.1, # a triangle crushed to a tenth of its area while most of its layer is not (a whole layer squashed is intended)
	"flat_ratio": 0.05, # a triangle squashed to this fraction of its area, either way round, is folded flat (a shut eye), not turned inside out
	"collapse_ratio": 0.02, # below this a triangle counts as folded flat on purpose (an eyelid shutting), not as a fault
	"displacement_warn": 0.6, # a vertex that travels more than this fraction of the figure's height
	"jitter_warn": 0.015, # a vertex whose second difference over one frame exceeds this fraction of the figure's height
	"cover_warn": 0.15, # an eye (or iris) of which this fraction is hidden by hair drawn in front of it
	"cover_error": 0.35,
}

const _EPS_AREA := 1e-4

var _rt: PuppeteerRuntime
var _meshes: Array = [] # {id, indices: PackedInt32Array, rest: PackedVector2Array, stats}
var _params: Array = []
var _limits := {}
var _figure_size := 1.0
var _pose_count := 0
var _findings: Array = []
var _stats := {}
var _eyes: Array = [] # {id, indices, hair: [mesh ids drawn in front]}


## Checks the figure of [param data]. A temporary figure is made under [param host] (a node in the scene tree) and freed again.
## Options: [code]quick[/code] (only every slider's ends, no pairs and no motions), [code]max_poses[/code] (default 400),
## [code]motions[/code] (default true), [code]limits[/code] (see [constant DEFAULT_LIMITS]).
static func check_data(data: PuppeteerFigureData, host: Node, options := {}) -> Dictionary:
	var figure := PuppeteerFigure.new()
	figure.auto_blink = false
	figure.auto_breath = false
	figure.look_at_mouse = false
	figure.data = data
	figure.set_process(false)
	host.add_child(figure)
	var report := PuppeteerRigCheck.new()._run(figure, data.document, options)
	host.remove_child(figure)
	figure.free()
	return report


## Loads a .puppet file and checks it ([method check_data]).
static func check_file(path: String, host: Node, options := {}) -> Dictionary:
	var errors := []
	var data := PuppeteerFigureData.from_file(path, errors, false)
	if data == null:
		return {"ok": false, "errors": 1, "warnings": 0, "poses": 0, "meshes": {}, "motions": {}, "figure_height": 0.0,
				"findings": [{"severity": "error", "mesh": "", "kind": "load", "pose": {}, "value": 0.0, "message": "Cannot load %s: %s" % [path, str(errors)]}]}
	return check_data(data, host, options)


func _run(figure: PuppeteerFigure, doc: Dictionary, options: Dictionary) -> Dictionary:
	_limits = DEFAULT_LIMITS.duplicate()
	_limits.merge(options.get("limits", {}), true)
	_rt = figure.get_backend() as PuppeteerRuntime
	if _rt == null:
		return {"ok": false, "errors": 1, "warnings": 0, "poses": 0, "meshes": {}, "motions": {}, "figure_height": 0.0,
				"findings": [{"severity": "error", "mesh": "", "kind": "load", "pose": {}, "value": 0.0,
						"message": "The figure has errors and was not built: %s" % figure.get_error_text()}]}
	_rt.set_physics_enabled(false)
	_params = _rt.get_parameters()
	var quick := bool(options.get("quick", false))
	var max_poses := int(options.get("max_poses", 400))
	_rest_pose()
	var rect := _rt.get_rect()
	_figure_size = maxf(1.0, rect.size.y)
	_collect_meshes(doc)
	var poses := _stress_poses(doc, quick, max_poses)
	for pose: Dictionary in poses:
		_apply_pose(pose)
		_measure_pose(pose, "")
		_measure_eyes(pose, "")
	_pose_count = poses.size()
	var motions := {}
	if bool(options.get("motions", true)) and not quick:
		motions = _check_motions()
	_rest_pose()
	return _report(motions)


# ---------------------------------------------------------------------------------------------------------------
# Poses

func _rest_pose() -> void:
	_rt.stop_motion()
	for p: PuppeteerParameter in _params:
		_rt.set_parameter(p.id, p.default_value)
	_rt.advance(0.0)


func _apply_pose(pose: Dictionary) -> void:
	for p: PuppeteerParameter in _params:
		_rt.set_parameter(p.id, float(pose.get(p.id, p.default_value)))
	_rt.advance(0.0)


## The values a slider is tried at: its two ends (for a slider that wraps around, four points of the circle).
func _extremes(p: PuppeteerParameter) -> Array:
	if p.repeat:
		var r := p.max_value - p.min_value
		return [p.min_value, p.min_value + r * 0.25, p.min_value + r * 0.5, p.min_value + r * 0.75]
	var out := []
	for v in [p.min_value, p.max_value]:
		if not is_equal_approx(v, p.default_value):
			out.append(v)
	return out


func _stress_poses(doc: Dictionary, quick: bool, max_poses: int) -> Array:
	var poses: Array = [{}]
	var seen := {"": true}
	var by_id := {}
	for p: PuppeteerParameter in _params:
		by_id[p.id] = p
	for p: PuppeteerParameter in _params:
		for v: float in _extremes(p):
			_add_pose(poses, seen, {p.id: v})
	if quick:
		return poses.slice(0, max_poses)
	# Sliders that move the same layer together: every combination of their ends.
	var groups := {} # node id -> parameter ids
	for b: Dictionary in doc.get("bindings", []):
		var node := String(b.get("node", ""))
		for pid in b.get("params", []):
			if by_id.has(pid):
				var arr: Array = groups.get(node, [])
				if not arr.has(pid):
					arr.append(pid)
				groups[node] = arr
	var pairs := {}
	for node: String in groups:
		var ids: Array = groups[node]
		for i in ids.size():
			for j in range(i + 1, ids.size()):
				var key := "%s|%s" % [ids[i], ids[j]]
				if pairs.has(key):
					continue
				pairs[key] = true
				var pa: PuppeteerParameter = by_id[ids[i]]
				var pb: PuppeteerParameter = by_id[ids[j]]
				for va: float in _extremes(pa):
					for vb: float in _extremes(pb):
						_add_pose(poses, seen, {pa.id: va, pb.id: vb})
	# The head angles together: all corners.
	var std: Dictionary = doc.get("standard", {})
	var head: Array = []
	for name in ["angle_x", "angle_y", "angle_z"]:
		if std.has(name) and by_id.has(std[name]):
			head.append(by_id[std[name]])
	if head.size() >= 2:
		var corners := [{}]
		for p: PuppeteerParameter in head:
			var next := []
			for c: Dictionary in corners:
				for v in [p.min_value, p.max_value]:
					var d := c.duplicate()
					d[p.id] = v
					next.append(d)
			corners = next
		for c: Dictionary in corners:
			_add_pose(poses, seen, c)
	return poses.slice(0, max_poses)


func _add_pose(poses: Array, seen: Dictionary, pose: Dictionary) -> void:
	var key := _pose_text(pose)
	if seen.has(key):
		return
	seen[key] = true
	poses.append(pose)


static func _pose_text(pose: Dictionary) -> String:
	var parts := []
	var keys := pose.keys()
	keys.sort()
	for k in keys:
		parts.append("%s=%s" % [k, String.num(float(pose[k]), 2)])
	return ", ".join(parts)


# ---------------------------------------------------------------------------------------------------------------
# Measuring

func _collect_meshes(doc: Dictionary) -> void:
	_meshes.clear()
	_stats.clear()
	_findings.clear()
	_eyes.clear()
	var order: Array = doc.get("nodes", [])
	for ni in order.size():
		var en: Dictionary = order[ni]
		if not ["eye_l", "eye_r", "eye", "iris"].has(PuppeteerPresets.role_of(en)):
			continue
		var hair := []
		for oi in range(ni + 1, order.size()):
			if String(PuppeteerPresets.role_of(order[oi])).begins_with("hair_"):
				hair.append(String(order[oi]["id"]))
		var eidx := PackedInt32Array()
		for i in en.get("indices", []):
			eidx.append(int(i))
		if not hair.is_empty() and eidx.size() >= 3:
			_eyes.append({"id": String(en["id"]), "indices": eidx, "hair": hair})
	for n: Dictionary in doc.get("nodes", []):
		if String(n.get("type", "")) != "mesh":
			continue
		var id := String(n["id"])
		# The reference is the picture as it was drawn (the file's vertices), not the figure at its default pose: a layer the rig keeps
		# squashed at rest (a shut mouth) must not count as stretched when it opens.
		var rest := PackedVector2Array()
		var flat: Array = n.get("vertices", [])
		for i in range(0, flat.size() - 1, 2):
			rest.append(Vector2(float(flat[i]), float(flat[i + 1])))
		var idx := PackedInt32Array()
		for i in n.get("indices", []):
			idx.append(int(i))
		if rest.is_empty() or idx.size() < 3 or rest.size() != _rt.get_mesh_vertices(id).size():
			continue
		_meshes.append({"id": id, "indices": idx, "rest": rest})
		_stats[id] = {"covered": 0.0, "covered_by": "", "triangles": idx.size() / 3, "flipped": 0, "collapsed": 0, "stretch_max": 1.0, "area_min": 1.0,
				"displacement_max": 0.0, "jitter_max": 0.0, "worst": {}}


## Measures every mesh in the pose that is posed now. [param tag] is "" for stress poses or "motion <id> t=..." for a frame.
func _measure_pose(pose: Dictionary, tag: String) -> void:
	var label := tag if tag != "" else (_pose_text(pose) if not pose.is_empty() else "rest")
	for m: Dictionary in _meshes:
		var id: String = m["id"]
		var cur := _rt.get_mesh_vertices(id)
		var rest: PackedVector2Array = m["rest"]
		if cur.size() != rest.size():
			continue
		var s: Dictionary = _stats[id]
		var idx: PackedInt32Array = m["indices"]
		var flipped := 0
		var collapsed := 0
		var stretch := 1.0
		var area_min := 1.0
		var dets := PackedFloat32Array()
		var tri_count := idx.size() / 3
		for t in tri_count:
			var a := idx[t * 3]
			var b := idx[t * 3 + 1]
			var c := idx[t * 3 + 2]
			var e1 := rest[b] - rest[a]
			var e2 := rest[c] - rest[a]
			var det0 := e1.x * e2.y - e1.y * e2.x
			if absf(det0) < _EPS_AREA * 2.0:
				continue # a sliver in the drawing itself
			var d1 := cur[b] - cur[a]
			var d2 := cur[c] - cur[a]
			# The map M that takes the rest edges to the drawn edges, M = [d1 d2] * [e1 e2]^-1.
			var inv := 1.0 / det0
			var ma := (d1.x * e2.y - d2.x * e1.y) * inv
			var mb := (d2.x * e1.x - d1.x * e2.x) * inv
			var mc := (d1.y * e2.y - d2.y * e1.y) * inv
			var md := (d2.y * e1.x - d1.y * e2.x) * inv
			var det := ma * md - mb * mc
			if det < -float(_limits["flat_ratio"]):
				flipped += 1
				continue
			if det < float(_limits["collapse_ratio"]):
				collapsed += 1
				continue
			dets.append(det)
			area_min = minf(area_min, det)
			var q := sqrt(((ma + md) * 0.5) ** 2 + ((mc - mb) * 0.5) ** 2)
			var r := sqrt(((ma - md) * 0.5) ** 2 + ((mc + mb) * 0.5) ** 2)
			# Only the largest singular value counts as stretch: a whole layer squashed to a line (an eye shutting) is intended.
			stretch = maxf(stretch, q + r)
		# A crush counts only when it is local: most of the layer is not squashed with it.
		if area_min <= float(_limits["area_warn"]) and not dets.is_empty():
			var sorted := Array(dets)
			sorted.sort()
			if float(sorted[sorted.size() / 2]) < 0.5:
				area_min = 1.0
		var displacement := 0.0
		for i in cur.size():
			displacement = maxf(displacement, cur[i].distance_to(rest[i]))
		s["displacement_max"] = maxf(s["displacement_max"], displacement)
		s["collapsed"] = maxi(s["collapsed"], collapsed)
		if flipped > s["flipped"]:
			s["flipped"] = flipped
			s["worst_flip"] = {"pose": pose, "label": label}
		if stretch > s["stretch_max"]:
			s["stretch_max"] = stretch
			s["worst_stretch"] = {"pose": pose, "label": label}
		if area_min < s["area_min"]:
			s["area_min"] = area_min
			s["worst_area"] = {"pose": pose, "label": label}
		if displacement >= s["displacement_max"]:
			s["worst_displacement"] = {"pose": pose, "label": label}


## How much of each eye is hidden by hair that is drawn in front of it in the pose that is posed now.
func _measure_eyes(pose: Dictionary, tag: String) -> void:
	var label := tag if tag != "" else (_pose_text(pose) if not pose.is_empty() else "rest")
	for e: Dictionary in _eyes:
		var ev := _rt.get_mesh_vertices(e["id"])
		var eidx: PackedInt32Array = e["indices"]
		if ev.is_empty():
			continue
		var box := Rect2(ev[0], Vector2.ZERO)
		for p in ev:
			box = box.expand(p)
		var centers := PackedVector2Array()
		for t in range(0, eidx.size() - 2, 3):
			centers.append((ev[eidx[t]] + ev[eidx[t + 1]] + ev[eidx[t + 2]]) / 3.0)
		var hidden := {}
		for hid: String in e["hair"]:
			var hv := _rt.get_mesh_vertices(hid)
			if hv.is_empty():
				continue
			var hbox := Rect2(hv[0], Vector2.ZERO)
			for p in hv:
				hbox = hbox.expand(p)
			if not hbox.intersects(box):
				continue
			var hidx: PackedInt32Array = _mesh_indices(hid)
			for ci in centers.size():
				if hidden.has(ci):
					continue
				var c := centers[ci]
				for t in range(0, hidx.size() - 2, 3):
					var a := hv[hidx[t]]
					var b := hv[hidx[t + 1]]
					var d := hv[hidx[t + 2]]
					if c.x < minf(a.x, minf(b.x, d.x)) or c.x > maxf(a.x, maxf(b.x, d.x)) or c.y < minf(a.y, minf(b.y, d.y)) or c.y > maxf(a.y, maxf(b.y, d.y)):
						continue
					if Geometry2D.point_is_inside_triangle(c, a, b, d):
						hidden[ci] = hid
						break
		var fraction := float(hidden.size()) / float(maxi(centers.size(), 1))
		var s: Dictionary = _stats[e["id"]]
		if fraction > s["covered"]:
			s["covered"] = fraction
			s["covered_by"] = hidden.values()[0] if not hidden.is_empty() else ""
			s["worst_cover"] = {"pose": pose, "label": label}


func _mesh_indices(id: String) -> PackedInt32Array:
	for m: Dictionary in _meshes:
		if m["id"] == id:
			return m["indices"]
	return PackedInt32Array()


func _check_motions() -> Dictionary:
	var out := {}
	for id: String in _rt.get_motions():
		_rest_pose()
		var duration := _rt.play_motion(id, false)
		if duration <= 0.0:
			continue
		var frames := mini(int(ceil(minf(duration, 12.0) * 60.0)), 720)
		var prev2 := {}
		var prev1 := {}
		var speed_max := 0.0
		var jitter_max := 0.0
		for f in frames:
			_rt.advance(1.0 / 60.0)
			var t := float(f + 1) / 60.0
			if f % 5 == 4:
				_measure_pose({}, "motion %s t=%s" % [id, String.num(t, 2)])
				_measure_eyes({}, "motion %s t=%s" % [id, String.num(t, 2)])
			for m: Dictionary in _meshes:
				var mid: String = m["id"]
				var cur := _rt.get_mesh_vertices(mid).duplicate()
				if prev1.has(mid) and prev1[mid].size() == cur.size():
					var p1: PackedVector2Array = prev1[mid]
					for i in cur.size():
						speed_max = maxf(speed_max, cur[i].distance_to(p1[i]))
					if prev2.has(mid):
						var p2: PackedVector2Array = prev2[mid]
						var worst := 0.0
						for i in cur.size():
							worst = maxf(worst, (cur[i] - p1[i] * 2.0 + p2[i]).length())
						jitter_max = maxf(jitter_max, worst)
						var s: Dictionary = _stats[mid]
						if worst > s["jitter_max"]:
							s["jitter_max"] = worst
							s["worst_jitter"] = {"pose": {}, "label": "motion %s t=%s" % [id, String.num(t, 2)]}
				prev2[mid] = prev1.get(mid, cur)
				prev1[mid] = cur
		out[id] = {"duration": duration, "frames": frames, "speed_max": speed_max, "jitter_max": jitter_max}
	_rt.stop_motion()
	return out


# ---------------------------------------------------------------------------------------------------------------
# The report

func _finding(severity: String, mesh: String, kind: String, where: Dictionary, value: float, message: String) -> void:
	_findings.append({"severity": severity, "mesh": mesh, "kind": kind, "pose": where.get("pose", {}), "label": where.get("label", ""),
			"value": value, "message": message})


func _report(motions: Dictionary) -> Dictionary:
	var errors := 0
	var warnings := 0
	var meshes := {}
	for m: Dictionary in _meshes:
		var id: String = m["id"]
		var s: Dictionary = _stats[id]
		if s["flipped"] >= int(_limits["flipped_error"]):
			_finding("error", id, "flipped", s["worst_flip"], s["flipped"],
					"%s: %d of %d triangles turn inside out at %s. Reduce the key shape offsets that cause it, or add rows to the mesh so the shape can follow." % [id, s["flipped"], s["triangles"], s["worst_flip"]["label"]])
		elif s["flipped"] > 0:
			_finding("warning", id, "flipped", s["worst_flip"], s["flipped"], "%s: %d triangle turns inside out at %s." % [id, s["flipped"], s["worst_flip"]["label"]])
		if s["stretch_max"] >= float(_limits["stretch_error"]):
			_finding("error", id, "stretch", s["worst_stretch"], s["stretch_max"],
					"%s: a triangle is stretched %.1f times at %s. A vertex is pulled far from its neighbors; check the key shape offsets of this layer and of the warps above it." % [id, s["stretch_max"], s["worst_stretch"]["label"]])
		elif s["stretch_max"] >= float(_limits["stretch_warn"]):
			_finding("warning", id, "stretch", s["worst_stretch"], s["stretch_max"], "%s: a triangle is stretched %.1f times at %s." % [id, s["stretch_max"], s["worst_stretch"]["label"]])
		if s["area_min"] <= float(_limits["area_warn"]):
			_finding("warning", id, "crushed", s["worst_area"], s["area_min"], "%s: a triangle is crushed to %.0f%% of its area at %s." % [id, s["area_min"] * 100.0, s["worst_area"]["label"]])
		if s["displacement_max"] >= float(_limits["displacement_warn"]) * _figure_size:
			_finding("warning", id, "displacement", s["worst_displacement"], s["displacement_max"],
					"%s: a vertex travels %.0f px (%.0f%% of the figure's height) at %s." % [id, s["displacement_max"], s["displacement_max"] / _figure_size * 100.0, s["worst_displacement"]["label"]])
		if s["jitter_max"] >= float(_limits["jitter_warn"]) * _figure_size:
			_finding("warning", id, "jitter", s["worst_jitter"], s["jitter_max"],
					"%s: a vertex jumps %.1f px against its own path in one frame during %s. The motion has a kink or two key shapes fight." % [id, s["jitter_max"], s["worst_jitter"]["label"]])
		if s["covered"] >= float(_limits["cover_error"]):
			_finding("error", id, "covered", s["worst_cover"], s["covered"], "%s: %.0f%% of it is hidden by %s at %s. Move or narrow that hair layer, or reduce how far the head turn slides the eyes and the hair." % [id, s["covered"] * 100.0, s["covered_by"], s["worst_cover"]["label"]])
		elif s["covered"] >= float(_limits["cover_warn"]):
			_finding("warning", id, "covered", s["worst_cover"], s["covered"], "%s: %.0f%% of it is hidden by %s at %s." % [id, s["covered"] * 100.0, s["covered_by"], s["worst_cover"]["label"]])
		var entry := {}
		for k: String in ["covered", "triangles", "flipped", "collapsed", "stretch_max", "area_min", "displacement_max", "jitter_max"]:
			entry[k] = s[k]
		meshes[id] = entry
	for f: Dictionary in _findings:
		if f["severity"] == "error":
			errors += 1
		else:
			warnings += 1
	return {"ok": errors == 0, "errors": errors, "warnings": warnings, "poses": _pose_count, "meshes": meshes, "motions": motions,
			"figure_height": _figure_size, "findings": _findings.duplicate(true)}


## The report as text, shortest useful form: one line for the verdict, then one line per finding.
static func describe(report: Dictionary) -> String:
	var lines := PackedStringArray()
	lines.append("Deformation check: %s (%d errors, %d warnings; %d poses, %d meshes, %d motions)" % [
			"OK" if report["ok"] else "PROBLEMS", report["errors"], report["warnings"], report["poses"], (report["meshes"] as Dictionary).size(), (report["motions"] as Dictionary).size()])
	for f: Dictionary in report["findings"]:
		lines.append("%s: %s" % [String(f["severity"]).to_upper(), f["message"]])
	return "\n".join(lines)
