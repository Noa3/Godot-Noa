@tool
extends EditorImportPlugin
## Imports a ".puppet" figure file as a scene: the root is a [PuppeteerFigure] with the data (document and pictures)
## stored inside, so the exported game needs no extra file.


func _get_importer_name() -> String:
	return "noa.puppeteer.figure"


func _get_visible_name() -> String:
	return "Puppeteer Figure"


func _get_recognized_extensions() -> PackedStringArray:
	return PackedStringArray(["puppet"])


func _get_save_extension() -> String:
	return "scn"


func _get_resource_type() -> String:
	return "PackedScene"


func _get_priority() -> float:
	return 1.0


func _get_import_order() -> int:
	return 0


func _get_preset_count() -> int:
	return 1


func _get_preset_name(_preset: int) -> String:
	return "Default"


func _get_import_options(_path: String, _preset: int) -> Array[Dictionary]:
	return [
		{"name": "auto_blink", "default_value": true},
		{"name": "auto_breath", "default_value": true},
	]


func _get_option_visibility(_path: String, _option: StringName, _options: Dictionary) -> bool:
	return true


func _import(source_file: String, save_path: String, options: Dictionary, _platform_variants: Array[String], _gen_files: Array[String]) -> Error:
	var errors: Array = []
	var data := PuppeteerFigureData.from_file(source_file, errors, false) # pinned notes are for the Studio, not for the game
	if data == null:
		for e in errors:
			push_error("Puppeteer: %s" % e)
		return ERR_FILE_CORRUPT
	var root := PuppeteerFigure.new()
	root.name = source_file.get_file().get_basename().to_pascal_case()
	root.data = data
	root.auto_blink = options.get("auto_blink", true)
	root.auto_breath = options.get("auto_breath", true)
	var scene := PackedScene.new()
	var err := scene.pack(root)
	root.free()
	if err != OK:
		return err
	return ResourceSaver.save(scene, "%s.%s" % [save_path, _get_save_extension()])
