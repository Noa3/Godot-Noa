/**************************************************************************/
/*  unity_ugui_converter.cpp                                              */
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

#include "unity_ugui_converter.h"

#include "unity_2d_converter.h"
#include "unity_import_report.h"
#include "unity_package_scripts.h"
#include "unity_project.h"

#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "scene/2d/node_2d.h"
#include "scene/gui/base_button.h"
#include "scene/gui/button.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/nine_patch_rect.h"
#include "scene/gui/option_button.h"
#include "scene/gui/range.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/slider.h"
#include "scene/gui/text_edit.h"
#include "scene/gui/texture_rect.h"
#include "scene/main/canvas_layer.h"
#include "scene/resources/font.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/style_box.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_texture.h"
#include "scene/theme/theme_db.h"

// Held at file scope so it can be released before the engine shuts down; a function-local static
// would be destroyed after ObjectDB::cleanup and crash at process exit.
static Ref<Shader> fill_shader_cache;

void UnityUGUIConverter::release_statics() {
	fill_shader_cache.unref();
}

namespace {

UnityYAML::Document _doc_from(const Variant &p_entry) {
	Dictionary d = p_entry;
	UnityYAML::Document doc;
	doc.class_id = d.get("class_id", 0);
	doc.file_id = d.get("file_id", 0);
	doc.type_name = d.get("type_name", "");
	doc.data = d.get("data", Dictionary());
	return doc;
}

Vector<UnityYAML::Document> _docs_of(const Node *p_node) {
	Vector<UnityYAML::Document> out;
	if (p_node->has_meta(UnityUGUIConverter::STASH_META)) {
		Array list = p_node->get_meta(UnityUGUIConverter::STASH_META);
		for (int i = 0; i < list.size(); i++) {
			out.push_back(_doc_from(list[i]));
		}
	}
	return out;
}

const UnityYAML::Document *_find(const Vector<UnityYAML::Document> &p_docs, UnityUGUIConverter::Kind p_kind) {
	for (const UnityYAML::Document &d : p_docs) {
		if (UnityUGUIConverter::kind_of(d) == p_kind) {
			return &d;
		}
	}
	return nullptr;
}

bool _enabled(const UnityYAML::Document *p_doc) {
	return p_doc && UnityYAML::to_int(p_doc->data.get("m_Enabled", 1), 1) != 0;
}

Color _color(const Dictionary &p_data, const char *p_key, const Color &p_default = Color(1, 1, 1, 1)) {
	return p_data.has(p_key) ? UnityYAML::to_color(p_data[p_key], p_default) : p_default;
}

struct Ctx {
	UnityPhysicsConverter::Host *host = nullptr;
	const Node *source_root = nullptr;
};

// Resolved reference ({__ref: scene, path}) to the source node it points at, relative to p_from.
const Node3D *_ref_node(const Node *p_from, const Variant &p_ref) {
	if (p_ref.get_type() != Variant::DICTIONARY) {
		return nullptr;
	}
	Dictionary r = p_ref;
	if (String(r.get("__ref", "")) != "scene") {
		return nullptr;
	}
	return Object::cast_to<Node3D>(p_from->get_node_or_null(NodePath(String(r["path"]))));
}

String _node_path(const Node *p_from, const Variant &p_ref) {
	if (p_ref.get_type() == Variant::DICTIONARY && String(Dictionary(p_ref).get("__ref", "")) == "scene") {
		return Dictionary(p_ref)["path"];
	}
	return String();
}

void _apply_rect(Control *p_control, const UnityYAML::Document *p_rect) {
	if (!p_rect) {
		p_control->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		return;
	}
	const Dictionary &d = p_rect->data;
	const Vector2 amin = UnityYAML::to_vector2(d.get("m_AnchorMin", Variant()), Vector2(0.5, 0.5));
	const Vector2 amax = UnityYAML::to_vector2(d.get("m_AnchorMax", Variant()), Vector2(0.5, 0.5));
	const Vector2 ap = UnityYAML::to_vector2(d.get("m_AnchoredPosition", Variant()));
	const Vector2 sd = UnityYAML::to_vector2(d.get("m_SizeDelta", Variant()), Vector2(100, 100));
	const Vector2 pv = UnityYAML::to_vector2(d.get("m_Pivot", Variant()), Vector2(0.5, 0.5));
	// Unity: offsetMin = anchoredPosition - sizeDelta * pivot, offsetMax = anchoredPosition + sizeDelta * (1 - pivot), y up.
	const Vector2 offset_min = ap - sd * pv;
	const Vector2 offset_max = ap + sd * (Vector2(1, 1) - pv);
	p_control->set_anchor(SIDE_LEFT, amin.x);
	p_control->set_anchor(SIDE_RIGHT, amax.x);
	p_control->set_anchor(SIDE_TOP, 1.0 - amax.y);
	p_control->set_anchor(SIDE_BOTTOM, 1.0 - amin.y);
	p_control->set_offset(SIDE_LEFT, offset_min.x);
	p_control->set_offset(SIDE_RIGHT, offset_max.x);
	p_control->set_offset(SIDE_TOP, -offset_max.y);
	p_control->set_offset(SIDE_BOTTOM, -offset_min.y);
	p_control->set_pivot_offset_ratio(Vector2(pv.x, 1.0 - pv.y));
	const Quaternion q = UnityYAML::to_quaternion(d.get("m_LocalRotation", Variant()));
	p_control->set_rotation(-q.get_euler().z);
	const Vector3 scale = UnityYAML::to_vector3(d.get("m_LocalScale", Variant()), Vector3(1, 1, 1));
	p_control->set_scale(Vector2(scale.x, scale.y));
}

struct SpriteResult {
	Ref<Texture2D> texture;
	Unity2DConverter::SpriteInfo info;
};

SpriteResult _sprite(Ctx &p_ctx, const Variant &p_ref) {
	SpriteResult r;
	r.info = Unity2DConverter::resolve_sprite(p_ref, p_ctx.host);
	if (r.info.found) {
		r.texture = Unity2DConverter::sprite_texture(r.info);
	}
	return r;
}

Ref<Font> _font_from(const Variant &p_ref) {
	if (p_ref.get_type() != Variant::DICTIONARY) {
		return Ref<Font>();
	}
	const String guid = Dictionary(p_ref).get("guid", "");
	const String path = guid.is_empty() ? String() : UnityProject::get_path(guid);
	if (path.is_empty() || !(path.ends_with(".ttf") || path.ends_with(".otf") || path.ends_with(".woff") || path.ends_with(".woff2"))) {
		return Ref<Font>();
	}
	return ResourceLoader::load(path, "Font");
}

// A TextMeshPro font asset (.asset) keeps the font file it was made from (m_SourceFontFile_EditorRef); that file is the font used here, so the
// glyph sizes and line height of the text are close to the original instead of the engine's default font.
Ref<Font> _tmp_font(const Variant &p_ref) {
	if (p_ref.get_type() != Variant::DICTIONARY) {
		return Ref<Font>();
	}
	const String guid = Dictionary(p_ref).get("guid", "");
	const String path = guid.is_empty() ? String() : UnityProject::get_path(guid);
	if (path.is_empty() || !path.ends_with(".asset")) {
		return Ref<Font>();
	}
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_file(path, docs) != OK) {
		return Ref<Font>();
	}
	for (const UnityYAML::Document &doc : docs) {
		for (const char *key : { "m_SourceFontFile_EditorRef", "m_SourceFontFile" }) {
			Ref<Font> f = _font_from(doc.data.get(key, Variant()));
			if (f.is_valid()) {
				return f;
			}
		}
	}
	return Ref<Font>();
}

String _rich_text(const String &p_unity) {
	// The tags both Text and TextMeshPro know: b, i, color, size.
	String t = p_unity;
	t = t.replace("<b>", "[b]").replace("</b>", "[/b]").replace("<i>", "[i]").replace("</i>", "[/i]");
	t = t.replace("</color>", "[/color]").replace("</size>", "[/font_size]");
	t = t.replace("<color=", "[color=").replace("<size=", "[font_size=");
	// Remaining closing brackets of the converted opening tags.
	String out;
	bool in_tag = false;
	for (int i = 0; i < t.length(); i++) {
		const char32_t ch = t[i];
		if (ch == '[' && i + 1 < t.length() && (t.substr(i, 7) == "[color=" || t.substr(i, 12) == "[font_size=")) {
			in_tag = true;
		}
		if (in_tag && ch == '>') {
			out += "]";
			in_tag = false;
			continue;
		}
		out += ch;
	}
	return out;
}

