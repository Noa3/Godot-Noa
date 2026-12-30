@tool
class_name PuppeteerNotes
extends RefCounted
## Pinned notes on a figure: a person points at a place on the figure while its sliders are in a certain pose and says what
## should change ("the left eyelid sticks out when she looks down"). A note keeps the place (in figure units, and the layer
## under it), the pose (every slider that is not at its default) and, if a motion was paused, which one and when. Notes
## live in the figure document under "notes" (so they are undoable and saved with the figure) and are left out when the figure
## is imported, so an exported game does not carry them. [method brief] turns the open notes into a text for an artist or a
## helper. Editor code: it is not part of an exported game.

static func _list(doc: Dictionary) -> Array:
	if not doc.has("notes") or not (doc["notes"] is Array):
		doc["notes"] = []
	return doc["notes"]


static func find(doc: Dictionary, id: String) -> Dictionary:
	for n: Dictionary in doc.get("notes", []):
		if String(n["id"]) == id:
			return n
	return {}


## Makes a note and returns its id ("" if the point is not finite). [param pose] is {slider id: value}: only the sliders that
## differ from their defaults are kept. [param motion] is {} or {id, time}.
static func add_note(doc: Dictionary, text: String, point: Vector2, node_id: String, pose: Dictionary, motion := {}) -> String:
	if not point.is_finite():
		return ""
	var list := _list(doc)
	var n := list.size() + 1
	var id := "note_%d" % n
	while not find(doc, id).is_empty():
		n += 1
		id = "note_%d" % n
	var kept := {}
	for p: Dictionary in doc.get("parameters", []):
		var pid := String(p["id"])
		if pose.has(pid) and absf(float(pose[pid]) - float(p["default"])) > 0.001 * maxf(1.0, float(p["max"]) - float(p["min"])):
			kept[pid] = snappedf(float(pose[pid]), 0.0001)
	var note := {"id": id, "text": text, "point": [snappedf(point.x, 0.01), snappedf(point.y, 0.01)], "node": node_id, "pose": kept, "done": false}
	if not motion.is_empty() and not String(motion.get("id", "")).is_empty():
		note["motion"] = {"id": String(motion["id"]), "time": snappedf(float(motion.get("time", 0.0)), 0.001)}
	list.append(note)
	return id


static func set_text(doc: Dictionary, id: String, text: String) -> bool:
	var n := find(doc, id)
	if n.is_empty() or String(n["text"]) == text:
		return false
	n["text"] = text
	return true


static func set_done(doc: Dictionary, id: String, done: bool) -> bool:
	var n := find(doc, id)
	if n.is_empty() or bool(n.get("done", false)) == done:
		return false
	n["done"] = done
	return true


## Lets a note cover a stretch of its motion: [param until] is the end time in seconds (the note's own motion time is the start). A time at or
## before the start takes the end away (the note is one moment again). Only a note that has a motion can have an end.
static func set_until(doc: Dictionary, id: String, until: float) -> bool:
	var n := find(doc, id)
	if n.is_empty() or not n.has("motion") or not is_finite(until):
		return false
	var m: Dictionary = n["motion"]
	var start := float(m["time"])
	if until <= start + 0.001:
		return m.erase("until")
	var value := snappedf(until, 0.001)
	if m.has("until") and is_equal_approx(float(m["until"]), value):
		return false
	m["until"] = value
	return true


## Makes the note point in a direction: [param to] is the figure place the arrow ends at (it starts at the note's place). Vector2.INF
## takes the arrow away. An arrow of no length is refused.
static func set_arrow(doc: Dictionary, id: String, to: Vector2) -> bool:
	var n := find(doc, id)
	if n.is_empty():
		return false
	if to == Vector2.INF:
		return n.erase("arrow")
	if not to.is_finite() or to.distance_to(Vector2(float(n["point"][0]), float(n["point"][1]))) < 1.0:
		return false
	var value := [snappedf(to.x, 0.01), snappedf(to.y, 0.01)]
	if n.has("arrow") and is_equal_approx(float(n["arrow"][0]), value[0]) and is_equal_approx(float(n["arrow"][1]), value[1]):
		return false
	n["arrow"] = value
	return true


static func move_note(doc: Dictionary, id: String, point: Vector2, node_id: String) -> bool:
	var n := find(doc, id)
	if n.is_empty() or not point.is_finite():
		return false
	n["point"] = [snappedf(point.x, 0.01), snappedf(point.y, 0.01)]
	n["node"] = node_id
	return true


