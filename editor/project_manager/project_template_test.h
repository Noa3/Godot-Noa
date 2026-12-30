/**************************************************************************/
/*  project_template_test.h                                               */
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

class ProjectTemplateManager;

// Command line test of the template download: `godot --test-templates <id|all> <path>`.
//
// It lists the templates, downloads the requested one (or all of them) from the template source, checks it against
// the index, installs it into <path> (into <path>/<id> for `all`), prints one `TEMPLATE-TEST` line per step and quits
// with exit code 0 on success and 1 on failure. It needs no window and no mouse clicks, so the download can be tested
// on a machine without a display.
class ProjectTemplateTest : public Node {
	GDCLASS(ProjectTemplateTest, Node);

	static String requested_id;
	static String requested_path;

	ProjectTemplateManager *manager = nullptr;
	Vector<String> queue;
	String current_id;
	bool all_templates = false;
	bool failed = false;
	bool index_done = false;
	bool owns_settings = false;

	void _start();
	void _index_ready();
	void _next();
	void _progress(int p_done, int p_total);
	void _prepare_finished(const String &p_id, const String &p_error);
	void _timeout();
	void _fail(const String &p_message);
	void _finish();
	String _get_destination(const String &p_id) const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// Called while the command line is parsed.
	static void set_request(const String &p_id, const String &p_path);
	static bool is_requested() { return !requested_id.is_empty(); }

	ProjectTemplateTest();
	~ProjectTemplateTest();
};
