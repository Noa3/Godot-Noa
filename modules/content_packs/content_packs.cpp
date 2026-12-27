/**************************************************************************/
/*  content_packs.cpp                                                     */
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

#include "content_packs.h"

#include "content_background.h"
#include "content_groups.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"
#include "scene/resources/packed_scene.h"

// Windows headers define STATUS_PENDING, STATUS_FAILED and others as macros (winnt.h), which break the ContentOperation::Status uses below.
#ifdef STATUS_PENDING
#undef STATUS_PENDING
#endif
#ifdef STATUS_FAILED
#undef STATUS_FAILED
#endif
#ifdef STATUS_CANCELED
#undef STATUS_CANCELED
#endif
#ifdef STATUS_RUNNING
#undef STATUS_RUNNING
#endif
#ifdef STATUS_SUCCEEDED
#undef STATUS_SUCCEEDED
#endif

static const char *CONFIG_PATH = "res://.godot/content_packs/config.json";
static const char *EMBEDDED_CATALOG_PATH = "res://.godot/content_packs/catalog.json";
static const char *CACHE_DIR = "user://content_packs";
static const int64_t HASH_CHUNK = 1 << 20;
static const uint64_t FRAME_BUDGET_USEC = 5000;

ContentPacks *ContentPacks::singleton = nullptr;

// ---------------------------------------------------------------- ContentOperation

void ContentOperation::_finish(Status p_status, const Variant &p_result, const String &p_error) {
	if (is_done()) {
		return;
	}
	status = p_status;
	result = p_result;
	error = p_error;
	if (p_status == STATUS_SUCCEEDED) {
		progress = 1.0;
	}
	if (p_status == STATUS_FAILED && !p_error.is_empty()) {
		WARN_PRINT(vformat("ContentPacks: %s", p_error));
	}
}

void ContentOperation::release() {
	if (counted && ContentPacks::get_singleton()) {
		ContentPacks::get_singleton()->_release_asset(address);
	}
	counted = false;
	if (kind == KIND_INSTANTIATE && instance_id.is_valid()) {
		Node *n = Object::cast_to<Node>(ObjectDB::get_instance(instance_id));
		if (n) {
			n->queue_free();
		}
		instance_id = ObjectID();
	}
	if (kind == KIND_LOAD || kind == KIND_INSTANTIATE) {
		result = Variant();
	}
}

void ContentOperation::cancel() {
	if (!is_done()) {
		_finish(STATUS_CANCELED, Variant(), "Canceled.");
	}
}

ContentOperation::~ContentOperation() {
	if (counted && ContentPacks::get_singleton()) {
		ContentPacks::get_singleton()->_release_asset(address);
	}
}

void ContentOperation::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_status"), &ContentOperation::get_status);
	ClassDB::bind_method(D_METHOD("is_done"), &ContentOperation::is_done);
	ClassDB::bind_method(D_METHOD("succeeded"), &ContentOperation::succeeded);
	ClassDB::bind_method(D_METHOD("get_progress"), &ContentOperation::get_progress);
	ClassDB::bind_method(D_METHOD("get_result"), &ContentOperation::get_result);
	ClassDB::bind_method(D_METHOD("get_error_message"), &ContentOperation::get_error_message);
	ClassDB::bind_method(D_METHOD("get_address"), &ContentOperation::get_address);
	ClassDB::bind_method(D_METHOD("get_info"), &ContentOperation::get_info);
	ClassDB::bind_method(D_METHOD("release"), &ContentOperation::release);
	ClassDB::bind_method(D_METHOD("cancel"), &ContentOperation::cancel);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "status", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_status");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "progress", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_progress");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "result", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE | PROPERTY_USAGE_NIL_IS_VARIANT), "", "get_result");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "error_message", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "", "get_error_message");

	ADD_SIGNAL(MethodInfo("completed", PropertyInfo(Variant::OBJECT, "operation", PROPERTY_HINT_RESOURCE_TYPE, "ContentOperation")));

	BIND_ENUM_CONSTANT_EXT(STATUS_WAITING, STATUS_PENDING);
	BIND_ENUM_CONSTANT(STATUS_RUNNING);
	BIND_ENUM_CONSTANT(STATUS_SUCCEEDED);
	BIND_ENUM_CONSTANT(STATUS_FAILED);
	BIND_ENUM_CONSTANT(STATUS_CANCELED);
}

// ---------------------------------------------------------------- ContentPacks: catalog

bool ContentPacks::_read_config() {
	if (!FileAccess::exists(CONFIG_PATH)) {
		return false;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(CONFIG_PATH)) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return false;
	}
	Dictionary d = json->get_data();
	config.present = true;
	config.base_url = String(d.get("base_url", "")).strip_edges();
	const Variant keys = d.get("public_keys", Variant());
	if (keys.get_type() == Variant::ARRAY) {
		const Array arr = keys;
		for (int i = 0; i < arr.size(); i++) {
			if (arr[i].get_type() == Variant::STRING && !String(arr[i]).is_empty()) {
				config.public_keys.push_back(arr[i]);
			}
		}
	}
	config.local_dir = d.get("local_dir", "content");
	return true;
}

bool ContentPacks::_verify_signature(const Vector<uint8_t> &p_data, const Vector<uint8_t> &p_signature, String &r_fingerprint) const {
	for (const String &key : config.public_keys) {
		const String fp = ContentSecurity::fingerprint(key);
		if (ContentSecurity::is_revoked(fp, revoked_keys)) {
			continue;
		}
		if (ContentSecurity::verify(p_data, p_signature, key)) {
			r_fingerprint = fp;
			return true;
		}
	}
	return false;
}

void ContentPacks::_load_revoked() {
	revoked_keys.clear();
	const String path = String(CACHE_DIR).path_join("revoked_keys.json");
	if (!FileAccess::exists(path)) {
		return;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(path)) == OK && json->get_data().get_type() == Variant::ARRAY) {
		const Array arr = json->get_data();
		for (int i = 0; i < arr.size(); i++) {
			if (arr[i].get_type() == Variant::STRING) {
				revoked_keys.push_back(arr[i]);
			}
		}
	}
}

// A catalog that passed the signature check can take trust away from keys; the game remembers that.
void ContentPacks::_merge_revoked(const ContentCatalog &p_catalog) {
	bool changed = false;
	for (const String &r : p_catalog.revoked_keys) {
		const String rev = r.strip_edges().to_lower();
		if (rev.length() >= 16 && !revoked_keys.has(rev)) {
			revoked_keys.push_back(rev);
			changed = true;
		}
	}
	if (changed) {
		DirAccess::make_dir_recursive_absolute(CACHE_DIR);
		Array arr;
		for (const String &r : revoked_keys) {
			arr.push_back(r);
		}
		Ref<FileAccess> f = FileAccess::open(String(CACHE_DIR).path_join("revoked_keys.json"), FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(JSON::stringify(arr));
		}
	}
}