Ref<StyleBox> _state_box(const Ref<Texture2D> &p_texture, const Vector4i &p_border, bool p_sliced, const Color &p_color) {
	if (p_texture.is_valid()) {
		Ref<StyleBoxTexture> sb;
		sb.instantiate();
		sb->set_texture(p_texture);
		sb->set_modulate(p_color);
		if (p_sliced) {
			sb->set_texture_margin(SIDE_LEFT, p_border.x);
			sb->set_texture_margin(SIDE_BOTTOM, p_border.y);
			sb->set_texture_margin(SIDE_RIGHT, p_border.z);
			sb->set_texture_margin(SIDE_TOP, p_border.w);
		}
		return sb;
	}
	Ref<StyleBoxFlat> sb;
	sb.instantiate();
	sb->set_bg_color(p_color);
	return sb;
}

void _style_selectable(Control *p_control, const UnityYAML::Document &p_selectable, const UnityYAML::Document *p_image, Ctx &p_ctx, bool p_has_graphic_children) {
	const Dictionary colors = p_selectable.data.get("m_Colors", Dictionary());
	Color base(1, 1, 1, 1);
	SpriteResult sprite;
	bool sliced = false;
	if (p_image && _enabled(p_image)) {
		base = _color(p_image->data, "m_Color");
		sprite = _sprite(p_ctx, p_image->data.get("m_Sprite", Variant()));
		sliced = UnityYAML::to_int(p_image->data.get("m_Type", 0)) == 1;
	} else {
		base = Color(1, 1, 1, 0); // No graphic on the object itself: nothing to draw, children show the look.
	}
	const bool tint = UnityYAML::to_int(p_selectable.data.get("m_Transition", 1), 1) == 1;
	auto tinted = [&](const char *key, const Color &fallback) {
		return tint ? base * _color(colors, key, fallback) : base;
	};
	p_control->add_theme_style_override("normal", _state_box(sprite.texture, sprite.info.border, sliced, tinted("m_NormalColor", Color(1, 1, 1, 1))));
	p_control->add_theme_style_override("hover", _state_box(sprite.texture, sprite.info.border, sliced, tinted("m_HighlightedColor", Color(0.96, 0.96, 0.96, 1))));
	p_control->add_theme_style_override("pressed", _state_box(sprite.texture, sprite.info.border, sliced, tinted("m_PressedColor", Color(0.78, 0.78, 0.78, 1))));
	p_control->add_theme_style_override("hover_pressed", _state_box(sprite.texture, sprite.info.border, sliced, tinted("m_PressedColor", Color(0.78, 0.78, 0.78, 1))));
	p_control->add_theme_style_override("disabled", _state_box(sprite.texture, sprite.info.border, sliced, tinted("m_DisabledColor", Color(0.78, 0.78, 0.78, 0.5))));
	Ref<StyleBoxEmpty> none;
	none.instantiate();
	p_control->add_theme_style_override("focus", none);
}

Dictionary _persistent_calls(const Variant &p_event) {
	// {m_PersistentCalls: {m_Calls: [{m_Target, m_TargetAssemblyTypeName, m_MethodName, m_Mode, m_Arguments, m_CallState}]}}
	Dictionary out;
	Array calls;
	if (p_event.get_type() == Variant::DICTIONARY) {
		Dictionary pc = Dictionary(p_event).get("m_PersistentCalls", Dictionary());
		Array list = pc.get("m_Calls", Array());
		for (const Variant &v : list) {
			if (v.get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary c = v;
			if (UnityYAML::to_int(c.get("m_CallState", 2), 2) == 0) {
				continue; // Off.
			}
			Dictionary call;
			call["target"] = c.get("m_Target", Variant());
			call["method"] = c.get("m_MethodName", "");
			call["mode"] = UnityYAML::to_int(c.get("m_Mode", 1), 1);
			call["arguments"] = c.get("m_Arguments", Dictionary());
			calls.push_back(call);
		}
	}
	out["calls"] = calls;
	return out;
}

String _text_of(const Node3D *p_node) {
	if (!p_node) {
		return String();
	}
	Vector<UnityYAML::Document> docs = _docs_of(p_node);
	if (const UnityYAML::Document *t = _find(docs, UnityUGUIConverter::TEXT)) {
		return t->data.get("m_Text", "");
	}
	if (const UnityYAML::Document *t = _find(docs, UnityUGUIConverter::TMP_TEXT)) {
		return t->data.get("m_text", "");
	}
	return String();
}

Control *_build(Ctx &p_ctx, const Node3D *p_src, int p_depth);

void _text_alignment(Label *p_label, RichTextLabel *p_rich, int p_h, int p_v) {
	const HorizontalAlignment ha = p_h == 1 ? HORIZONTAL_ALIGNMENT_CENTER : (p_h == 2 ? HORIZONTAL_ALIGNMENT_RIGHT : (p_h == 3 ? HORIZONTAL_ALIGNMENT_FILL : HORIZONTAL_ALIGNMENT_LEFT));
	const VerticalAlignment va = p_v == 1 ? VERTICAL_ALIGNMENT_CENTER : (p_v == 2 ? VERTICAL_ALIGNMENT_BOTTOM : VERTICAL_ALIGNMENT_TOP);
	if (p_label) {
		p_label->set_horizontal_alignment(ha);
		p_label->set_vertical_alignment(va);
	}
	if (p_rich) {
		p_rich->set_horizontal_alignment(ha);
		p_rich->set_vertical_alignment(va);
	}
}

// Upper/lower case for the parts of a text outside of <tags>.
String _case_outside_tags(const String &p_text, bool p_upper) {
	String out;
	bool in_tag = false;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (c == '<') {
			in_tag = true;
		}
		if (in_tag) {
			out += String::chr(c);
		} else {
			out += p_upper ? String::chr(String::chr(c).to_upper()[0]) : String::chr(String::chr(c).to_lower()[0]);
		}
		if (c == '>') {
			in_tag = false;
		}
	}
	return out;
}

// Looks a value up in the saved properties of a material file ("m_Floats" / "m_Colors" are lists of one-entry maps).
Variant _material_property(const Dictionary &p_material, const char *p_list, const String &p_name) {
	Dictionary saved = p_material.get("m_SavedProperties", Dictionary());
	Array list = saved.get(p_list, Array());
	for (int i = 0; i < list.size(); i++) {
		if (list[i].get_type() == Variant::DICTIONARY && Dictionary(list[i]).has(p_name)) {
			return Dictionary(list[i])[p_name];
		}
	}
	return Variant();
}

// The look a TextMeshPro material adds to the text: face colour, outline and underlay (shadow).
struct TmpMaterialLook {
	Color face = Color(1, 1, 1, 1);
	float outline_width = 0;
	Color outline_color = Color(0, 0, 0, 1);
	bool underlay = false;
	Color underlay_color = Color(0, 0, 0, 0.5);
	Vector2 underlay_offset;
	float underlay_softness = 0;
};

