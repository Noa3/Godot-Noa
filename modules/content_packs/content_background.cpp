/**************************************************************************/
/*  content_background.cpp                                                */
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

#include "content_background.h"

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h"

static String _fake_dir() {
	return OS::get_singleton()->get_environment("GODOT_NOA_CONTENT_FAKE_BACKGROUND");
}

static bool _is_android() {
	return OS::get_singleton()->get_name() == "Android" && Engine::get_singleton()->has_singleton("JavaClassWrapper") && Engine::get_singleton()->has_singleton("AndroidRuntime");
}

// Calls on the Java side go through Godot's JavaClassWrapper, so that no Java code has to be built into the game.
static Object *_java_wrapper() {
	return Engine::get_singleton()->get_singleton_object("JavaClassWrapper");
}

static Variant _call(const Variant &p_target, const StringName &p_method, const Variant &p_a = Variant(), const Variant &p_b = Variant(), const Variant &p_c = Variant()) {
	Object *obj = p_target;
	if (!obj) {
		return Variant();
	}
	Callable::CallError ce;
	Variant args[3] = { p_a, p_b, p_c };
	int count = 0;
	if (p_c.get_type() != Variant::NIL) {
		count = 3;
	} else if (p_b.get_type() != Variant::NIL) {
		count = 2;
	} else if (p_a.get_type() != Variant::NIL) {
		count = 1;
	}
	const Variant *argp[3] = { &args[0], &args[1], &args[2] };
	return obj->callp(p_method, argp, count, ce);
}

static Variant _android_context() {
	return _call(Engine::get_singleton()->get_singleton_object("AndroidRuntime"), "getApplicationContext");
}

static Variant _download_manager() {
	return _call(_android_context(), "getSystemService", "download");
}

bool ContentBackground::is_supported() {
	return !_fake_dir().is_empty() || _is_android();
}

String ContentBackground::download_dir() {
	const String fake = _fake_dir();
	if (!fake.is_empty()) {
		return fake.path_join("files");
	}
	if (!_is_android()) {
		return String();
	}
	// App-specific folder on external storage: the app reads and writes it without a permission.
	const Variant dir = _call(_android_context(), "getExternalFilesDir", "content_packs");
	if (dir.get_type() != Variant::OBJECT) {
		return String();
	}
	return String(_call(dir, "getAbsolutePath"));
}

bool ContentBackground::enqueue(const String &p_url, const String &p_file_name, const String &p_title, bool p_wifi_only, int64_t &r_id, String &r_error) {
	const String fake = _fake_dir();
	if (!fake.is_empty()) {
		const String queue = fake.path_join("queue");
		DirAccess::make_dir_recursive_absolute(queue);
		DirAccess::make_dir_recursive_absolute(fake.path_join("files"));
		r_id = int64_t(OS::get_singleton()->get_ticks_usec() % 1000000000) + 1;
		Dictionary d;
		d["url"] = p_url;
		d["file"] = p_file_name;
		d["wifi_only"] = p_wifi_only;
		Ref<FileAccess> f = FileAccess::open(queue.path_join(itos(r_id) + ".json"), FileAccess::WRITE);
		if (f.is_null()) {
			r_error = "Could not write the request.";
			return false;
		}
		f->store_string(JSON::stringify(d));
		return true;
	}
	if (!_is_android()) {
		r_error = "Background downloads are not supported on this platform.";
		return false;
	}
	Object *jcw = _java_wrapper();
	const Variant ctx = _android_context();
	const Variant dm = _download_manager();
	if (!jcw || dm.get_type() != Variant::OBJECT || ctx.get_type() != Variant::OBJECT) {
		r_error = "The Android download service is not available.";
		return false;
	}
	const Variant uri_class = _call(jcw, "wrap", "android.net.Uri");
	const Variant uri = _call(uri_class, "parse", p_url);
	const Variant request_class = _call(jcw, "wrap", "android.app.DownloadManager$Request");
	if (uri.get_type() != Variant::OBJECT || request_class.get_type() != Variant::OBJECT) {
		r_error = "Could not make the download request.";
		return false;
	}
	const Variant request = _call(request_class, "new", uri);
	if (request.get_type() != Variant::OBJECT) {
		r_error = "Could not make the download request.";
		return false;
	}
	_call(request, "setTitle", p_title);
	// DownloadManager.Request.NETWORK_MOBILE = 1, NETWORK_WIFI = 2.
	_call(request, "setAllowedNetworkTypes", p_wifi_only ? 2 : 3);
	// VISIBILITY_VISIBLE_NOTIFY_COMPLETED = 1: the system shows the progress and a note when the download is done.
	_call(request, "setNotificationVisibility", 1);
	_call(request, "setDestinationInExternalFilesDir", ctx, "content_packs", p_file_name);
	const Variant id = _call(dm, "enqueue", request);
	if (id.get_type() != Variant::INT) {
		r_error = "The system did not accept the download.";
		return false;
	}
	r_id = int64_t(id);
	return true;
}