String ContentPacks::_local_dir() const {
	const String env = OS::get_singleton()->get_environment("GODOT_NOA_CONTENT_DIR");
	if (!env.is_empty()) {
		return env;
	}
	const String exe_dir = OS::get_singleton()->get_executable_path().get_base_dir();
	Vector<String> candidates;
	candidates.push_back(exe_dir.path_join(config.local_dir));
	candidates.push_back(exe_dir.path_join("../Resources").path_join(config.local_dir).simplify_path());
	candidates.push_back(ProjectSettings::get_singleton()->get_resource_path().path_join(config.local_dir));
	for (const String &c : candidates) {
		if (DirAccess::dir_exists_absolute(c)) {
			return c;
		}
	}
	return candidates[0];
}

String ContentPacks::_cache_dir() const {
	return CACHE_DIR;
}

bool ContentPacks::_try_catalog_files(const String &p_json_path, const String &p_sig_path, bool p_signed, ContentCatalog &r_catalog, String &r_error) {
	if (!FileAccess::exists(p_json_path)) {
		return false;
	}
	Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_json_path);
	if (p_signed) {
		if (!FileAccess::exists(p_sig_path)) {
			r_error = vformat("%s has no signature.", p_json_path);
			return false;
		}
		String signer;
		if (!_verify_signature(bytes, FileAccess::get_file_as_bytes(p_sig_path), signer)) {
			r_error = vformat("The signature of %s is not valid.", p_json_path);
			return false;
		}
		if (!ContentCatalog::from_json(String::utf8((const char *)bytes.ptr(), bytes.size()), r_catalog, r_error)) {
			return false;
		}
		if (ContentSecurity::is_revoked(signer, r_catalog.revoked_keys)) {
			r_error = vformat("%s was signed with a key that the developer has withdrawn.", p_json_path);
			return false;
		}
		return true;
	}
	return ContentCatalog::from_json(String::utf8((const char *)bytes.ptr(), bytes.size()), r_catalog, r_error);
}

bool ContentPacks::_adopt_catalog(const ContentCatalog &p_catalog, const String &p_source) {
	HashMap<String, GroupState> old_states;
	for (const KeyValue<String, GroupState> &kv : group_states) {
		old_states[kv.key] = kv.value;
	}
	const ContentCatalog old_catalog = catalog;
	catalog = p_catalog;
	catalog_source = p_source;
	group_states.clear();
	for (const ContentCatalog::Group &g : catalog.groups) {
		const ContentCatalog::Group *old = old_catalog.find_group(g.name);
		if (old && old->sha256 == g.sha256 && old->file == g.file && old_states.has(g.name)) {
			group_states[g.name] = old_states[g.name];
		}
	}
	_merge_revoked(catalog);
	catalog_loaded = true;
	return true;
}

bool ContentPacks::_ensure_catalog(String &r_error) {
	if (catalog_loaded) {
		return true;
	}

	if (_read_config()) {
		ContentCatalog best;
		String best_source;
		String problems;
		const auto consider = [&](const String &p_json, const String &p_sig, bool p_signed, const String &p_source) {
			ContentCatalog c;
			String err;
			if (_try_catalog_files(p_json, p_sig, p_signed, c, err)) {
				if (best_source.is_empty() || c.created > best.created) {
					best = c;
					best_source = p_source;
				}
			} else if (!err.is_empty()) {
				problems += err + " ";
			}
		};
		_load_revoked();
		consider(EMBEDDED_CATALOG_PATH, String(), false, "game");
		if (!best_source.is_empty()) {
			_merge_revoked(best); // What the game itself says about keys counts before the signed files are looked at.
		}
		const String local = _local_dir();
		consider(local.path_join("catalog.json"), local.path_join("catalog.json.sig"), true, "content folder");
		consider(String(CACHE_DIR).path_join("catalog.json"), String(CACHE_DIR).path_join("catalog.json.sig"), true, "downloaded update");
		if (best_source.is_empty()) {
			r_error = "No valid content catalog was found. " + problems;
			return false;
		}
		direct_mode = false;
		return _adopt_catalog(best, best_source);
	}

	// No export: everything is in the project (the game runs from the editor).
	Ref<ContentGroups> groups = ContentGroups::load_default();
	if (groups.is_null()) {
		r_error = vformat("There is no content catalog. Export the game, or create %s.", ContentGroups::get_default_path());
		return false;
	}
	ContentCatalog c;
	c.build_id = "project";
	for (int i = 0; i < groups->get_groups().size(); i++) {
		Ref<ContentGroup> g = groups->get_groups()[i];
		if (g.is_valid() && ContentGroups::is_valid_group_name(g->get_group_name())) {
			ContentCatalog::Group cg;
			cg.name = g->get_group_name();
			c.groups.push_back(cg);
		}
	}
	for (const ContentGroups::Item &item : groups->collect_items()) {
		ContentCatalog::Entry e;
		e.address = item.address;
		e.path = item.path;
		e.group = item.group;
		e.labels = item.labels;
		e.type = ResourceLoader::get_resource_type(item.path);
		c.entries.push_back(e);
	}
	c.reindex();
	direct_mode = true;
	return _adopt_catalog(c, "project");
}

// ---------------------------------------------------------------- ContentPacks: groups

Vector<String> ContentPacks::_group_closure(const String &p_group) const {
	Vector<String> order;
	HashSet<String> seen;
	Vector<String> stack;
	stack.push_back(p_group);
	while (!stack.is_empty()) {
		const String name = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		if (seen.has(name)) {
			continue;
		}
		seen.insert(name);
		order.push_back(name);
		const ContentCatalog::Group *g = catalog.find_group(name);
		if (g) {
			for (const String &r : g->requires_groups) {
				stack.push_back(r);
			}
		}
	}
	return order;
}

bool ContentPacks::_group_pack_path(const ContentCatalog::Group &p_group, String &r_path, bool &r_cached) const {
	r_cached = false;
	if (p_group.delivery == 1) {
		r_path = _local_dir().path_join(p_group.file);
		r_cached = FileAccess::exists(r_path);
		return true;
	}
	if (p_group.delivery == 2) {
		r_path = String(CACHE_DIR).path_join(p_group.file);
		if (FileAccess::exists(r_path)) {
			Ref<FileAccess> f = FileAccess::open(r_path, FileAccess::READ);
			r_cached = f.is_valid() && int64_t(f->get_length()) == p_group.size;
		}
		if (!r_cached) {
			// The system may have downloaded it in the background (the game was closed or in the background).
			const String bg = _background_dir();
			if (!bg.is_empty() && FileAccess::exists(bg.path_join(p_group.file))) {
				Ref<FileAccess> f = FileAccess::open(bg.path_join(p_group.file), FileAccess::READ);
				if (f.is_valid() && int64_t(f->get_length()) == p_group.size) {
					r_path = bg.path_join(p_group.file);
					r_cached = true;
				}
			}
		}
		return true;
	}
	return false;
}

String ContentPacks::_group_url(const ContentCatalog::Group &p_group) const {
	return config.base_url.trim_suffix("/") + "/" + p_group.file;
}

static String _marker_text(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		return String();
	}
	return vformat("%d:%d", int64_t(f->get_length()), int64_t(FileAccess::get_modified_time(p_path)));
}