TmpMaterialLook _tmp_material_look(const Dictionary &p_text) {
	TmpMaterialLook look;
	Variant ref = p_text.get("m_sharedMaterial", Variant());
	if (ref.get_type() != Variant::DICTIONARY) {
		return look;
	}
	const String guid = Dictionary(ref).get("guid", "");
	const String path = guid.is_empty() ? String() : UnityProject::get_path(guid);
	if (path.is_empty()) {
		return look;
	}
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_file(path, docs) != OK) {
		return look;
	}
	for (const UnityYAML::Document &doc : docs) {
		if (doc.type_name != "Material") {
			continue;
		}
		const Dictionary &m = doc.data;
		auto color_of = [&](const char *p_name, const Color &p_default) {
			Variant v = _material_property(m, "m_Colors", p_name);
			return v.get_type() == Variant::DICTIONARY ? UnityYAML::to_color(v) : p_default;
		};
		auto float_of = [&](const char *p_name, float p_default) {
			Variant v = _material_property(m, "m_Floats", p_name);
			return v.get_type() == Variant::NIL ? p_default : (float)UnityYAML::to_float(v);
		};
		const String keywords = String(m.get("m_ShaderKeywords", "")) + " " + String(Variant(m.get("m_ValidKeywords", Array())));
		look.face = color_of("_FaceColor", look.face);
		look.outline_width = float_of("_OutlineWidth", 0);
		look.outline_color = color_of("_OutlineColor", look.outline_color);
		look.underlay = keywords.contains("UNDERLAY_ON");
		look.underlay_color = color_of("_UnderlayColor", look.underlay_color);
		look.underlay_offset = Vector2(float_of("_UnderlayOffsetX", 0), float_of("_UnderlayOffsetY", 0));
		look.underlay_softness = float_of("_UnderlaySoftness", 0);
		if (!keywords.contains("OUTLINE_ON") && !keywords.strip_edges().is_empty()) {
			look.outline_width = 0; // The outline is only drawn with its keyword.
		}
		break;
	}
	return look;
}

Control *_make_text(Ctx &p_ctx, const UnityYAML::Document &p_doc, bool p_tmp) {
	const Dictionary &d = p_doc.data;
	String text;
	int size = 14;
	Color color(1, 1, 1, 1);
	int h = 0, v = 0;
	bool wrap = true;
	bool rich = false;
	Ref<Font> font;
	// TextMeshPro only.
	int style = 0, overflow = 0;
	Vector4 margin;
	float char_spacing = 0, word_spacing = 0, line_spacing = 0;
	bool auto_size = false;
	float size_min = 18, size_max = 72;
	TmpMaterialLook look;
	if (p_tmp) {
		text = d.get("m_text", "");
		size = (int)Math::round(UnityYAML::to_float(d.get("m_fontSize", 36), 36));
		color = d.has("m_fontColor") ? _color(d, "m_fontColor") : _color(d, "m_fontColor32");
		const int ha = (int)UnityYAML::to_int(d.get("m_HorizontalAlignment", d.get("m_textAlignment", 1)), 1) & 0xFF;
		const int va = d.has("m_VerticalAlignment") ? (int)UnityYAML::to_int(d["m_VerticalAlignment"]) : ((int)UnityYAML::to_int(d.get("m_textAlignment", 256), 256) & 0xFF00);
		h = ha & 2 ? 1 : (ha & 4 ? 2 : (ha & 8 ? 3 : 0));
		v = va & 512 ? 1 : (va & 1024 ? 2 : 0);
		// Newer files keep the wrap switch as a mode (0 = no wrap), older ones as a flag.
		wrap = d.has("m_TextWrappingMode") ? UnityYAML::to_int(d["m_TextWrappingMode"]) != 0 : UnityYAML::to_int(d.get("m_enableWordWrapping", 1), 1) != 0;
		rich = UnityYAML::to_int(d.get("m_isRichText", 1), 1) != 0;
		style = (int)UnityYAML::to_int(d.get("m_fontStyle", 0));
		overflow = (int)UnityYAML::to_int(d.get("m_overflowMode", 0));
		margin = d.get("m_margin", Variant()).get_type() == Variant::DICTIONARY ? Vector4(UnityYAML::to_float(Dictionary(d["m_margin"]).get("x", 0)), UnityYAML::to_float(Dictionary(d["m_margin"]).get("y", 0)), UnityYAML::to_float(Dictionary(d["m_margin"]).get("z", 0)), UnityYAML::to_float(Dictionary(d["m_margin"]).get("w", 0))) : Vector4();
		char_spacing = UnityYAML::to_float(d.get("m_characterSpacing", 0));
		word_spacing = UnityYAML::to_float(d.get("m_wordSpacing", 0));
		line_spacing = UnityYAML::to_float(d.get("m_lineSpacing", 0));
		auto_size = UnityYAML::to_int(d.get("m_enableAutoSizing", 0)) != 0;
		size_min = UnityYAML::to_float(d.get("m_fontSizeMin", 18), 18);
		size_max = UnityYAML::to_float(d.get("m_fontSizeMax", 72), 72);
		look = _tmp_material_look(d);
		color *= look.face;
		if (UnityYAML::to_int(d.get("m_enableVertexGradient", 0)) != 0 && d.get("m_fontColorGradient", Variant()).get_type() == Variant::DICTIONARY) {
			// A gradient over the glyphs cannot be drawn by a label; the average colour is used.
			Dictionary g = d["m_fontColorGradient"];
			const Color avg = (UnityYAML::to_color(g.get("topLeft", Variant())) + UnityYAML::to_color(g.get("topRight", Variant())) + UnityYAML::to_color(g.get("bottomLeft", Variant())) + UnityYAML::to_color(g.get("bottomRight", Variant()))) * 0.25;
			color *= avg;
			UnityImportReport::count("text:TextMeshPro vertex gradient drawn as its average colour");
		}
		if (overflow >= 4) {
			UnityImportReport::count("text:TextMeshPro overflow mode Scroll/Page/Linked is drawn like Overflow");
		}
		if (UnityYAML::to_float(d.get("m_paragraphSpacing", 0)) != 0) {
			UnityImportReport::count("text:TextMeshPro paragraph spacing is not applied");
		}
		font = _tmp_font(d.get("m_fontAsset", Variant()));
		if (font.is_null()) {
			UnityImportReport::count("text:TextMeshPro font asset without a readable source font file (default font)");
		}
	} else {
		text = d.get("m_Text", "");
		Dictionary fd = d.get("m_FontData", Dictionary());
		size = (int)UnityYAML::to_int(fd.get("m_FontSize", 14), 14);
		color = _color(d, "m_Color");
		const int align = (int)UnityYAML::to_int(fd.get("m_Alignment", 0));
		h = align % 3;
		v = align / 3;
		wrap = UnityYAML::to_int(fd.get("m_HorizontalOverflow", 0)) == 0;
		rich = UnityYAML::to_int(fd.get("m_RichText", 1), 1) != 0;
		font = _font_from(fd.get("m_Font", Variant()));
	}
	// TextMeshPro look: case, bold/italic, spacing (a font variation), underline/strikethrough (rich text).
	const bool bold = style & 1, italic = style & 2, underline = style & 4, strike = style & 64;
	if (style & 16 || style & 32) {
		text = _case_outside_tags(text, true);
		if (style & 32) {
			UnityImportReport::count("text:TextMeshPro small caps are drawn as upper case");
		}
	} else if (style & 8) {
		text = _case_outside_tags(text, false);
	}
	if (p_tmp && (bold || italic || char_spacing != 0 || word_spacing != 0)) {
		Ref<FontVariation> variation;
		variation.instantiate();
		variation->set_base_font(font.is_valid() ? font : ThemeDB::get_singleton()->get_fallback_font());
		if (bold) {
			variation->set_variation_embolden(0.6);
		}
		if (italic) {
			Transform2D skew;
			skew[1].x = 0.25;
			variation->set_variation_transform(skew);
		}
		// Spacing is in hundredths of an em in the file.
		variation->set_spacing(TextServer::SPACING_GLYPH, (int)Math::round(char_spacing * 0.01 * size));
		variation->set_spacing(TextServer::SPACING_SPACE, (int)Math::round(word_spacing * 0.01 * size));
		font = variation;
	}
	const bool use_rich = (rich && text.contains("<")) || (p_tmp && (underline || strike));
	Control *result = nullptr;
	if (use_rich) {
		RichTextLabel *rt = memnew(RichTextLabel);
		rt->set_use_bbcode(true);
		String bb = _rich_text(text);
		if (underline) {
			bb = "[u]" + bb + "[/u]";
		}
		if (strike) {
			bb = "[s]" + bb + "[/s]";
		}
		rt->set_text(bb);
		rt->set_fit_content(false);
		rt->set_scroll_active(false);
		rt->add_theme_font_size_override("normal_font_size", size);
		rt->add_theme_color_override("default_color", color);
		if (font.is_valid()) {
			rt->add_theme_font_override("normal_font", font);
		}
		rt->set_autowrap_mode(wrap ? TextServer::AUTOWRAP_WORD_SMART : TextServer::AUTOWRAP_OFF);
		_text_alignment(nullptr, rt, h, v);
		rt->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		if (line_spacing != 0) {
			rt->add_theme_constant_override("line_separation", (int)Math::round(line_spacing * 0.01 * size));
		}
		result = rt;
	} else {
		Label *label = memnew(Label);
		label->set_text(text);
		label->add_theme_font_size_override("font_size", size);
		label->add_theme_color_override("font_color", color);
		if (font.is_valid()) {
			label->add_theme_font_override("font", font);
		}
		label->set_autowrap_mode(wrap ? TextServer::AUTOWRAP_WORD_SMART : TextServer::AUTOWRAP_OFF);
		// Unity's Overflow mode lets the text run out of its rect; Masking and Truncate cut it, Ellipsis ends it with "...".
		label->set_clip_text(!p_tmp || overflow != 0 || auto_size);
		if (p_tmp && overflow == 1) {
			label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
		} else if (p_tmp && overflow == 3) {
			label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_CHAR);
		}
		_text_alignment(label, nullptr, h, v);
		label->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		// Godot's label adds 3 px between lines by default; Unity's text has the font's line height and only the spacing set in the file.
		label->add_theme_constant_override("line_spacing", (int)Math::round(line_spacing * 0.01 * size));
		result = label;
	}
	if (p_tmp) {
		if (margin != Vector4()) {
			Ref<StyleBoxEmpty> box;
			box.instantiate();
			box->set_content_margin(SIDE_LEFT, margin.x);
			box->set_content_margin(SIDE_TOP, margin.y);
			box->set_content_margin(SIDE_RIGHT, margin.z);
			box->set_content_margin(SIDE_BOTTOM, margin.w);
			result->add_theme_style_override("normal", box);
		}
		if (look.outline_width > 0.001f && look.outline_color.a > 0) {
			result->add_theme_constant_override("outline_size", MAX(1, (int)Math::round(look.outline_width * size * 0.4)));
			result->add_theme_color_override("font_outline_color", look.outline_color);
		}
		if (look.underlay && look.underlay_color.a > 0) {
			const float unit = size * 0.15f;
			result->add_theme_constant_override("shadow_offset_x", (int)Math::round(look.underlay_offset.x * unit));
			result->add_theme_constant_override("shadow_offset_y", (int)Math::round(-look.underlay_offset.y * unit));
			result->add_theme_constant_override("shadow_outline_size", (int)Math::round(look.underlay_softness * size * 0.2));
			result->add_theme_color_override("font_shadow_color", look.underlay_color);
			UnityImportReport::count("text:TextMeshPro underlay drawn as a label shadow (size approximated)");
		}
		if (auto_size) {
			Node *fit = Object::cast_to<Node>(ClassDB::instantiate("TextFit"));
			if (fit) {
				fit->set("min_size", (int)Math::round(size_min));
				fit->set("max_size", (int)Math::round(size_max));
				fit->set_name("TextFit");
				result->add_child(fit);
			} else {
				UnityImportReport::count("text:TextMeshPro auto sizing needs the unity_api module; the saved size is used");
			}
		}
	}
	return result;
}

