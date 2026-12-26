@tool
class_name DecalExamples
extends RefCounted
## A ready library built from [DecalTextures]: bullets (wood, metal, stone, default), blood (flesh and default),
## scorch, dirt, cracks, footprints (dry, wet, snow), tyre tracks and puddles. Use it to try the kit,
## then replace the textures with your own or add entries.
##
##   var manager := DecalManager.of(self)
##   manager.library = DecalExamples.library()
##
## Built on first use and kept; takes about a second.

static var _library: DecalLibrary


static func library() -> DecalLibrary:
	if _library != null:
		return _library
	var lib := DecalLibrary.new()
	var hole_wood := _style([DecalTextures.bullet_hole(1), DecalTextures.bullet_hole(2), DecalTextures.bullet_hole(3)], 0.12, 0.2)
	hole_wood.tint_a = Color(0.85, 0.7, 0.55)
	hole_wood.lifetime = 0.0
	hole_wood.wet_darkening = 0.3
	var hole_metal := _style([DecalTextures.bullet_hole(4), DecalTextures.bullet_hole(5)], 0.1, 0.16)
	hole_metal.tint_a = Color(0.7, 0.72, 0.78)
	var hole_stone := _style([DecalTextures.bullet_hole(6), DecalTextures.bullet_hole(7)], 0.14, 0.24)
	hole_stone.tint_a = Color(0.9, 0.9, 0.9)
	var hole_default := _style([DecalTextures.bullet_hole(8)], 0.12, 0.2)
	lib.add(&"bullet", hole_wood, &"wood")
	lib.add(&"bullet", hole_metal, &"metal")
	lib.add(&"bullet", hole_stone, &"stone")
	lib.add(&"bullet", hole_default)
	var blood := _style([DecalTextures.blood_splat(1), DecalTextures.blood_splat(2), DecalTextures.blood_splat(3)], 0.35, 0.8)
	blood.lifetime = 120.0
	blood.fade_out = 20.0
	blood.wet_darkening = 0.2
	lib.add(&"blood", blood)
	var blood_flesh := _style([DecalTextures.blood_splat(4), DecalTextures.blood_splat(5)], 0.18, 0.35)
	blood_flesh.lifetime = 90.0
	blood_flesh.fade_out = 15.0
	lib.add(&"blood", blood_flesh, &"flesh")
	var scorch := _style([DecalTextures.scorch(1), DecalTextures.scorch(2)], 1.0, 1.8)
	scorch.lifetime = 240.0
	scorch.fade_out = 40.0
	scorch.priority = 2.0
	lib.add(&"scorch", scorch)
	var dirt := _style([DecalTextures.dirt(1), DecalTextures.dirt(2), DecalTextures.dirt(3)], 0.8, 1.6)
	dirt.wet_darkening = 0.6
	lib.add(&"dirt", dirt)
	var crack := _style([DecalTextures.crack(1), DecalTextures.crack(2)], 1.0, 1.6)
	crack.priority = 3.0
	lib.add(&"crack", crack)
	lib.add(&"footprint", _footprints(&"dry"), &"", DecalEntry.Weather.ANY)
	lib.add(&"footprint", _footprints(&"wet"), &"", DecalEntry.Weather.WET)
	lib.add(&"footprint", _footprints(&"snow"), &"", DecalEntry.Weather.SNOW)
	var tyre := _style([DecalTextures.tyre_track()], 0.32, 0.32)
	tyre.lifetime = 90.0
	tyre.fade_out = 20.0
	tyre.hidden_by_snow = false
	lib.add(&"tyre", tyre)
	_ribbons(lib)
	lib.add(&"puddle", puddle_style())
	_library = lib
	return lib