void ContentPacks::_request_group(const String &p_group) {
	for (const String &name : _group_closure(p_group)) {
		GroupState &st = group_states[name];
		if (st.state == GroupState::NOT_READY || st.state == GroupState::FAILED) {
			st = GroupState();
			st.state = GroupState::WORKING;
			st.phase = GroupState::PHASE_QUEUED;
		}
	}
}

void ContentPacks::_step_group(const String &p_name, GroupState &r_state, const ContentCatalog &p_catalog, bool p_prefetch) {
	const ContentCatalog::Group *g = p_catalog.find_group(p_name);
	if (!g) {
		r_state.state = GroupState::FAILED;
		r_state.error = "Unknown group.";
		return;
	}
	const uint64_t begin = OS::get_singleton()->get_ticks_usec();

	while (r_state.state == GroupState::WORKING) {
		switch (r_state.phase) {
			case GroupState::PHASE_QUEUED: {
				if (g->delivery == 0) {
					r_state.state = GroupState::READY;
					return;
				}
				bool cached = false;
				_group_pack_path(*g, r_state.pack_path, cached);
				if (g->delivery == 1) {
					if (!cached) {
						r_state.state = GroupState::FAILED;
						r_state.error = vformat("The pack \"%s\" is missing from the content folder.", g->file);
						return;
					}
					const bool verify = bool(GLOBAL_GET("godot_noa/content_packs/verify_local_packs"));
					r_state.phase = verify ? GroupState::PHASE_HASH : GroupState::PHASE_MOUNT;
					break;
				}
				if (cached) {
					// A pack that was checked before (same size and time as when it was checked) is not hashed again.
					const String marker = r_state.pack_path + ".ok";
					const bool known = FileAccess::exists(marker) && FileAccess::get_file_as_string(marker).strip_edges() == _marker_text(r_state.pack_path);
					r_state.phase = known ? GroupState::PHASE_MOUNT : GroupState::PHASE_HASH;
					break;
				}
				if (config.base_url.is_empty()) {
					r_state.state = GroupState::FAILED;
					r_state.error = "The pack is not on this device and the game has no download address.";
					return;
				}
				if (active_downloads >= MAX(1, int(GLOBAL_GET("godot_noa/content_packs/max_parallel_downloads")))) {
					return; // Wait for a free slot.
				}
				_background_cancel_file(g->file); // The game is open: it downloads itself, the system's copy would only be a second one.
				r_state.download.instantiate();
				r_state.download->start_file(_group_url(*g), r_state.pack_path + ".part", g->size);
				active_downloads++;
				r_state.phase = GroupState::PHASE_DOWNLOAD;
			} break;

			case GroupState::PHASE_DOWNLOAD: {
				const bool over = r_state.download->poll(FRAME_BUDGET_USEC);
				const int64_t got = r_state.download->get_received();
				if (got != r_state.last_reported) {
					r_state.last_reported = got;
					emit_signal(SNAME("download_progress"), p_name, got, g->size);
				}
				if (!over) {
					return;
				}
				active_downloads--;
				if (r_state.download->has_failed()) {
					r_state.state = GroupState::FAILED;
					r_state.error = r_state.download->get_error();
					return;
				}
				DirAccess::remove_absolute(r_state.pack_path);
				if (DirAccess::rename_absolute(r_state.pack_path + ".part", r_state.pack_path) != OK) {
					r_state.state = GroupState::FAILED;
					r_state.error = "Could not store the downloaded pack.";
					return;
				}
				r_state.phase = GroupState::PHASE_HASH;
			} break;

			case GroupState::PHASE_HASH: {
				if (!r_state.hash_started) {
					r_state.hash_file = FileAccess::open(r_state.pack_path, FileAccess::READ);
					if (r_state.hash_file.is_null() || int64_t(r_state.hash_file->get_length()) != g->size) {
						r_state.state = GroupState::FAILED;
						r_state.error = vformat("The pack \"%s\" has the wrong size.", g->file);
						DirAccess::remove_absolute(r_state.pack_path);
						return;
					}
					r_state.hash_ctx.instantiate();
					r_state.hash_ctx->start(HashingContext::HASH_SHA256);
					r_state.hash_started = true;
					r_state.hashed = 0;
				}
				while (r_state.hashed < g->size) {
					PackedByteArray chunk;
					chunk.resize(MIN<int64_t>(HASH_CHUNK, g->size - r_state.hashed));
					r_state.hash_file->get_buffer(chunk.ptrw(), chunk.size());
					r_state.hash_ctx->update(chunk);
					r_state.hashed += chunk.size();
					if (OS::get_singleton()->get_ticks_usec() - begin > FRAME_BUDGET_USEC) {
						return;
					}
				}
				const PackedByteArray hash = r_state.hash_ctx->finish();
				r_state.hash_ctx.unref();
				r_state.hash_file.unref();
				r_state.hash_started = false;
				String hex;
				for (int i = 0; i < 32; i++) {
					hex += String::num_int64(hash[i], 16, false).lpad(2, "0");
				}
				if (hex != g->sha256) {
					DirAccess::remove_absolute(r_state.pack_path);
					DirAccess::remove_absolute(r_state.pack_path + ".ok");
					if (g->delivery == 2 && r_state.restarts == 0 && !config.base_url.is_empty()) {
						// A stored part may have been wrong: one more try from nothing.
						r_state.restarts++;
						r_state.download.instantiate();
						r_state.download->start_file(_group_url(*g), r_state.pack_path + ".part", g->size);
						active_downloads++;
						r_state.phase = GroupState::PHASE_DOWNLOAD;
						break;
					}
					r_state.state = GroupState::FAILED;
					r_state.error = vformat("The pack \"%s\" does not match the catalog (hash differs) and was not used.", g->file);
					return;
				}
				if (g->delivery == 2) {
					Ref<FileAccess> m = FileAccess::open(r_state.pack_path + ".ok", FileAccess::WRITE);
					if (m.is_valid()) {
						m->store_string(_marker_text(r_state.pack_path));
					}
				}
				r_state.phase = GroupState::PHASE_MOUNT;
			} break;

			case GroupState::PHASE_MOUNT: {
				if (p_prefetch) {
					// Only stored and checked: the game mounts it when it switches to the new catalog.
					r_state.state = GroupState::READY;
					return;
				}
				// Replace files: a newer pack of the same group (after a catalog update) wins over an older one mounted before.
				if (!bool(ProjectSettings::get_singleton()->call(SNAME("load_resource_pack"), r_state.pack_path, true, 0))) {
					r_state.state = GroupState::FAILED;
					r_state.error = vformat("The pack \"%s\" could not be loaded.", g->file);
					return;
				}
				r_state.mounted = true;
				mounted_packs.insert(r_state.pack_path.get_file());
				r_state.state = GroupState::READY;
				return;
			}
		}
	}
}

int64_t ContentPacks::_missing_bytes(const ContentCatalog::Group &p_group, bool p_ignore_state) const {
	if (p_group.delivery != 2) {
		return 0;
	}
	HashMap<String, GroupState>::ConstIterator it = group_states.find(p_group.name);
	if (!p_ignore_state && it && it->value.state == GroupState::READY) {
		return 0;
	}
	String path;
	bool cached = false;
	_group_pack_path(p_group, path, cached);
	if (cached) {
		return 0;
	}
	int64_t have = 0;
	if (FileAccess::exists(path + ".part")) {
		Ref<FileAccess> f = FileAccess::open(path + ".part", FileAccess::READ);
		have = f.is_valid() ? MIN<int64_t>(f->get_length(), p_group.size) : 0;
	}
	return p_group.size - have;
}

