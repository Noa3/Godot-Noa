/**************************************************************************/
/*  input_glyphs.h                                                        */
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

#include "core/io/resource.h"
#include "core/object/object.h"
#include "scene/resources/texture.h"

// Names and symbols for controls, so a prompt can say "Press [A]" on an Xbox pad, "[Cross]" on a PlayStation pad
// and "[E]" on the keyboard. All methods are static.
class InputGlyphs : public Object {
	GDCLASS(InputGlyphs, Object);

protected:
	static void _bind_methods();

public:
	// "keyboard", "xbox", "playstation", "nintendo" or "generic", from the name of the gamepad with that device id.
	// Device -1 (keyboard and mouse) gives "keyboard".
	static String get_style_for_device(int p_device);
	// A short name for a control path in the given style ("keyboard" ignores the style for keys), for example "A", "Cross", "Space", "Left Stick".
	static String get_display_name(const String &p_path, const String &p_style = "xbox");
	// An id that tells a glyph apart, such as "playstation/button_south" or "keyboard/space".
	static String get_glyph_id(const String &p_path, const String &p_style = "xbox");
};

// Maps glyph ids to textures. The engine ships no pictures; fill it with a set of your own or a free one.
class InputGlyphSet : public Resource {
	GDCLASS(InputGlyphSet, Resource);

	Dictionary glyphs;

protected:
	static void _bind_methods();

public:
	void set_glyphs(const Dictionary &p_glyphs) { glyphs = p_glyphs; }
	Dictionary get_glyphs() const { return glyphs; }
	// The texture for a control in a style, falling back to the "generic" style. Null if there is none.
	Ref<Texture2D> get_glyph(const String &p_path, const String &p_style = "xbox") const;
};
