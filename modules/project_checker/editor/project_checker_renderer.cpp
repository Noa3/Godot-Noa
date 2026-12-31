/**************************************************************************/
/*  project_checker_renderer.cpp                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#ifdef TOOLS_ENABLED

#include "project_checker.h"
#include "project_checker_context.h"

#include "core/io/config_file.h"
#include "core/string/translation_server.h"

// Two checks that look for things a renderer cannot do or does slowly:
//  - dx11_compat_missing: a Windows export preset uses "DirectX 11 Compatibility" (the Compatibility renderer over
//    ANGLE), but the project uses features that renderer does not have (docs/godot-noa/RENDERER.md and the list of
//    missing features in the graphics API notes).
//  - mobile_leaves_tile: a project for the Mobile renderer uses something that takes it off its fast one-pass path on
//    tile GPUs (phones). That is a hint only: how much it costs has not been measured on a phone.
// Both read the project files once, collect "hits" (which feature, where) and turn them into findings.

namespace {

struct Hit {
	String kind;
	String path;
	int line = -1;
	String detail;
};

struct Section {
	String type;
	bool is_node = false;
	int line = 0;
	HashMap<String, String> props;
	String body; // All text of the section, for shaders.
};

bool _is_true(const String &p_value) {
	return p_value.strip_edges() == "true";
}

Vector<Section> _parse_sections(const String &p_text) {
	Vector<Section> sections;
	String file_type;
	bool open = false;
	const Vector<String> lines = p_text.split("\n");
	for (int i = 0; i < lines.size(); i++) {
		const String &raw = lines[i];
		if (raw.begins_with("[")) {
			open = false;
			if (raw.begins_with("[gd_resource")) {
				file_type = ProjectCheckerUtil::get_attribute(raw, "type");
			} else if (raw.begins_with("[node") || raw.begins_with("[sub_resource") || raw.begins_with("[resource]")) {
				Section s;
				s.line = i + 1;
				s.is_node = raw.begins_with("[node");
				s.type = raw.begins_with("[resource]") ? file_type : ProjectCheckerUtil::get_attribute(raw, "type");
				sections.push_back(s);
				open = true;
			}
			continue;
		}
		if (!open) {
			continue;
		}
		Section &s = sections.write[sections.size() - 1];
		s.body += raw + "\n";
		const int eq = raw.find(" = ");
		if (eq > 0 && !s.props.has(raw.substr(0, eq))) {
			s.props[raw.substr(0, eq)] = raw.substr(eq + 3).strip_edges();
		}
	}
	return sections;
}

// A shader's code without // and /* */ comments.
String _shader_code(const String &p_text) {
	String out;
	bool block = false;
	for (const String &line : p_text.split("\n")) {
		String l = line;
		if (block) {
			const int end = l.find("*/");
			if (end < 0) {
				continue;
			}
			l = l.substr(end + 2);
			block = false;
		}
		int start = l.find("/*");
		while (start >= 0) {
			const int end = l.find("*/", start + 2);
			if (end < 0) {
				l = l.substr(0, start);
				block = true;
				break;
			}
			l = l.substr(0, start) + " " + l.substr(end + 2);
			start = l.find("/*");
		}
		const int comment = l.find("//");
		if (comment >= 0) {
			l = l.substr(0, comment);
		}
		out += l + "\n";
	}
	return out;
}

bool _is_unverified_type(const String &p_type) {
	static const char *const types[] = { "BBMeshInstance", "BBTerrain", "BBWater", "SheenMaterial", "IridescentMaterial", "SkinMaterial", "TranslucentMaterial", "HairMaterial", "StrandHairMaterial", "EyeMaterial", nullptr };
	for (int i = 0; types[i]; i++) {
		if (p_type == types[i]) {
			return true;
		}
	}
	return p_type.begins_with("BBLight") || p_type == "PostProcessGodRays";
}

void _hit(Vector<Hit> &r_hits, HashSet<String> &r_seen, const String &p_kind, const String &p_path, int p_line, const String &p_detail = String()) {
	// One hit per kind, file and detail: ten far-off lights in a scene are one finding.
	const String key = p_kind + "|" + p_path + "|" + p_detail;
	if (r_seen.has(key)) {
		return;
	}
	r_seen.insert(key);
	Hit h;
	h.kind = p_kind;
	h.path = p_path;
	h.line = p_line;
	h.detail = p_detail;
	r_hits.push_back(h);
}