// ---------------------------------------------------------------- ContentPacks: operations

void ContentPacks::_resolve_keys(const String &p_key, Vector<const ContentCatalog::Entry *> &r_entries) const {
	if (const ContentCatalog::Entry *e = catalog.find_entry(p_key)) {
		r_entries.push_back(e);
		return;
	}
	for (const ContentCatalog::Entry &e : catalog.entries) {
		if (e.labels.has(p_key)) {
			r_entries.push_back(&e);
		}
	}
}

void ContentPacks::_release_asset(const String &p_address) {
	HashMap<String, LoadedAsset>::Iterator it = loaded.find(p_address);
	if (!it) {
		return;
	}
	it->value.refs--;
	if (it->value.refs <= 0) {
		loaded.remove(it);
	}
}

void ContentPacks::_begin_catalog_fetch(const Ref<ContentOperation> &p_op) {
	if (config.base_url.is_empty()) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), "The game has no download address for content.");
		return;
	}
	const String base = config.base_url.trim_suffix("/");
	p_op->catalog_download.instantiate();
	p_op->catalog_download->start_memory(base + "/catalog.json", 16 << 20);
	p_op->signature_download.instantiate();
	p_op->signature_download->start_memory(base + "/catalog.json.sig", 1 << 16);
}

// Waits for catalog and signature; true when both are there, checked and read.
bool ContentPacks::_fetch_catalog(const Ref<ContentOperation> &p_op, ContentCatalog &r_fresh) {
	const bool a = p_op->catalog_download->poll();
	const bool b = p_op->signature_download->poll();
	if (p_op->catalog_download->has_failed() || p_op->signature_download->has_failed()) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("Could not fetch the catalog: %s", p_op->catalog_download->has_failed() ? p_op->catalog_download->get_error() : p_op->signature_download->get_error()));
		return false;
	}
	if (!(a && b)) {
		return false;
	}
	const Vector<uint8_t> &bytes = p_op->catalog_download->get_memory();
	String signer;
	if (!_verify_signature(bytes, p_op->signature_download->get_memory(), signer)) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), "The downloaded catalog is not signed by the developer of this game and was not used.");
		return false;
	}
	String err;
	if (!ContentCatalog::from_json(String::utf8((const char *)bytes.ptr(), bytes.size()), r_fresh, err)) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), err);
		return false;
	}
	if (ContentSecurity::is_revoked(signer, r_fresh.revoked_keys)) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), "The downloaded catalog was signed with a key that the developer has withdrawn.");
		return false;
	}
	return true;
}

// Compares a new catalog with the one in use. r_prefetch gets the packs that are worth loading before the switch:
// the changed ones the player already has, and what the given keys (addresses or labels) need.
void ContentPacks::_diff_catalog(const ContentCatalog &p_fresh, const PackedStringArray &p_keys, Dictionary &r_info, Vector<String> &r_prefetch) const {
	PackedStringArray changed, added, removed;
	HashSet<String> want;
	for (const ContentCatalog::Group &g : p_fresh.groups) {
		const ContentCatalog::Group *old = catalog.find_group(g.name);
		if (!old) {
			added.push_back(g.name);
		} else if (old->sha256 != g.sha256 || old->file != g.file) {
			changed.push_back(g.name);
			// Does the player have the old one?
			HashMap<String, GroupState>::ConstIterator it = group_states.find(g.name);
			String path;
			bool cached = false;
			_group_pack_path(*old, path, cached);
			if (g.delivery == 2 && ((it && it->value.state == GroupState::READY) || cached)) {
				want.insert(g.name);
			}
		}
	}
	for (const ContentCatalog::Group &g : catalog.groups) {
		if (!p_fresh.find_group(g.name)) {
			removed.push_back(g.name);
		}
	}
	for (const String &key : p_keys) {
		if (const ContentCatalog::Entry *e = p_fresh.find_entry(key)) {
			want.insert(e->group);
		} else {
			for (const ContentCatalog::Entry &e2 : p_fresh.entries) {
				if (e2.labels.has(key)) {
					want.insert(e2.group);
				}
			}
		}
	}
	// With what they need.
	HashSet<String> all;
	Vector<String> stack;
	for (const String &w : want) {
		stack.push_back(w);
	}
	int64_t bytes = 0;
	while (!stack.is_empty()) {
		const String name = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		if (all.has(name)) {
			continue;
		}
		all.insert(name);
		const ContentCatalog::Group *g = p_fresh.find_group(name);
		if (!g) {
			continue;
		}
		for (const String &r : g->requires_groups) {
			stack.push_back(r);
		}
		if (g->delivery == 2) {
			const ContentCatalog::Group *old = catalog.find_group(name);
			const bool same = old && old->sha256 == g->sha256 && old->file == g->file;
			if (!same || !group_states.has(name) || group_states[name].state != GroupState::READY) {
				const int64_t missing = _missing_bytes(*g, true);
				if (missing > 0 || !same) {
					r_prefetch.push_back(name);
					bytes += missing;
				}
			}
		}
	}
	r_info["available"] = p_fresh.created > catalog.created && p_fresh.build_id != catalog.build_id;
	r_info["build_id"] = p_fresh.build_id;
	r_info["game_version"] = p_fresh.game_version;
	r_info["changed_groups"] = changed;
	r_info["new_groups"] = added;
	r_info["removed_groups"] = removed;
	r_info["download_bytes"] = bytes;
}

void ContentPacks::_persist_pending() {
	DirAccess::make_dir_recursive_absolute(CACHE_DIR);
	Ref<FileAccess> f = FileAccess::open(String(CACHE_DIR).path_join("catalog.json"), FileAccess::WRITE);
	Ref<FileAccess> s = FileAccess::open(String(CACHE_DIR).path_join("catalog.json.sig"), FileAccess::WRITE);
	if (f.is_valid() && s.is_valid()) {
		f->store_buffer(pending_json.ptr(), pending_json.size());
		s->store_buffer(pending_sig.ptr(), pending_sig.size());
	}
}

bool ContentPacks::apply_update() {
	if (!has_pending) {
		return false;
	}
	for (const KeyValue<String, GroupState> &kv : pending_states) {
		if (kv.value.state == GroupState::WORKING) {
			return false; // Not everything is there yet.
		}
		if (kv.value.state == GroupState::FAILED) {
			return false;
		}
	}
	_persist_pending();
	HashSet<String> prefetched;
	for (const KeyValue<String, GroupState> &kv : pending_states) {
		prefetched.insert(kv.key);
	}
	_adopt_catalog(pending, "downloaded update");
	// The packs that are stored and checked are mounted now (no new download, no new hashing).
	for (const String &name : prefetched) {
		GroupState st;
		st.state = GroupState::WORKING;
		st.phase = GroupState::PHASE_QUEUED;
		group_states[name] = st;
	}
	has_pending = false;
	pending_states.clear();
	pending_json.clear();
	pending_sig.clear();
	clear_cache();
	emit_signal(SNAME("catalog_changed"));
	return true;
}

