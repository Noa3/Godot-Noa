/**************************************************************************/
/*  content_download.cpp                                                  */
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

#include "content_download.h"

#include "core/crypto/crypto.h"
#include "core/io/dir_access.h"
#include "core/os/os.h"

static String _lower_header(const String &p_line, String &r_value) {
	const int colon = p_line.find_char(':');
	if (colon < 0) {
		return String();
	}
	r_value = p_line.substr(colon + 1).strip_edges();
	return p_line.substr(0, colon).strip_edges().to_lower();
}

void ContentDownload::_close_client() {
	if (client.is_valid()) {
		client->close();
		client.unref();
	}
	out.unref();
	headers_done = false;
}

void ContentDownload::_fail(const String &p_error) {
	_close_client();
	error = p_error;
	stage = STAGE_ERROR;
}

void ContentDownload::_retry_or_fail(const String &p_error) {
	_close_client();
	attempts++;
	if (attempts >= MAX_ATTEMPTS) {
		_fail(p_error);
		return;
	}
	// 1, 2, 4 seconds; the next request resumes what is already stored.
	retry_at = OS::get_singleton()->get_ticks_msec() + (uint64_t(1000) << (attempts - 1));
	stage = STAGE_WAITING;
}

void ContentDownload::start_file(const String &p_url, const String &p_file_path, int64_t p_expected_size) {
	url = p_url;
	cur_url = p_url;
	file_path = p_file_path;
	expected_size = p_expected_size;
	redirects = 0;
	attempts = 0;
	error = String();
	DirAccess::make_dir_recursive_absolute(file_path.get_base_dir());
	stage = STAGE_WAITING;
	retry_at = 0;
}

void ContentDownload::start_memory(const String &p_url, int64_t p_limit) {
	url = p_url;
	cur_url = p_url;
	file_path = String();
	memory.clear();
	memory_limit = p_limit;
	expected_size = 0;
	redirects = 0;
	attempts = 0;
	error = String();
	stage = STAGE_WAITING;
	retry_at = 0;
}

void ContentDownload::restart_from_zero() {
	_close_client();
	if (!file_path.is_empty()) {
		DirAccess::remove_absolute(file_path);
	}
	memory.clear();
	received = 0;
	existing = 0;
	redirects = 0;
	cur_url = url;
	error = String();
	stage = STAGE_WAITING;
	retry_at = 0;
}

void ContentDownload::cancel() {
	_close_client();
	if (stage != STAGE_DONE) {
		stage = STAGE_ERROR;
		error = "Canceled.";
	}
}

bool ContentDownload::_start_request() {
	String scheme, host, path, fragment;
	int port = 0;
	if (cur_url.parse_url(scheme, host, port, path, fragment) != OK || host.is_empty() || (scheme != "http://" && scheme != "https://")) {
		_fail(vformat("The address \"%s\" is not a valid http or https address.", cur_url));
		return false;
	}
	const bool tls = scheme == "https://";
	if (port <= 0) {
		port = tls ? 443 : 80;
	}
	if (path.is_empty()) {
		path = "/";
	}

	// What is stored already.
	existing = 0;
	if (!file_path.is_empty()) {
		if (FileAccess::exists(file_path)) {
			Ref<FileAccess> f = FileAccess::open(file_path, FileAccess::READ);
			existing = f.is_valid() ? int64_t(f->get_length()) : 0;
			if (expected_size > 0 && existing > expected_size) {
				DirAccess::remove_absolute(file_path);
				existing = 0;
			}
		}
	} else {
		existing = 0;
		memory.clear();
	}
	received = existing;

	client = Ref<HTTPClient>(HTTPClient::create());
	if (client.is_null()) {
		_fail("This build has no HTTP client.");
		return false;
	}
	client->set_read_chunk_size(1 << 20);
	Ref<TLSOptions> tls_options;
	if (tls) {
		tls_options = TLSOptions::client();
	}
	if (client->connect_to_host(host, port, tls_options) != OK) {
		_retry_or_fail(vformat("Could not connect to %s.", host));
		return false;
	}
	stage = STAGE_CONNECTING;
	return true;
}

