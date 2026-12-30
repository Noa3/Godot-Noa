@tool
class_name PuppeteerCommission
extends RefCounted
## A commission: a task for an outside helper (a person's own AI agent, or any artist), written as a folder under
## "<project>/.puppeteer/commissions/<name>/":
##   BRIEF.md       what to do, in English, with the person's own description copied word for word
##   FORMAT.md      the figure format (a copy of the package's description)
##   validate.gd    `godot --headless -s validate.gd -- takes/take-1` runs the same strict check the Studio will run
##   input/         a copy of the figure (figure.puppet and its pictures), and notes.md when the task is a revision
##   takes/         the helper's results, one folder per try: takes/take-1/figure.puppet, pictures, report.md, and an empty READY file last
## The commissions folder has its own ".gitignore" and ".gdignore": it stays out of version control and out of GodotN's file scan,
## so nothing in it is imported, run or exported. Puppeteer never starts the helper; the person does that.
## Editor code: it is not part of an exported game.

const ROOT := "res://.puppeteer/commissions"
const KINDS := ["rig", "revise", "free"]
const MAX_DESCRIPTION := 8000


## The folder that holds all commissions of this project (absolute path), made with its ".gitignore" and ".gdignore".
static func ensure_root(root: String = ROOT) -> String:
	if DirAccess.make_dir_recursive_absolute(root) != OK and not DirAccess.dir_exists_absolute(root):
		return ""
	for name in [".gitignore", ".gdignore"]:
		var path := root.path_join(name)
		if not FileAccess.file_exists(path):
			var f := FileAccess.open(path, FileAccess.WRITE)
			if f == null:
				return ""
			f.store_string("*\n" if name == ".gitignore" else "")
			f.close()
	return root


## A folder name made from a title: letters, digits, "-" and "_"; "commission" if nothing is left.
static func folder_name(title: String) -> String:
	var out := ""
	for i in title.strip_edges().length():
		var c := title.strip_edges()[i]
		out += c if (c >= "a" and c <= "z") or (c >= "A" and c <= "Z") or (c >= "0" and c <= "9") or c == "_" or c == "-" else ("-" if c == " " else "")
	out = out.left(40).strip_edges()
	return out if not out.is_empty() else "commission"


## Writes a commission folder and returns {ok, error, dir}. [param kind] is "rig" (add the rig), "revise" (change the figure
## as the notes say) or "free" (whatever the description says). [param document] is the open figure (copied, never changed);
## [param notes_text] is the notes brief for "revise".
static func create(title: String, kind: String, description: String, document: PuppeteerDocument, notes_text := "", root: String = ROOT, pictures := {}) -> Dictionary:
	var out := {"ok": false, "error": "", "dir": ""}
	if not KINDS.has(kind):
		out["error"] = "Unknown kind of commission."
		return out
	if description.strip_edges().is_empty():
		out["error"] = "Describe what you want first."
		return out
	if description.length() > MAX_DESCRIPTION:
		out["error"] = "The description is longer than %d characters." % MAX_DESCRIPTION
		return out
	if document == null:
		out["error"] = "Open a figure first."
		return out
	if kind == "revise" and notes_text.strip_edges().is_empty():
		out["error"] = "There are no open notes to revise from."
		return out
	if ensure_root(root).is_empty():
		out["error"] = "Cannot write the folder %s." % root
		return out
	var base := folder_name(title)
	var name := base
	var n := 2
	while DirAccess.dir_exists_absolute(root.path_join(name)):
		name = "%s-%d" % [base, n]
		n += 1
	var dir := root.path_join(name)
	for sub in ["", "input", "takes"]:
		if DirAccess.make_dir_recursive_absolute(dir.path_join(sub)) != OK:
			out["error"] = "Cannot write the folder %s." % dir
			return out
	var copy := _plain_copy(document)
	if copy.save(dir.path_join("input").path_join("figure.puppet")) != OK:
		out["error"] = "Cannot write the figure copy."
		return out
	if kind == "revise":
		_write(dir.path_join("input").path_join("notes.md"), notes_text)
		write_pictures(dir, 0, document, pictures)
	_write(dir.path_join("BRIEF.md"), brief_text(kind, description, name))
	_write(dir.path_join("FORMAT.md"), FileAccess.get_file_as_string("res://addons/puppeteer/FORMAT.md"))
	_write(dir.path_join("validate.gd"), validate_script())
	out["ok"] = true
	out["dir"] = dir
	return out