void ContentPacks::_step_catalog_fetch(const Ref<ContentOperation> &p_op) {
	if (!p_op->update_started) {
		ContentCatalog fresh;
		if (!_fetch_catalog(p_op, fresh)) {
			return;
		}
		Dictionary info;
		Vector<String> prefetch;
		_diff_catalog(fresh, p_op->kind == ContentOperation::KIND_PREPARE_UPDATE ? p_op->update_keys : PackedStringArray(), info, prefetch);
		p_op->info = info;
		if (p_op->kind == ContentOperation::KIND_CHECK_CATALOG || !bool(info["available"])) {
			p_op->_finish(ContentOperation::STATUS_SUCCEEDED, info, String());
			return;
		}
		if (has_pending) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), "An update is already being prepared.");
			return;
		}
		pending = fresh;
		pending_json = p_op->catalog_download->get_memory();
		pending_sig = p_op->signature_download->get_memory();
		pending_states.clear();
		for (const String &name : prefetch) {
			GroupState st;
			st.state = GroupState::WORKING;
			st.phase = GroupState::PHASE_QUEUED;
			pending_states[name] = st;
		}
		has_pending = true;
		p_op->update_started = true;
	}

	// Wait for the packs of the new version.
	int64_t got = 0;
	int64_t want = 0;
	bool all_ready = true;
	for (const KeyValue<String, GroupState> &kv : pending_states) {
		const ContentCatalog::Group *g = pending.find_group(kv.key);
		if (kv.value.state == GroupState::FAILED) {
			has_pending = false;
			const String err = vformat("The update was not stored: group \"%s\": %s", kv.key, kv.value.error);
			pending_states.clear();
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), err);
			return;
		}
		if (kv.value.state != GroupState::READY) {
			all_ready = false;
		}
		if (g && g->size > 0) {
			want += g->size;
			got += kv.value.state == GroupState::READY ? g->size : (kv.value.download.is_valid() ? MIN<int64_t>(kv.value.download->get_received(), g->size) : 0);
		}
	}
	p_op->progress = want > 0 ? float(double(got) / double(want)) : 1.0f;
	if (!all_ready) {
		return;
	}
	Dictionary result = p_op->info;
	result["applied"] = false;
	if (p_op->apply_when_ready) {
		result["applied"] = apply_update();
	}
	p_op->_finish(ContentOperation::STATUS_SUCCEEDED, result, String());
}

void ContentPacks::_step_operation(const Ref<ContentOperation> &p_op) {
	if (p_op->is_done()) {
		return;
	}
	ContentOperation::Kind kind = p_op->kind;

	if (p_op->status == ContentOperation::STATUS_WAITING) {
		String err;
		if (!_ensure_catalog(err) && !((kind == ContentOperation::KIND_CHECK_CATALOG || kind == ContentOperation::KIND_PREPARE_UPDATE) && config.present)) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), err);
			return;
		}
		p_op->status = ContentOperation::STATUS_RUNNING;
		if (kind == ContentOperation::KIND_CHECK_CATALOG || kind == ContentOperation::KIND_PREPARE_UPDATE) {
			_begin_catalog_fetch(p_op);
		}
	}
	if (p_op->is_done()) {
		return;
	}

	if (kind == ContentOperation::KIND_CHECK_CATALOG || kind == ContentOperation::KIND_PREPARE_UPDATE) {
		_step_catalog_fetch(p_op);
		return;
	}

	if (!p_op->resolved) {
		Vector<const ContentCatalog::Entry *> entries;
		if (kind == ContentOperation::KIND_DOWNLOAD) {
			_resolve_keys(p_op->address, entries);
		} else if (const ContentCatalog::Entry *e = catalog.find_entry(p_op->address)) {
			entries.push_back(e);
		}
		if (entries.is_empty()) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("There is no content with the address or label \"%s\".", p_op->address));
			return;
		}
		HashSet<String> seen;
		for (const ContentCatalog::Entry *e : entries) {
			for (const String &g : _group_closure(e->group)) {
				if (!seen.has(g)) {
					seen.insert(g);
					p_op->groups_needed.push_back(g);
				}
			}
			_request_group(e->group);
			if (kind != ContentOperation::KIND_DOWNLOAD) {
				p_op->resource_path = e->path;
			}
		}
		p_op->resolved = true;
	}

	// Wait for the packs.
	int64_t got = 0;
	int64_t want = 0;
	bool all_ready = true;
	for (const String &name : p_op->groups_needed) {
		GroupState &st = group_states[name];
		if (st.state == GroupState::FAILED) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("The group \"%s\" is not available: %s", name, st.error));
			return;
		}
		if (st.state != GroupState::READY) {
			all_ready = false;
		}
		const ContentCatalog::Group *g = catalog.find_group(name);
		if (g && g->size > 0) {
			want += g->size;
			got += st.state == GroupState::READY ? g->size : (st.download.is_valid() ? MIN<int64_t>(st.download->get_received(), g->size) : 0);
		}
	}
	const float group_part = want > 0 ? float(double(got) / double(want)) : 1.0f;
	p_op->progress = (kind == ContentOperation::KIND_DOWNLOAD ? 1.0f : 0.9f) * group_part;
	if (!all_ready) {
		return;
	}
	if (kind == ContentOperation::KIND_DOWNLOAD) {
		p_op->_finish(ContentOperation::STATUS_SUCCEEDED, true, String());
		return;
	}

	// Load.
	if (!p_op->load_requested) {
		HashMap<String, LoadedAsset>::Iterator it = loaded.find(p_op->address);
		if (it && it->value.refs > 0 && kind == ContentOperation::KIND_LOAD) {
			it->value.refs++;
			p_op->counted = true;
			p_op->_finish(ContentOperation::STATUS_SUCCEEDED, it->value.resource, String());
			return;
		}
		const Error err = ResourceLoader::load_threaded_request(p_op->resource_path);
		if (err != OK) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("Could not start loading \"%s\".", p_op->resource_path));
			return;
		}
		p_op->load_requested = true;
	}

	float load_progress = 0;
	const ResourceLoader::ThreadLoadStatus ls = ResourceLoader::load_threaded_get_status(p_op->resource_path, &load_progress);
	if (ls == ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
		p_op->progress = 0.9f + 0.1f * load_progress;
		return;
	}
	if (ls != ResourceLoader::THREAD_LOAD_LOADED) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("Could not load \"%s\".", p_op->resource_path));
		return;
	}
	Ref<Resource> res = ResourceLoader::load_threaded_get(p_op->resource_path);
	if (res.is_null()) {
		p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("Could not load \"%s\".", p_op->resource_path));
		return;
	}
	LoadedAsset &la = loaded[p_op->address];
	if (la.resource.is_null()) {
		la.resource = res;
	}
	la.refs++;
	p_op->counted = true;

	if (kind == ContentOperation::KIND_INSTANTIATE) {
		Ref<PackedScene> scene = res;
		if (scene.is_null()) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("\"%s\" is not a scene.", p_op->address));
			return;
		}
		Node *instance = scene->instantiate();
		if (!instance) {
			p_op->_finish(ContentOperation::STATUS_FAILED, Variant(), vformat("\"%s\" could not be instantiated.", p_op->address));
			return;
		}
		Node *parent = Object::cast_to<Node>(ObjectDB::get_instance(p_op->parent_id));
		if (parent) {
			parent->add_child(instance);
		}
		p_op->instance_id = instance->get_instance_id();
		p_op->_finish(ContentOperation::STATUS_SUCCEEDED, instance, String());
		return;
	}
	p_op->_finish(ContentOperation::STATUS_SUCCEEDED, res, String());
}