bool ContentDownload::_append(const PackedByteArray &p_chunk) {
	if (p_chunk.is_empty()) {
		return true;
	}
	if (file_path.is_empty()) {
		if (memory_limit > 0 && memory.size() + p_chunk.size() > memory_limit) {
			_fail("The answer is larger than allowed.");
			return false;
		}
		memory.append_array(p_chunk);
	} else {
		if (out.is_null() || !out->store_buffer(p_chunk.ptr(), p_chunk.size())) {
			_fail(vformat("Could not write \"%s\".", file_path));
			return false;
		}
	}
	received += p_chunk.size();
	return true;
}

// Looks at the status line and the headers. Returns false when the download changed its stage (redirect, retry, error).
bool ContentDownload::_handle_headers() {
	headers_done = true;
	const int code = client->get_response_code();
	List<String> headers;
	client->get_response_headers(&headers);
	String location;
	String content_range;
	for (const String &line : headers) {
		String value;
		const String name = _lower_header(line, value);
		if (name == "location") {
			location = value;
		} else if (name == "content-range") {
			content_range = value;
		}
	}

	if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
		if (location.is_empty() || ++redirects > 5) {
			_fail("Too many redirects.");
			return false;
		}
		if (location.begins_with("/")) {
			String scheme, host, path, fragment;
			int port = 0;
			cur_url.parse_url(scheme, host, port, path, fragment);
			location = scheme + host + (port > 0 ? ":" + itos(port) : "") + location;
		} else if (!location.begins_with("http://") && !location.begins_with("https://")) {
			_fail("Unsupported redirect.");
			return false;
		}
		_close_client();
		cur_url = location;
		stage = STAGE_WAITING;
		retry_at = 0;
		return false;
	}

	if (code == 416) {
		// The server has no bytes after what is stored: either the file is complete, or the stored part is wrong.
		_close_client();
		if (expected_size > 0 && existing == expected_size) {
			received = existing;
			total = existing;
			stage = STAGE_DONE;
			return false;
		}
		if (!file_path.is_empty()) {
			DirAccess::remove_absolute(file_path);
		}
		_retry_or_fail("The server refused the range.");
		return false;
	}

	if (code == 200 || code == 206) {
		int64_t length = client->get_response_body_length();
		if (code == 206) {
			// "bytes a-b/total": a must be what is stored.
			int64_t start = -1;
			int64_t full = 0;
			const int space = content_range.find_char(' ');
			const int dash = content_range.find_char('-');
			const int slash = content_range.find_char('/');
			if (space >= 0 && dash > space && slash > dash) {
				start = content_range.substr(space + 1, dash - space - 1).to_int();
				full = content_range.substr(slash + 1).to_int();
			}
			if (start != existing) {
				_close_client();
				if (!file_path.is_empty()) {
					DirAccess::remove_absolute(file_path);
				}
				_retry_or_fail("The server sent the wrong part of the file.");
				return false;
			}
			total = full > 0 ? full : (length >= 0 ? existing + length : 0);
		} else {
			// A full answer: the server did not take the range, so start the file again.
			existing = 0;
			received = 0;
			memory.clear();
			total = length >= 0 ? length : 0;
		}
		if (!file_path.is_empty()) {
			out = FileAccess::open(file_path, existing > 0 ? FileAccess::READ_WRITE : FileAccess::WRITE);
			if (out.is_null()) {
				_fail(vformat("Could not write \"%s\".", file_path));
				return false;
			}
			if (existing > 0) {
				out->seek_end();
			}
		}
		return true;
	}

	const String msg = vformat("The server answered with the error %d.", code);
	if (code >= 500 || code == 408 || code == 429) {
		_retry_or_fail(msg);
	} else {
		_fail(msg);
	}
	return false;
}

