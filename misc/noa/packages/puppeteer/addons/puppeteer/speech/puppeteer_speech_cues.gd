class_name PuppeteerSpeechCues
extends RefCounted
## Cues for a spoken line: expressions and motions at points in time. The file is a list:
##
## [codeblock]
## [{"t": 0.0, "expression": "smile"}, {"t": 1.2, "motion": "nod"}, {"t": 2.5, "expression": "neutral"}]
## [/codeblock]
##
## An entry has [code]t[/code] (seconds from the start of the sound, 0 or more) and [code]expression[/code], [code]motion[/code]
## or both. [code]"neutral"[/code] (or [code]null[/code]) takes the expression away. The two lists do not touch each other. A bad
## entry is dropped with a warning (of an entry with two parts only the bad one): a typo must not silence the whole line.
##
## The file is a plain list of small dictionaries, so any tool can write it; the same list is also read by other avatar players
## that use this layout.

## Largest file read by [method from_file], in bytes.
const MAX_FILE_BYTES := 4 * 1024 * 1024
## Most entries read from one list; the rest are ignored with one warning.
const MAX_ENTRIES := 20000

## The expression to show from this time on ("" = none). Sorted by [code]t[/code].
var expressions: Array = [] # of {"t": float, "expression": String}
## Motions to play once from this time on. Sorted by [code]t[/code].
var motions: Array = [] # of {"t": float, "motion": String}
var warnings := PackedStringArray()


## [param input] is the parsed file (an Array). [param known_expressions] and [param known_motions] are the names the figure has
## ([code]null[/code] = do not check). Returns an empty set with a warning if [param input] is not a list.
static func parse(input: Variant, known_expressions: Variant = null, known_motions: Variant = null) -> PuppeteerSpeechCues:
	var out := PuppeteerSpeechCues.new()
	if not input is Array:
		out.warnings.append("cues: not a list, ignored")
		return out
	var list: Array = input
	var count := mini(list.size(), MAX_ENTRIES)
	if list.size() > count:
		out.warnings.append("cues: %d entries, only the first %d are read" % [list.size(), count])
	for i in count:
		out._read_entry(i, list[i], known_expressions, known_motions)
	out.expressions = _sorted(out.expressions)
	out.motions = _sorted(out.motions)
	return out


## Reads and parses a cue file. A file that is missing, too big or not valid JSON gives an empty set with one warning.
static func from_file(path: String, known_expressions: Variant = null, known_motions: Variant = null) -> PuppeteerSpeechCues:
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		var missing := PuppeteerSpeechCues.new()
		missing.warnings.append("cues: cannot read %s" % path)
		return missing
	if file.get_length() > MAX_FILE_BYTES:
		var big := PuppeteerSpeechCues.new()
		big.warnings.append("cues: %s is larger than %d bytes, ignored" % [path, MAX_FILE_BYTES])
		return big
	var json := JSON.new()
	if json.parse(file.get_as_text()) != OK:
		var bad := PuppeteerSpeechCues.new()
		bad.warnings.append("cues: %s is not valid JSON (line %d)" % [path, json.get_error_line()])
		return bad
	return parse(json.data, known_expressions, known_motions)


## The expression in force at [param t] ("" = none, also before the first cue). Of several cues at the same time the last one in
## the file counts.
func expression_at(t: float) -> String:
	# binary search for the last cue that is not after t
	var low := 0
	var high := expressions.size()
	while low < high:
		var mid := (low + high) >> 1
		if float((expressions[mid] as Dictionary)["t"]) <= t:
			low = mid + 1
		else:
			high = mid
	return "" if low == 0 else String((expressions[low - 1] as Dictionary)["expression"])


func _read_entry(index: int, entry: Variant, known_expressions: Variant, known_motions: Variant) -> void:
	if not entry is Dictionary:
		warnings.append("cues[%d]: not an object, dropped" % index)
		return
	var cue: Dictionary = entry
	var time: Variant = cue.get("t")
	if not (time is float or time is int) or not is_finite(float(time)) or float(time) < 0.0:
		warnings.append("cues[%d]: \"t\" must be a number of seconds, 0 or more, dropped" % index)
		return
	var has_expression := cue.has("expression")
	var has_motion := cue.has("motion")
	if not has_expression and not has_motion:
		warnings.append("cues[%d]: neither \"expression\" nor \"motion\", dropped" % index)
		return
	var at := float(time)
	if has_expression:
		var value: Variant = cue["expression"]
		if value == null or (value is String and (value == "neutral" or value == "")):
			expressions.append({"t": at, "expression": ""})
		elif not value is String:
			warnings.append("cues[%d]: \"expression\" must be a name, dropped" % index)
		elif known_expressions != null and not _has_name(known_expressions, value):
			warnings.append("cues[%d]: the figure has no expression \"%s\", dropped" % [index, value])
		else:
			expressions.append({"t": at, "expression": value})
	if has_motion:
		var value: Variant = cue["motion"]
		if not value is String or (value as String).is_empty():
			warnings.append("cues[%d]: \"motion\" must be a name, dropped" % index)
		elif known_motions != null and not _has_name(known_motions, value):
			warnings.append("cues[%d]: the figure has no motion \"%s\", dropped" % [index, value])
		else:
			motions.append({"t": at, "motion": value})


static func _has_name(names: Variant, value: String) -> bool:
	if names is PackedStringArray:
		return (names as PackedStringArray).has(value)
	if names is Array:
		return (names as Array).has(value)
	if names is Dictionary:
		return (names as Dictionary).has(value)
	return false


## Sorts by time and keeps the order of the file for cues at the same time (the sort of an Array is not stable by itself).
static func _sorted(list: Array) -> Array:
	var keyed: Array = []
	for i in list.size():
		keyed.append([float((list[i] as Dictionary)["t"]), i, list[i]])
	keyed.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0] or (a[0] == b[0] and a[1] < b[1]))
	var out: Array = []
	for item: Array in keyed:
		out.append(item[2])
	return out
