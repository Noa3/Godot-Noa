/**************************************************************************/
/*  save_system.cpp                                                       */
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

#include "save_system.h"

#include "player_prefs.h"
#include "save_marker.h"
#include "save_storage.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

// A node in the root of the running game that tells the save system when the app is paused or closed, and drives the
// delayed writing of PlayerPrefs. It only exists once saving was used, so games without saves do not pay for it.
class SaveSystemHook : public Node {
	GDCLASS(SaveSystemHook, Node);

protected:
	void _notification(int p_what) {
		SaveSystem *system = SaveSystem::get_singleton();
		if (!system) {
			return;
		}
		switch (p_what) {
			case NOTIFICATION_READY: {
				set_process_mode(PROCESS_MODE_ALWAYS);
				set_process_internal(true);
			} break;
			case NOTIFICATION_INTERNAL_PROCESS: {
				if (PlayerPrefs::get_singleton()) {
					PlayerPrefs::get_singleton()->tick(get_process_delta_time());
				}
			} break;
			case NOTIFICATION_APPLICATION_PAUSED: {
				system->emit_autosave_requested("pause");
			} break;
			case NOTIFICATION_WM_CLOSE_REQUEST: {
				system->emit_autosave_requested("close_request");
			} break;
			case NOTIFICATION_APPLICATION_FOCUS_OUT: {
				if (GLOBAL_GET("savegame/autosave_on_focus_out")) {
					system->emit_autosave_requested("focus_out");
				}
			} break;
		}
	}
};

void SaveSystem::register_internal_classes() {
	GDREGISTER_INTERNAL_CLASS(SaveSystemHook);
}

void SaveSystem::register_settings() {
	GLOBAL_DEF("savegame/directory", "user://saves");
	GLOBAL_DEF(PropertyInfo(Variant::INT, "savegame/version", PROPERTY_HINT_RANGE, "1,1000000,1"), 1);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "savegame/backup_count", PROPERTY_HINT_RANGE, "1,9,1"), 2);
	GLOBAL_DEF("savegame/compress", true);
	GLOBAL_DEF("savegame/verify_files", true);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "savegame/max_size_mb", PROPERTY_HINT_RANGE, "0,1024,1,suffix:MB"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "savegame/thumbnail_max_size", PROPERTY_HINT_RANGE, "32,512,1,suffix:px"), 256);
	GLOBAL_DEF("savegame/autosave_on_focus_out", OS::get_singleton()->has_feature("web"));
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "savegame/prefs_autosave_delay", PROPERTY_HINT_RANGE, "0,60,0.1,suffix:s"), 2.0);
	GLOBAL_DEF("savegame/prefs_path", "user://player_prefs.save");
}

