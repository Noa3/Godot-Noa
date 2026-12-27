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
## The format is the cue format of layered-avatar-studio (MIT, Tenshi Hinanawi); see THIRD_PARTY_NOTICES.md in this folder's parent.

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
	var index := 0
	for entry: Variant in input:
		index += 1
		if not entry is Dictionary:
			out.warnings.append("cue %d: not an object, ignored" % index)
			continue
		var c: Dictionary = entry
		var t: Variant = c.get("t")
		var has_expression := c.has("expression")
		var has_motion := c.has("motion")
		if not (t is float or t is int) or not is_finite(float(t)) or float(t) < 0.0 or not (has_expression or has_motion):
			out.warnings.append("cue %d: needs t (seconds, 0 or more) and expression or motion, ignored" % index)
			continue
		if has_motion:
			var m: Variant = c["motion"]
			if m is String and (known_motions == null or (m as String) in known_motions):
				out.motions.append({"t": float(t), "motion": m})
			else:
				out.warnings.append("cue %d: unknown motion %s, ignored" % [index, JSON.stringify(m)])
		if has_expression:
			var e: Variant = c["expression"]
			if e == null or (e is String and e == "neutral"):
				out.expressions.append({"t": float(t), "expression": ""})
			elif not e is String:
				out.warnings.append("cue %d: expression is not a name, ignored" % index)
			elif known_expressions != null and not (e as String) in known_expressions:
				out.warnings.append("cue %d: unknown expression \"%s\", ignored" % [index, e])
			else:
				out.expressions.append({"t": float(t), "expression": e})
	out.expressions.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["t"] < b["t"])
	out.motions.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a["t"] < b["t"])
	return out


static func from_file(path: String, known_expressions: Variant = null, known_motions: Variant = null) -> PuppeteerSpeechCues:
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		var none := PuppeteerSpeechCues.new()
		none.warnings.append("%s: cannot be opened" % path)
		return none
	return parse(JSON.parse_string(file.get_as_text()), known_expressions, known_motions)


## The expression in force at [param t] ("" = none, also before the first cue).
func expression_at(t: float) -> String:
	var e := ""
	for c: Dictionary in expressions:
		if float(c["t"]) > t:
			break
		e = c["expression"]
	return e