## The notes of [param document] as the text for the helper, naming the picture of each note that has one in [param pictures]
## (note id -> Image) as written by [method write_pictures]. [param revision] 0 is the first commission.
static func notes_brief(document: PuppeteerDocument, figure_name: String, pictures := {}, revision := 0) -> String:
	var names := {}
	for id: String in pictures:
		names[id] = "`%s/note-%d.png`" % [picture_folder(revision), PuppeteerNotes.number_of(document.document, id)]
	return PuppeteerNotes.brief(document.document, figure_name, true, names)


## The folder for note pictures, relative to the commission: "input/pictures" or, for revision N, "input/pictures-rN".
static func picture_folder(revision: int) -> String:
	return "input/pictures" if revision <= 0 else "input/pictures-r%d" % revision


## Writes the pictures of notes (note id -> Image) as png files named by the note's number.
static func write_pictures(commission_dir: String, revision: int, document: PuppeteerDocument, pictures: Dictionary) -> void:
	if pictures.is_empty():
		return
	var dir := commission_dir.path_join(picture_folder(revision))
	DirAccess.make_dir_recursive_absolute(dir)
	for id: String in pictures:
		(pictures[id] as Image).save_png(dir.path_join("note-%d.png" % PuppeteerNotes.number_of(document.document, id)))


## The highest revision number in a commission folder (0 = none).
static func latest_revision(commission_dir: String) -> int:
	var best := 0
	var d := DirAccess.open(commission_dir)
	if d == null:
		return 0
	for f in d.get_files():
		if f.begins_with("revision-") and f.ends_with(".md") and f.substr(9, f.length() - 12).is_valid_int():
			best = maxi(best, f.substr(9, f.length() - 12).to_int())
	return best


## The number the next take of a commission should get.
static func next_take_number(commission_dir: String) -> int:
	var best := 0
	for t: Dictionary in list_takes(commission_dir):
		best = maxi(best, String(t["name"]).substr(5).to_int())
	return best + 1


## A second (third, ...) request in the same commission, from the open notes: writes `revision-N.md`, a fresh copy of the figure as
## it is now (`input/figure-rN.puppet`, which includes any earlier take the person accepted) and the pictures of the notes. The
## helper writes its answer as the next take. [param extra_text] is optional and copied word for word.
## Returns {ok, error, number, file}.
static func add_revision(commission_dir: String, document: PuppeteerDocument, extra_text := "", pictures := {}, figure_name := "the figure") -> Dictionary:
	var out := {"ok": false, "error": "", "number": 0, "file": ""}
	if document == null:
		out["error"] = "Open a figure first."
		return out
	if not FileAccess.file_exists(commission_dir.path_join("BRIEF.md")):
		out["error"] = "This is not a commission folder."
		return out
	if extra_text.length() > MAX_DESCRIPTION:
		out["error"] = "The text is longer than %d characters." % MAX_DESCRIPTION
		return out
	var n := latest_revision(commission_dir) + 1
	var notes := notes_brief(document, figure_name, pictures, n)
	if not (document.document.get("notes", []) as Array).any(func(x: Dictionary) -> bool: return not bool(x.get("done", false))):
		out["error"] = "There are no open notes to revise from."
		return out
	var copy := _plain_copy(document)
	if copy.save(commission_dir.path_join("input").path_join("figure-r%d.puppet" % n)) != OK:
		out["error"] = "Cannot write the figure copy."
		return out
	write_pictures(commission_dir, n, document, pictures)
	var lines := PackedStringArray([
		"# Revision request %d" % n,
		"",
		"This is a newer request in the same commission. It replaces the task in `BRIEF.md`; all the rules there still apply.",
		"",
		"- Start from `input/figure-r%d.puppet` (the figure as the person has it now, with any result of yours that they accepted)." % n,
		"- Change what the notes below ask for, and keep everything else as it is.",
		"- Write your result into `takes/take-%d/` (the next free number when this file was written; if that folder exists, use the next one) and put `READY` last." % next_take_number(commission_dir),
		"",
	])
	if not extra_text.strip_edges().is_empty():
		var fence := "```"
		while extra_text.contains(fence):
			fence += "`"
		lines.append_array(["## In the person's own words", "", fence, extra_text.strip_edges(), fence, ""])
	lines.append(notes)
	lines.append_array(PuppeteerNotes.fixed_lines(document.document))
	_write(commission_dir.path_join("revision-%d.md" % n), "\n".join(lines))
	out["ok"] = true
	out["number"] = n
	out["file"] = commission_dir.path_join("revision-%d.md" % n)
	return out


