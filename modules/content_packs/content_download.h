/**************************************************************************/
/*  content_download.h                                                    */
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

#include "core/io/file_access.h"
#include "core/io/http_client.h"

// Godot-Noa: one download over HTTP(S) that is polled from the main loop (no threads, so it works on every platform).
// It resumes a partly downloaded file with a Range request, follows redirects and tries again after a lost connection.
class ContentDownload : public RefCounted {
	GDSOFTCLASS(ContentDownload, RefCounted);

public:
	enum Stage {
		STAGE_IDLE,
		STAGE_CONNECTING,
		STAGE_REQUESTING,
		STAGE_BODY,
		STAGE_WAITING,
		STAGE_DONE,
		STAGE_ERROR,
	};

private:
	String url;
	String file_path; // Where the data goes while it is loaded (a ".part" file), empty = keep it in memory.
	Vector<uint8_t> memory;
	int64_t memory_limit = 0;
	int64_t expected_size = 0; // 0 = unknown.

	Ref<HTTPClient> client;
	Ref<FileAccess> out;
	Stage stage = STAGE_IDLE;
	String error;

	String cur_url;
	int redirects = 0;
	int attempts = 0;
	uint64_t retry_at = 0;
	int64_t existing = 0; // Bytes that were already there when this request began.
	int64_t received = 0; // Bytes of the whole file that are stored now.
	int64_t total = 0; // Size of the whole file, as far as the server said.
	bool headers_done = false;

	void _fail(const String &p_error);
	void _retry_or_fail(const String &p_error);
	bool _start_request();
	void _close_client();
	bool _handle_headers();
	bool _append(const PackedByteArray &p_chunk);

public:
	static constexpr int MAX_ATTEMPTS = 4;

	// A file download: resumes what is in file_path (unless the file is larger than expected_size).
	void start_file(const String &p_url, const String &p_file_path, int64_t p_expected_size);
	// A small download that is kept in memory (a catalog).
	void start_memory(const String &p_url, int64_t p_limit);

	// Call every frame. Returns true when the download is over (done or failed).
	bool poll(uint64_t p_budget_usec = 3000);
	void cancel();

	Stage get_stage() const { return stage; }
	bool is_done() const { return stage == STAGE_DONE; }
	bool has_failed() const { return stage == STAGE_ERROR; }
	const String &get_error() const { return error; }
	int64_t get_received() const { return received; }
	int64_t get_total() const { return total > 0 ? total : expected_size; }
	const Vector<uint8_t> &get_memory() const { return memory; }
	// A hash mismatch of a resumed file: start again from nothing.
	void restart_from_zero();
};