# Tyre tracks as ribbons: rubber on hard ground, wet (darker), mud on dirt (with a raised edge), snow.
static func _ribbons(lib: DecalLibrary) -> void:
	# Rubber on hard ground: rolling leaves a soft gray mark, the tread shows only where the wheel slips.
	var rubber := _ribbon(DecalTextures.tyre_ribbon(&"rubber"), 0.24, 0.8)
	rubber.tread_when_slipping = true
	rubber.skid_darkening = 0.45
	rubber.edge_irregularity = 0.15
	lib.add_ribbon(&"tyre", rubber)
	var wet := _ribbon(DecalTextures.tyre_ribbon(&"rubber"), 0.24, 0.9)
	wet.tread_when_slipping = true
	wet.wet_darkening = 0.5
	wet.gloss = 0.35
	wet.edge_irregularity = 0.15
	lib.add_ribbon(&"tyre", wet, &"", DecalEntry.Weather.WET)
	# Mud: pressed in, the walls catch the light, a raised rim, an uneven border.
	var mud := _ribbon(DecalTextures.tyre_ribbon(&"mud"), 0.27, 0.9)
	mud.berm = 0.5
	mud.depth = 0.85
	mud.edge_irregularity = 0.5
	mud.lifetime = 240.0
	mud.fade_out = 40.0
	mud.normal_strength = 1.2
	mud.wet_darkening = 0.3
	lib.add_ribbon(&"tyre", mud, &"dirt")
	var mud_wet := _ribbon(DecalTextures.tyre_ribbon(&"mud"), 0.28, 0.95)
	mud_wet.berm = 0.85
	mud_wet.depth = 1.0
	mud_wet.gloss = 0.4
	mud_wet.wet_darkening = 0.0
	mud_wet.tint = Color(0.72, 0.7, 0.7)
	mud_wet.edge_irregularity = 0.55
	mud_wet.lifetime = 240.0
	mud_wet.fade_out = 40.0
	mud_wet.normal_strength = 1.3
	lib.add_ribbon(&"tyre", mud_wet, &"dirt", DecalEntry.Weather.WET)
	var snow := _ribbon(DecalTextures.tyre_ribbon(&"snow"), 0.27, 0.9)
	snow.berm = 0.7
	snow.depth = 0.7
	snow.edge_irregularity = 0.35
	snow.lifetime = 300.0
	snow.fade_out = 60.0
	snow.normal_strength = 1.3
	snow.skid_darkening = 0.3
	lib.add_ribbon(&"tyre", snow, &"", DecalEntry.Weather.SNOW)
	lib.add_ribbon(&"tyre", snow, &"dirt", DecalEntry.Weather.SNOW)


static func _ribbon(variant: DecalVariant, width: float, strength: float) -> RibbonStyle:
	var style := RibbonStyle.new()
	style.albedo = variant.albedo
	style.normal = variant.normal
	style.orm = variant.orm
	style.width = width
	style.strength = strength
	return style


static func puddle_style() -> DecalStyle:
	var style := _style([DecalTextures.puddle(1), DecalTextures.puddle(2), DecalTextures.puddle(3), DecalTextures.puddle(4), DecalTextures.puddle(5), DecalTextures.puddle(6), DecalTextures.puddle(7), DecalTextures.puddle(8)], 1.0, 1.0)
	style.depth_factor = 0.3
	style.normal_fade = 0.6
	style.distance_fade_begin = 60.0
	return style


static func _footprints(ground: StringName) -> DecalStyle:
	var style := _style([DecalTextures.footprint(false, ground), DecalTextures.footprint(true, ground)], 0.28, 0.28)
	style.random_rotation = false
	style.lifetime = 45.0 if ground != &"snow" else 120.0
	style.fade_out = 12.0
	style.aspect = 1.9
	style.depth_factor = 0.5
	style.priority = 0.5
	style.hidden_by_snow = ground == &"dry"
	return style


static func _style(variants: Array, size_min: float, size_max: float) -> DecalStyle:
	var style := DecalStyle.new()
	for variant in variants:
		style.variants.append(variant)
	style.size_min = size_min
	style.size_max = size_max
	return style


## Drop the cached library (frees the textures once nothing uses them).
static func clear() -> void:
	_library = null