static func remove_note(doc: Dictionary, id: String) -> bool:
	var list := _list(doc)
	for i in list.size():
		if String(list[i]["id"]) == id:
			list.remove_at(i)
			return true
	return false


## The pose of a note as slider values for every slider of the figure (the ones the note does not name are at their defaults).
static func full_pose(doc: Dictionary, note: Dictionary) -> Dictionary:
	var out := {}
	for p: Dictionary in doc.get("parameters", []):
		var pid := String(p["id"])
		out[pid] = float((note["pose"] as Dictionary).get(pid, p["default"]))
	return out


static func number_of(doc: Dictionary, id: String) -> int:
	var list: Array = doc.get("notes", [])
	for i in list.size():
		if String(list[i]["id"]) == id:
			return i + 1
	return 0


## The notes that are marked done, as text lines for a revision request: the result they asked for is there now, so it must stay as it is.
## Empty when no note is done.
static func fixed_lines(doc: Dictionary) -> PackedStringArray:
	var lines := PackedStringArray()
	for n: Dictionary in doc.get("notes", []):
		if bool(n.get("done", false)):
			var first := String(n["text"]).strip_edges().split("\n")[0]
			lines.append("- Note %d: %s" % [number_of(doc, String(n["id"])), first if first != "" else "(no text)"])
	if lines.is_empty():
		return lines
	lines.insert(0, "")
	lines.insert(0, "These earlier notes were checked against your last result and are fixed. Keep that result as it is; do not undo it while you work on the open notes.")
	lines.insert(0, "")
	lines.insert(0, "## Notes that are fixed")
	return lines


## A text for whoever works on the figure: the open notes (or all) in order, each with its place, the layer under it and the pose.
## Written in English; the note texts are the person's own words and are copied unchanged.
static func brief(doc: Dictionary, figure_name: String, open_only := true, picture_names := {}) -> String:
	var lines := PackedStringArray()
	lines.append("# Notes on %s" % figure_name)
	lines.append("")
	lines.append("Each note was pinned on the figure while its sliders were in the pose given. Place is in figure units (x right, y down, the figure's own origin). \"Layer\" is the layer drawn under the pin.")
	lines.append("")
	var count := 0
	for n: Dictionary in doc.get("notes", []):
		if open_only and bool(n.get("done", false)):
			continue
		count += 1
		lines.append("## %d. %s" % [number_of(doc, String(n["id"])), "(done)" if bool(n.get("done", false)) else "open"])
		lines.append("")
		lines.append(String(n["text"]) if not String(n["text"]).strip_edges().is_empty() else "(no text)")
		lines.append("")
		lines.append("- Place: (%s, %s)%s" % [String.num(float(n["point"][0]), 1), String.num(float(n["point"][1]), 1),
				", layer `%s`" % n["node"] if not String(n["node"]).is_empty() else ""])
		var pose := PackedStringArray()
		for pid: String in n["pose"]:
			pose.append("%s = %s" % [pid, String.num(float(n["pose"][pid]), 3)])
		lines.append("- Pose: %s" % (", ".join(pose) if not pose.is_empty() else "all sliders at their defaults"))
		if n.has("motion"):
			if n["motion"].has("until"):
				lines.append("- Motion: `%s` from %s s to %s s" % [n["motion"]["id"], String.num(float(n["motion"]["time"]), 2), String.num(float(n["motion"]["until"]), 2)])
			else:
				lines.append("- Motion: `%s` paused at %s s" % [n["motion"]["id"], String.num(float(n["motion"]["time"]), 2)])
		if n.has("arrow"):
			var d := Vector2(float(n["arrow"][0]) - float(n["point"][0]), float(n["arrow"][1]) - float(n["point"][1]))
			lines.append("- Direction: the arrow ends at (%s, %s), that is %s units %s and %s units %s of the place: move or bend it that way" % [
					String.num(float(n["arrow"][0]), 1), String.num(float(n["arrow"][1]), 1), String.num(absf(d.x), 1), "right" if d.x >= 0.0 else "left",
					String.num(absf(d.y), 1), "down" if d.y >= 0.0 else "up"])
		if picture_names.has(String(n["id"])):
			lines.append("- Picture: %s" % picture_names[String(n["id"])])
		lines.append("")
	if count == 0:
		lines.append("There are no %snotes." % ("open " if open_only else ""))
	return "\n".join(lines) + "\n"
