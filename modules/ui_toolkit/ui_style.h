/**************************************************************************/
/*  ui_style.h                                                            */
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

#pragma once

#include "core/math/color.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"

class Texture2D;

namespace UITK {

// A length as written in USS: `auto`, `none`, `12px` or `50%`.
struct Length {
	enum Unit {
		AUTO,
		PX,
		PERCENT,
		NONE,
	};

	Unit unit = AUTO;
	float value = 0.0f;

	static Length px(float p_value) {
		Length l;
		l.unit = PX;
		l.value = p_value;
		return l;
	}
	static Length percent(float p_value) {
		Length l;
		l.unit = PERCENT;
		l.value = p_value;
		return l;
	}
	static Length none() {
		Length l;
		l.unit = NONE;
		return l;
	}

	bool is_definite() const { return unit == PX || unit == PERCENT; }
	// Pixels for a given basis (the parent's size on the same axis). Returns p_default for auto and none.
	float resolve(float p_basis, float p_default = 0.0f) const {
		switch (unit) {
			case PX:
				return value;
			case PERCENT:
				return p_basis * value / 100.0f;
			default:
				return p_default;
		}
	}
};

enum FlexDirection {
	DIR_ROW,
	DIR_ROW_REVERSE,
	DIR_COLUMN,
	DIR_COLUMN_REVERSE,
};

enum FlexWrap {
	WRAP_NONE,
	WRAP_WRAP,
	WRAP_WRAP_REVERSE,
};

enum AlignItems {
	ALIGN_AUTO,
	ALIGN_FLEX_START,
	ALIGN_FLEX_END,
	ALIGN_CENTER,
	ALIGN_STRETCH,
};

enum JustifyContent {
	JUSTIFY_FLEX_START,
	JUSTIFY_FLEX_END,
	JUSTIFY_CENTER,
	JUSTIFY_SPACE_BETWEEN,
	JUSTIFY_SPACE_AROUND,
	JUSTIFY_SPACE_EVENLY,
};

enum Position {
	POSITION_RELATIVE,
	POSITION_ABSOLUTE,
};

enum BackgroundScale {
	BG_STRETCH_TO_FILL,
	BG_SCALE_AND_CROP,
	BG_SCALE_TO_FIT,
};

// `background-size`: auto (image size), contain, cover or one/two lengths.
enum BackgroundSizeMode {
	BGSIZE_NONE, // not set: -unity-background-scale-mode decides
	BGSIZE_AUTO,
	BGSIZE_CONTAIN,
	BGSIZE_COVER,
	BGSIZE_LENGTH,
};

enum FontStyle {
	FONT_NORMAL,
	FONT_ITALIC,
	FONT_BOLD,
	FONT_BOLD_ITALIC,
};

enum TextAlign {
	TEXT_UPPER_LEFT,
	TEXT_UPPER_CENTER,
	TEXT_UPPER_RIGHT,
	TEXT_MIDDLE_LEFT,
	TEXT_MIDDLE_CENTER,
	TEXT_MIDDLE_RIGHT,
	TEXT_LOWER_LEFT,
	TEXT_LOWER_CENTER,
	TEXT_LOWER_RIGHT,
};

// One entry of `transition` / `transition-property` & co.
struct Transition {
	String property; // "all" or a property name
	float duration = 0.0f; // seconds
	float delay = 0.0f;
	String easing = "ease";
};

// Everything USS can set on one element, after the cascade. One of these lives in the metadata `_uitk_style` of every
// element so the flex layout of the parent can read it.
class UIComputedStyle : public RefCounted {
	GDCLASS(UIComputedStyle, RefCounted);

public:
	// Layout.
	Length width, height;
	Length min_width, min_height;
	Length max_width = Length::none(), max_height = Length::none();
	Length margin[4]; // left, top, right, bottom
	Length padding[4];
	float border_width[4] = { 0, 0, 0, 0 };
	float flex_grow = 0.0f;
	float flex_shrink = 1.0f;
	Length flex_basis;
	AlignItems align_self = ALIGN_AUTO;
	AlignItems align_items = ALIGN_STRETCH;
	AlignItems align_content = ALIGN_FLEX_START;
	JustifyContent justify_content = JUSTIFY_FLEX_START;
	FlexDirection flex_direction = DIR_COLUMN;
	FlexWrap flex_wrap = WRAP_NONE;
	Position position = POSITION_RELATIVE;
	Length inset[4]; // left, top, right, bottom
	float row_gap = 0.0f;
	float column_gap = 0.0f;
	int z_index = 0;
	bool display_none = false;
	bool overflow_hidden = false;

