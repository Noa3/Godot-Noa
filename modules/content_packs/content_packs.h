/**************************************************************************/
/*  content_packs.h                                                       */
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

#include "content_catalog.h"
#include "content_download.h"

#include "core/crypto/hashing_context.h"
#include "core/object/class_db.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"

// Windows headers define STATUS_PENDING, STATUS_FAILED and others as macros (winnt.h), which break the enum below.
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

class Node;
class Resource;

// Godot-Noa: what a call to ContentPacks returns while the work is going on. Wait for it with "await op.completed".
class ContentOperation : public RefCounted {
	GDCLASS(ContentOperation, RefCounted);

public:
	enum Status {
		STATUS_WAITING, // Script name STATUS_PENDING; the C++ name avoids the Windows macro STATUS_PENDING.
		STATUS_RUNNING,
		STATUS_SUCCEEDED,
		STATUS_FAILED,
		STATUS_CANCELED,
	};

	enum Kind {
		KIND_LOAD,
		KIND_INSTANTIATE,
		KIND_DOWNLOAD,
		KIND_CHECK_CATALOG,
		KIND_PREPARE_UPDATE,
	};

private:
	friend class ContentPacks;

	Kind kind = KIND_LOAD;
	Status status = STATUS_WAITING;
	String address;
	String error;
	Variant result;
	float progress = 0.0;
	ObjectID parent_id;

	// Work state, used by ContentPacks.
	Vector<String> groups_needed;
	bool resolved = false;
	bool load_requested = false;
	bool counted = false; // Holds one reference of the loaded asset.
	bool finished_signal_sent = false;
	String resource_path;
	Ref<ContentDownload> catalog_download;
	Ref<ContentDownload> signature_download;
	bool update_started = false;
	PackedStringArray update_keys;
	bool apply_when_ready = false;
	Dictionary info;
	ObjectID instance_id;

	void _finish(Status p_status, const Variant &p_result, const String &p_error);

protected:
	static void _bind_methods();

public:
	Status get_status() const { return status; }
	bool is_done() const { return status >= STATUS_SUCCEEDED; }
	bool succeeded() const { return status == STATUS_SUCCEEDED; }
	float get_progress() const { return progress; }
	Variant get_result() const { return result; }
	String get_error_message() const { return error; }
	String get_address() const { return address; }
	Kind get_kind() const { return kind; }
	// What an update check or preparation found out (see ContentPacks.check_catalog_update()).
	Dictionary get_info() const { return info; }

	// Gives the asset back. The last release of an address lets go of the loaded resource.
	void release();
	void cancel();

	~ContentOperation();
};

VARIANT_ENUM_CAST(ContentOperation::Status);

// Godot-Noa: loads parts of a game when they are needed, from the game itself or from packs that are downloaded.
class ContentPacks : public Object {
	GDCLASS(ContentPacks, Object);

	static ContentPacks *singleton;
	friend class ContentOperation;

	struct Config {
		bool present = false;
		String base_url;
		Vector<String> public_keys; // The game accepts a catalog signed by any of them (a spare one for key loss).
		String local_dir = "content";
	};

	struct GroupState {
		enum State {
			NOT_READY,
			WORKING,
			READY,
			FAILED,
		};
		enum Phase {
			PHASE_QUEUED,
			PHASE_DOWNLOAD,
			PHASE_HASH,
			PHASE_MOUNT,
		};
		State state = NOT_READY;
		Phase phase = PHASE_QUEUED;
		String error;
		String pack_path;
		bool mounted = false;
		Ref<ContentDownload> download;
		Ref<FileAccess> hash_file;
		Ref<HashingContext> hash_ctx;
		bool hash_started = false;
		int64_t hashed = 0;
		int restarts = 0;
		int64_t last_reported = -1;
	};

	struct LoadedAsset {
		Ref<Resource> resource;
		int refs = 0;
	};