void ContentPacks::_update() {
	if (active.is_empty() && group_states.is_empty() && pending_states.is_empty()) {
		return;
	}
	for (KeyValue<String, GroupState> &kv : group_states) {
		if (kv.value.state == GroupState::WORKING) {
			_step_group(kv.key, kv.value, catalog, false);
		}
	}
	for (KeyValue<String, GroupState> &kv : pending_states) {
		if (kv.value.state == GroupState::WORKING) {
			_step_group(kv.key, kv.value, pending, true);
		}
	}
	const Vector<Ref<ContentOperation>> ops = active;
	for (const Ref<ContentOperation> &op : ops) {
		_step_operation(op);
	}
	// Tell the ones that are over, once.
	Vector<Ref<ContentOperation>> finished;
	for (int i = active.size() - 1; i >= 0; i--) {
		if (active[i]->is_done()) {
			finished.push_back(active[i]);
			active.remove_at(i);
		}
	}
	for (const Ref<ContentOperation> &op : finished) {
		op->emit_signal(SNAME("completed"), op);
	}
}

void ContentPacks::_idle_callback() {
	if (singleton) {
		singleton->_update();
	}
}

Ref<ContentOperation> ContentPacks::load_asset(const String &p_address) {
	Ref<ContentOperation> op;
	op.instantiate();
	op->kind = ContentOperation::KIND_LOAD;
	op->address = p_address;
	active.push_back(op);
	return op;
}

Ref<ContentOperation> ContentPacks::instantiate(const String &p_address, Node *p_parent) {
	Ref<ContentOperation> op;
	op.instantiate();
	op->kind = ContentOperation::KIND_INSTANTIATE;
	op->address = p_address;
	if (p_parent) {
		op->parent_id = p_parent->get_instance_id();
	}
	active.push_back(op);
	return op;
}

Ref<ContentOperation> ContentPacks::download(const String &p_key) {
	Ref<ContentOperation> op;
	op.instantiate();
	op->kind = ContentOperation::KIND_DOWNLOAD;
	op->address = p_key;
	active.push_back(op);
	return op;
}

Ref<ContentOperation> ContentPacks::check_catalog_update() {
	Ref<ContentOperation> op;
	op.instantiate();
	op->kind = ContentOperation::KIND_CHECK_CATALOG;
	active.push_back(op);
	return op;
}

Ref<ContentOperation> ContentPacks::prepare_update(const PackedStringArray &p_keys, bool p_apply_when_ready) {
	Ref<ContentOperation> op;
	op.instantiate();
	op->kind = ContentOperation::KIND_PREPARE_UPDATE;
	op->update_keys = p_keys;
	op->apply_when_ready = p_apply_when_ready;
	active.push_back(op);
	return op;
}

void ContentPacks::release(const Ref<ContentOperation> &p_operation) {
	ERR_FAIL_COND(p_operation.is_null());
	p_operation->release();
}

// ---------------------------------------------------------------- ContentPacks: questions

bool ContentPacks::has_address(const String &p_address) {
	String err;
	return _ensure_catalog(err) && catalog.find_entry(p_address) != nullptr;
}

PackedStringArray ContentPacks::get_addresses(const String &p_label) {
	PackedStringArray out;
	String err;
	if (!_ensure_catalog(err)) {
		return out;
	}
	for (const ContentCatalog::Entry &e : catalog.entries) {
		if (p_label.is_empty() || e.labels.has(p_label)) {
			out.push_back(e.address);
		}
	}
	return out;
}

PackedStringArray ContentPacks::get_labels() {
	PackedStringArray out;
	String err;
	if (!_ensure_catalog(err)) {
		return out;
	}
	HashSet<String> seen;
	for (const ContentCatalog::Entry &e : catalog.entries) {
		for (const String &l : e.labels) {
			if (!seen.has(l)) {
				seen.insert(l);
				out.push_back(l);
			}
		}
	}
	return out;
}

String ContentPacks::get_group_of(const String &p_address) {
	String err;
	if (!_ensure_catalog(err)) {
		return String();
	}
	const ContentCatalog::Entry *e = catalog.find_entry(p_address);
	return e ? e->group : String();
}

PackedStringArray ContentPacks::get_groups() {
	PackedStringArray out;
	String err;
	if (!_ensure_catalog(err)) {
		return out;
	}
	for (const ContentCatalog::Group &g : catalog.groups) {
		out.push_back(g.name);
	}
	return out;
}

Dictionary ContentPacks::get_group_info(const String &p_group) {
	Dictionary d;
	String err;
	if (!_ensure_catalog(err)) {
		return d;
	}
	const ContentCatalog::Group *g = catalog.find_group(p_group);
	if (!g) {
		return d;
	}
	static const char *delivery_names[] = { "bundled", "local", "remote" };
	static const char *state_names[] = { "not_ready", "working", "ready", "failed" };
	d["delivery"] = delivery_names[CLAMP(g->delivery, 0, 2)];
	d["size"] = g->size;
	d["requires"] = g->requires_groups;
	GroupState::State state = GroupState::NOT_READY;
	String error;
	HashMap<String, GroupState>::ConstIterator it = group_states.find(p_group);
	if (it) {
		state = it->value.state;
		error = it->value.error;
	}
	if (g->delivery == 0) {
		state = GroupState::READY;
	}
	d["state"] = state_names[state];
	d["error"] = error;
	String path;
	bool cached = false;
	_group_pack_path(*g, path, cached);
	d["cached"] = g->delivery == 0 || cached;
	return d;
}

bool ContentPacks::is_available(const String &p_key) {
	String err;
	if (!_ensure_catalog(err)) {
		return false;
	}
	Vector<const ContentCatalog::Entry *> entries;
	_resolve_keys(p_key, entries);
	if (entries.is_empty()) {
		return false;
	}
	for (const ContentCatalog::Entry *e : entries) {
		for (const String &name : _group_closure(e->group)) {
			const ContentCatalog::Group *g = catalog.find_group(name);
			if (g && g->delivery != 0) {
				HashMap<String, GroupState>::ConstIterator it = group_states.find(name);
				if (!it || it->value.state != GroupState::READY) {
					return false;
				}
			}
		}
	}
	return true;
}

