/**************************************************************************/
/*  ui_transitions.h                                                      */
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

#include "ui_style.h"

#include "scene/gui/control.h"

namespace UITK {

// USS transitions. When the cascade produces a new style for an element, `update` compares it with the old one and starts
// animations for the properties named in `transition-property`. The element is drawn with the interpolated style
// (`Element::get_displayed_style`), the computed style stays the target. Animations advance on `process_frame`.
namespace Transitions {

// Returns the style to display: p_new when nothing animates, otherwise a copy with the interpolated values.
Ref<UIComputedStyle> update(Control *p_element, const Ref<UIComputedStyle> &p_old, const Ref<UIComputedStyle> &p_old_displayed, const Ref<UIComputedStyle> &p_new);

// Advances all running transitions (called every frame; public for tests).
void tick();

bool is_animating(const Control *p_element);
int active_count();

// Maps an easing name (`ease`, `ease-in-out-cubic`, `cubic-bezier(...)`) and t in 0..1 to the eased progress.
float ease(const String &p_name, float p_t);

void cleanup();

} //namespace Transitions
} //namespace UITK