	bool catalog_loaded = false;
	bool direct_mode = false; // Running from the editor or without an export: everything is in the project.
	ContentCatalog catalog;
	Config config;
	PackedStringArray revoked_keys;
	// Background downloads that the system does for us (file name of the pack -> id of the system download).
	HashMap<String, int64_t> background_ids;
	bool background_loaded = false;
	mutable String background_dir;
	mutable bool background_dir_known = false;
	// Keys that a signed catalog took away trust from; kept in user://.
	String catalog_source;
	HashMap<String, GroupState> group_states;
	HashMap<String, LoadedAsset> loaded;
	// A newer catalog that was fetched and checked, and the packs that are loaded for it before the game switches over.
	HashSet<String> mounted_packs; // File names of the packs mounted in this session: they are in use until the game ends.
	bool has_pending = false;
	ContentCatalog pending;
	Vector<uint8_t> pending_json;
	Vector<uint8_t> pending_sig;
	HashMap<String, GroupState> pending_states;
	Vector<Ref<ContentOperation>> active;
	int active_downloads = 0;

	bool _read_config();
	String _local_dir() const;
	String _cache_dir() const;
	String _background_dir() const;
	void _load_background();
	void _save_background() const;
	void _background_cancel_file(const String &p_file);
	void _groups_for_key(const String &p_key, Vector<String> &r_groups);
	bool _verify_signature(const Vector<uint8_t> &p_data, const Vector<uint8_t> &p_signature, String &r_fingerprint) const;
	void _load_revoked();
	void _merge_revoked(const ContentCatalog &p_catalog);
	bool _try_catalog_files(const String &p_json_path, const String &p_sig_path, bool p_signed, ContentCatalog &r_catalog, String &r_error);
	bool _ensure_catalog(String &r_error);
	bool _adopt_catalog(const ContentCatalog &p_catalog, const String &p_source);
	Vector<String> _group_closure(const String &p_group) const;
	void _request_group(const String &p_group);
	void _step_group(const String &p_name, GroupState &r_state, const ContentCatalog &p_catalog, bool p_prefetch);
	bool _group_pack_path(const ContentCatalog::Group &p_group, String &r_path, bool &r_cached) const;
	String _group_url(const ContentCatalog::Group &p_group) const;
	void _step_operation(const Ref<ContentOperation> &p_op);
	void _begin_catalog_fetch(const Ref<ContentOperation> &p_op);
	void _step_catalog_fetch(const Ref<ContentOperation> &p_op);
	void _resolve_keys(const String &p_key, Vector<const ContentCatalog::Entry *> &r_entries) const;
	void _release_asset(const String &p_address);
	void _update();
	int64_t _missing_bytes(const ContentCatalog::Group &p_group, bool p_ignore_state) const;
	bool _fetch_catalog(const Ref<ContentOperation> &p_op, ContentCatalog &r_fresh);
	void _diff_catalog(const ContentCatalog &p_fresh, const PackedStringArray &p_keys, Dictionary &r_info, Vector<String> &r_prefetch) const;
	void _persist_pending();

protected:
	static void _bind_methods();

public:
	static ContentPacks *get_singleton() { return singleton; }
	static void _idle_callback();

	Ref<ContentOperation> load_asset(const String &p_address);
	Ref<ContentOperation> instantiate(const String &p_address, Node *p_parent = nullptr);
	Ref<ContentOperation> download(const String &p_key);
	Ref<ContentOperation> check_catalog_update();
	Ref<ContentOperation> prepare_update(const PackedStringArray &p_keys = PackedStringArray(), bool p_apply_when_ready = false);
	bool apply_update();
	bool has_pending_update() const { return has_pending; }
	void release(const Ref<ContentOperation> &p_operation);

	bool has_address(const String &p_address);
	PackedStringArray get_addresses(const String &p_label = String());
	PackedStringArray get_labels();
	String get_group_of(const String &p_address);
	PackedStringArray get_groups();
	Dictionary get_group_info(const String &p_group);
	bool is_available(const String &p_key);
	int64_t get_download_size(const String &p_key);
	int get_reference_count(const String &p_address) const;
	int64_t clear_cache();
	bool is_background_download_supported() const;
	Dictionary start_background_download(const String &p_key = String(), bool p_wifi_only = true);
	Dictionary get_background_status(const String &p_key = String());
	void cancel_background_download(const String &p_key = String());
	String get_catalog_version();
	String get_catalog_source();

	ContentPacks();
	~ContentPacks();
};