## The sentence to give to the agent for a commission (it names the newest revision, if there is one).
static func instruction_text(commission_dir: String) -> String:
	var n := latest_revision(commission_dir)
	if n > 0:
		return "Read BRIEF.md and then revision-%d.md in this folder completely and do what revision-%d.md says. Work only inside this folder." % [n, n]
	return "Read BRIEF.md in this folder completely and do what it says. Work only inside this folder."


## A copy of the figure for the helper: no source paths (the Studio keeps those itself), no pinned notes (they are in notes.md).
static func _plain_copy(document: PuppeteerDocument) -> PuppeteerDocument:
	var doc := document.document.duplicate(true)
	doc.erase("source")
	doc.erase("notes")
	for n: Dictionary in doc.get("nodes", []):
		n.erase("source")
	var images: Array[Image] = []
	for img in document.images:
		images.append(img.duplicate())
	return PuppeteerDocument.from_parts(doc, images, "")


static func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f != null:
		f.store_string(text)
		f.close()


## The task text for the helper (English). The person's description is copied word for word inside a fenced block.
static func brief_text(kind: String, description: String, name: String) -> String:
	var task: String = {
		"rig": "Add a rig to the figure in `input/`: sliders (parameters) and key shapes, lattices or curves where they help, so the figure can move like a Live2D style character. Keep the pictures and the layers as they are.",
		"revise": "Change the figure in `input/` as the notes in `input/notes.md` ask. Each note names a place, the layer under it and the pose of the sliders in which the problem shows. Change only what the notes ask for.",
		"free": "Do what the request below asks, starting from the figure in `input/`.",
	}[kind]
	var fence := "```"
	while description.contains(fence):
		fence += "`"
	var lines := PackedStringArray([
		"# Commission: %s" % name,
		"",
		"You are asked to change a 2D figure of the Puppeteer format (a layered character that moves with sliders). Read this file completely first.",
		"",
		"## The request (the person's own words)",
		"",
		fence,
		description.strip_edges(),
		fence,
		"",
		"## The task",
		"",
		task,
		"",
		"## Rules",
		"",
		"- Work only inside this folder. Do not read, write or run anything outside it.",
		"- Never change `input/`. Write your result into a new folder `takes/take-N/` (N = 1, 2, 3, ...; the next number each time).",
		"- A take contains: `figure.puppet` (the figure, JSON, see `FORMAT.md`), the picture files it lists under \"textures\" (png, jpg or webp, plain file names), optionally `report.md` (what you did and what you were unsure about), and, as the very last step, an empty file named `READY`.",
		"- A take holds data only: no scripts, no folders, no links, no paths, no `res://` or `user://` text, no URLs. Anything else is rejected.",
		"- Limits: pictures up to 8192 pixels a side, files up to 16 MB, at most 64 files, at most 4000 nodes and 512 parameters.",
		"- If this folder holds files `revision-N.md`, the one with the highest N is your current task: it replaces the task above, and `input/figure-rN.puppet` replaces `input/figure.puppet` as the figure to start from. Everything else here still applies.",
		"- Keep ids stable: do not rename layers (nodes) or sliders that already exist, so the person can compare the results.",
		"- Check your take before you say you are done: `godot --headless -s validate.gd -- takes/take-N` (run it from this folder; it prints OK or the problems).",
		"- Do not put keys, passwords or personal data in any file here.",
		"",
		"## About the format",
		"",
		"`FORMAT.md` describes every field. Sliders have an id, a range and a default. A key shape (binding) says how a layer, lattice or curve changes at certain slider values. Presets in the Studio use these ids: ParamAngleX/Y/Z (head), ParamEyeLOpen/ParamEyeROpen, ParamEyeBallX/Y, ParamMouthOpenY, ParamBreath. The character's own left side is at +x on the screen.",
		"",
	])
	return "\n".join(lines)