Control *_make_image(Ctx &p_ctx, const UnityYAML::Document &p_doc) {
	const Dictionary &d = p_doc.data;
	const Color color = _color(d, "m_Color");
	SpriteResult sprite = _sprite(p_ctx, d.get("m_Sprite", Variant()));
	const int type = (int)UnityYAML::to_int(d.get("m_Type", 0));
	Control *result = nullptr;
	if (!sprite.texture.is_valid()) {
		ColorRect *cr = memnew(ColorRect);
		cr->set_color(color);
		result = cr;
	} else if (type == 1 && (sprite.info.border.x + sprite.info.border.y + sprite.info.border.z + sprite.info.border.w) > 0) {
		NinePatchRect *np = memnew(NinePatchRect);
		np->set_texture(sprite.texture);
		np->set_patch_margin(SIDE_LEFT, sprite.info.border.x);
		np->set_patch_margin(SIDE_BOTTOM, sprite.info.border.y);
		np->set_patch_margin(SIDE_RIGHT, sprite.info.border.z);
		np->set_patch_margin(SIDE_TOP, sprite.info.border.w);
		np->set_draw_center(UnityYAML::to_int(d.get("m_FillCenter", 1), 1) != 0);
		np->set_shrink_to_fit(true); // The rect of the RectTransform decides the size, also when it is 0.
		np->set_self_modulate(color);
		if (sprite.info.point_filter) {
			np->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
			UnityImportReport::count("converted:Point filter mode -> texture_filter Nearest");
		}
		result = np;
	} else {
		TextureRect *tr = memnew(TextureRect);
		tr->set_texture(sprite.texture);
		tr->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
		if (type == 2) {
			tr->set_stretch_mode(TextureRect::STRETCH_TILE);
		} else if (UnityYAML::to_int(d.get("m_PreserveAspect", 0)) != 0) {
			tr->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
		} else {
			tr->set_stretch_mode(TextureRect::STRETCH_SCALE);
		}
		tr->set_self_modulate(color);
		if (sprite.info.point_filter) {
			tr->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
			UnityImportReport::count("converted:Point filter mode -> texture_filter Nearest");
		}
		result = tr;
	}
	if (type == 3) {
		// Filled Image (health bars, cooldowns): a shader hides the part that is not filled; scripts change "fill".
		Ref<Shader> &fill_shader = fill_shader_cache;
		if (fill_shader.is_null()) {
			fill_shader.instantiate();
			fill_shader->set_code(
					"shader_type canvas_item;\n"
					"uniform float fill : hint_range(0.0, 1.0) = 1.0;\n"
					"uniform int method = 0;\n"
					"uniform int origin = 0;\n"
					"uniform bool clockwise = true;\n"
					"void fragment() {\n"
					"	bool keep = true;\n"
					"	if (method == 0) { keep = origin == 0 ? UV.x <= fill : UV.x >= 1.0 - fill; }\n"
					"	else if (method == 1) { keep = origin == 0 ? UV.y >= 1.0 - fill : UV.y <= fill; }\n"
					"	else { vec2 p = UV - vec2(0.5); float a = atan(p.x, -p.y) / 6.28318530718; if (a < 0.0) { a += 1.0; } if (!clockwise) { a = 1.0 - a; } keep = a <= fill; }\n"
					"	if (!keep) { discard; }\n"
					"}\n");
		}
		Ref<ShaderMaterial> mat;
		mat.instantiate();
		mat->set_shader(fill_shader);
		mat->set_shader_parameter("fill", UnityYAML::to_float(d.get("m_FillAmount", 1), 1));
		mat->set_shader_parameter("method", (int)UnityYAML::to_int(d.get("m_FillMethod", 0)));
		mat->set_shader_parameter("origin", (int)UnityYAML::to_int(d.get("m_FillOrigin", 0)));
		mat->set_shader_parameter("clockwise", UnityYAML::to_int(d.get("m_FillClockwise", 1), 1) != 0);
		result->set_material(mat);
	}
	result->set_mouse_filter(UnityYAML::to_int(d.get("m_RaycastTarget", 1), 1) != 0 ? Control::MOUSE_FILTER_STOP : Control::MOUSE_FILTER_IGNORE);
	return result;
}

Control *_make_raw_image(Ctx &p_ctx, const UnityYAML::Document &p_doc) {
	const Dictionary &d = p_doc.data;
	TextureRect *tr = memnew(TextureRect);
	if (d.get("m_Texture", Variant()).get_type() == Variant::DICTIONARY) {
		const String guid = Dictionary(d["m_Texture"]).get("guid", "");
		const String path = guid.is_empty() ? String() : UnityProject::get_path(guid);
		if (!path.is_empty() && path.get_extension().to_lower() == "rendertexture") {
			// A Render Texture: the camera that fills it is a SubViewport in the scene; the link hands its image to this rectangle.
			if (ClassDB::class_exists("UnityRenderTextureLink")) {
				Node *link = Object::cast_to<Node>(ClassDB::instantiate("UnityRenderTextureLink"));
				link->set("guid", guid);
				link->set_name("RenderTextureLink");
				tr->add_child(link, true);
				UnityImportReport::count("converted:RawImage with a Render Texture -> TextureRect linked to the camera's SubViewport");
			}
		} else if (!path.is_empty()) {
			tr->set_texture(ResourceLoader::load(path, "Texture2D"));
		}
	}
	tr->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	tr->set_self_modulate(_color(d, "m_Color"));
	tr->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	return tr;
}

