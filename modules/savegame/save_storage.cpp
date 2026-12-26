/**************************************************************************/
/*  save_storage.cpp                                                      */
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

#include "save_storage.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"

String SaveStorage::temp_path(const String &p_base) {
	return p_base + ".tmp";
}

String SaveStorage::backup_path(const String &p_base, int p_index) {
	return p_index <= 1 ? p_base + ".bak" : p_base + ".bak" + itos(p_index);
}

String SaveStorage::corrupt_path(const String &p_base) {
	return p_base + ".corrupt";
}

bool SaveStorage::any_file_exists(const String &p_base) {
	if (FileAccess::exists(p_base) || FileAccess::exists(temp_path(p_base))) {
		return true;
	}
	for (int i = 1; i <= MAX_BACKUPS; i++) {
		if (FileAccess::exists(backup_path(p_base, i))) {
			return true;
		}
	}
	return false;
}

// Looks at one file. Returns OK when it is a complete, valid save file.
static Error _examine(const String &p_path, bool p_full, int64_t p_max_payload, SaveStorage::Found &r_found, String &r_message) {
	Error open_err = OK;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ, &open_err);
	if (f.is_null()) {
		r_message = "The file could not be opened.";
		return open_err != OK ? open_err : ERR_FILE_CANT_OPEN;
	}
	const int64_t length = f->get_length();
	uint8_t fixed[SaveContainer::FIXED_SIZE];
	if (length < SaveContainer::FIXED_SIZE || f->get_buffer(fixed, SaveContainer::FIXED_SIZE) != SaveContainer::FIXED_SIZE) {
		r_message = "The file is too short to be a save file.";
		return ERR_FILE_CORRUPT;
	}
	SaveContainerLayout layout;
	Error err = SaveContainer::parse_layout(fixed, length, layout, r_message);
	if (err != OK) {
		return err;
	}
	if (length != layout.total_size) {
		r_message = length < layout.total_size ? "The save file is cut off (it was not written completely)." : "The save file has unexpected data at its end.";
		return ERR_FILE_CORRUPT;
	}
	r_found.file_size = length;
	if (p_full) {
		if ((int64_t)layout.raw_size > p_max_payload) {
			r_message = "The save data is larger than the allowed size on this platform.";
			return ERR_OUT_OF_MEMORY;
		}
		Vector<uint8_t> all;
		all.resize(length);
		f->seek(0);
		if (f->get_buffer(all.ptrw(), length) != (uint64_t)length) {
			r_message = "The save file could not be read completely.";
			return ERR_FILE_CANT_READ;
		}
		return SaveContainer::parse_file(all, p_max_payload, r_found.header, r_found.raw, r_message);
	}
	Vector<uint8_t> header_bytes;
	header_bytes.resize(layout.header_size);
	if (f->get_buffer(header_bytes.ptrw(), layout.header_size) != layout.header_size) {
		r_message = "The save file could not be read completely.";
		return ERR_FILE_CANT_READ;
	}
	return SaveContainer::parse_header(header_bytes.ptr(), layout.header_size, r_found.header, r_message);
}

Error SaveStorage::read_best(const String &p_base, bool p_full, int64_t p_max_payload, Found &r_found, String &r_message) {
	bool have = false;
	int damaged = 0;
	Error first_error = ERR_FILE_NOT_FOUND;
	String first_message = "There is no save in this slot.";
	const String sources[2] = { "main", "temporary" };
	const String paths[2] = { p_base, temp_path(p_base) };

	for (int i = 0; i < 2; i++) {
		if (!FileAccess::exists(paths[i])) {
			continue;
		}
		Found candidate;
		String message;
		Error err = _examine(paths[i], p_full, p_max_payload, candidate, message);
		if (err == OK) {
			if (!have || candidate.header.sequence > r_found.header.sequence) {
				r_found = candidate;
				r_found.source = sources[i];
				have = true;
			}
		} else {
			damaged++;
			if (first_error == ERR_FILE_NOT_FOUND) {
				first_error = err;
				first_message = message;
			}
		}
	}
	if (!have) {
		for (int i = 1; i <= MAX_BACKUPS; i++) {
			const String path = backup_path(p_base, i);
			if (!FileAccess::exists(path)) {
				continue;
			}
			Found candidate;
			String message;
			Error err = _examine(path, p_full, p_max_payload, candidate, message);
			if (err == OK) {
				r_found = candidate;
				r_found.source = "backup";
				have = true;
				break;
			}
			damaged++;
			if (first_error == ERR_FILE_NOT_FOUND) {
				first_error = err;
				first_message = message;
			}
		}
	}
	if (!have) {
		r_found.damaged = damaged;
		r_message = first_message;
		return first_error;
	}
	r_found.damaged = damaged;
	return OK;
}