Vector<Hit> _collect_hits(ProjectChecker::Context &p_ctx) {
	Vector<Hit> hits;
	HashSet<String> seen;

	Ref<ConfigFile> project;
	project.instantiate();
	if (project->load(p_ctx.disk("res://project.godot")) == OK) {
		const String project_path = "res://project.godot";
		if (_is_true(String(project->get_value("rendering", "raytracing/enabled", false)).to_lower())) {
			_hit(hits, seen, "raytracing", project_path, -1);
		}
		if (_is_true(String(project->get_value("rendering", "textures/streaming/enabled", false)).to_lower())) {
			_hit(hits, seen, "texture_streaming", project_path, -1);
		}
		if (int(project->get_value("rendering", "anti_aliasing/quality/screen_space_aa", 0)) != 0) {
			_hit(hits, seen, "mobile_aa", project_path, -1);
		}
		if (!Math::is_equal_approx(double(project->get_value("rendering", "scaling_3d/scale", 1.0)), 1.0)) {
			_hit(hits, seen, "mobile_scale", project_path, -1);
		}
	}

	for (const String &path : p_ctx.files) {
		const String ext = path.get_extension().to_lower();
		if (ext == "tscn" || ext == "tres") {
			for (const Section &s : _parse_sections(p_ctx.read_text(path))) {
				const String &t = s.type;
				if (s.is_node) {
					if (t == "PostProcessVolume3D" || t == "PostProcess") {
						_hit(hits, seen, "post_process", path, s.line, t);
					} else if (t == "FogZone3D" || t == "LightBeam3D" || t == "SmokeCloud3D") {
						_hit(hits, seen, "depth_node", path, s.line, t);
					} else if (t == "VoxelGI") {
						_hit(hits, seen, "voxelgi", path, s.line);
					}
				}
				if (_is_unverified_type(t)) {
					_hit(hits, seen, "unverified", path, s.line, t);
				}
				if (t == "Compositor" || t == "CompositorEffect") {
					_hit(hits, seen, "compositor", path, s.line);
				} else if (t == "Environment") {
					if (_is_true(s.props.has("glow_enabled") ? s.props["glow_enabled"] : String())) {
						_hit(hits, seen, "glow", path, s.line);
					}
					if (s.props.has("background_mode") && s.props["background_mode"].strip_edges() == "3") {
						_hit(hits, seen, "bg_canvas", path, s.line);
					}
					static const char *const env_kinds[][2] = { { "ssao_enabled", "env_ssao" }, { "ssr_enabled", "env_ssr" }, { "ssil_enabled", "env_ssil" }, { "sdfgi_enabled", "env_sdfgi" }, { "volumetric_fog_enabled", "env_volfog" } };
					for (const auto &k : env_kinds) {
						if (s.props.has(k[0]) && _is_true(s.props[k[0]])) {
							_hit(hits, seen, k[1], path, s.line);
						}
					}
				} else if (t == "CameraAttributesPractical") {
					if ((s.props.has("dof_blur_far_enabled") && _is_true(s.props["dof_blur_far_enabled"])) || (s.props.has("dof_blur_near_enabled") && _is_true(s.props["dof_blur_near_enabled"]))) {
						_hit(hits, seen, "dof", path, s.line);
					}
				} else if (t == "StandardMaterial3D" || t == "ORMMaterial3D") {
					if (s.props.has("refraction_enabled") && _is_true(s.props["refraction_enabled"])) {
						_hit(hits, seen, "refraction", path, s.line);
					}
					if (s.props.has("proximity_fade_enabled") && _is_true(s.props["proximity_fade_enabled"])) {
						_hit(hits, seen, "proximity", path, s.line);
					}
				} else if (t == "Shader") {
					const String code = _shader_code(s.body);
					if (code.contains("shader_type spatial")) {
						if (code.contains("hint_screen_texture")) {
							_hit(hits, seen, "screen_texture", path, s.line);
						}
						if (code.contains("hint_depth_texture")) {
							_hit(hits, seen, "depth_texture", path, s.line);
						}
					}
				}
			}
		} else if (ext == "gdshader") {
			const String code = _shader_code(p_ctx.read_text(path));
			if (code.contains("shader_type spatial")) {
				if (code.contains("hint_screen_texture")) {
					_hit(hits, seen, "screen_texture", path, -1);
				}
				if (code.contains("hint_depth_texture")) {
					_hit(hits, seen, "depth_texture", path, -1);
				}
			}
		} else if (ext == "glsl") {
			_hit(hits, seen, "rd_use", path, -1, "glsl");
		}
	}

	for (const KeyValue<String, String> &kv : p_ctx.scripts) {
		int line_no = 0;
		for (const String &line : kv.value.split("\n")) {
			line_no++;
			const String code = ProjectCheckerUtil::strip_gdscript_line(line, true);
			if (code.contains("extends CompositorEffect")) {
				_hit(hits, seen, "compositor", kv.key, line_no);
			}
			if (code.contains("RenderingDevice") || code.contains("RDShader") || code.contains("RDUniform")) {
				_hit(hits, seen, "rd_use", kv.key, line_no, "script");
			}
		}
	}
	return hits;
}

} // namespace