ContentBackground::Status ContentBackground::query(int64_t p_id, int64_t &r_bytes, int64_t &r_total) {
	r_bytes = 0;
	r_total = 0;
	const String fake = _fake_dir();
	if (!fake.is_empty()) {
		const String base = fake.path_join("queue").path_join(itos(p_id));
		if (FileAccess::exists(base + ".cancel")) {
			return BACKGROUND_UNKNOWN;
		}
		if (!FileAccess::exists(base + ".json")) {
			return BACKGROUND_UNKNOWN;
		}
		if (!FileAccess::exists(base + ".status")) {
			return BACKGROUND_PENDING;
		}
		const String s = FileAccess::get_file_as_string(base + ".status").strip_edges();
		if (s == "running") {
			return BACKGROUND_RUNNING;
		} else if (s == "paused") {
			return BACKGROUND_PAUSED;
		} else if (s == "successful") {
			return BACKGROUND_SUCCESSFUL;
		} else if (s == "failed") {
			return BACKGROUND_FAILED;
		}
		return BACKGROUND_PENDING;
	}
	if (!_is_android()) {
		return BACKGROUND_UNKNOWN;
	}
	Object *jcw = _java_wrapper();
	const Variant dm = _download_manager();
	const Variant query_class = _call(jcw, "wrap", "android.app.DownloadManager$Query");
	if (dm.get_type() != Variant::OBJECT || query_class.get_type() != Variant::OBJECT) {
		return BACKGROUND_UNKNOWN;
	}
	const Variant q = _call(query_class, "new");
	PackedInt64Array ids;
	ids.push_back(p_id);
	_call(q, "setFilterById", ids);
	const Variant cursor = _call(dm, "query", q);
	if (cursor.get_type() != Variant::OBJECT) {
		return BACKGROUND_UNKNOWN;
	}
	Status result = BACKGROUND_UNKNOWN;
	if (bool(_call(cursor, "moveToFirst"))) {
		const int status = int(_call(cursor, "getInt", _call(cursor, "getColumnIndex", "status")));
		r_bytes = int64_t(_call(cursor, "getLong", _call(cursor, "getColumnIndex", "bytes_so_far")));
		r_total = int64_t(_call(cursor, "getLong", _call(cursor, "getColumnIndex", "total_size")));
		// DownloadManager.STATUS_*: PENDING 1, RUNNING 2, PAUSED 4, SUCCESSFUL 8, FAILED 16.
		switch (status) {
			case 1:
				result = BACKGROUND_PENDING;
				break;
			case 2:
				result = BACKGROUND_RUNNING;
				break;
			case 4:
				result = BACKGROUND_PAUSED;
				break;
			case 8:
				result = BACKGROUND_SUCCESSFUL;
				break;
			case 16:
				result = BACKGROUND_FAILED;
				break;
			default:
				break;
		}
	}
	_call(cursor, "close");
	return result;
}

void ContentBackground::cancel(int64_t p_id) {
	const String fake = _fake_dir();
	if (!fake.is_empty()) {
		Ref<FileAccess> f = FileAccess::open(fake.path_join("queue").path_join(itos(p_id)) + ".cancel", FileAccess::WRITE);
		return;
	}
	if (!_is_android()) {
		return;
	}
	const Variant dm = _download_manager();
	if (dm.get_type() == Variant::OBJECT) {
		PackedInt64Array ids;
		ids.push_back(p_id);
		_call(dm, "remove", ids); // Also deletes the part that was loaded.
	}
}