## The small script in each commission folder: it runs the same check as the Studio, through the figure package.
static func validate_script() -> String:
	return """extends SceneTree
## Checks a take: godot --headless -s validate.gd -- takes/take-1
## It runs the strict check of the Puppeteer package (the same the Studio runs before it shows a take) and prints OK or the problems.

func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.is_empty():
		print("Usage: godot --headless -s validate.gd -- takes/take-N")
		quit(2)
		return
	var checker: GDScript = load("res://addons/puppeteer/editor/take_check.gd")
	if checker == null:
		print("The Puppeteer package is not installed in this project (res://addons/puppeteer).")
		quit(2)
		return
	var dir := ProjectSettings.globalize_path(args[0]) if args[0].begins_with("res://") else args[0]
	var result: Dictionary = checker.check_take(dir)
	for e in result["errors"]:
		print("PROBLEM: ", e)
	for w in result["warnings"]:
		print("NOTE: ", w)
	print("OK" if result["ok"] else "NOT OK")
	quit(0 if result["ok"] else 1)
"""


## The takes in a commission folder, oldest first: [{name, dir, ready, rejected}].
static func list_takes(commission_dir: String) -> Array:
	var out := []
	var takes_dir := commission_dir.path_join("takes")
	var d := DirAccess.open(takes_dir)
	if d == null:
		return out
	var names := []
	for n in d.get_directories():
		if n.begins_with("take-") and n.substr(5).is_valid_int():
			names.append(n)
	names.sort_custom(func(a: String, b: String) -> bool: return a.substr(5).to_int() < b.substr(5).to_int())
	for n: String in names:
		var dir := takes_dir.path_join(n)
		out.append({"name": n, "dir": dir, "ready": FileAccess.file_exists(dir.path_join(PuppeteerTakeCheck.READY_FILE)),
				"rejected": FileAccess.file_exists(dir.path_join(PuppeteerTakeCheck.REJECTED_FILE))})
	return out


## The commission folders of this project: [{name, dir}], newest first.
static func list_commissions(root: String = ROOT) -> Array:
	var out := []
	var d := DirAccess.open(root)
	if d == null:
		return out
	var names := Array(d.get_directories())
	names.sort_custom(func(a: String, b: String) -> bool: return FileAccess.get_modified_time(root.path_join(a)) > FileAccess.get_modified_time(root.path_join(b)))
	for n: String in names:
		out.append({"name": n, "dir": root.path_join(n)})
	return out


static func mark_rejected(take_dir: String) -> bool:
	var f := FileAccess.open(take_dir.path_join(PuppeteerTakeCheck.REJECTED_FILE), FileAccess.WRITE)
	if f == null:
		return false
	f.close()
	return true


## What a take changes compared with the open figure, in words: [PackedStringArray] of short lines (added and removed sliders,
## layers, key shapes, motions, expressions, springs; changed pictures).
static func diff_summary(current: Dictionary, taken: Dictionary, current_images: Array, taken_images: Array) -> PackedStringArray:
	var out := PackedStringArray()
	var ids := func(doc: Dictionary, key: String) -> Dictionary:
		var d := {}
		for e: Variant in doc.get(key, []):
			if e is Dictionary and (e as Dictionary).has("id"):
				d[String(e["id"])] = true
		return d
	for pair: Array in [["parameters", "sliders"], ["nodes", "layers and deformers"], ["motions", "motions"], ["expressions", "expressions"], ["physics", "springs"]]:
		var before: Dictionary = ids.call(current, pair[0])
		var after: Dictionary = ids.call(taken, pair[0])
		var added := []
		var removed := []
		for id: String in after:
			if not before.has(id):
				added.append(id)
		for id: String in before:
			if not after.has(id):
				removed.append(id)
		if not added.is_empty():
			out.append("New %s (%d): %s" % [pair[1], added.size(), ", ".join(PackedStringArray(added.slice(0, 8))) + (", ..." if added.size() > 8 else "")])
		if not removed.is_empty():
			out.append("Removed %s (%d): %s" % [pair[1], removed.size(), ", ".join(PackedStringArray(removed.slice(0, 8))) + (", ..." if removed.size() > 8 else "")])
	var b_before := (current.get("bindings", []) as Array).size()
	var b_after := (taken.get("bindings", []) as Array).size()
	if b_before != b_after:
		out.append("Key shapes: %d before, %d after." % [b_before, b_after])
	elif str(current.get("bindings", [])) != str(taken.get("bindings", [])):
		out.append("Some key shapes have other values.")
	if current_images.size() != taken_images.size():
		out.append("Pictures: %d before, %d after." % [current_images.size(), taken_images.size()])
	else:
		for i in current_images.size():
			if (current_images[i] as Image).get_data() != (taken_images[i] as Image).get_data():
				out.append("Picture %d is different." % (i + 1))
	if out.is_empty():
		out.append("No difference in sliders, layers, motions, expressions, springs, key shapes or pictures.")
	return out
