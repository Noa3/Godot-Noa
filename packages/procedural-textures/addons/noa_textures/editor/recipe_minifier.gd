@tool
class_name TextureGraphMinifier
extends RefCounted
## Makes recipe and node files smaller for the export: no white space, and the export templates
## of the material node (Blender, Unity, Unreal, ... only the editor of Material Maker uses
## them) are left out. The result loads exactly like the original.

static func minify(text : String, node_type : String = "") -> String:
	var parsed = JSON.parse_string(text)
	if parsed == null:
		return text
	if parsed is Dictionary and node_type.begins_with("material"):
		parsed.erase("export")
		if parsed.has("shader_model") and parsed.shader_model is Dictionary:
			parsed.shader_model.exports = {}
	return JSON.stringify(parsed)