int64_t ContentPacks::get_download_size(const String &p_key) {
	String err;
	if (!_ensure_catalog(err)) {
		return 0;
	}
	HashSet<String> seen;
	int64_t total = 0;
	const auto add_group = [&](const String &p_group) {
		for (const String &name : _group_closure(p_group)) {
			if (!seen.has(name)) {
				seen.insert(name);
				if (const ContentCatalog::Group *g = catalog.find_group(name)) {
					total += _missing_bytes(*g, false);
				}
			}
		}
	};
	if (p_key.is_empty()) {
		for (const ContentCatalog::Group &g : catalog.groups) {
			add_group(g.name);
		}
		return total;
	}
	Vector<const ContentCatalog::Entry *> entries;
	_resolve_keys(p_key, entries);
	for (const ContentCatalog::Entry *e : entries) {
		add_group(e->group);
	}
	return total;
}

int ContentPacks::get_reference_count(const String &p_address) const {
	HashMap<String, LoadedAsset>::ConstIterator it = loaded.find(p_address);
	return it ? it->value.refs : 0;
}

// ---------------------------------------------------------------- ContentPacks: background downloads

String ContentPacks::_background_dir() const {
	if (!background_dir_known) {
		background_dir = ContentBackground::download_dir();
		background_dir_known = true;
	}
	return background_dir;
}

bool ContentPacks::is_background_download_supported() const {
	return ContentBackground::is_supported() && !_background_dir().is_empty();
}

void ContentPacks::_load_background() {
	if (background_loaded) {
		return;
	}
	background_loaded = true;
	const String path = String(CACHE_DIR).path_join("background.json");
	if (!FileAccess::exists(path)) {
		return;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(FileAccess::get_file_as_string(path)) == OK && json->get_data().get_type() == Variant::DICTIONARY) {
		const Dictionary d = json->get_data();
		for (const Variant &k : d.keys()) {
			background_ids[String(k)] = int64_t(d[k]);
		}
	}
}

void ContentPacks::_save_background() const {
	DirAccess::make_dir_recursive_absolute(CACHE_DIR);
	Dictionary d;
	for (const KeyValue<String, int64_t> &kv : background_ids) {
		d[kv.key] = kv.value;
	}
	Ref<FileAccess> f = FileAccess::open(String(CACHE_DIR).path_join("background.json"), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(JSON::stringify(d));
	}
}

void ContentPacks::_background_cancel_file(const String &p_file) {
	_load_background();
	HashMap<String, int64_t>::Iterator it = background_ids.find(p_file);
	if (!it) {
		return;
	}
	int64_t bytes, total;
	const ContentBackground::Status s = ContentBackground::query(it->value, bytes, total);
	if (s == ContentBackground::BACKGROUND_PENDING || s == ContentBackground::BACKGROUND_RUNNING || s == ContentBackground::BACKGROUND_PAUSED) {
		ContentBackground::cancel(it->value);
	}
	background_ids.remove(it);
	_save_background();
}

void ContentPacks::_groups_for_key(const String &p_key, Vector<String> &r_groups) {
	HashSet<String> seen;
	const auto add = [&](const String &p_group) {
		for (const String &name : _group_closure(p_group)) {
			if (!seen.has(name)) {
				seen.insert(name);
				r_groups.push_back(name);
			}
		}
	};
	if (p_key.is_empty()) {
		for (const ContentCatalog::Group &g : catalog.groups) {
			add(g.name);
		}
		return;
	}
	Vector<const ContentCatalog::Entry *> entries;
	_resolve_keys(p_key, entries);
	for (const ContentCatalog::Entry *e : entries) {
		add(e->group);
	}
}

// Asks the system to download the packs that an address or label needs (all missing remote packs if the key is empty).
// The call returns at once; the system goes on when the game is closed. Next start, the finished packs are found,
// checked (hash) and used like any other pack.
Dictionary ContentPacks::start_background_download(const String &p_key, bool p_wifi_only) {
	Dictionary result;
	result["started"] = 0;
	result["already_running"] = 0;
	result["bytes"] = 0;
	result["error"] = "";
	String err;
	if (!_ensure_catalog(err)) {
		result["error"] = err;
		return result;
	}
	if (!is_background_download_supported()) {
		result["error"] = "Background downloads are not supported on this platform.";
		return result;
	}
	if (config.base_url.is_empty()) {
		result["error"] = "The game has no download address.";
		return result;
	}
	_load_background();
	Vector<String> names;
	_groups_for_key(p_key, names);
	int started = 0, running = 0;
	int64_t bytes = 0;
	for (const String &name : names) {
		const ContentCatalog::Group *g = catalog.find_group(name);
		if (!g || g->delivery != 2) {
			continue;
		}
		HashMap<String, GroupState>::ConstIterator st = group_states.find(name);
		String path;
		bool cached = false;
		_group_pack_path(*g, path, cached);
		if (cached || (st && (st->value.state == GroupState::READY || st->value.state == GroupState::WORKING))) {
			continue;
		}
		if (background_ids.has(g->file)) {
			int64_t b, t;
			const ContentBackground::Status s = ContentBackground::query(background_ids[g->file], b, t);
			if (s == ContentBackground::BACKGROUND_PENDING || s == ContentBackground::BACKGROUND_RUNNING || s == ContentBackground::BACKGROUND_PAUSED) {
				running++;
				continue;
			}
		}
		// A leftover with the same name would make the system refuse the download.
		const String target = _background_dir().path_join(g->file);
		DirAccess::make_dir_recursive_absolute(_background_dir());
		if (FileAccess::exists(target)) {
			DirAccess::remove_absolute(target);
		}
		int64_t id = 0;
		String enqueue_error;
		if (!ContentBackground::enqueue(_group_url(*g), g->file, vformat("%s: %s", String(GLOBAL_GET("application/config/name")), name), p_wifi_only, id, enqueue_error)) {
			result["error"] = enqueue_error;
			continue;
		}
		background_ids[g->file] = id;
		started++;
		bytes += g->size;
	}
	_save_background();
	result["started"] = started;
	result["already_running"] = running;
	result["bytes"] = bytes;
	return result;
}

// state: "none" (nothing queued), "waiting", "running", "done", "failed". "groups" has the same per group.
Dictionary ContentPacks::get_background_status(const String &p_key) {
	Dictionary result;
	result["state"] = "none";
	result["received"] = 0;
	result["total"] = 0;
	result["groups"] = Dictionary();
	String err;
	if (!_ensure_catalog(err) || !is_background_download_supported()) {
		return result;
	}
	_load_background();
	Vector<String> names;
	_groups_for_key(p_key, names);
	Dictionary per_group;
	int64_t received = 0, total = 0;
	bool any_failed = false, any_running = false, any_waiting = false, any_done = false, any_queued = false;
	for (const String &name : names) {
		const ContentCatalog::Group *g = catalog.find_group(name);
		if (!g || g->delivery != 2) {
			continue;
		}
		String path;
		bool cached = false;
		_group_pack_path(*g, path, cached);
		String state = "none";
		int64_t b = 0, t = 0;
		if (cached) {
			state = "done";
			b = t = g->size;
			any_done = true;
		} else if (background_ids.has(g->file)) {
			const ContentBackground::Status s = ContentBackground::query(background_ids[g->file], b, t);
			t = t > 0 ? t : g->size;
			switch (s) {
				case ContentBackground::BACKGROUND_PENDING:
				case ContentBackground::BACKGROUND_PAUSED:
					state = "waiting";
					any_waiting = true;
					any_queued = true;
					break;
				case ContentBackground::BACKGROUND_RUNNING:
					state = "running";
					any_running = true;
					any_queued = true;
					break;
				case ContentBackground::BACKGROUND_SUCCESSFUL:
					// Finished, but the file is not (yet) what the catalog says.
					state = "failed";
					any_failed = true;
					break;
				case ContentBackground::BACKGROUND_FAILED:
					state = "failed";
					any_failed = true;
					break;
				default:
					break;
			}
		}
		Dictionary gd;
		gd["state"] = state;
		gd["received"] = b;
		gd["total"] = t > 0 ? t : g->size;
		per_group[name] = gd;
		received += b;
		total += t > 0 ? t : g->size;
	}
	result["groups"] = per_group;
	result["received"] = received;
	result["total"] = total;
	if (any_failed) {
		result["state"] = "failed";
	} else if (any_running) {
		result["state"] = "running";
	} else if (any_waiting) {
		result["state"] = "waiting";
	} else if (any_done && !any_queued) {
		result["state"] = per_group.is_empty() ? "none" : "done";
	}
	return result;
}

