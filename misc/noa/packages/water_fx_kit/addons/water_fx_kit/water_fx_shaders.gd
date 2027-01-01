class_name WaterFxShaders
extends RefCounted
## Loads the compute shaders of the package: the imported resource when there is one, else the text is compiled
## (editor without import, tests). #include lines are resolved here for the second case.

const DIR := "res://addons/water_fx_kit/shaders/"


static func load_spirv(rd: RenderingDevice, shader_name: String) -> RDShaderSPIRV:
	var path := DIR + shader_name + ".glsl"
	if ResourceLoader.exists(path, "RDShaderFile"):
		var file := load(path) as RDShaderFile
		if file != null:
			var spirv := file.get_spirv()
			if spirv.compile_error_compute == "":
				return spirv
	var text := _read_with_includes(path)
	if text == "":
		push_error("Water FX: shader %s not found" % path)
		return null
	var src := RDShaderSource.new()
	src.language = RenderingDevice.SHADER_LANGUAGE_GLSL
	src.source_compute = text
	var compiled := rd.shader_compile_spirv_from_source(src)
	if compiled.compile_error_compute != "":
		push_error("Water FX: shader %s: %s" % [shader_name, compiled.compile_error_compute])
		return null
	return compiled


static func _read_with_includes(path: String) -> String:
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return ""
	var out := PackedStringArray()
	for line in f.get_as_text().split("\n"):
		var t := line.strip_edges()
		if t.begins_with("#[compute]"):
			continue
		if t.begins_with("#include"):
			var q1 := t.find("\"")
			var q2 := t.rfind("\"")
			out.append(_read_with_includes(t.substr(q1 + 1, q2 - q1 - 1)))
			continue
		out.append(line)
	return "\n".join(out)
