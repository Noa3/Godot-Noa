/**************************************************************************/
/*  text_fit.h                                                            */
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

#include "scene/main/node.h"

class Control;

// Auto sizing for the Label or RichTextLabel it is a child of: picks the largest font size between
// min_size and max_size whose text fits the rect of the parent (as "Auto Size" of other engines' text
// components does). Refits when the text or the rect changes.
class TextFit : public Node {
	GDCLASS(TextFit, Node);

	int min_size = 18;
	int max_size = 72;
	bool dirty = false;
	bool fitting = false;
	String last_text;
	Size2 last_rect;
	int last_result = 0;

	void _request();
	void _fit();
	Control *_target() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void set_min_size(int p_size);
	int get_min_size() const { return min_size; }
	void set_max_size(int p_size);
	int get_max_size() const { return max_size; }
	int get_fitted_size() const { return last_result; }
	void fit_now();
};