void ContentPacks::cancel_background_download(const String &p_key) {
	String err;
	if (!_ensure_catalog(err)) {
		return;
	}
	_load_background();
	Vector<String> names;
	_groups_for_key(p_key, names);
	for (const String &name : names) {
		if (const ContentCatalog::Group *g = catalog.find_group(name)) {
			_background_cancel_file(g->file);
		}
	}
}

int64_t ContentPacks::clear_cache() {
	// Deletes downloaded packs that are not needed any more: parts, and packs of other catalogs. Packs mounted in this
	// session stay (their files are in use) until the game is restarted.
	int64_t freed = 0;
	Ref<DirAccess> da = DirAccess::open(CACHE_DIR);
	if (da.is_null()) {
		return 0;
	}
	HashSet<String> keep;
	for (const String &m : mounted_packs) {
		keep.insert(m);
	}
	String err;
	if (_ensure_catalog(err)) {
		for (const ContentCatalog::Group &g : catalog.groups) {
			if (g.delivery == 2) {
				keep.insert(g.file);
			}
		}
	}
	if (has_pending) {
		for (const ContentCatalog::Group &g : pending.groups) {
			if (g.delivery == 2) {
				keep.insert(g.file);
			}
		}
	}
	// Markers and unfinished downloads of what is kept.
	Vector<String> extra;
	for (const String &k : keep) {
		extra.push_back(k + ".ok");
		extra.push_back(k + ".part");
	}
	for (const String &k : extra) {
		keep.insert(k);
	}
	keep.insert("catalog.json");
	keep.insert("catalog.json.sig");
	keep.insert("revoked_keys.json");
	keep.insert("background.json");
	const String bg_dir = _background_dir();
	if (!bg_dir.is_empty()) {
		Ref<DirAccess> bg = DirAccess::open(bg_dir);
		if (bg.is_valid()) {
			for (const String &f : bg->get_files()) {
				if (!keep.has(f) && !keep.has(f.trim_suffix(".ok")) && !keep.has(f.trim_suffix(".part"))) {
					Ref<FileAccess> fa = FileAccess::open(bg_dir.path_join(f), FileAccess::READ);
					const int64_t size = fa.is_valid() ? int64_t(fa->get_length()) : 0;
					fa.unref();
					if (DirAccess::remove_absolute(bg_dir.path_join(f)) == OK) {
						freed += size;
					}
				}
			}
		}
	}
	for (const String &f : da->get_files()) {
		if (keep.has(f)) {
			continue;
		}
		const String path = String(CACHE_DIR).path_join(f);
		Ref<FileAccess> fa = FileAccess::open(path, FileAccess::READ);
		const int64_t size = fa.is_valid() ? int64_t(fa->get_length()) : 0;
		fa.unref();
		if (DirAccess::remove_absolute(path) == OK) {
			freed += size;
		}
	}
	return freed;
}

String ContentPacks::get_catalog_version() {
	String err;
	return _ensure_catalog(err) ? catalog.game_version : String();
}

String ContentPacks::get_catalog_source() {
	String err;
	return _ensure_catalog(err) ? catalog_source : String();
}

void ContentPacks::_bind_methods() {
	ClassDB::bind_method(D_METHOD("load_asset", "address"), &ContentPacks::load_asset);
	ClassDB::bind_method(D_METHOD("instantiate", "address", "parent"), &ContentPacks::instantiate, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("download", "address_or_label"), &ContentPacks::download);
	ClassDB::bind_method(D_METHOD("check_catalog_update"), &ContentPacks::check_catalog_update);
	ClassDB::bind_method(D_METHOD("prepare_update", "keys", "apply_when_ready"), &ContentPacks::prepare_update, DEFVAL(PackedStringArray()), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("apply_update"), &ContentPacks::apply_update);
	ClassDB::bind_method(D_METHOD("has_pending_update"), &ContentPacks::has_pending_update);
	ClassDB::bind_method(D_METHOD("release", "operation"), &ContentPacks::release);

	ClassDB::bind_method(D_METHOD("has_address", "address"), &ContentPacks::has_address);
	ClassDB::bind_method(D_METHOD("get_addresses", "label"), &ContentPacks::get_addresses, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_labels"), &ContentPacks::get_labels);
	ClassDB::bind_method(D_METHOD("get_group_of", "address"), &ContentPacks::get_group_of);
	ClassDB::bind_method(D_METHOD("get_groups"), &ContentPacks::get_groups);
	ClassDB::bind_method(D_METHOD("get_group_info", "group"), &ContentPacks::get_group_info);
	ClassDB::bind_method(D_METHOD("is_available", "address_or_label"), &ContentPacks::is_available);
	ClassDB::bind_method(D_METHOD("get_download_size", "address_or_label"), &ContentPacks::get_download_size, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_reference_count", "address"), &ContentPacks::get_reference_count);
	ClassDB::bind_method(D_METHOD("clear_cache"), &ContentPacks::clear_cache);
	ClassDB::bind_method(D_METHOD("is_background_download_supported"), &ContentPacks::is_background_download_supported);
	ClassDB::bind_method(D_METHOD("start_background_download", "address_or_label", "wifi_only"), &ContentPacks::start_background_download, DEFVAL(String()), DEFVAL(true));
	ClassDB::bind_method(D_METHOD("get_background_status", "address_or_label"), &ContentPacks::get_background_status, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("cancel_background_download", "address_or_label"), &ContentPacks::cancel_background_download, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_catalog_version"), &ContentPacks::get_catalog_version);
	ClassDB::bind_method(D_METHOD("get_catalog_source"), &ContentPacks::get_catalog_source);

	ADD_SIGNAL(MethodInfo("download_progress", PropertyInfo(Variant::STRING, "group"), PropertyInfo(Variant::INT, "received"), PropertyInfo(Variant::INT, "total")));
	ADD_SIGNAL(MethodInfo("catalog_changed"));
}

ContentPacks::ContentPacks() {
	singleton = this;
}

ContentPacks::~ContentPacks() {
	singleton = nullptr;
}
