/**************************************************************************/
/*  package_restorer.h                                                    */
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

#ifdef TOOLS_ENABLED

#include "scene/main/node.h"

class HTTPRequest;

// Installs what PackageLock::get_missing() found, after the developer agreed. Git and folder packages
// come from PackageManager::restore(); extensions are downloaded one after the other, checked against the
// SHA-256 in packages.json and unpacked by ExtensionCatalog. Add it to the scene tree, call start() once and
// wait for "finished" ({"error", "message", "restored", "failed"}). Plugins are never enabled here.
class PackageRestorer : public Node {
	GDCLASS(PackageRestorer, Node);

	HTTPRequest *http = nullptr;
	Vector<Dictionary> queue; // Catalog entries of the extensions still to do.
	String download_path;
	int restored = 0;
	String failures;
	bool running = false;

	void _next();
	void _request_done(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body);
	void _finish();

protected:
	static void _bind_methods();

public:
	bool is_running() const { return running; }
	void start();
	// Installs catalog entries (already resolved by ExtensionCatalog::resolve_install, the developer agreed to all of them).
	void start_entries(const Array &p_entries);
	PackageRestorer();
};

#endif // TOOLS_ENABLED
