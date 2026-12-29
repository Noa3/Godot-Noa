/**************************************************************************/
/*  project_compat_check.h                                                */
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

#include "core/string/ustring.h"
#include "core/templates/vector.h"

// Read-only pre-flight check for an existing Godot project folder.
// Never writes to the project. Used by the project manager ("Check Compatibility") and by
// `--check-project-compat <path>` on the command line.
class ProjectCompatCheck {
public:
	enum Severity {
		SEVERITY_INFO,
		SEVERITY_WARNING,
		SEVERITY_ERROR,
	};

	struct Finding {
		Severity severity = SEVERITY_INFO;
		String text;
	};

	struct Result {
		Vector<Finding> findings;
		int scanned_files = 0;
		int scanned_text_resources = 0;
		bool truncated = false;

		int count(Severity p_severity) const;
		bool has_errors() const { return count(SEVERITY_ERROR) > 0; }
		String to_text() const;
	};

	// p_project_path is an absolute path to the folder that contains "project.godot".
	static Result check(const String &p_project_path);

	// Splits "4.1.2" into up to three numbers, missing parts are set to p_missing.
	static void parse_version(const String &p_version, int r_parts[3], int p_missing);
	// New Godot 4 name of a class that was renamed since Godot 3, or an empty string.
	static String get_renamed_class_hint(const String &p_class);
	// Returns -1, 0 or 1 like a three-way comparison of two versions.
	static int compare_version(const int p_a[3], const int p_b[3]);

private:
	static const int MAX_VISITED_FILES = 200000;
	static const int64_t MAX_TEXT_RESOURCE_SIZE = 64 * 1024 * 1024;
	static const int MAX_IMPORT_FILES = 5000;
	static const int MAX_CS_FILES = 5000;

	struct Scan;
	static void _walk(const String &p_dir, const String &p_rel, Scan &r_scan);
	static void _check_project_file(const String &p_project_path, Result &r_result);
	static void _check_gdextension(const String &p_project_path, const String &p_rel_path, Result &r_result);
	static void _check_csharp(const Scan &p_scan, Result &r_result);
	static void _check_csharp_parallel(const Scan &p_scan, Result &r_result);
	static void _check_import_files(const Scan &p_scan, Result &r_result);
	static void _check_export_templates(const String &p_project_path, Result &r_result);
	static void _collect_classes(const String &p_file, const String &p_rel_path, Scan &r_scan);
};
