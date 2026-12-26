/**************************************************************************/
/*  save_system.h                                                         */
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

#include "save_cloud_provider.h"
#include "save_container.h"
#include "save_types.h"

#include "core/object/object.h"
#include "core/os/mutex.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/templates/list.h"
#include "core/variant/typed_array.h"

class SceneTree;

// Save slots for games. See docs/godot-noa/SAVEGAME.md for the format, the safety rules and the limits of each platform.
class SaveSystem : public Object {
	GDCLASS(SaveSystem, Object);

	static inline SaveSystem *singleton = nullptr;

public:
	enum JobKind {
		JOB_SAVE,
		JOB_LOAD,
		JOB_PREFS,
	};

private:
	struct Job {
		JobKind kind = JOB_SAVE;
		String slot;
		String base;
		SaveContainerHeader header;
		Vector<uint8_t> raw;
		Ref<Image> thumbnail;
		int thumbnail_max = 256;
		bool compress = true;
		int backups = 2;
		bool verify = true;
		int64_t max_payload = 0;
		bool migrate = true;
	};

	struct Outcome {
		JobKind kind = JOB_SAVE;
		String slot;
		String base;
		Error error = OK;
		String message;
		SaveContainerHeader header;
		int64_t size = 0;
		String source;
		int damaged = 0;
		Dictionary data;
		bool migrate = true;
	};

	struct Settings {
		String directory;
		int backups = 2;
		bool compress = true;
		bool verify = true;
		int64_t max_payload = 0;
		int thumbnail_max = 256;
	};

	String directory_override;
	int64_t version_override = -1;
	HashMap<int64_t, Callable> migrations;
	Ref<SaveCloudProvider> cloud;
	String last_message;
	ObjectID hook_id;

	Mutex io_mutex;
	mutable Mutex queue_mutex;
	List<Job> queue;
	Vector<Outcome> finished;
	int pending = 0;
	bool delivering = false;
#ifdef THREADS_ENABLED
	Thread worker;
	Semaphore worker_sem;
	bool worker_running = false;
	bool worker_exit = false;
	static void _worker_thunk(void *p_self);
	void _worker_loop();
	void _start_worker();
#endif

	Settings _read_settings() const;
	Error _prepare_save(const String &p_slot, const Dictionary &p_data, const Dictionary &p_options, Job &r_job, String &r_message) const;
	static Vector<uint8_t> _encode_thumbnail(Ref<Image> p_image, int p_max_side);
	void _run_job(Job &p_job, Outcome &r_out);
	void _enqueue(Job &p_job);
	void _wait_idle();
	void _deliver_finished();
	void _finish(const Outcome &p_out);
	Ref<SaveLoadResult> _make_load_result(const Outcome &p_out);
	Error _migrate(Dictionary &r_data, int64_t p_from, int64_t p_to, String &r_message);
	void _cloud_upload(const String &p_slot, int64_t p_sequence);
	static void _web_sync();

protected:
	static void _bind_methods();

public:
	static SaveSystem *get_singleton() { return singleton; }

	// Slot ids are file names: 1 to 64 lower case letters, digits, "_" and "-". The name shown to players is the display name.
	static bool is_valid_slot_id(const String &p_slot);

	void set_save_directory(const String &p_directory);
	String get_save_directory() const;
	String get_slot_path(const String &p_slot) const;
	int64_t get_max_save_size() const;

	void set_current_version(int64_t p_version);
	int64_t get_current_version() const;
	void add_migration(int64_t p_from_version, const Callable &p_step);
	void clear_migrations();

	Error save_slot(const String &p_slot, const Dictionary &p_data, const Dictionary &p_options = Dictionary());
	Error save_slot_async(const String &p_slot, const Dictionary &p_data, const Dictionary &p_options = Dictionary());
	Ref<SaveLoadResult> load_slot(const String &p_slot, const Dictionary &p_options = Dictionary());
	Error load_slot_async(const String &p_slot, const Dictionary &p_options = Dictionary());

	bool has_slot(const String &p_slot);
	Ref<SaveSlotInfo> get_slot_info(const String &p_slot);
	TypedArray<SaveSlotInfo> list_slots();
	Error delete_slot(const String &p_slot);
	Error copy_slot(const String &p_from, const String &p_to);
	PackedByteArray export_slot_data(const String &p_slot);
	Error import_slot_data(const String &p_slot, const PackedByteArray &p_file_data);

	bool flush(int p_timeout_msec = -1);
	int get_pending_count() const;
	String get_last_error_message() const { return last_message; }

	Dictionary collect_state(SceneTree *p_tree = nullptr);
	Dictionary apply_state(const Dictionary &p_state, SceneTree *p_tree = nullptr);

	void set_cloud_provider(const Ref<SaveCloudProvider> &p_provider);
	Ref<SaveCloudProvider> get_cloud_provider() const { return cloud; }
	TypedArray<Dictionary> cloud_list_slots();
	Error cloud_pull_slot(const String &p_slot);

	Dictionary get_platform_info() const;
	bool request_persistent_storage();

	// Called by the hook node when the app is paused, closed or loses focus (Web).
	void emit_autosave_requested(const String &p_reason);

	static void ensure_hook();
	// Used by PlayerPrefs: queues the already encoded preferences for writing.
	void queue_prefs_save(const String &p_path, const Vector<uint8_t> &p_raw);
	Error read_file_best(const String &p_base, Dictionary &r_data, String &r_message);

	static void register_settings();
	static void register_internal_classes();

	SaveSystem();
	~SaveSystem();
};