int64_t SaveStorage::next_sequence(const String &p_base) {
	int64_t highest = 0;
	const int count = 2 + MAX_BACKUPS;
	for (int i = 0; i < count; i++) {
		const String path = i == 0 ? p_base : (i == 1 ? temp_path(p_base) : backup_path(p_base, i - 1));
		if (!FileAccess::exists(path)) {
			continue;
		}
		Found f;
		String message;
		if (_examine(path, false, 0, f, message) == OK) {
			highest = MAX(highest, f.header.sequence);
		}
	}
	return highest + 1;
}

Error SaveStorage::write(const String &p_base, const Vector<uint8_t> &p_file, int p_backups, bool p_verify, String &r_message) {
	p_backups = CLAMP(p_backups, 1, (int)MAX_BACKUPS);
	const String dir = p_base.get_base_dir();
	if (!dir.is_empty() && !DirAccess::dir_exists_absolute(dir)) {
		Error mk = DirAccess::make_dir_recursive_absolute(dir);
		if (mk != OK) {
			r_message = "The save folder could not be created: " + dir;
			return mk;
		}
	}

	const String tmp = temp_path(p_base);
	{
		Error open_err = OK;
		Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::WRITE, &open_err);
		if (f.is_null()) {
			r_message = "The save file could not be created (is the disk full or write protected?).";
			return open_err != OK ? open_err : ERR_FILE_CANT_OPEN;
		}
		f->store_buffer(p_file);
		f->flush();
		const Error write_err = f->get_error();
		f->close();
		if (write_err != OK) {
			DirAccess::remove_absolute(tmp);
			r_message = "Writing the save file failed (is the disk full?).";
			return ERR_FILE_CANT_WRITE;
		}
	}

	if (p_verify) {
		Found check;
		String message;
		const Error verify_err = _examine(tmp, true, SaveContainer::HARD_MAX_PAYLOAD, check, message);
		if (verify_err != OK) {
			DirAccess::remove_absolute(tmp);
			r_message = "The written file did not pass the check: " + message;
			return ERR_FILE_CORRUPT;
		}
	}

	// Make room: the current file becomes the newest backup, but only if it is itself a good file. A damaged one is
	// kept aside for inspection and never replaces a good backup.
	if (FileAccess::exists(p_base)) {
		Found current;
		String message;
		const Error cur_err = _examine(p_base, p_verify, SaveContainer::HARD_MAX_PAYLOAD, current, message);
		if (cur_err == OK) {
			for (int i = p_backups - 1; i >= 1; i--) {
				const String from = backup_path(p_base, i);
				if (FileAccess::exists(from)) {
					DirAccess::rename_absolute(from, backup_path(p_base, i + 1));
				}
			}
			const Error mv = DirAccess::rename_absolute(p_base, backup_path(p_base, 1));
			if (mv != OK) {
				DirAccess::remove_absolute(tmp);
				r_message = "The previous save file could not be moved to its backup.";
				return mv;
			}
		} else {
			DirAccess::rename_absolute(p_base, corrupt_path(p_base));
		}
	}

	const Error finish = DirAccess::rename_absolute(tmp, p_base);
	if (finish != OK) {
		// Put the old file back so that the slot is not left without its main file. The new file stays as .tmp and is found by reading.
		if (!FileAccess::exists(p_base) && FileAccess::exists(backup_path(p_base, 1))) {
			DirAccess::rename_absolute(backup_path(p_base, 1), p_base);
		}
		r_message = "The new save file could not be moved into place.";
		return finish;
	}

	for (int i = p_backups + 1; i <= MAX_BACKUPS; i++) {
		const String extra = backup_path(p_base, i);
		if (FileAccess::exists(extra)) {
			DirAccess::remove_absolute(extra);
		}
	}
	return OK;
}

void SaveStorage::remove_all(const String &p_base) {
	const String paths[3] = { p_base, temp_path(p_base), corrupt_path(p_base) };
	for (int i = 0; i < 3; i++) {
		if (FileAccess::exists(paths[i])) {
			DirAccess::remove_absolute(paths[i]);
		}
	}
	for (int i = 1; i <= MAX_BACKUPS; i++) {
		const String path = backup_path(p_base, i);
		if (FileAccess::exists(path)) {
			DirAccess::remove_absolute(path);
		}
	}
}