bool SaveSystem::is_valid_slot_id(const String &p_slot) {
	if (p_slot.is_empty() || p_slot.length() > 64) {
		return false;
	}
	for (int i = 0; i < p_slot.length(); i++) {
		const char32_t c = p_slot[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
		if (!ok) {
			return false;
		}
	}
	// Names Windows does not allow as file names.
	static const char *reserved[] = { "con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9" };
	for (const char *name : reserved) {
		if (p_slot == name) {
			return false;
		}
	}
	return true;
}

void SaveSystem::set_save_directory(const String &p_directory) {
	_wait_idle();
	directory_override = p_directory;
}

String SaveSystem::get_save_directory() const {
	String dir = directory_override.is_empty() ? String(GLOBAL_GET("savegame/directory")) : directory_override;
	while (dir.length() > 1 && dir.ends_with("/") && !dir.ends_with("://")) {
		dir = dir.left(-1);
	}
	return dir;
}

String SaveSystem::get_slot_path(const String &p_slot) const {
	return get_save_directory().path_join(p_slot + ".save");
}

int64_t SaveSystem::get_max_save_size() const {
	const int mb = GLOBAL_GET("savegame/max_size_mb");
	if (mb > 0) {
		return MIN((int64_t)mb * 1024 * 1024, (int64_t)SaveContainer::HARD_MAX_PAYLOAD);
	}
	// The browser's storage is small and shared with the whole site; phones may kill the app while it writes.
	if (OS::get_singleton()->has_feature("web")) {
		return 16LL * 1024 * 1024;
	}
	if (OS::get_singleton()->has_feature("android") || OS::get_singleton()->has_feature("ios")) {
		return 64LL * 1024 * 1024;
	}
	return 256LL * 1024 * 1024;
}

void SaveSystem::set_current_version(int64_t p_version) {
	ERR_FAIL_COND_MSG(p_version < 0, "The save version must not be negative.");
	version_override = p_version;
}

int64_t SaveSystem::get_current_version() const {
	return version_override >= 0 ? version_override : (int64_t)(int)GLOBAL_GET("savegame/version");
}

void SaveSystem::add_migration(int64_t p_from_version, const Callable &p_step) {
	ERR_FAIL_COND_MSG(!p_step.is_valid(), "The migration step is not a valid Callable.");
	migrations[p_from_version] = p_step;
}

void SaveSystem::clear_migrations() {
	migrations.clear();
}

SaveSystem::Settings SaveSystem::_read_settings() const {
	Settings s;
	s.directory = get_save_directory();
	s.backups = CLAMP((int)GLOBAL_GET("savegame/backup_count"), 1, (int)SaveStorage::MAX_BACKUPS);
	s.compress = GLOBAL_GET("savegame/compress");
	s.verify = GLOBAL_GET("savegame/verify_files");
	s.max_payload = get_max_save_size();
	s.thumbnail_max = CLAMP((int)GLOBAL_GET("savegame/thumbnail_max_size"), 32, 512);
	return s;
}

Error SaveSystem::_prepare_save(const String &p_slot, const Dictionary &p_data, const Dictionary &p_options, Job &r_job, String &r_message) const {
	if (!is_valid_slot_id(p_slot)) {
		r_message = "\"" + p_slot + "\" is not a valid slot id. Use 1 to 64 lower case letters, digits, \"_\" or \"-\". Put the name shown to players in the \"display_name\" option.";
		return ERR_INVALID_PARAMETER;
	}
	const Settings s = _read_settings();
	r_job.kind = JOB_SAVE;
	r_job.slot = p_slot;
	r_job.base = s.directory.path_join(p_slot + ".save");
	r_job.backups = s.backups;
	r_job.verify = s.verify;
	r_job.max_payload = s.max_payload;
	r_job.thumbnail_max = s.thumbnail_max;
	r_job.compress = s.compress;

	Error err = SaveContainer::encode_payload(p_data, s.max_payload, r_job.raw, r_message);
	if (err != OK) {
		return err;
	}

	r_job.header.saved_at = (int64_t)Time::get_singleton()->get_unix_time_from_system();
	r_job.header.version = get_current_version();

	const Variant name = p_options.get("display_name", String());
	if (name.get_type() != Variant::STRING && name.get_type() != Variant::STRING_NAME) {
		r_message = "The option \"display_name\" must be a String.";
		return ERR_INVALID_PARAMETER;
	}
	r_job.header.display_name = name;

	const Variant play = p_options.get("play_time", 0.0);
	if (play.get_type() != Variant::FLOAT && play.get_type() != Variant::INT) {
		r_message = "The option \"play_time\" must be a number of seconds.";
		return ERR_INVALID_PARAMETER;
	}
	r_job.header.play_time = play;

	if (p_options.has("version")) {
		const Variant version = p_options["version"];
		if (version.get_type() != Variant::INT || (int64_t)version < 0) {
			r_message = "The option \"version\" must be a positive integer.";
			return ERR_INVALID_PARAMETER;
		}
		r_job.header.version = version;
	}
	if (p_options.has("compress")) {
		r_job.compress = p_options["compress"];
	}
	if (p_options.has("metadata")) {
		const Variant meta = p_options["metadata"];
		if (meta.get_type() != Variant::DICTIONARY) {
			r_message = "The option \"metadata\" must be a Dictionary.";
			return ERR_INVALID_PARAMETER;
		}
		err = SaveContainer::validate_variant(meta, r_message);
		if (err != OK) {
			return err;
		}
		r_job.header.metadata = meta;
	}
	if (p_options.has("thumbnail")) {
		Ref<Image> image = p_options["thumbnail"];
		if (image.is_valid() && !image->is_empty()) {
			r_job.thumbnail.instantiate();
			r_job.thumbnail->copy_from(image);
		}
	}
	return OK;
}

Vector<uint8_t> SaveSystem::_encode_thumbnail(Ref<Image> p_image, int p_max_side) {
	if (p_image.is_null() || p_image->is_empty() || p_image->is_compressed()) {
		return Vector<uint8_t>();
	}
	const int w = p_image->get_width();
	const int h = p_image->get_height();
	if (MAX(w, h) > p_max_side) {
		const float scale = (float)p_max_side / (float)MAX(w, h);
		p_image->resize(MAX(1, (int)(w * scale)), MAX(1, (int)(h * scale)), Image::INTERPOLATE_BILINEAR);
	}
	if (p_image->get_format() != Image::FORMAT_RGB8 && p_image->get_format() != Image::FORMAT_RGBA8) {
		p_image->convert(Image::FORMAT_RGBA8);
	}
	Vector<uint8_t> png = p_image->save_png_to_buffer();
	while (png.size() > SaveContainer::MAX_THUMBNAIL_SIZE && p_image->get_width() > 16) {
		p_image->resize(p_image->get_width() / 2, p_image->get_height() / 2, Image::INTERPOLATE_BILINEAR);
		png = p_image->save_png_to_buffer();
	}
	if (png.size() > SaveContainer::MAX_THUMBNAIL_SIZE) {
		return Vector<uint8_t>();
	}
	return png;
}

void SaveSystem::_run_job(Job &p_job, Outcome &r_out) {
	r_out.kind = p_job.kind;
	r_out.slot = p_job.slot;
	r_out.base = p_job.base;
	r_out.migrate = p_job.migrate;

	MutexLock io_lock(io_mutex);
	if (p_job.kind == JOB_LOAD) {
		SaveStorage::Found found;
		r_out.error = SaveStorage::read_best(p_job.base, true, p_job.max_payload, found, r_out.message);
		r_out.damaged = found.damaged;
		if (r_out.error == OK) {
			r_out.header = found.header;
			r_out.size = found.file_size;
			r_out.source = found.source;
			r_out.damaged = found.damaged;
			r_out.error = SaveContainer::decode_payload(found.raw, r_out.data, r_out.message);
		}
		return;
	}

	p_job.header.sequence = SaveStorage::next_sequence(p_job.base);
	if (p_job.thumbnail.is_valid()) {
		p_job.header.thumbnail = _encode_thumbnail(p_job.thumbnail, p_job.thumbnail_max);
		p_job.thumbnail.unref();
	}
	Vector<uint8_t> file;
	r_out.error = SaveContainer::build(p_job.header, p_job.raw, p_job.compress, file, r_out.message);
	if (r_out.error == OK) {
		r_out.error = SaveStorage::write(p_job.base, file, p_job.backups, p_job.verify, r_out.message);
	}
	r_out.header = p_job.header;
	r_out.size = file.size();
	r_out.source = "main";
}

#ifdef THREADS_ENABLED
void SaveSystem::_worker_thunk(void *p_self) {
	static_cast<SaveSystem *>(p_self)->_worker_loop();
}

void SaveSystem::_worker_loop() {
	while (true) {
		worker_sem.wait();
		Job job;
		bool have = false;
		{
			MutexLock lock(queue_mutex);
			if (!queue.is_empty()) {
				job = queue.front()->get();
				queue.pop_front();
				have = true;
			} else if (worker_exit) {
				break;
			}
		}
		if (!have) {
			continue;
		}
		Outcome out;
		_run_job(job, out);
		{
			MutexLock lock(queue_mutex);
			finished.push_back(out);
			pending--;
		}
		callable_mp(this, &SaveSystem::_deliver_finished).call_deferred();
	}
}

void SaveSystem::_start_worker() {
	if (worker_running) {
		return;
	}
	Thread::Settings settings;
	settings.priority = Thread::PRIORITY_LOW;
	worker.start(_worker_thunk, this, settings);
	worker_running = true;
}
#endif

void SaveSystem::_enqueue(Job &p_job) {
#ifdef THREADS_ENABLED
	{
		MutexLock lock(queue_mutex);
		if (p_job.kind != JOB_LOAD) {
			// A newer save of the same file replaces one that has not started yet, so that frequent autosaves cannot pile up.
			for (List<Job>::Element *E = queue.front(); E; E = E->next()) {
				if (E->get().kind == p_job.kind && E->get().base == p_job.base) {
					Outcome skipped;
					skipped.kind = E->get().kind;
					skipped.slot = E->get().slot;
					skipped.base = E->get().base;
					skipped.error = ERR_SKIP;
					skipped.message = "Replaced by a newer save of the same slot before it was written.";
					finished.push_back(skipped);
					E->erase();
					pending--;
					break;
				}
			}
		}
		queue.push_back(p_job);
		pending++;
	}
	_start_worker();
	worker_sem.post();
#else
	// No threads on this platform (single threaded Web export): the work happens now, the result is reported next frame.
	Outcome out;
	_run_job(p_job, out);
	{
		MutexLock lock(queue_mutex);
		finished.push_back(out);
	}
	callable_mp(this, &SaveSystem::_deliver_finished).call_deferred();
#endif
}

bool SaveSystem::flush(int p_timeout_msec) {
	const uint64_t start = OS::get_singleton()->get_ticks_msec();
	while (true) {
		{
			MutexLock lock(queue_mutex);
			if (pending == 0) {
				break;
			}
		}
		if (p_timeout_msec >= 0 && OS::get_singleton()->get_ticks_msec() - start >= (uint64_t)p_timeout_msec) {
			return false;
		}
		OS::get_singleton()->delay_usec(500);
	}
	_deliver_finished();
	return true;
}

void SaveSystem::_wait_idle() {
	flush(-1);
}

int SaveSystem::get_pending_count() const {
	MutexLock lock(queue_mutex);
	return pending;
}

void SaveSystem::_deliver_finished() {
	if (delivering) {
		return;
	}
	delivering = true;
	Vector<Outcome> list;
	{
		MutexLock lock(queue_mutex);
		list = finished;
		finished.clear();
	}
	for (const Outcome &out : list) {
		_finish(out);
	}
	delivering = false;
}

void SaveSystem::_web_sync() {
#ifdef WEB_ENABLED
	// The browser keeps the files in memory and copies them to its database a moment later. Ask for the copy now.
	if (Engine::get_singleton()->has_singleton("JavaScriptBridge")) {
		Object *bridge = Engine::get_singleton()->get_singleton_object("JavaScriptBridge");
		if (bridge && bridge->has_method("force_fs_sync")) {
			bridge->call("force_fs_sync");
		}
	}
#endif
}

void SaveSystem::_cloud_upload(const String &p_slot, int64_t p_sequence) {
	if (cloud.is_null() || !cloud->is_available()) {
		return;
	}
	const PackedByteArray bytes = FileAccess::get_file_as_bytes(get_slot_path(p_slot));
	if (!bytes.is_empty()) {
		cloud->upload_slot(p_slot, bytes, p_sequence);
	}
}

void SaveSystem::_finish(const Outcome &p_out) {
	switch (p_out.kind) {
		case JOB_SAVE: {
			Ref<SaveSlotInfo> info;
			if (p_out.error == OK) {
				info = SaveSlotInfo::create(p_out.slot, p_out.header, p_out.size, "main");
				_web_sync();
				_cloud_upload(p_out.slot, p_out.header.sequence);
			}
			last_message = p_out.message;
			emit_signal(SNAME("save_finished"), p_out.slot, (int)p_out.error, p_out.message, info);
		} break;
		case JOB_PREFS: {
			if (p_out.error == OK) {
				_web_sync();
			}
			if (PlayerPrefs::get_singleton()) {
				PlayerPrefs::get_singleton()->on_saved(p_out.error, p_out.message);
			}
		} break;
		case JOB_LOAD: {
			emit_signal(SNAME("load_finished"), p_out.slot, _make_load_result(p_out));
		} break;
	}
}

Error SaveSystem::_migrate(Dictionary &r_data, int64_t p_from, int64_t p_to, String &r_message) {
	for (int64_t v = p_from; v < p_to; v++) {
		if (!migrations.has(v)) {
			r_message = vformat("The save is from version %d, but this game has no migration from version %d to %d.", p_from, v, v + 1);
			return ERR_UNAVAILABLE;
		}
		const Callable step = migrations[v];
		if (!step.is_valid()) {
			r_message = vformat("The migration from version %d to %d belongs to an object that no longer exists.", v, v + 1);
			return ERR_UNAVAILABLE;
		}
		const Variant ret = step.call(r_data);
		if (ret.get_type() != Variant::DICTIONARY) {
			r_message = vformat("The migration from version %d to %d must return the converted Dictionary.", v, v + 1);
			return ERR_INVALID_DATA;
		}
		if (SaveContainer::validate_variant(ret, r_message) != OK) {
			return ERR_INVALID_DATA;
		}
		r_data = ret;
	}
	return OK;
}

Ref<SaveLoadResult> SaveSystem::_make_load_result(const Outcome &p_out) {
	Ref<SaveLoadResult> result;
	result.instantiate();
	result->set_damaged_files(p_out.damaged);
	if (p_out.error != OK) {
		result->set_error(p_out.error, p_out.message);
		last_message = p_out.message;
		return result;
	}
	Ref<SaveSlotInfo> info = SaveSlotInfo::create(p_out.slot, p_out.header, p_out.size, p_out.source);
	result->set_info(info);
	result->set_source(p_out.source);

	Dictionary data = p_out.data;
	const int64_t file_version = p_out.header.version;
	const int64_t game_version = get_current_version();
	if (p_out.migrate && file_version != game_version) {
		if (file_version > game_version) {
			const String message = vformat("The save was written by a newer version of the game (save version %d, this game understands up to %d).", file_version, game_version);
			result->set_error(ERR_FILE_UNRECOGNIZED, message);
			last_message = message;
			return result;
		}
		String message;
		const Error err = _migrate(data, file_version, game_version, message);
		if (err != OK) {
			result->set_error(err, message);
			last_message = message;
			return result;
		}
		result->set_migrated_from(file_version);
	}
	result->set_data(data);
	if (p_out.damaged > 0 || p_out.source != "main") {
		last_message = "The newest save file was damaged or incomplete; the last good file was loaded.";
	} else {
		last_message = String();
	}
	return result;
}

Error SaveSystem::save_slot(const String &p_slot, const Dictionary &p_data, const Dictionary &p_options) {
	Job job;
	String message;
	Error err = _prepare_save(p_slot, p_data, p_options, job, message);
	if (err != OK) {
		last_message = message;
		return err;
	}
	_wait_idle();
	Outcome out;
	_run_job(job, out);
	_finish(out);
	return out.error;
}

Error SaveSystem::save_slot_async(const String &p_slot, const Dictionary &p_data, const Dictionary &p_options) {
	Job job;
	String message;
	Error err = _prepare_save(p_slot, p_data, p_options, job, message);
	if (err != OK) {
		last_message = message;
		return err;
	}
	_enqueue(job);
	return OK;
}

static bool _load_options_migrate(const Dictionary &p_options) {
	return p_options.get("migrate", true);
}

Ref<SaveLoadResult> SaveSystem::load_slot(const String &p_slot, const Dictionary &p_options) {
	if (!is_valid_slot_id(p_slot)) {
		Ref<SaveLoadResult> bad;
		bad.instantiate();
		bad->set_error(ERR_INVALID_PARAMETER, "\"" + p_slot + "\" is not a valid slot id.");
		last_message = bad->get_message();
		return bad;
	}
	const Settings s = _read_settings();
	Job job;
	job.kind = JOB_LOAD;
	job.slot = p_slot;
	job.base = s.directory.path_join(p_slot + ".save");
	job.max_payload = s.max_payload;
	job.migrate = _load_options_migrate(p_options);
	_wait_idle();
	Outcome out;
	_run_job(job, out);
	return _make_load_result(out);
}

Error SaveSystem::load_slot_async(const String &p_slot, const Dictionary &p_options) {
	if (!is_valid_slot_id(p_slot)) {
		last_message = "\"" + p_slot + "\" is not a valid slot id.";
		return ERR_INVALID_PARAMETER;
	}
	const Settings s = _read_settings();
	Job job;
	job.kind = JOB_LOAD;
	job.slot = p_slot;
	job.base = s.directory.path_join(p_slot + ".save");
	job.max_payload = s.max_payload;
	job.migrate = _load_options_migrate(p_options);
	_enqueue(job);
	return OK;
}

bool SaveSystem::has_slot(const String &p_slot) {
	return get_slot_info(p_slot).is_valid();
}

Ref<SaveSlotInfo> SaveSystem::get_slot_info(const String &p_slot) {
	if (!is_valid_slot_id(p_slot)) {
		return Ref<SaveSlotInfo>();
	}
	_wait_idle();
	MutexLock io_lock(io_mutex);
	SaveStorage::Found found;
	String message;
	if (SaveStorage::read_best(get_slot_path(p_slot), false, 0, found, message) != OK) {
		return Ref<SaveSlotInfo>();
	}
	return SaveSlotInfo::create(p_slot, found.header, found.file_size, found.source);
}

struct SlotInfoNewestFirst {
	bool operator()(const Ref<SaveSlotInfo> &p_a, const Ref<SaveSlotInfo> &p_b) const {
		if (p_a->get_saved_at() != p_b->get_saved_at()) {
			return p_a->get_saved_at() > p_b->get_saved_at();
		}
		return p_a->get_slot() < p_b->get_slot();
	}
};

TypedArray<SaveSlotInfo> SaveSystem::list_slots() {
	TypedArray<SaveSlotInfo> out;
	_wait_idle();
	const String dir = get_save_directory();
	Ref<DirAccess> da = DirAccess::open(dir);
	if (da.is_null()) {
		return out;
	}
	// The player prefs file uses the slot file format; it is no slot when savegame/directory is the folder it lives in.
	const String prefs_path = (PlayerPrefs::get_singleton() ? PlayerPrefs::get_singleton()->get_file_path() : String(GLOBAL_GET("savegame/prefs_path"))).simplify_path();
	Vector<String> ids;
	da->list_dir_begin();
	String file = da->get_next();
	while (!file.is_empty()) {
		if (!da->current_is_dir()) {
			const int p = file.find(".save");
			if (p > 0) {
				const String rest = file.substr(p);
				const bool ours = rest == ".save" || rest == ".save.tmp" || rest.begins_with(".save.bak");
				const String id = file.left(p);
				if (ours && is_valid_slot_id(id) && !ids.has(id) && dir.path_join(id + ".save").simplify_path() != prefs_path) {
					ids.push_back(id);
				}
			}
		}
		file = da->get_next();
	}
	da->list_dir_end();
	ids.sort();

	MutexLock io_lock(io_mutex);
	Vector<Ref<SaveSlotInfo>> infos;
	for (const String &id : ids) {
		SaveStorage::Found found;
		String message;
		if (SaveStorage::read_best(get_slot_path(id), false, 0, found, message) == OK) {
			infos.push_back(SaveSlotInfo::create(id, found.header, found.file_size, found.source));
		} else {
			// Every file of the slot is unusable: still list it, so that the player sees it and can delete it.
			Ref<SaveSlotInfo> broken = SaveSlotInfo::create(id, SaveContainerHeader(), 0, "damaged");
			infos.push_back(broken);
		}
	}
	infos.sort_custom<SlotInfoNewestFirst>();
	for (const Ref<SaveSlotInfo> &info : infos) {
		out.push_back(info);
	}
	return out;
}

Error SaveSystem::delete_slot(const String &p_slot) {
	if (!is_valid_slot_id(p_slot)) {
		last_message = "\"" + p_slot + "\" is not a valid slot id.";
		return ERR_INVALID_PARAMETER;
	}
	_wait_idle();
	const String base = get_slot_path(p_slot);
	{
		MutexLock io_lock(io_mutex);
		if (!SaveStorage::any_file_exists(base) && !FileAccess::exists(SaveStorage::corrupt_path(base))) {
			return ERR_FILE_NOT_FOUND;
		}
		SaveStorage::remove_all(base);
	}
	_web_sync();
	if (cloud.is_valid() && cloud->is_available()) {
		cloud->delete_slot(p_slot);
	}
	return OK;
}

Error SaveSystem::copy_slot(const String &p_from, const String &p_to) {
	if (!is_valid_slot_id(p_from) || !is_valid_slot_id(p_to)) {
		last_message = "Not a valid slot id.";
		return ERR_INVALID_PARAMETER;
	}
	if (p_from == p_to) {
		return OK;
	}
	const PackedByteArray bytes = export_slot_data(p_from);
	if (bytes.is_empty()) {
		return ERR_FILE_NOT_FOUND;
	}
	return import_slot_data(p_to, bytes);
}

PackedByteArray SaveSystem::export_slot_data(const String &p_slot) {
	if (!is_valid_slot_id(p_slot)) {
		return PackedByteArray();
	}
	_wait_idle();
	const Settings s = _read_settings();
	MutexLock io_lock(io_mutex);
	SaveStorage::Found found;
	String message;
	if (SaveStorage::read_best(get_slot_path(p_slot), true, s.max_payload, found, message) != OK) {
		last_message = message;
		return PackedByteArray();
	}
	Vector<uint8_t> file;
	if (SaveContainer::build(found.header, found.raw, s.compress, file, message) != OK) {
		last_message = message;
		return PackedByteArray();
	}
	return file;
}

Error SaveSystem::import_slot_data(const String &p_slot, const PackedByteArray &p_file_data) {
	if (!is_valid_slot_id(p_slot)) {
		last_message = "\"" + p_slot + "\" is not a valid slot id.";
		return ERR_INVALID_PARAMETER;
	}
	_wait_idle();
	const Settings s = _read_settings();
	SaveContainerHeader header;
	Vector<uint8_t> raw;
	String message;
	Error err = SaveContainer::parse_file(p_file_data, s.max_payload, header, raw, message);
	if (err == OK) {
		// Also make sure the payload is safe data before it enters the slot.
		Dictionary data;
		err = SaveContainer::decode_payload(raw, data, message);
	}
	if (err != OK) {
		last_message = message;
		return err;
	}
	const String base = get_slot_path(p_slot);
	MutexLock io_lock(io_mutex);
	header.sequence = SaveStorage::next_sequence(base);
	Vector<uint8_t> file;
	err = SaveContainer::build(header, raw, s.compress, file, message);
	if (err == OK) {
		err = SaveStorage::write(base, file, s.backups, s.verify, message);
	}
	last_message = message;
	if (err == OK) {
		_web_sync();
	}
	return err;
}

Dictionary SaveSystem::collect_state(SceneTree *p_tree) {
	Dictionary out;
	SceneTree *tree = p_tree ? p_tree : SceneTree::get_singleton();
	ERR_FAIL_NULL_V(tree, out);
	const Vector<Node *> nodes = tree->get_nodes_in_group(SaveMarker::GROUP_NAME);
	for (int i = 0; i < nodes.size(); i++) {
		SaveMarker *marker = Object::cast_to<SaveMarker>(nodes[i]);
		if (!marker || !marker->is_enabled()) {
			continue;
		}
		const String id = marker->get_effective_id();
		if (id.is_empty()) {
			continue;
		}
		if (out.has(id)) {
			ERR_PRINT(vformat("SaveSystem: two SaveMarker nodes use the id \"%s\". Only the first is saved; give them different save_id values.", id));
			continue;
		}
		out[id] = marker->collect();
	}
	return out;
}

Dictionary SaveSystem::apply_state(const Dictionary &p_state, SceneTree *p_tree) {
	Dictionary report;
	PackedStringArray applied;
	PackedStringArray missing_in_scene;
	PackedStringArray not_in_save;
	PackedStringArray skipped;
	SceneTree *tree = p_tree ? p_tree : SceneTree::get_singleton();
	ERR_FAIL_NULL_V(tree, report);

	HashSet<String> seen;
	const Vector<Node *> nodes = tree->get_nodes_in_group(SaveMarker::GROUP_NAME);
	for (int i = 0; i < nodes.size(); i++) {
		SaveMarker *marker = Object::cast_to<SaveMarker>(nodes[i]);
		if (!marker || !marker->is_enabled()) {
			continue;
		}
		const String id = marker->get_effective_id();
		if (id.is_empty() || seen.has(id)) {
			continue;
		}
		seen.insert(id);
		const Variant entry = p_state.get(id, Variant());
		if (entry.get_type() != Variant::DICTIONARY) {
			not_in_save.push_back(id);
			continue;
		}
		const PackedStringArray problems = marker->apply(entry);
		applied.push_back(id);
		for (const String &problem : problems) {
			skipped.push_back(id + ": " + problem);
		}
	}
	const Array keys = p_state.keys();
	for (int i = 0; i < keys.size(); i++) {
		const String id = keys[i];
		if (!seen.has(id)) {
			missing_in_scene.push_back(id);
		}
	}
	report["applied"] = applied;
	report["missing_in_scene"] = missing_in_scene;
	report["not_in_save"] = not_in_save;
	report["skipped"] = skipped;
	return report;
}

void SaveSystem::set_cloud_provider(const Ref<SaveCloudProvider> &p_provider) {
	cloud = p_provider;
}

TypedArray<Dictionary> SaveSystem::cloud_list_slots() {
	if (cloud.is_null() || !cloud->is_available()) {
		return TypedArray<Dictionary>();
	}
	return cloud->list_remote_slots();
}

Error SaveSystem::cloud_pull_slot(const String &p_slot) {
	if (cloud.is_null() || !cloud->is_available()) {
		last_message = "No cloud provider is available.";
		return ERR_UNAVAILABLE;
	}
	const PackedByteArray bytes = cloud->download_slot(p_slot);
	if (bytes.is_empty()) {
		last_message = "The cloud provider returned no data for this slot.";
		return ERR_FILE_NOT_FOUND;
	}
	return import_slot_data(p_slot, bytes);
}

Dictionary SaveSystem::get_platform_info() const {
	Dictionary info;
	const bool web = OS::get_singleton()->has_feature("web");
	const bool mobile = OS::get_singleton()->has_feature("android") || OS::get_singleton()->has_feature("ios");
	info["platform"] = OS::get_singleton()->get_name();
	info["save_directory"] = ProjectSettings::get_singleton()->globalize_path(get_save_directory());
	// False in a private browser window: saves are then lost when the page is closed.
	info["persistent"] = OS::get_singleton()->is_userfs_persistent();
	info["max_save_size"] = get_max_save_size();
	info["delayed_persistence"] = web;
	info["may_be_closed_at_any_time"] = web || mobile;
#ifdef THREADS_ENABLED
	info["background_writes"] = true;
#else
	info["background_writes"] = false;
#endif
	return info;
}

bool SaveSystem::request_persistent_storage() {
#ifdef WEB_ENABLED
	// Asks the browser not to clear the site's data when it runs low on space. The browser may show a question.
	if (Engine::get_singleton()->has_singleton("JavaScriptBridge")) {
		Object *bridge = Engine::get_singleton()->get_singleton_object("JavaScriptBridge");
		if (bridge) {
			const Variant ret = bridge->call("eval", "(navigator.storage && navigator.storage.persist) ? (navigator.storage.persist(), true) : false");
			return ret.get_type() == Variant::BOOL && (bool)ret;
		}
	}
#endif
	return false;
}

void SaveSystem::emit_autosave_requested(const String &p_reason) {
	emit_signal(SNAME("autosave_requested"), p_reason);
	if (PlayerPrefs::get_singleton()) {
		PlayerPrefs::get_singleton()->save();
	}
	// The app may be gone in a moment (phones give a few seconds): finish what is queued, but never hang.
	flush(2000);
}

void SaveSystem::ensure_hook() {
	SaveSystem *system = singleton;
	if (!system || ObjectDB::get_instance(system->hook_id)) {
		return;
	}
	SceneTree *tree = SceneTree::get_singleton();
	if (!tree || !tree->get_root()) {
		return;
	}
	SaveSystemHook *hook = memnew(SaveSystemHook);
	hook->set_name("SaveSystemHook");
	system->hook_id = hook->get_instance_id();
	tree->get_root()->call_deferred(SNAME("add_child"), hook, false, (int)Node::INTERNAL_MODE_BACK);
}

void SaveSystem::queue_prefs_save(const String &p_path, const Vector<uint8_t> &p_raw) {
	const Settings s = _read_settings();
	Job job;
	job.kind = JOB_PREFS;
	job.base = p_path;
	job.raw = p_raw;
	job.header.saved_at = (int64_t)Time::get_singleton()->get_unix_time_from_system();
	job.header.version = 1;
	job.compress = false;
	job.backups = s.backups;
	job.verify = s.verify;
	job.max_payload = s.max_payload;
	_enqueue(job);
}

Error SaveSystem::read_file_best(const String &p_base, Dictionary &r_data, String &r_message) {
	_wait_idle();
	MutexLock io_lock(io_mutex);
	SaveStorage::Found found;
	Error err = SaveStorage::read_best(p_base, true, SaveContainer::HARD_MAX_PAYLOAD, found, r_message);
	if (err != OK) {
		return err;
	}
	return SaveContainer::decode_payload(found.raw, r_data, r_message);
}

void SaveSystem::_bind_methods() {
	ClassDB::bind_static_method("SaveSystem", D_METHOD("is_valid_slot_id", "slot"), &SaveSystem::is_valid_slot_id);
	ClassDB::bind_method(D_METHOD("set_save_directory", "directory"), &SaveSystem::set_save_directory);
	ClassDB::bind_method(D_METHOD("get_save_directory"), &SaveSystem::get_save_directory);
	ClassDB::bind_method(D_METHOD("get_slot_path", "slot"), &SaveSystem::get_slot_path);
	ClassDB::bind_method(D_METHOD("get_max_save_size"), &SaveSystem::get_max_save_size);

	ClassDB::bind_method(D_METHOD("set_current_version", "version"), &SaveSystem::set_current_version);
	ClassDB::bind_method(D_METHOD("get_current_version"), &SaveSystem::get_current_version);
	ClassDB::bind_method(D_METHOD("add_migration", "from_version", "step"), &SaveSystem::add_migration);
	ClassDB::bind_method(D_METHOD("clear_migrations"), &SaveSystem::clear_migrations);

	ClassDB::bind_method(D_METHOD("save_slot", "slot", "data", "options"), &SaveSystem::save_slot, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("save_slot_async", "slot", "data", "options"), &SaveSystem::save_slot_async, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("load_slot", "slot", "options"), &SaveSystem::load_slot, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("load_slot_async", "slot", "options"), &SaveSystem::load_slot_async, DEFVAL(Dictionary()));

	ClassDB::bind_method(D_METHOD("has_slot", "slot"), &SaveSystem::has_slot);
	ClassDB::bind_method(D_METHOD("get_slot_info", "slot"), &SaveSystem::get_slot_info);
	ClassDB::bind_method(D_METHOD("list_slots"), &SaveSystem::list_slots);
	ClassDB::bind_method(D_METHOD("delete_slot", "slot"), &SaveSystem::delete_slot);
	ClassDB::bind_method(D_METHOD("copy_slot", "from_slot", "to_slot"), &SaveSystem::copy_slot);
	ClassDB::bind_method(D_METHOD("export_slot_data", "slot"), &SaveSystem::export_slot_data);
	ClassDB::bind_method(D_METHOD("import_slot_data", "slot", "file_data"), &SaveSystem::import_slot_data);

	ClassDB::bind_method(D_METHOD("flush", "timeout_msec"), &SaveSystem::flush, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("get_pending_count"), &SaveSystem::get_pending_count);
	ClassDB::bind_method(D_METHOD("get_last_error_message"), &SaveSystem::get_last_error_message);

	ClassDB::bind_method(D_METHOD("collect_state", "tree"), &SaveSystem::collect_state, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("apply_state", "state", "tree"), &SaveSystem::apply_state, DEFVAL(Variant()));

	ClassDB::bind_method(D_METHOD("set_cloud_provider", "provider"), &SaveSystem::set_cloud_provider);
	ClassDB::bind_method(D_METHOD("get_cloud_provider"), &SaveSystem::get_cloud_provider);
	ClassDB::bind_method(D_METHOD("cloud_list_slots"), &SaveSystem::cloud_list_slots);
	ClassDB::bind_method(D_METHOD("cloud_pull_slot", "slot"), &SaveSystem::cloud_pull_slot);

	ClassDB::bind_method(D_METHOD("get_platform_info"), &SaveSystem::get_platform_info);
	ClassDB::bind_method(D_METHOD("request_persistent_storage"), &SaveSystem::request_persistent_storage);
	ClassDB::bind_method(D_METHOD("emit_autosave_requested", "reason"), &SaveSystem::emit_autosave_requested);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_version"), "set_current_version", "get_current_version");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "save_directory"), "set_save_directory", "get_save_directory");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cloud_provider", PROPERTY_HINT_RESOURCE_TYPE, "SaveCloudProvider", PROPERTY_USAGE_NONE), "set_cloud_provider", "get_cloud_provider");

	ADD_SIGNAL(MethodInfo("save_finished", PropertyInfo(Variant::STRING, "slot"), PropertyInfo(Variant::INT, "error"), PropertyInfo(Variant::STRING, "message"), PropertyInfo(Variant::OBJECT, "info", PROPERTY_HINT_RESOURCE_TYPE, "SaveSlotInfo")));
	ADD_SIGNAL(MethodInfo("load_finished", PropertyInfo(Variant::STRING, "slot"), PropertyInfo(Variant::OBJECT, "result", PROPERTY_HINT_RESOURCE_TYPE, "SaveLoadResult")));
	ADD_SIGNAL(MethodInfo("autosave_requested", PropertyInfo(Variant::STRING, "reason")));
}

SaveSystem::SaveSystem() {
	singleton = this;
}

SaveSystem::~SaveSystem() {
#ifdef THREADS_ENABLED
	// Finish everything that was queued: a save started before the game closed must not be lost.
	if (worker_running) {
		{
			MutexLock lock(queue_mutex);
			worker_exit = true;
		}
		worker_sem.post();
		worker.wait_to_finish();
		worker_running = false;
	}
#endif
	singleton = nullptr;
}
