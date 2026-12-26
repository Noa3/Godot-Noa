@tool
class_name DecalLibrary
extends Resource
## The table the manager reads: which [DecalStyle] belongs to which kind of decal on which surface
## in which weather. A bullet leaves a splinter hole in wood, a bright dent in metal and a wet mark in flesh;
## the developer fills this table once and spawns by name afterwards.

@export var entries: Array[DecalEntry] = []
## The same table for ribbons (tyre tracks and the like).
@export var ribbon_entries: Array[RibbonEntry] = []
## Words in a material name that stand for a surface name (for imported models whose
## nodes carry no tag). Key: part of the material name in lower case, value: surface name.
@export var material_hints: Dictionary = {"wood": &"wood", "metal": &"metal", "steel": &"metal", "stone": &"stone", "concrete": &"stone", "brick": &"stone", "dirt": &"dirt", "grass": &"dirt", "sand": &"dirt", "skin": &"flesh", "flesh": &"flesh"}


func add(kind: StringName, style: DecalStyle, surface: StringName = &"", weather: DecalEntry.Weather = DecalEntry.Weather.ANY) -> DecalEntry:
	var entry := DecalEntry.new()
	entry.kind = kind
	entry.surface = surface
	entry.weather = weather
	entry.style = style
	entries.append(entry)
	return entry


func add_ribbon(kind: StringName, style: RibbonStyle, surface: StringName = &"", weather: DecalEntry.Weather = DecalEntry.Weather.ANY) -> RibbonEntry:
	var entry := RibbonEntry.new()
	entry.kind = kind
	entry.surface = surface
	entry.weather = weather
	entry.style = style
	ribbon_entries.append(entry)
	return entry


## Like [method find_style], for ribbons.
func find_ribbon(kind: StringName, surface: StringName = &"", weather: DecalEntry.Weather = DecalEntry.Weather.ANY) -> RibbonStyle:
	var best: RibbonStyle = null
	var best_score := -1
	for entry in ribbon_entries:
		if entry == null or entry.style == null or entry.kind != kind:
			continue
		var score := 0
		if entry.surface != &"":
			if entry.surface != surface:
				continue
			score += 4
		if entry.weather != DecalEntry.Weather.ANY:
			if entry.weather != weather:
				continue
			score += 2
		if score > best_score:
			best_score = score
			best = entry.style
	return best


## The best style for [param kind]. A matching surface counts more than a matching weather; an entry
## for another surface or another weather never matches. Returns null when nothing fits.
func find_style(kind: StringName, surface: StringName = &"", weather: DecalEntry.Weather = DecalEntry.Weather.ANY) -> DecalStyle:
	var best: DecalStyle = null
	var best_score := -1
	for entry in entries:
		if entry == null or entry.style == null or entry.kind != kind:
			continue
		var score := 0
		if entry.surface != &"":
			if entry.surface != surface:
				continue
			score += 4
		if entry.weather != DecalEntry.Weather.ANY:
			if entry.weather != weather:
				continue
			score += 2
		if score > best_score:
			best_score = score
			best = entry.style
	return best


## Surface name for a material name, from [member material_hints]. Empty when no hint matches.
func surface_for_material(material_name: String) -> StringName:
	var lower := material_name.to_lower()
	if lower.is_empty():
		return &""
	for hint in material_hints:
		if lower.contains(String(hint)):
			return StringName(material_hints[hint])
	return &""