Control *_build(Ctx &p_ctx, const Node3D *p_src, int p_depth) {
	if (p_depth > 100) {
		return nullptr;
	}
	Vector<UnityYAML::Document> docs = _docs_of(p_src);
	const UnityYAML::Document *rect = _find(docs, UnityUGUIConverter::RECT_TRANSFORM);
	const UnityYAML::Document *image = _find(docs, UnityUGUIConverter::IMAGE);
	const UnityYAML::Document *raw = _find(docs, UnityUGUIConverter::RAW_IMAGE);
	const UnityYAML::Document *text = _find(docs, UnityUGUIConverter::TEXT);
	const UnityYAML::Document *tmp = _find(docs, UnityUGUIConverter::TMP_TEXT);
	const UnityYAML::Document *button = _find(docs, UnityUGUIConverter::BUTTON);
	const UnityYAML::Document *toggle = _find(docs, UnityUGUIConverter::TOGGLE);
	const UnityYAML::Document *slider = _find(docs, UnityUGUIConverter::SLIDER);
	const UnityYAML::Document *input = _find(docs, UnityUGUIConverter::INPUT_FIELD);
	const UnityYAML::Document *group = _find(docs, UnityUGUIConverter::CANVAS_GROUP);
	const UnityYAML::Document *dropdown = _find(docs, UnityUGUIConverter::DROPDOWN);
	const UnityYAML::Document *scroll = _find(docs, UnityUGUIConverter::SCROLL_RECT);
	const UnityYAML::Document *scrollbar = _find(docs, UnityUGUIConverter::SCROLLBAR);
	const UnityYAML::Document *mask = _find(docs, UnityUGUIConverter::MASK);
	Dictionary ui; // For the C# runtime: events and references of interactive components.

	Control *c = nullptr;
	if (button) {
		Button *b = memnew(Button);
		_style_selectable(b, *button, image, p_ctx, false);
		b->set_disabled(UnityYAML::to_int(button->data.get("m_Interactable", 1), 1) == 0);
		b->set_focus_mode(Control::FOCUS_NONE);
		Dictionary info = _persistent_calls(button->data.get("m_OnClick", Variant()));
		ui["Button"] = info;
		c = b;
	} else if (toggle) {
		Button *b = memnew(Button);
		b->set_toggle_mode(true);
		b->set_pressed_no_signal(UnityYAML::to_int(toggle->data.get("m_IsOn", 1), 1) != 0);
		b->set_disabled(UnityYAML::to_int(toggle->data.get("m_Interactable", 1), 1) == 0);
		b->set_focus_mode(Control::FOCUS_NONE);
		Ref<StyleBoxEmpty> none;
		none.instantiate();
		for (const char *style : { "normal", "hover", "pressed", "hover_pressed", "disabled", "focus" }) {
			b->add_theme_style_override(style, none);
		}
		Dictionary info = _persistent_calls(toggle->data.get("onValueChanged", Variant()));
		info["is_on"] = UnityYAML::to_int(toggle->data.get("m_IsOn", 1), 1) != 0;
		info["graphic"] = _node_path(p_src, toggle->data.get("graphic", Variant()));
		ui["Toggle"] = info;
		// The check mark follows the state.
		if (const Node3D *graphic = _ref_node(p_src, toggle->data.get("graphic", Variant()))) {
			(void)graphic;
		}
		c = b;
	} else if (slider) {
		const int dir = (int)UnityYAML::to_int(slider->data.get("m_Direction", 0));
		HSlider *hs = nullptr;
		Slider *s = nullptr;
		if (dir >= 2) {
			s = memnew(VSlider);
		} else {
			hs = memnew(HSlider);
			s = hs;
		}
		s->set_min(UnityYAML::to_float(slider->data.get("m_MinValue", 0)));
		s->set_max(UnityYAML::to_float(slider->data.get("m_MaxValue", 1), 1));
		s->set_step(UnityYAML::to_int(slider->data.get("m_WholeNumbers", 0)) != 0 ? 1.0 : 0.0);
		s->set_value_no_signal(UnityYAML::to_float(slider->data.get("m_Value", 0)));
		s->set_editable(UnityYAML::to_int(slider->data.get("m_Interactable", 1), 1) != 0);
		s->set_focus_mode(Control::FOCUS_NONE);
		// Unity's own child objects (background, fill, handle) draw the slider; Godot's drawing is switched off.
		Ref<StyleBoxEmpty> none;
		none.instantiate();
		for (const char *style : { "slider", "grabber_area", "grabber_area_highlight" }) {
			s->add_theme_style_override(style, none);
		}
		Ref<ImageTexture> blank = ImageTexture::create_from_image(Image::create_empty(1, 1, false, Image::FORMAT_RGBA8));
		for (const char *icon : { "grabber", "grabber_highlight", "grabber_disabled", "tick" }) {
			s->add_theme_icon_override(icon, blank);
		}
		Dictionary info = _persistent_calls(slider->data.get("m_OnValueChanged", Variant()));
		info["direction"] = dir;
		info["fill_rect"] = _node_path(p_src, slider->data.get("m_FillRect", Variant()));
		info["handle_rect"] = _node_path(p_src, slider->data.get("m_HandleRect", Variant()));
		ui["Slider"] = info;
		c = s;
	} else if (input) {
		LineEdit *le = memnew(LineEdit);
		le->set_text(input->data.get("m_Text", ""));
		const Node3D *placeholder = _ref_node(p_src, input->data.get("m_Placeholder", Variant()));
		le->set_placeholder(_text_of(placeholder));
		le->set_max_length((int)UnityYAML::to_int(input->data.get("m_CharacterLimit", 0)));
		le->set_editable(UnityYAML::to_int(input->data.get("m_Interactable", 1), 1) != 0);
		le->set_secret(UnityYAML::to_int(input->data.get("m_ContentType", 0)) == 7);
		le->set_flat(true);
		Dictionary info = _persistent_calls(input->data.get("m_OnValueChanged", Variant()));
		info["text_component"] = _node_path(p_src, input->data.get("m_TextComponent", Variant()));
		info["placeholder"] = _node_path(p_src, input->data.get("m_Placeholder", Variant()));
		ui["InputField"] = info;
		c = le;
	} else if (dropdown) {
		OptionButton *ob = memnew(OptionButton);
		Array options = Dictionary(dropdown->data.get("m_Options", Dictionary())).get("m_Options", Array());
		for (const Variant &v : options) {
			ob->add_item(Dictionary(v).get("m_Text", ""));
		}
		const int value = (int)UnityYAML::to_int(dropdown->data.get("m_Value", 0));
		if (value >= 0 && value < ob->get_item_count()) {
			ob->select(value);
		}
		ob->set_disabled(UnityYAML::to_int(dropdown->data.get("m_Interactable", 1), 1) == 0);
		ob->set_focus_mode(Control::FOCUS_NONE);
		// Unity's own children draw the closed dropdown (caption, arrow); Godot's drawing is switched off.
		Ref<StyleBoxEmpty> none;
		none.instantiate();
		for (const char *style : { "normal", "hover", "pressed", "hover_pressed", "disabled", "focus" }) {
			ob->add_theme_style_override(style, none);
		}
		for (const char *color : { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "font_disabled_color" }) {
			ob->add_theme_color_override(color, Color(1, 1, 1, 0));
		}
		ob->add_theme_icon_override("arrow", ImageTexture::create_from_image(Image::create_empty(1, 1, false, Image::FORMAT_RGBA8)));
		Dictionary info = _persistent_calls(dropdown->data.get("m_OnValueChanged", Variant()));
		info["caption_text"] = _node_path(p_src, dropdown->data.get("m_CaptionText", Variant()));
		info["caption_image"] = _node_path(p_src, dropdown->data.get("m_CaptionImage", Variant()));
		info["template"] = _node_path(p_src, dropdown->data.get("m_Template", Variant()));
		Array texts;
		for (const Variant &v : options) {
			texts.push_back(Dictionary(v).get("m_Text", ""));
		}
		info["options"] = texts;
		ui["Dropdown"] = info;
		// The caption already shows the selected option in the imported scene.
		c = ob;
	} else if (text || tmp) {
		c = _make_text(p_ctx, text ? *text : *tmp, tmp != nullptr);
	} else if (raw) {
		c = _make_raw_image(p_ctx, *raw);
	} else if (image && _enabled(image)) {
		c = _make_image(p_ctx, *image);
	} else {
		c = memnew(Control);
		c->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	}
	// A graphic next to a text or an interactive component (rare): the picture is kept as a background child.
	c->set_name(p_src->get_name());
	_apply_rect(c, rect);
	if (mask) {
		c->set_clip_contents(true);
	}
	if (group) {
		const real_t alpha = UnityYAML::to_float(group->data.get("m_Alpha", 1), 1);
		c->set_modulate(Color(1, 1, 1, alpha));
		if (UnityYAML::to_int(group->data.get("m_BlocksRaycasts", 1), 1) == 0) {
			c->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		}
	}
	if (scroll) {
		const Dictionary &d = scroll->data;
		Dictionary s;
		s["content"] = _node_path(p_src, d.get("m_Content", Variant()));
		s["viewport"] = _node_path(p_src, d.get("m_Viewport", Variant()));
		s["horizontal_scrollbar"] = _node_path(p_src, d.get("m_HorizontalScrollbar", Variant()));
		s["vertical_scrollbar"] = _node_path(p_src, d.get("m_VerticalScrollbar", Variant()));
		s["horizontal"] = UnityYAML::to_int(d.get("m_Horizontal", 1), 1) != 0;
		s["vertical"] = UnityYAML::to_int(d.get("m_Vertical", 1), 1) != 0;
		s["movement_type"] = UnityYAML::to_int(d.get("m_MovementType", 1), 1);
		s["inertia"] = UnityYAML::to_int(d.get("m_Inertia", 1), 1) != 0;
		s["deceleration_rate"] = UnityYAML::to_float(d.get("m_DecelerationRate", 0.135), 0.135);
		s["sensitivity"] = UnityYAML::to_float(d.get("m_ScrollSensitivity", 1), 1);
		s["elasticity"] = UnityYAML::to_float(d.get("m_Elasticity", 0.1), 0.1);
		s["horizontal_visibility"] = UnityYAML::to_int(d.get("m_HorizontalScrollbarVisibility", 0));
		s["vertical_visibility"] = UnityYAML::to_int(d.get("m_VerticalScrollbarVisibility", 0));
		s["enabled"] = _enabled(scroll);
		Dictionary changed = _persistent_calls(d.get("m_OnValueChanged", Variant()));
		s["calls"] = changed["calls"];
		ui["Scroll"] = s;
	}
	if (scrollbar) {
		const Dictionary &d = scrollbar->data;
		Dictionary s;
		s["handle"] = _node_path(p_src, d.get("m_HandleRect", Variant()));
		s["direction"] = UnityYAML::to_int(d.get("m_Direction", 0));
		s["value"] = UnityYAML::to_float(d.get("m_Value", 0));
		s["size"] = UnityYAML::to_float(d.get("m_Size", 0.2), 0.2);
		s["steps"] = UnityYAML::to_int(d.get("m_NumberOfSteps", 0));
		Dictionary changed = _persistent_calls(d.get("m_OnValueChanged", Variant()));
		s["calls"] = changed["calls"];
		ui["Scrollbar"] = s;
	}
	if (const UnityYAML::Document *lg = _find(docs, UnityUGUIConverter::LAYOUT_GROUP)) {
		const Dictionary &d = lg->data;
		Dictionary l;
		l["type"] = UnityUGUIConverter::layout_group_type(*lg);
		l["padding"] = d.get("m_Padding", Dictionary());
		l["spacing"] = d.get("m_Spacing", 0);
		l["alignment"] = UnityYAML::to_int(d.get("m_ChildAlignment", 0));
		l["control_w"] = UnityYAML::to_int(d.get("m_ChildControlWidth", 1), 1) != 0;
		l["control_h"] = UnityYAML::to_int(d.get("m_ChildControlHeight", 1), 1) != 0;
		l["expand_w"] = UnityYAML::to_int(d.get("m_ChildForceExpandWidth", 1), 1) != 0;
		l["expand_h"] = UnityYAML::to_int(d.get("m_ChildForceExpandHeight", 1), 1) != 0;
		l["scale_w"] = UnityYAML::to_int(d.get("m_ChildScaleWidth", 0)) != 0;
		l["scale_h"] = UnityYAML::to_int(d.get("m_ChildScaleHeight", 0)) != 0;
		l["reverse"] = UnityYAML::to_int(d.get("m_ReverseArrangement", 0)) != 0;
		l["enabled"] = _enabled(lg);
		if (String(l["type"]) == "Grid") {
			l["cell_size"] = UnityYAML::to_vector2(d.get("m_CellSize", Variant()), Vector2(100, 100));
			l["grid_spacing"] = UnityYAML::to_vector2(d.get("m_Spacing", Variant()), Vector2());
			l["spacing"] = 0;
			l["start_corner"] = UnityYAML::to_int(d.get("m_StartCorner", 0));
			l["start_axis"] = UnityYAML::to_int(d.get("m_StartAxis", 0));
			l["constraint"] = UnityYAML::to_int(d.get("m_Constraint", 0));
			l["constraint_count"] = UnityYAML::to_int(d.get("m_ConstraintCount", 2), 2);
		}
		ui["Layout"] = l;
	}
	if (const UnityYAML::Document *fit = _find(docs, UnityUGUIConverter::CONTENT_SIZE_FITTER)) {
		Dictionary f;
		f["horizontal"] = UnityYAML::to_int(fit->data.get("m_HorizontalFit", 0));
		f["vertical"] = UnityYAML::to_int(fit->data.get("m_VerticalFit", 0));
		f["enabled"] = _enabled(fit);
		ui["Fitter"] = f;
	}
	if (const UnityYAML::Document *le = _find(docs, UnityUGUIConverter::LAYOUT_ELEMENT)) {
		Dictionary e;
		for (const char *key : { "m_MinWidth", "m_MinHeight", "m_PreferredWidth", "m_PreferredHeight", "m_FlexibleWidth", "m_FlexibleHeight" }) {
			e[String(key).substr(2)] = UnityYAML::to_float(le->data.get(key, -1), -1);
		}
		e["ignore"] = UnityYAML::to_int(le->data.get("m_IgnoreLayout", 0)) != 0;
		e["enabled"] = _enabled(le);
		ui["LayoutElement"] = e;
	}
	for (const UnityYAML::Document &d : docs) {
		if (UnityUGUIConverter::kind_of(d) == UnityUGUIConverter::UNSUPPORTED) {
			const UnityPackageScripts::Entry *known = UnityUGUIConverter::package_script_of(d.data);
			UnityImportReport::count("ui:" + (known ? String(known->name) : d.type_name) + " (layout is kept as saved, behavior not converted)");
		}
	}
	if (!ui.is_empty()) {
		c->set_meta("unity_ui", ui);
	}
	c->set_visible(p_src->is_visible() && p_src->get_process_mode() != Node::PROCESS_MODE_DISABLED);
	if (p_depth > 0) {
		// A Canvas on a child object (override sorting) that is switched off hides everything below it.
		const UnityYAML::Document *child_canvas = _find(docs, UnityUGUIConverter::CANVAS);
		if (child_canvas && UnityYAML::to_int(child_canvas->data.get("m_Enabled", 1), 1) == 0) {
			c->set_visible(false);
			UnityImportReport::count("component:Canvas disabled in Unity (kept hidden, Canvas.enabled shows it)");
		}
		// Override Sorting: the nested canvas is drawn at its own sorting order among the other canvases of the root canvas.
		if (child_canvas && UnityYAML::to_int(child_canvas->data.get("m_OverrideSorting", 0)) != 0) {
			c->set_z_as_relative(false);
			c->set_z_index(CLAMP((int)UnityYAML::to_int(child_canvas->data.get("m_SortingOrder", 0)), -4096, 4096));
			UnityImportReport::count("ui:Canvas Override Sorting converted to z_index (the sorting layer of the canvas is ignored)");
		}
	}
	c->set_process_mode(p_src->get_process_mode());
	for (const char *key : { "unity_components", "unity_tag", "unity_layer", "unity_builtin_components", "_unity_2d" }) {
		if (p_src->has_meta(key)) {
			c->set_meta(key, p_src->get_meta(key));
		}
	}
	c->set_meta("unity_go", true);

	// Nodes that are no 3D objects (the UIDocument of a UI Toolkit component on this object) move over to the control.
	for (int i = p_src->get_child_count() - 1; i >= 0; i--) {
		Node *other = p_src->get_child(i);
		if (!Object::cast_to<Node3D>(other)) {
			const_cast<Node3D *>(p_src)->remove_child(other);
			c->add_child(other, true);
			c->move_child(other, 0);
		}
	}
	for (int i = 0; i < p_src->get_child_count(); i++) {
		const Node3D *child = Object::cast_to<Node3D>(p_src->get_child(i));
		if (!child) {
			continue;
		}
		if (!_find(_docs_of(child), UnityUGUIConverter::RECT_TRANSFORM)) {
			// A world object below a UI object (a character portrait with its camera, a prefab instance): it is not UI, but it
			// stays in the tree below the Control so that its scripts and children exist; the 2D conversion turns it into 2D nodes.
			UnityImportReport::count("ui:non-UI object below a Canvas kept as world content: " + String(child->get_name()));
			Node3D *world = const_cast<Node3D *>(child);
			const_cast<Node3D *>(p_src)->remove_child(world);
			c->add_child(world, true);
			i--;
			continue;
		}
		Control *cc = _build(p_ctx, child, p_depth + 1);
		if (cc) {
			c->add_child(cc, true);
		}
	}
	return c;
}

