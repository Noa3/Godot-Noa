/**************************************************************************/
/*  package_restorer.cpp                                                  */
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

#include "package_restorer.h"

#include "extension_catalog.h"
#include "package_lock.h"
#include "package_manager.h"

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "scene/main/http_request.h"

static constexpr int64_t MAX_DOWNLOAD_BYTES = 1024LL * 1024 * 1024;
static constexpr double DOWNLOAD_TIMEOUT_SECONDS = 1800.0; // The timer covers the whole download.

void PackageRestorer::start() {
	ERR_FAIL_COND(running);
	running = true;
	restored = 0;
	failures = String();
	queue.clear();
	// Extensions first in the list, so Git packages (which block while cloning) do not delay the checks.
	const Array missing = PackageLock::get_missing();
	bool has_git = false;
	for (int i = 0; i < missing.size(); i++) {
		const Dictionary m = missing[i];
		if (String(m["kind"]) == "extension") {
			const Dictionary rec = Dictionary(PackageManager::_read_manifest().get("extensions", Dictionary())).get(m["id"], Dictionary());
			const Dictionary entry = ExtensionCatalog::entry_from_record(m["id"], rec);
			if (!entry.is_empty()) {
				queue.push_back(entry);
			}
		} else {
			has_git = true;
		}
	}
	if (has_git) {
		const Dictionary r = PackageManager::restore();
		if (int(r["error"]) == OK) {
			restored += String(r["message"]).get_slice(" ", 1).to_int();
		} else {
			failures += String(r["message"]) + "\n";
		}
	}
	_next();
}

void PackageRestorer::start_entries(const Array &p_entries) {
	ERR_FAIL_COND(running);
	running = true;
	restored = 0;
	failures = String();
	queue.clear();
	for (const Variant &v : p_entries) {
		queue.push_back(v);
	}
	_next();
}

void PackageRestorer::_next() {
	if (queue.is_empty()) {
		_finish();
		return;
	}
	const Dictionary entry = queue[0];
	// Already on this computer (checked again by hash): no network needed.
	const String stored = ExtensionCatalog::store_find(entry["sha256"]);
	if (!stored.is_empty()) {
		const Dictionary r = ExtensionCatalog::install_archive(entry, stored, true);
		if (int(r["error"]) == OK) {
			restored++;
			queue.remove_at(0);
			_next();
			return;
		}
	}
	download_path = OS::get_singleton()->get_cache_path().path_join("godot_noa_restore_" + itos(Time::get_singleton()->get_ticks_usec()) + ".zip");
	http->set_download_file(download_path);
	// Same cap as the catalog dialog; the size in the entry (if known) is allowed with a margin.
	const int64_t entry_size = entry.get("size_bytes", int64_t(-1));
	http->set_body_size_limit(int(entry_size > 0 && entry_size < MAX_DOWNLOAD_BYTES / 2 ? entry_size * 2 + 1024 * 1024 : MAX_DOWNLOAD_BYTES));
	http->set_timeout(DOWNLOAD_TIMEOUT_SECONDS);
	if (http->request(entry["download_url"]) != OK) {
		failures += String(entry["name"]) + ": could not start the download.\n";
		queue.remove_at(0);
		_next();
	}
}

void PackageRestorer::_request_done(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body) {
	if (queue.is_empty()) {
		return;
	}
	const Dictionary entry = queue[0];
	queue.remove_at(0);
	if (p_result != HTTPRequest::RESULT_SUCCESS || p_code != 200) {
		failures += vformat("%s: the download failed (result %d, HTTP %d).\n", entry["name"], p_result, p_code);
	} else {
		// The hash in packages.json is checked here; a changed file installs nothing.
		const Dictionary r = ExtensionCatalog::install_archive(entry, download_path, true);
		if (int(r["error"]) == OK) {
			restored++;
		} else {
			failures += vformat("%s: %s\n", entry["name"], r["message"]);
		}
	}
	DirAccess::remove_absolute(download_path);
	_next();
}

void PackageRestorer::_finish() {
	running = false;
	Dictionary r;
	r["error"] = failures.is_empty() ? OK : FAILED;
	r["restored"] = restored;
	r["failed"] = failures;
	r["message"] = failures.is_empty() ? vformat("Restored %d package(s).", restored) : failures.strip_edges();
	emit_signal(SNAME("finished"), r);
}

void PackageRestorer::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start"), &PackageRestorer::start);
	ClassDB::bind_method(D_METHOD("start_entries", "entries"), &PackageRestorer::start_entries);
	ClassDB::bind_method(D_METHOD("is_running"), &PackageRestorer::is_running);
	ADD_SIGNAL(MethodInfo("finished", PropertyInfo(Variant::DICTIONARY, "result")));
}

PackageRestorer::PackageRestorer() {
	http = memnew(HTTPRequest);
	http->connect("request_completed", callable_mp(this, &PackageRestorer::_request_done));
	add_child(http);
}

#endif // TOOLS_ENABLED
