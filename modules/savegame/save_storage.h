/**************************************************************************/
/*  save_storage.h                                                        */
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

#include "save_container.h"

// Reads and writes the files of one save (a "base path" such as user://saves/slot1.save) so that a crash, a power loss
// or a killed app cannot destroy the last good save.
//
// Writing: the new file is written next to the old one as <base>.tmp, checked, the old file is moved to <base>.bak
// (older backups move to .bak2, .bak3, ...) and only then the new file takes the name <base>. At every moment at least
// one complete file exists. Reading picks the newest file that passes the check sum, so a damaged file falls back to
// the last good one. Nothing is deleted on reading.
class SaveStorage {
public:
	enum {
		MAX_BACKUPS = 9,
	};

	struct Found {
		SaveContainerHeader header;
		Vector<uint8_t> raw; // Unpacked payload. Only filled when reading in full.
		String source; // "main", "temporary" or "backup".
		int64_t file_size = 0;
		int damaged = 0; // How many existing files failed the check.
	};

	static String temp_path(const String &p_base);
	static String backup_path(const String &p_base, int p_index);
	static String corrupt_path(const String &p_base);

	static bool any_file_exists(const String &p_base);

	// p_full: read the whole file, check the check sum and return the payload. Otherwise only the header is read (structure and size are checked).
	static Error read_best(const String &p_base, bool p_full, int64_t p_max_payload, Found &r_found, String &r_message);
	static int64_t next_sequence(const String &p_base);

	static Error write(const String &p_base, const Vector<uint8_t> &p_file, int p_backups, bool p_verify, String &r_message);
	static void remove_all(const String &p_base);
};