bool _has_rect(const Node *p_node) {
	return p_node && _find(_docs_of(p_node), UnityUGUIConverter::RECT_TRANSFORM) != nullptr;
}

void _collect_roots(Node *p_node, Vector<Node3D *> &r_roots) {
	Node3D *n3 = Object::cast_to<Node3D>(p_node);
	if (n3 && _has_rect(n3) && !_has_rect(p_node->get_parent())) {
		r_roots.push_back(n3);
		return;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_roots(p_node->get_child(i), r_roots);
	}
}

} // namespace

const UnityPackageScripts::Entry *UnityUGUIConverter::package_script_of(const Dictionary &p_data) {
	Variant script = p_data.get("m_Script", Variant());
	if (script.get_type() != Variant::DICTIONARY) {
		return nullptr;
	}
	return UnityPackageScripts::find(String(Dictionary(script).get("guid", "")));
}

UnityUGUIConverter::Kind UnityUGUIConverter::kind_of(const UnityYAML::Document &p_doc) {
	switch (p_doc.class_id) {
		case 223:
			return CANVAS;
		case 224:
			return RECT_TRANSFORM;
		case 222:
			return CANVAS_RENDERER;
		case 225:
			return CANVAS_GROUP;
		case 114:
			break;
		default:
			return NONE;
	}
	const Dictionary &d = p_doc.data;
	if (d.has("m_OnClick")) {
		return BUTTON;
	}
	if (d.has("m_IsOn")) {
		return TOGGLE;
	}
	if (d.has("m_FillRect") && d.has("m_MinValue")) {
		return SLIDER;
	}
	if (d.has("m_TextComponent") && (d.has("m_CaretBlinkRate") || d.has("m_CharacterLimit"))) {
		return INPUT_FIELD;
	}
	if (d.has("m_FontData")) {
		return TEXT;
	}
	if (d.has("m_text") && d.has("m_fontSize")) {
		return TMP_TEXT;
	}
	if (d.has("m_UVRect") && d.has("m_Texture")) {
		return RAW_IMAGE;
	}
	if (d.has("m_Sprite") && d.has("m_Type") && d.has("m_RaycastTarget")) {
		return IMAGE;
	}
	if (d.has("m_UiScaleMode")) {
		return CANVAS_SCALER;
	}
	if (d.has("m_ShowMaskGraphic") || (d.has("m_Padding") && d.has("m_Softness"))) {
		return MASK;
	}
	if (d.has("m_Template") && d.has("m_Options")) {
		return DROPDOWN;
	}
	if (d.has("m_Content") && d.has("m_ScrollSensitivity")) {
		return SCROLL_RECT;
	}
	if (d.has("m_HandleRect") && d.has("m_NumberOfSteps")) {
		return SCROLLBAR;
	}
	if (d.has("m_ChildAlignment") && d.has("m_Padding") && (d.has("m_Spacing") || d.has("m_CellSize"))) {
		return LAYOUT_GROUP;
	}
	if (d.has("m_HorizontalFit") && d.has("m_VerticalFit")) {
		return CONTENT_SIZE_FITTER;
	}
	if (d.has("m_MinWidth") && d.has("m_FlexibleWidth")) {
		return LAYOUT_ELEMENT;
	}
	if (d.has("m_BlockingObjects") || d.has("m_FirstSelected") || d.has("m_HorizontalAxis") || d.has("m_IgnoreLayout") || d.has("m_Navigation")) {
		return IGNORED;
	}
	if (d.has("m_Content") || d.has("m_ChildAlignment") || d.has("m_Spacing") || d.has("m_CellSize") || d.has("m_Options")) {
		return UNSUPPORTED;
	}
	// More scripts of the uGUI and TextMesh Pro packages (Unity 6 keeps them in the package cache, so their GUIDs are not in
	// Assets). They are recognised by their fields, like the ones above, so they are not reported as missing scripts.
	if (d.has("m_EffectColor") || d.has("m_AspectMode") || d.has("m_Delegates")) {
		return UNSUPPORTED; // Outline, Shadow, AspectRatioFitter, EventTrigger: not converted, counted in the report.
	}
	if (d.has("m_AllowSwitchOff") || (d.has("m_fontAsset") && !d.has("m_text")) || d.has("m_ParentTMPText")) {
		return IGNORED; // ToggleGroup, TMP sub meshes.
	}
	// Last: the script's GUID. A script of the uGUI package that none of the shapes above caught is still not a game script.
	const UnityPackageScripts::Entry *known = package_script_of(d);
	if (known && String(known->package) == "com.unity.ugui") {
		const String name = known->name;
		if (name == "GraphicRaycaster" || name == "EventSystem" || name == "StandaloneInputModule" || name == "Physics2DRaycaster" || name == "PanelEventHandler" || name.begins_with("TMP_")) {
			return IGNORED;
		}
		return UNSUPPORTED;
	}
	return NONE;
}