bool ContentDownload::poll(uint64_t p_budget_usec) {
	const uint64_t begin = OS::get_singleton()->get_ticks_usec();

	while (true) {
		switch (stage) {
			case STAGE_IDLE:
			case STAGE_DONE:
			case STAGE_ERROR:
				return stage != STAGE_IDLE;

			case STAGE_WAITING: {
				if (OS::get_singleton()->get_ticks_msec() < retry_at) {
					return false;
				}
				if (!_start_request()) {
					if (stage == STAGE_ERROR) {
						return true;
					}
					return false;
				}
			} break;

			case STAGE_CONNECTING: {
				client->poll();
				switch (client->get_status()) {
					case HTTPClient::STATUS_CONNECTED: {
						Vector<String> headers;
						headers.push_back("User-Agent: Godot-Noa ContentPacks");
						headers.push_back("Accept-Encoding: identity");
						if (existing > 0) {
							headers.push_back(vformat("Range: bytes=%d-", existing));
						}
						String scheme, host, path, fragment;
						int port = 0;
						cur_url.parse_url(scheme, host, port, path, fragment);
						if (path.is_empty()) {
							path = "/";
						}
						if (client->request(HTTPClient::METHOD_GET, path, headers, nullptr, 0) != OK) {
							_retry_or_fail("The request could not be sent.");
							break;
						}
						stage = STAGE_REQUESTING;
					} break;
					case HTTPClient::STATUS_CANT_CONNECT:
					case HTTPClient::STATUS_CANT_RESOLVE:
					case HTTPClient::STATUS_CONNECTION_ERROR:
					case HTTPClient::STATUS_TLS_HANDSHAKE_ERROR:
					case HTTPClient::STATUS_DISCONNECTED: {
						_retry_or_fail("Could not connect to the server.");
					} break;
					default:
						return false;
				}
			} break;

			case STAGE_REQUESTING: {
				client->poll();
				const HTTPClient::Status st = client->get_status();
				if (st == HTTPClient::STATUS_BODY || (st == HTTPClient::STATUS_CONNECTED && client->has_response())) {
					if (!_handle_headers()) {
						if (stage == STAGE_ERROR || stage == STAGE_DONE) {
							return true;
						}
						break;
					}
					stage = STAGE_BODY;
					if (st == HTTPClient::STATUS_CONNECTED) {
						// No body at all.
						if (total > 0 && received < total) {
							_retry_or_fail("The answer was empty.");
						} else {
							out.unref();
							_close_client();
							stage = STAGE_DONE;
							return true;
						}
					}
				} else if (st == HTTPClient::STATUS_CONNECTION_ERROR || st == HTTPClient::STATUS_DISCONNECTED || st == HTTPClient::STATUS_CANT_CONNECT) {
					_retry_or_fail("The connection was lost.");
				} else {
					return false;
				}
			} break;

			case STAGE_BODY: {
				// No poll() here: it would report a closed connection before the last bytes are read.
				const HTTPClient::Status st = client->get_status();
				if (st == HTTPClient::STATUS_BODY) {
					PackedByteArray chunk = client->read_response_body_chunk();
					if (!chunk.is_empty()) {
						if (!_append(chunk)) {
							return true;
						}
					}
					if (OS::get_singleton()->get_ticks_usec() - begin > p_budget_usec || chunk.is_empty()) {
						return false;
					}
				} else if (st == HTTPClient::STATUS_CONNECTED || st == HTTPClient::STATUS_DISCONNECTED) {
					// The body ended. Is everything there?
					const int64_t want = total > 0 ? total : expected_size;
					if (want > 0 && received < want) {
						_retry_or_fail("The connection ended before the file was complete.");
						break;
					}
					out.unref();
					_close_client();
					stage = STAGE_DONE;
					return true;
				} else {
					_retry_or_fail("The connection was lost.");
				}
			} break;
		}
		if (OS::get_singleton()->get_ticks_usec() - begin > p_budget_usec) {
			return stage == STAGE_DONE || stage == STAGE_ERROR;
		}
	}
}