	// Painting.
	Color background_color = Color(0, 0, 0, 0);
	Color background_tint = Color(1, 1, 1, 1);
	String background_image;
	// The reference names the sprite of the image (fileID 21300000), not the texture: only then Unity uses the sprite's border.
	bool background_is_sprite = false;
	BackgroundScale background_scale = BG_STRETCH_TO_FILL;
	// background-size / -position / -repeat. When none of them is set the older scale mode above is used.
	BackgroundSizeMode background_size_mode = BGSIZE_NONE;
	Length background_size[2];
	bool background_position_set = false;
	Length background_position[2] = { Length::percent(0), Length::percent(0) };
	bool background_repeat[2] = { false, false };
	int slice[4] = { 0, 0, 0, 0 };
	bool slice_tiled = false; // -unity-slice-type: tiled; the default is sliced (stretched)
	Color border_color[4];
	float border_radius[4] = { 0, 0, 0, 0 }; // top-left, top-right, bottom-right, bottom-left
	float opacity = 1.0f;

	// Transform. Applied after layout, so it never moves siblings. The origin defaults to the center like in Unity.
	Length translate[2];
	float rotate = 0.0f; // degrees, clockwise
	float scale[2] = { 1.0f, 1.0f };
	Length transform_origin[2] = { Length::percent(50), Length::percent(50) };

	// Transitions (from the style after the change, as in CSS). The four lists cycle like in CSS.
	Vector<String> transition_property;
	Vector<float> transition_duration;
	Vector<float> transition_delay;
	Vector<String> transition_easing;
	Vector<Transition> get_transitions() const;

	// Text effects.
	Color text_shadow_color = Color(0, 0, 0, 0);
	Vector2 text_shadow_offset;
	Color text_outline_color = Color(0, 0, 0, 0);
	float text_outline_width = 0.0f;
	bool text_overflow_ellipsis = false;

	// Inherited.
	Color color = Color(0.82f, 0.82f, 0.82f, 1);
	String font;
	float font_size = 14.0f;
	FontStyle font_style = FONT_NORMAL;
	TextAlign text_align = TEXT_UPPER_LEFT;
	bool white_space_nowrap = false;
	bool visible = true;
	float letter_spacing = 0.0f;
	float word_spacing = 0.0f;

	// Custom properties (`--name: value`), inherited.
	HashMap<String, String> variables;

	UIComputedStyle();

	// A new style for a child: inherited values from p_parent (may be null), everything else initial.
	void inherit_from(const UIComputedStyle *p_parent);
	// Copies every field (Object has no copy assignment). Keep in sync when adding fields.
	void copy_from(const UIComputedStyle &p_other);

	float margin_px(int p_side, float p_basis) const { return margin[p_side].resolve(p_basis, 0.0f); }
	float padding_px(int p_side, float p_basis) const { return padding[p_side].resolve(p_basis, 0.0f); }
};

// Context for resolving one declaration.
struct DeclarationContext {
	String base_dir; // for relative url(...) paths: folder of the .uss or .uxml file
	const HashMap<String, String> *variables = nullptr;
};

// Turns Unity-style asset references into Godot paths:
//   project://database/Assets/UI/x.uss?fileID=...&guid=...  ->  res://Assets/UI/x.uss
//   /Assets/UI/x.uss, Assets/UI/x.uss                        ->  res://Assets/UI/x.uss
//   ../x.png (relative to p_base_dir)                        ->  res://.../x.png
String resolve_asset_path(const String &p_reference, const String &p_base_dir);
// resource("name") or "resource://name": the file below any folder called Resources, without its extension. Empty when there is none.
String resolve_resource_name(const String &p_reference);

// Splits "1px 2px 3px" or "rgb(1, 2, 3) 4px" on spaces outside of brackets and quotes.
Vector<String> split_values(const String &p_value);

bool parse_length(const String &p_text, Length &r_length);
bool parse_color(const String &p_text, Color &r_color);

// The names of all properties USS applies, ending with nullptr (used for completion in the UI Builder).
const char *const *get_known_properties();
// True when USS knows the property name (including the extensions of this fork).
bool is_known_property(const String &p_name);
// True when the name is valid USS (Unity supports it) but this module does not apply it yet.
bool is_ignored_property(const String &p_name);

// Replaces var(--x) and var(--x, fallback). Returns false and sets r_error on an unknown variable without fallback.
bool substitute_variables(const String &p_value, const HashMap<String, String> &p_variables, String &r_result, String &r_error);

// Applies one declaration to p_style. Returns false and sets r_error when the value is invalid.
bool apply_declaration(UIComputedStyle &r_style, const String &p_property, const String &p_value, const DeclarationContext &p_context, String &r_error);

} //namespace UITK