String UnityUGUIConverter::layout_group_type(const UnityYAML::Document &p_doc) {
	const Dictionary &d = p_doc.data;
	String guid;
	if (d.get("m_Script", Variant()).get_type() == Variant::DICTIONARY) {
		guid = Dictionary(d["m_Script"]).get("guid", "");
	}
	// The scripts of the uGUI package have fixed guids; the three groups share most serialized fields.
	if (guid == "8a8695521f0d02e499659fee002a26c2" || d.has("m_CellSize")) {
		return "Grid";
	}
	if (guid == "30649d3a9faa99c48a7b1166b86bf2a0") {
		return "Horizontal";
	}
	if (guid == "59f8146938fff824cb5fd77236b75775") {
		return "Vertical";
	}
	UnityImportReport::count("ui:layout group of unknown type treated as vertical");
	return "Vertical";
}

void UnityUGUIConverter::stash(Node3D *p_node, const UnityYAML::Document &p_component) {
	Array list = p_node->get_meta(STASH_META, Array());
	Dictionary d;
	d["class_id"] = p_component.class_id;
	d["file_id"] = p_component.file_id;
	d["type_name"] = p_component.type_name;
	d["data"] = p_component.data;
	list.push_back(d);
	p_node->set_meta(STASH_META, list);
}