// -------------------------------------------------------------------------------------------------------------

void ProjectChecker::_check_renderer_features(Context &p_ctx) {
	const bool want_dx11 = p_ctx.enabled("dx11_compat_missing");
	const bool want_mobile = p_ctx.enabled("mobile_leaves_tile");
	if (!want_dx11 && !want_mobile) {
		return;
	}

	// What the export presets say.
	String dx11_preset;
	bool has_phone_preset = false;
	Ref<ConfigFile> presets;
	presets.instantiate();
	if (presets->load(p_ctx.disk("res://export_presets.cfg")) == OK) {
		for (const String &section : presets->get_sections()) {
			if (!section.begins_with("preset.") || section.ends_with(".options")) {
				continue;
			}
			const String platform = presets->get_value(section, "platform", "");
			if (platform == "Android" || platform == "iOS") {
				has_phone_preset = true;
			}
			if (platform == "Windows Desktop" && dx11_preset.is_empty() && bool(presets->get_value(section + ".options", "rendering/directx11_compatibility", false))) {
				dx11_preset = presets->get_value(section, "name", "Windows Desktop");
			}
		}
	}

	// Which renderer a phone gets.
	bool mobile_renderer = false;
	if (want_mobile) {
		Ref<ConfigFile> project;
		project.instantiate();
		if (project->load(p_ctx.disk("res://project.godot")) == OK) {
			const String method = project->get_value("rendering", "renderer/rendering_method", "forward_plus");
			const String phone_method = project->get_value("rendering", "renderer/rendering_method.mobile", method == "gl_compatibility" ? "gl_compatibility" : "mobile");
			mobile_renderer = phone_method == "mobile" && (method == "mobile" || has_phone_preset);
		}
	}

	if (dx11_preset.is_empty() && !mobile_renderer) {
		return;
	}

	const Vector<Hit> hits = _collect_hits(p_ctx);

	if (!dx11_preset.is_empty()) {
		struct Text {
			const char *kind;
			bool sure;
			const char *what;
			const char *why;
		};
		const Text texts[] = {
			{ "raytracing", true, TTRC("ray tracing or path tracing is on"), TTRC("Ray tracing and path tracing need the Vulkan driver. In the Compatibility renderer the setting does nothing.") },
			{ "texture_streaming", true, TTRC("texture streaming is on"), TTRC("Texture streaming is only built for the Vulkan, Direct3D 12 and Metal drivers and does nothing in the Compatibility renderer.") },
			{ "post_process", true, TTRC("it has a post-process volume"), TTRC("The post_process module works with compositor effects, which the Compatibility renderer does not have. The effects are skipped with a warning.") },
			{ "compositor", true, TTRC("it uses a compositor effect"), TTRC("Compositor effects work on the rendering device, which the Compatibility renderer does not have.") },
			{ "env_ssao", true, TTRC("an Environment has ambient occlusion (SSAO) on"), TTRC("SSAO is not implemented in the Compatibility renderer.") },
			{ "env_ssr", true, TTRC("an Environment has screen-space reflections (SSR) on"), TTRC("SSR is not implemented in the Compatibility renderer.") },
			{ "env_ssil", true, TTRC("an Environment has screen-space indirect light (SSIL) on"), TTRC("SSIL is not implemented in the Compatibility renderer.") },
			{ "env_sdfgi", true, TTRC("an Environment has SDFGI on"), TTRC("SDFGI is not implemented in the Compatibility renderer.") },
			{ "env_volfog", true, TTRC("an Environment has volumetric fog on"), TTRC("Volumetric fog is not implemented in the Compatibility renderer.") },
			{ "voxelgi", true, TTRC("it has a VoxelGI node"), TTRC("VoxelGI is not available in the Compatibility renderer (use baked lightmaps instead).") },
			{ "rd_use", true, TTRC("it uses the RenderingDevice (compute shaders)"), TTRC("There is no RenderingDevice in the Compatibility renderer, so scripts and shader files that use it fail.") },
			{ "unverified", false, TTRC("it uses a fork feature that was not tested there"), TTRC("This was not tested with the Compatibility renderer, so it may work or not. Try it before you ship.") },
		};
		for (const Hit &h : hits) {
			for (const Text &t : texts) {
				if (h.kind != t.kind) {
					continue;
				}
				const String what = TTR(t.what) + (h.detail.is_empty() || h.detail == "glsl" || h.detail == "script" ? String() : " (" + h.detail + ")");
				p_ctx.report("dx11_compat_missing", t.sure ? SEVERITY_WARNING : SEVERITY_INFO, TTR("Export"), h.path, h.line,
						vformat(TTR("The Windows preset \"%s\" uses DirectX 11 Compatibility, but %s"), dx11_preset, what),
						TTR(t.why) + " " + TTR("The option \"DirectX 11 Compatibility\" of the Windows export preset switches the exported game to the Compatibility renderer (OpenGL through ANGLE). Turn the option off for this preset, or leave the feature out, or keep a second preset for the Compatibility version."));
			}
		}
	}

	if (mobile_renderer) {
		struct Text {
			const char *kind;
			const char *what;
		};
		const Text texts[] = {
			{ "glow", TTRC("an Environment has glow on (it needs the neighboring pixels)") },
			{ "dof", TTRC("depth of field is on (it needs the neighboring pixels)") },
			{ "bg_canvas", TTRC("an Environment uses the Canvas background") },
			{ "mobile_aa", TTRC("FXAA or SMAA is on in the project settings") },
			{ "mobile_scale", TTRC("3D scaling is not 1.0 in the project settings") },
			{ "post_process", TTRC("a post-process volume is in the scene (it is a compositor effect after transparent objects)") },
			{ "compositor", TTRC("a compositor effect is used") },
			{ "depth_node", TTRC("a node reads the depth buffer") },
			{ "screen_texture", TTRC("a shader reads the screen with hint_screen_texture") },
			{ "depth_texture", TTRC("a shader reads the depth with hint_depth_texture") },
			{ "refraction", TTRC("a material has refraction on (it reads the screen)") },
			{ "proximity", TTRC("a material has proximity fade on (it reads the depth)") },
		};
		for (const Hit &h : hits) {
			for (const Text &t : texts) {
				if (h.kind != t.kind) {
					continue;
				}
				const String what = TTR(t.what) + (h.detail.is_empty() ? String() : " (" + h.detail + ")");
				p_ctx.report("mobile_leaves_tile", SEVERITY_INFO, TTR("Mobile"), h.path, h.line,
						vformat(TTR("The Mobile renderer leaves its fast path: %s"), what),
						TTR("On phones and other tile GPUs the picture normally stays in fast tile memory and is tone mapped in the same pass. This takes it out of that path, so the picture is written to main memory and read again. It is a hint, not an error: it is fine if you need the effect. How much it costs has not been measured on a phone. See docs/godot-noa/RENDERER.md, section on-tile rendering."));
			}
		}
	}
}

#endif // TOOLS_ENABLED
