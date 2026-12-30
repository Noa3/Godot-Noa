/**************************************************************************/
/*  test_text_fit.h                                                       */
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

#include "../text_fit.h"

#include "scene/gui/label.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestTextFit {

TEST_CASE("[SceneTree][TextFit] the largest size that fits the rectangle is chosen") {
	Label *label = memnew(Label);
	label->set_text("A fairly long line of text that has to wrap inside a small box");
	label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	label->set_clip_text(true);
	SceneTree::get_singleton()->get_root()->add_child(label);
	label->set_position(Point2());
	label->set_size(Size2(120, 40));
	TextFit *fit = memnew(TextFit);
	fit->set_min_size(8);
	fit->set_max_size(60);
	label->add_child(fit);
	fit->fit_now();
	const int small_box = fit->get_fitted_size();
	CHECK(small_box >= 8);
	CHECK(small_box < 60);

	label->set_size(Size2(400, 300));
	fit->fit_now();
	CHECK(fit->get_fitted_size() > small_box);

	label->set_size(Size2(10, 10));
	fit->fit_now();
	CHECK(fit->get_fitted_size() == 8); // Never below the minimum.
	memdelete(label);
}

} // namespace TestTextFit