bool UnityUGUIConverter::has_ui(const Node *p_root) {
	if (p_root->has_meta(STASH_META)) {
		return true;
	}
	for (int i = 0; i < p_root->get_child_count(); i++) {
		if (has_ui(p_root->get_child(i))) {
			return true;
		}
	}
	return false;
}

const Vector<String> &UnityUGUIConverter::reference_keys() {
	static Vector<String> keys;
	if (keys.is_empty()) {
		for (const char *k : { "m_OnClick", "onValueChanged", "m_OnValueChanged", "m_OnEndEdit", "graphic", "m_FillRect", "m_HandleRect", "m_TextComponent", "m_Placeholder", "m_TargetGraphic", "m_Content", "m_Viewport", "m_HorizontalScrollbar", "m_VerticalScrollbar", "m_CaptionText", "m_CaptionImage", "m_ItemText", "m_Template" }) {
			keys.push_back(k);
		}
	}
	return keys;
}

// Unity gives a click to the nearest object with a click handler above the graphic that was hit, so the graphics below a button
// (an arrow overlay with Raycast Target on) must not swallow it: they pass it on to their parent. Graphics outside of any
// interactive control keep blocking what lies behind them.
static void _pass_clicks_up(Node *p_node, bool p_under_interactive) {
	Control *c = Object::cast_to<Control>(p_node);
	bool interactive = false;
	if (c) {
		interactive = Object::cast_to<BaseButton>(c) || Object::cast_to<Range>(c) || Object::cast_to<ScrollContainer>(c) || Object::cast_to<LineEdit>(c) || Object::cast_to<TextEdit>(c);
		if (p_under_interactive && !interactive && c->get_mouse_filter() == Control::MOUSE_FILTER_STOP) {
			c->set_mouse_filter(Control::MOUSE_FILTER_PASS);
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_pass_clicks_up(p_node->get_child(i), p_under_interactive || interactive);
	}
}

// 3D objects below a Screen Space - Camera or World Space canvas (a character portrait made of meshes) live in the canvas's own
// space: pixels, with the canvas as a real object in the world. They move under one holder that carries that transform; at runtime
// the compat layer places it (camera, plane distance, canvas scale factor) for Screen Space - Camera, a World Space canvas keeps
// the transform of its object.
static void _move_world_content(CanvasLayer *p_layer, const Dictionary &p_canvas, const Transform3D &p_canvas_transform) {
	const int mode = (int)UnityYAML::to_int(p_canvas.get("m_RenderMode", 0));
	if (mode != 1 && mode != 2) {
		return;
	}
	Vector<Node3D *> found;
	LocalVector<Node *> stack;
	stack.push_back(p_layer);
	while (!stack.is_empty()) {
		Node *n = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		for (int i = 0; i < n->get_child_count(); i++) {
			Node *c = n->get_child(i);
			Node3D *c3 = Object::cast_to<Node3D>(c);
			if (c3) {
				found.push_back(c3); // Everything below it comes along.
			} else {
				stack.push_back(c);
			}
		}
	}
	if (found.is_empty()) {
		return;
	}
	Node3D *holder = memnew(Node3D);
	holder->set_name("CanvasSpace");
	for (Node3D *n : found) {
		n->get_parent()->remove_child(n);
		holder->add_child(n, true);
	}
	Dictionary info;
	info["mode"] = mode;
	info["plane_distance"] = UnityYAML::to_float(p_canvas.get("m_PlaneDistance", 100), 100);
	if (p_canvas.get("m_Camera", Variant()).get_type() == Variant::DICTIONARY) {
		info["camera"] = UnityYAML::to_int(Dictionary(p_canvas["m_Camera"]).get("fileID", 0));
	}
	info["rotation"] = p_canvas_transform.basis.get_rotation_quaternion();
	holder->set_meta("unity_canvas_space", info);
	// The transform the canvas has in the file (for Screen Space - Camera the one Unity computed last): kept for a World Space canvas
	// and for a camera canvas whose own camera is one of its children (no placement from that camera is possible then).
	holder->set_transform(p_canvas_transform);
	p_layer->add_child(holder, true);
	UnityImportReport::count("ui:3D objects below a " + String(mode == 1 ? "Screen Space - Camera" : "World Space") + " canvas placed in the canvas space (" + itos(found.size()) + " roots)");
}

Node *UnityUGUIConverter::convert(Node *p_root, UnityPhysicsConverter::Host *p_host) {
	if (!has_ui(p_root)) {
		return p_root;
	}
	Ctx ctx;
	ctx.host = p_host;
	ctx.source_root = p_root;
	Vector<Node3D *> roots;
	_collect_roots(p_root, roots);
	Node *result = p_root;
	for (Node3D *src : roots) {
		Vector<UnityYAML::Document> docs = _docs_of(src);
		const UnityYAML::Document *canvas = _find(docs, CANVAS);
		Control *ui = _build(ctx, src, 0);
		if (!ui) {
			continue;
		}
		Node *replacement = ui;
		if (canvas) {
			// The Canvas object becomes the CanvasLayer, its Controls anchor to the viewport.
			CanvasLayer *layer = memnew(CanvasLayer);
			layer->set_name(src->get_name());
			layer->set_layer((int)UnityYAML::to_int(canvas->data.get("m_SortingOrder", 0)));
			if (UnityYAML::to_int(canvas->data.get("m_RenderMode", 0)) == 2) {
				UnityImportReport::count("ui:world-space Canvas shown as a screen overlay");
			}
			if (UnityYAML::to_int(canvas->data.get("m_RenderMode", 0)) == 1 && canvas->data.get("m_Camera", Variant()).get_type() == Variant::DICTIONARY) {
				// Screen Space - Camera: the canvas belongs to that camera (an overlay camera of a stack draws it).
				const int64_t camera_id = UnityYAML::to_int(Dictionary(canvas->data["m_Camera"]).get("fileID", 0));
				if (camera_id != 0) {
					layer->set_meta("unity_canvas_camera", camera_id);
				}
			}
			while (ui->get_child_count() > 0) {
				Node *child = ui->get_child(0);
				ui->remove_child(child);
				layer->add_child(child, true);
			}
			for (const char *key : { "unity_components", "unity_tag", "unity_layer", "unity_go" }) {
				if (ui->has_meta(key)) {
					layer->set_meta(key, ui->get_meta(key));
				}
			}
			layer->set_process_mode(ui->get_process_mode());
			layer->set_visible(ui->is_visible() && UnityYAML::to_int(canvas->data.get("m_Enabled", 1), 1) != 0);
			if (UnityYAML::to_int(canvas->data.get("m_Enabled", 1), 1) == 0) {
				UnityImportReport::count("component:Canvas disabled in Unity (kept hidden, Canvas.enabled shows it)");
			}
			if (const UnityYAML::Document *scaler = _find(docs, CANVAS_SCALER)) {
				Dictionary s;
				s["mode"] = UnityYAML::to_int(scaler->data.get("m_UiScaleMode", 0));
				s["reference_resolution"] = UnityYAML::to_vector2(scaler->data.get("m_ReferenceResolution", Variant()), Vector2(800, 600));
				s["match"] = UnityYAML::to_float(scaler->data.get("m_MatchWidthOrHeight", 0));
				s["scale_factor"] = UnityYAML::to_float(scaler->data.get("m_ScaleFactor", 1), 1);
				s["screen_match_mode"] = UnityYAML::to_int(scaler->data.get("m_ScreenMatchMode", 0));
				layer->set_meta("unity_canvas_scaler", s);
			}
			memdelete(ui);
			_move_world_content(layer, canvas->data, src->get_transform());
			replacement = layer;
			UnityImportReport::count("ui:Canvas");
		}
		_pass_clicks_up(replacement, false);
		Node *parent = src->get_parent();
		if (parent) {
			const int index = src->get_index();
			parent->remove_child(src);
			parent->add_child(replacement, true);
			parent->move_child(replacement, index);
		} else {
			result = replacement;
		}
		memdelete(src);
	}
	return result;
}
