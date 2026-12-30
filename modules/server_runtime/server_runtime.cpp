/**************************************************************************/
/*  server_runtime.cpp                                                    */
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

#include "server_runtime.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/logger.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/string/print_string.h"
#include "core/templates/safe_refcount.h"
#include "scene/main/multiplayer_api.h"
#include "scene/main/node.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

#include <stdio.h>

#if defined(UNIX_ENABLED)
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#endif

#if defined(WINDOWS_ENABLED)
#include <windows.h>
#endif

ServerRuntime *ServerRuntime::singleton = nullptr;

// State shared with signal handlers and the console thread. It lives outside of the object, because a signal handler
// and a thread that cannot be woken up (Windows console) may outlive it.
namespace {
SafeNumeric<int> g_signal_count;
SafeNumeric<int> g_last_signal;

Mutex g_console_mutex;
LocalVector<String> g_console_lines;
SafeFlag g_console_stop;
SafeFlag g_console_ended;
bool g_console_detached = false;
Thread *g_console_thread = nullptr;

#if defined(UNIX_ENABLED)
struct sigaction g_old_actions[3];
const int g_handled_signals[3] = { SIGINT, SIGTERM, SIGHUP };
bool g_handlers_installed = false;

void _signal_handler(int p_signal) {
	g_last_signal.set(p_signal);
	g_signal_count.increment();
}
#endif

#if defined(WINDOWS_ENABLED)
bool g_handlers_installed = false;

BOOL WINAPI _ctrl_handler(DWORD p_type) {
	switch (p_type) {
		case CTRL_C_EVENT:
		case CTRL_BREAK_EVENT:
			g_last_signal.set(2);
			g_signal_count.increment();
			return TRUE;
		case CTRL_CLOSE_EVENT:
		case CTRL_LOGOFF_EVENT:
		case CTRL_SHUTDOWN_EVENT:
			g_last_signal.set(15);
			g_signal_count.increment();
			// Windows ends the process when this function returns. Give the game time to save; the process ends before the wait does.
			Sleep(8000);
			return TRUE;
		default:
			return FALSE;
	}
}
#endif

String _signal_name(int p_signal) {
	switch (p_signal) {
		case 2:
			return "SIGINT";
		case 15:
			return "SIGTERM";
		case 1:
			return "SIGHUP";
		default:
			return "signal " + itos(p_signal);
	}
}

void _push_console_bytes(Vector<char> &r_pending, const char *p_data, int p_count) {
	for (int i = 0; i < p_count; i++) {
		char c = p_data[i];
		if (c == '\n') {
			String line = String::utf8(r_pending.ptr(), r_pending.size()).strip_edges();
			r_pending.clear();
			MutexLock lock(g_console_mutex);
			if (g_console_lines.size() < 1000) {
				g_console_lines.push_back(line);
			}
		} else if (r_pending.size() < 65536) {
			r_pending.push_back(c);
		}
	}
}

#if defined(UNIX_ENABLED)
void _console_reader(void *) {
	Vector<char> pending;
	char buffer[512];
	const bool is_tty = isatty(0);
	while (!g_console_stop.is_set()) {
		if (is_tty && tcgetpgrp(0) != getpgrp()) {
			// A background process must not read from the terminal (the system would stop it).
			OS::get_singleton()->delay_usec(200000);
			continue;
		}
		struct pollfd pfd;
		pfd.fd = 0;
		pfd.events = POLLIN;
		pfd.revents = 0;
		int r = poll(&pfd, 1, 100);
		if (r < 0) {
			if (errno == EINTR) {
				continue;
			}
			break;
		}
		if (r == 0) {
			continue;
		}
		if (pfd.revents & (POLLIN | POLLHUP)) {
			ssize_t n = read(0, buffer, sizeof(buffer));
			if (n <= 0) {
				break;
			}
			_push_console_bytes(pending, buffer, (int)n);
		} else {
			break;
		}
	}
	if (!pending.is_empty()) {
		_push_console_bytes(pending, "\n", 1); // A last line without a line break.
	}
	g_console_ended.set();
}
#elif defined(WINDOWS_ENABLED)
void _console_reader(void *) {
	HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
	Vector<char> pending;
	char buffer[512];
	if (h == nullptr || h == INVALID_HANDLE_VALUE) {
		g_console_ended.set();
		return;
	}
	const DWORD type = GetFileType(h);
	while (!g_console_stop.is_set()) {
		if (type == FILE_TYPE_PIPE) {
			DWORD available = 0;
			if (!PeekNamedPipe(h, nullptr, 0, nullptr, &available, nullptr)) {
				break;
			}
			if (available == 0) {
				Sleep(50);
				continue;
			}
		}
		DWORD got = 0;
		if (!ReadFile(h, buffer, sizeof(buffer), &got, nullptr) || got == 0) {
			break;
		}
		_push_console_bytes(pending, buffer, (int)got);
	}
	g_console_ended.set();
}
#endif

bool _truthy(const String &p_text) {
	const String t = p_text.strip_edges().to_lower();
	return t.is_empty() || t == "1" || t == "true" || t == "yes" || t == "on";
}

String _normalize_name(const String &p_name) {
	return p_name.strip_edges().to_lower().replace("-", "_");
}
} // namespace

PackedStringArray ServerRuntime::split_command_line(const String &p_line) {
	PackedStringArray result;
	String current;
	bool has_token = false;
	bool in_quote = false;
	for (int i = 0; i < p_line.length(); i++) {
		const char32_t c = p_line[i];
		if (in_quote) {
			if (c == '\\' && i + 1 < p_line.length() && (p_line[i + 1] == '"' || p_line[i + 1] == '\\')) {
				current += p_line[i + 1];
				i++;
			} else if (c == '"') {
				in_quote = false;
			} else {
				current += c;
			}
		} else if (c == '"') {
			in_quote = true;
			has_token = true;
		} else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
			if (has_token || !current.is_empty()) {
				result.push_back(current);
				current = String();
				has_token = false;
			}
		} else {
			current += c;
		}
	}
	if (has_token || !current.is_empty()) {
		result.push_back(current);
	}
	return result;
}

void ServerRuntime::parse_arguments(const Vector<String> &p_args, HashMap<String, String> &r_values) {
	for (int i = 0; i < p_args.size(); i++) {
		const String &arg = p_args[i];
		if (!arg.begins_with("--") || arg.length() <= 2) {
			continue;
		}
		const String body = arg.substr(2);
		const int eq = body.find_char('=');
		if (eq >= 0) {
			r_values[_normalize_name(body.left(eq))] = body.substr(eq + 1);
		} else if (i + 1 < p_args.size() && !p_args[i + 1].begins_with("-")) {
			r_values[_normalize_name(body)] = p_args[i + 1];
			i++;
		} else {
			r_values[_normalize_name(body)] = "true";
		}
	}
}

bool ServerRuntime::_is_secret_name(const String &p_name) {
	const String n = p_name.to_lower();
	return n.contains("password") || n.contains("passwd") || n.contains("secret") || n.contains("token") || n.contains("api_key");
}

// ---------------------------------------------------------------------------------------------------------------------
// Settings

void ServerRuntime::_ensure_config_loaded() {
	if (config_loaded) {
		return;
	}
	config_loaded = true;
	arg_values.clear();
	file_values.clear();
	env_cache.clear();

	Vector<String> all_args;
	for (const String &a : OS::get_singleton()->get_cmdline_args()) {
		all_args.push_back(a);
	}
	for (const String &a : OS::get_singleton()->get_cmdline_user_args()) {
		all_args.push_back(a);
	}
	parse_arguments(all_args, arg_values);

	Vector<String> candidates;
	String explicit_path;
	if (arg_values.has("config")) {
		explicit_path = arg_values["config"];
	} else {
		const String env_name = env_prefix + "CONFIG";
		if (OS::get_singleton()->has_environment(env_name)) {
			explicit_path = OS::get_singleton()->get_environment(env_name);
		}
	}
	if (!explicit_path.is_empty()) {
		candidates.push_back(explicit_path);
	} else {
		candidates.push_back(OS::get_singleton()->get_executable_path().get_base_dir().path_join("server.cfg"));
		candidates.push_back("user://server.cfg");
		candidates.push_back("res://server.cfg");
	}
	config_file_path = String();
	for (const String &path : candidates) {
		if (!FileAccess::exists(path)) {
			continue;
		}
		Ref<ConfigFile> cf;
		cf.instantiate();
		if (cf->load(path) != OK) {
			ERR_PRINT(vformat("ServerRuntime: could not read the config file '%s'.", path));
			continue;
		}
		config_file_path = path;
		// A file with only comments under [server] has no section, which is fine.
		if (cf->has_section("server")) {
			for (const String &key : cf->get_section_keys("server")) {
				file_values[_normalize_name(key)] = String(cf->get_value("server", key));
			}
		}
		break;
	}
	if (!explicit_path.is_empty() && config_file_path.is_empty()) {
		WARN_PRINT(vformat("ServerRuntime: the config file '%s' does not exist.", explicit_path));
	}
}

bool ServerRuntime::_lookup(const String &p_name, String &r_value, ConfigSource &r_source) {
	_ensure_config_loaded();
	const String name = _normalize_name(p_name);
	if (arg_values.has(name)) {
		r_value = arg_values[name];
		r_source = SOURCE_COMMAND_LINE;
		return true;
	}
	// `--no-name` switches a flag off.
	const String negated = "no_" + name;
	if (arg_values.has(negated) && _truthy(arg_values[negated])) {
		r_value = "false";
		r_source = SOURCE_COMMAND_LINE;
		return true;
	}
	const String env_name = env_prefix + name.to_upper();
	if (OS::get_singleton()->has_environment(env_name)) {
		r_value = OS::get_singleton()->get_environment(env_name);
		r_source = SOURCE_ENVIRONMENT;
		return true;
	}
	if (file_values.has(name)) {
		r_value = file_values[name];
		r_source = SOURCE_FILE;
		return true;
	}
	return false;
}

Variant ServerRuntime::_convert(const String &p_text, const Variant &p_like) const {
	switch (p_like.get_type()) {
		case Variant::BOOL:
			return _truthy(p_text);
		case Variant::INT:
			if (p_text.strip_edges().is_valid_int()) {
				return p_text.strip_edges().to_int();
			}
			WARN_PRINT(vformat("ServerRuntime: '%s' is not a whole number, using the default.", p_text));
			return p_like;
		case Variant::FLOAT:
			if (p_text.strip_edges().is_valid_float()) {
				return p_text.strip_edges().to_float();
			}
			WARN_PRINT(vformat("ServerRuntime: '%s' is not a number, using the default.", p_text));
			return p_like;
		default:
			return p_text;
	}
}

void ServerRuntime::declare_option(const String &p_name, const Variant &p_default, const String &p_description) {
	ERR_FAIL_COND_MSG(p_name.strip_edges().is_empty(), "ServerRuntime: an option needs a name.");
	Option &o = options[_normalize_name(p_name)];
	o.default_value = p_default;
	o.description = p_description;
	o.declared = true;
}

Variant ServerRuntime::get_option(const String &p_name, const Variant &p_default) {
	const String name = _normalize_name(p_name);
	Variant like = p_default;
	if (options.has(name) && like.get_type() == Variant::NIL) {
		like = options[name].default_value;
	}
	String text;
	ConfigSource source;
	if (_lookup(name, text, source)) {
		return _convert(text, like);
	}
	return like;
}

bool ServerRuntime::has_option(const String &p_name) {
	String text;
	ConfigSource source;
	return _lookup(p_name, text, source);
}

String ServerRuntime::get_option_source(const String &p_name) {
	String text;
	ConfigSource source;
	if (!_lookup(p_name, text, source)) {
		return "default";
	}
	switch (source) {
		case SOURCE_COMMAND_LINE:
			return "command line";
		case SOURCE_ENVIRONMENT:
			return "environment";
		case SOURCE_FILE:
			return "file";
		default:
			return "default";
	}
}

Dictionary ServerRuntime::get_options() {
	Dictionary result;
	for (const KeyValue<String, Option> &E : options) {
		Dictionary entry;
		entry["value"] = get_option(E.key);
		entry["default"] = E.value.default_value;
		entry["description"] = E.value.description;
		entry["source"] = get_option_source(E.key);
		result[E.key] = entry;
	}
	return result;
}

void ServerRuntime::reload_config() {
	config_loaded = false;
	_ensure_config_loaded();
}

void ServerRuntime::set_env_prefix(const String &p_prefix) {
	env_prefix = p_prefix;
	config_loaded = false;
}

String ServerRuntime::get_config_file_path() {
	_ensure_config_loaded();
	return config_file_path;
}

// ---------------------------------------------------------------------------------------------------------------------
// Server log file

namespace {
struct LogSink {
	Mutex mutex;
	Ref<FileAccess> file;
	String path;
	bool json = false;
	uint64_t max_bytes = 0;
	int keep = 5;
	uint64_t size = 0;
	bool open = false;
	bool logger_installed = false;
};
LogSink g_log;
thread_local bool g_log_suppress = false; // Set while log() prints to the console, so the engine logger does not write the line twice.

String _utc_now() {
	return Time::get_singleton()->get_datetime_string_from_system(true) + "Z";
}

void _rotate_log_locked() {
	g_log.file.unref();
	if (g_log.keep <= 0) {
		DirAccess::remove_absolute(g_log.path);
	} else {
		Ref<DirAccess> da = DirAccess::create_for_path(g_log.path.get_base_dir());
		if (da.is_valid()) {
			da->remove(g_log.path + "." + itos(g_log.keep));
			for (int i = g_log.keep - 1; i >= 1; i--) {
				if (FileAccess::exists(g_log.path + "." + itos(i))) {
					da->rename(g_log.path + "." + itos(i), g_log.path + "." + itos(i + 1));
				}
			}
			da->rename(g_log.path, g_log.path + ".1");
		}
	}
	g_log.file = FileAccess::open(g_log.path, FileAccess::WRITE);
	g_log.size = 0;
}

// A text log line must stay one line: line breaks in a message or field would let a printed string forge log entries.
String _escape_log_text(const String &p_text) {
	return p_text.replace("\n", "\\n").replace("\r", "\\r");
}

void _write_log(const String &p_level, const String &p_message, const Dictionary &p_fields) {
	MutexLock lock(g_log.mutex);
	if (!g_log.open || g_log.file.is_null()) {
		return;
	}
	String line;
	if (g_log.json) {
		Dictionary d;
		d["time"] = _utc_now();
		d["level"] = p_level.to_lower();
		d["message"] = p_message;
		if (!p_fields.is_empty()) {
			d["fields"] = p_fields;
		}
		line = JSON::stringify(d, "", false);
	} else {
		line = "[" + _utc_now() + "] [" + p_level.to_upper() + "] " + _escape_log_text(p_message);
		for (const Variant &key : p_fields.keys()) {
			line += " " + _escape_log_text(String(key)) + "=" + _escape_log_text(String(p_fields[key]));
		}
	}
	line += "\n";
	const CharString utf8 = line.utf8();
	if (g_log.max_bytes > 0 && g_log.size + utf8.length() > g_log.max_bytes && g_log.size > 0) {
		_rotate_log_locked();
		if (g_log.file.is_null()) {
			return;
		}
	}
	g_log.file->store_buffer((const uint8_t *)utf8.get_data(), utf8.length());
	g_log.file->flush();
	g_log.size += utf8.length();
}

// Takes everything the engine prints into the server log.
class ServerRuntimeLogger : public Logger {
public:
	virtual void logv(const char *p_format, va_list p_list, bool p_err) override {
		if (g_log_suppress || !g_log.open) {
			return;
		}
		va_list copy;
		va_copy(copy, p_list);
		char stack[1024];
		int n = vsnprintf(stack, sizeof(stack), p_format, copy);
		va_end(copy);
		String text;
		if (n < 0) {
			return;
		} else if (n < (int)sizeof(stack)) {
			text = String::utf8(stack, n);
		} else {
			Vector<char> big;
			big.resize(n + 1);
			va_copy(copy, p_list);
			vsnprintf(big.ptrw(), n + 1, p_format, copy);
			va_end(copy);
			text = String::utf8(big.ptr(), n);
		}
		while (text.ends_with("\n") || text.ends_with("\r")) {
			text = text.left(-1);
		}
		if (!text.is_empty()) {
			_write_log(p_err ? "error" : "info", text, Dictionary());
		}
	}

	virtual void log_error(const char *p_function, const char *p_file, int p_line, const char *p_code, const char *p_rationale, bool p_editor_notify, ErrorType p_type, const Vector<Ref<ScriptBacktrace>> &p_script_backtraces) override {
		if (g_log_suppress || !g_log.open) {
			return;
		}
		const char *what = (p_rationale && p_rationale[0]) ? p_rationale : p_code;
		const String level = p_type == ERR_WARNING ? "warn" : "error";
		Dictionary fields;
		fields["where"] = String::utf8(p_file) + ":" + itos(p_line) + " (" + String::utf8(p_function) + ")";
		_write_log(level, String::utf8(what), fields);
	}
};
} // namespace

bool ServerRuntime::open_log(const String &p_path, const String &p_format, int p_max_megabytes, int p_keep_files) {
	ERR_FAIL_COND_V_MSG(p_path.is_empty(), false, "ServerRuntime: the log needs a file path.");
	close_log();
	{
		MutexLock lock(g_log.mutex);
		DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
		g_log.path = p_path;
		g_log.json = p_format.to_lower() == "json";
		g_log.max_bytes = p_max_megabytes > 0 ? (uint64_t)p_max_megabytes * 1024 * 1024 : 0;
		g_log.keep = MAX(0, p_keep_files);
		// A new start keeps the old log as .1, like a rotation.
		if (FileAccess::exists(p_path) && FileAccess::open(p_path, FileAccess::READ).is_valid()) {
			Ref<FileAccess> old = FileAccess::open(p_path, FileAccess::READ);
			const bool has_content = old->get_length() > 0;
			old.unref();
			if (has_content) {
				_rotate_log_locked();
			}
		}
		if (g_log.file.is_null()) {
			g_log.file = FileAccess::open(p_path, FileAccess::WRITE);
		}
		if (g_log.file.is_null()) {
			ERR_PRINT(vformat("ServerRuntime: cannot write the log file '%s'.", p_path));
			return false;
		}
		g_log.size = 0;
		g_log.open = true;
		if (!g_log.logger_installed) {
			OS::get_singleton()->add_logger(memnew(ServerRuntimeLogger));
			g_log.logger_installed = true;
		}
	}
	return true;
}

void ServerRuntime::close_log() {
	MutexLock lock(g_log.mutex);
	g_log.open = false;
	g_log.file.unref();
}

bool ServerRuntime::is_log_open() const {
	MutexLock lock(g_log.mutex);
	return g_log.open;
}

void ServerRuntime::write_log_only(const String &p_level, const String &p_message, const Dictionary &p_fields) {
	_write_log(p_level.to_lower(), p_message, p_fields);
}

void ServerRuntime::log(const String &p_level, const String &p_message, const Dictionary &p_fields) {
	const String level = p_level.to_lower();
	String line = "[" + _utc_now() + "] [" + level.to_upper() + "] " + p_message;
	for (const Variant &key : p_fields.keys()) {
		line += " " + String(key) + "=" + String(p_fields[key]);
	}
	_write_log(level, p_message, p_fields);
	g_log_suppress = true;
	if (level == "error") {
		print_error(line);
	} else {
		print_line(line);
	}
	g_log_suppress = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Commands

void ServerRuntime::register_command(const String &p_name, const Callable &p_callable, const String &p_help, const String &p_usage) {
	const String name = p_name.strip_edges().to_lower();
	ERR_FAIL_COND_MSG(name.is_empty() || name.contains(" "), "ServerRuntime: a command name must be one word.");
	ERR_FAIL_COND_MSG(!p_callable.is_valid(), vformat("ServerRuntime: the function for the command '%s' is not valid.", name));
	Command c;
	c.callable = p_callable;
	c.help = p_help;
	c.usage = p_usage;
	commands[name] = c;
}

void ServerRuntime::unregister_command(const String &p_name) {
	commands.erase(p_name.strip_edges().to_lower());
}

bool ServerRuntime::has_command(const String &p_name) const {
	return commands.has(p_name.strip_edges().to_lower());
}

PackedStringArray ServerRuntime::get_command_names() const {
	Vector<String> names;
	for (const KeyValue<String, Command> &E : commands) {
		names.push_back(E.key);
	}
	names.sort();
	PackedStringArray result;
	result.append_array(names);
	return result;
}

String ServerRuntime::execute(const String &p_line) {
	const PackedStringArray tokens = split_command_line(p_line);
	if (tokens.is_empty()) {
		return String();
	}
	const String name = tokens[0].to_lower();
	String output;
	if (!commands.has(name)) {
		output = vformat("Unknown command '%s'. Type 'help' for a list.", tokens[0]);
	} else {
		PackedStringArray args;
		for (int i = 1; i < tokens.size(); i++) {
			args.push_back(tokens[i]);
		}
		const Callable callable = commands[name].callable;
		if (!callable.is_valid()) {
			output = vformat("The command '%s' belongs to an object that no longer exists.", name);
		} else {
			Variant arg = args;
			const Variant *argptr[1] = { &arg };
			Variant ret;
			Callable::CallError ce;
			callable.callp(argptr, 1, ret, ce);
			if (ce.error != Callable::CallError::CALL_OK) {
				output = vformat("The command '%s' failed: its function must take one argument (the list of words after the name).", name);
			} else if (ret.get_type() != Variant::NIL) {
				output = String(ret);
			}
		}
	}
	emit_signal(SNAME("command_executed"), p_line, output);
	return output;
}

int ServerRuntime::_get_connected_peer_count(bool &r_has_peer) const {
	r_has_peer = false;
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (!tree) {
		return 0;
	}
	Ref<MultiplayerAPI> mp = tree->get_multiplayer();
	if (mp.is_null() || !mp->has_multiplayer_peer() || !mp->is_server()) {
		return 0;
	}
	r_has_peer = true;
	return mp->get_peer_ids().size();
}

int ServerRuntime::get_player_count() const {
	bool has_peer;
	return _get_connected_peer_count(has_peer);
}

String ServerRuntime::_cmd_help(const PackedStringArray &p_args) {
	if (!p_args.is_empty()) {
		const String name = p_args[0].to_lower();
		if (!commands.has(name)) {
			return vformat("Unknown command '%s'.", p_args[0]);
		}
		const Command &c = commands[name];
		String text = c.usage.is_empty() ? name : c.usage;
		if (!c.help.is_empty()) {
			text += "\n  " + c.help;
		}
		return text;
	}
	String text = "Commands:";
	for (const String &name : get_command_names()) {
		const Command &c = commands[name];
		text += "\n  " + name.rpad(12) + c.help;
	}
	return text;
}

String ServerRuntime::_cmd_status(const PackedStringArray &p_args) {
	const int total = (int)get_uptime();
	String text = vformat("Project: %s", String(GLOBAL_GET("application/config/name")));
	text += vformat("\nUptime: %dh %02dm %02ds", total / 3600, (total / 60) % 60, total % 60);
	bool has_peer;
	const int players = _get_connected_peer_count(has_peer);
	text += has_peer ? vformat("\nPlayers: %d", players) : String("\nPlayers: no server connection open");
	text += vformat("\nFrames per second: %d%s", (int)Engine::get_singleton()->get_frames_per_second(), idle_active ? " (idle mode, nobody connected)" : "");
	text += vformat("\nMemory (engine): %s", String::humanize_size(Memory::get_mem_usage()));
	if (shutdown_requested_flag) {
		text += "\nStopping: " + shutdown_reason;
	}
	return text;
}

String ServerRuntime::_cmd_config(const PackedStringArray &p_args) {
	_ensure_config_loaded();
	String text = vformat("Config file: %s", config_file_path.is_empty() ? String("none") : config_file_path);
	text += vformat("\nEnvironment prefix: %s", env_prefix);
	Vector<String> names;
	for (const KeyValue<String, Option> &E : options) {
		names.push_back(E.key);
	}
	names.sort();
	if (names.is_empty()) {
		text += "\nNo options declared.";
	}
	for (const String &name : names) {
		const Option &o = options[name];
		String value = String(get_option(name));
		if (_is_secret_name(name) && !value.is_empty()) {
			value = "********";
		}
		text += vformat("\n  %s = %s  (%s)", name.rpad(16), value, get_option_source(name));
		if (!o.description.is_empty()) {
			text += "  " + o.description;
		}
	}
	return text;
}

String ServerRuntime::_cmd_players(const PackedStringArray &p_args) {
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	bool has_peer;
	_get_connected_peer_count(has_peer);
	if (!tree || !has_peer) {
		return "No server connection is open.";
	}
	Vector<int> ids = tree->get_multiplayer()->get_peer_ids();
	if (ids.is_empty()) {
		return "Nobody is connected.";
	}
	String text = vformat("%d connected:", ids.size());
	for (int id : ids) {
		text += "\n  " + itos(id);
	}
	return text;
}

String ServerRuntime::_cmd_kick(const PackedStringArray &p_args) {
	if (p_args.is_empty() || !p_args[0].is_valid_int()) {
		return "Usage: kick <peer id> [reason]";
	}
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	bool has_peer;
	_get_connected_peer_count(has_peer);
	if (!tree || !has_peer) {
		return "No server connection is open.";
	}
	const int id = p_args[0].to_int();
	Vector<int> ids = tree->get_multiplayer()->get_peer_ids();
	if (!ids.has(id)) {
		return vformat("Nobody with the id %d is connected.", id);
	}
	tree->get_multiplayer()->get_multiplayer_peer()->disconnect_peer(id, false);
	String reason;
	for (int i = 1; i < p_args.size(); i++) {
		reason += (i > 1 ? " " : "") + p_args[i];
	}
	return vformat("Removed %d%s.", id, reason.is_empty() ? String() : " (" + reason + ")");
}

String ServerRuntime::_cmd_quit(const PackedStringArray &p_args) {
	request_shutdown("console command", 0);
	return "Shutting down.";
}

void ServerRuntime::_register_builtin_commands() {
	auto add = [&](const String &p_name, const Callable &p_call, const String &p_help, const String &p_usage) {
		Command c;
		c.callable = p_call;
		c.help = p_help;
		c.usage = p_usage;
		c.builtin = true;
		commands[p_name] = c;
	};
	add("help", callable_mp(this, &ServerRuntime::_cmd_help), "Lists the commands, or tells how one is used.", "help [command]");
	add("status", callable_mp(this, &ServerRuntime::_cmd_status), "Shows uptime, players, frame rate and memory.", "status");
	add("config", callable_mp(this, &ServerRuntime::_cmd_config), "Shows the options and where each value comes from.", "config");
	add("players", callable_mp(this, &ServerRuntime::_cmd_players), "Lists the connected players (peer ids).", "players");
	add("kick", callable_mp(this, &ServerRuntime::_cmd_kick), "Disconnects a player.", "kick <peer id> [reason]");
	add("quit", callable_mp(this, &ServerRuntime::_cmd_quit), "Stops the server cleanly.", "quit");
	add("stop", callable_mp(this, &ServerRuntime::_cmd_quit), "Same as quit.", "stop");
	add("exit", callable_mp(this, &ServerRuntime::_cmd_quit), "Same as quit.", "exit");
}

// ---------------------------------------------------------------------------------------------------------------------
// Running

double ServerRuntime::get_uptime() const {
	if (!running) {
		return 0.0;
	}
	return (OS::get_singleton()->get_ticks_msec() - start_msec) / 1000.0;
}

void ServerRuntime::set_console_enabled(bool p_enabled) {
	console_enabled = p_enabled;
}

void ServerRuntime::set_idle_max_fps(int p_fps) {
	idle_max_fps = MAX(0, p_fps);
}

void ServerRuntime::set_shutdown_grace_seconds(double p_seconds) {
	shutdown_grace_seconds = MAX(0.0, p_seconds);
}

bool ServerRuntime::start() {
	if (running) {
		return true;
	}
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	ERR_FAIL_NULL_V_MSG(tree, false, "ServerRuntime: the game has no scene tree yet. Call start() from a script (for example _ready()).");

	_ensure_config_loaded();
	{
		String text;
		ConfigSource source;
		if (_lookup("idle_fps", text, source)) {
			idle_max_fps = MAX(0, (int)_convert(text, idle_max_fps));
		}
		if (_lookup("shutdown_grace", text, source)) {
			shutdown_grace_seconds = MAX(0.0, (double)_convert(text, shutdown_grace_seconds));
		}
		if (_lookup("console", text, source)) {
			console_enabled = _truthy(text);
		}
	}
	if (!options.has("idle_fps")) {
		declare_option("idle_fps", idle_max_fps, "Frames per second while nobody is connected (0 = no limit).");
	}
	if (!options.has("shutdown_grace")) {
		declare_option("shutdown_grace", shutdown_grace_seconds, "Seconds a game may take to save before the stop is forced.");
	}
	if (!options.has("server_log")) {
		declare_option("server_log", String(), "Write a server log to this file (rotated by size).");
		declare_option("server_log_format", "text", "Log format: text or json (one JSON object per line).");
		declare_option("server_log_max_mb", 10, "Rotate the log at this size in MB (0 = never).");
		declare_option("server_log_files", 5, "Old log files to keep.");
	}
	{
		const String log_path = String(get_option("server_log")).strip_edges();
		if (!log_path.is_empty() && !is_log_open()) {
			open_log(log_path, get_option("server_log_format"), get_option("server_log_max_mb"), get_option("server_log_files"));
		}
	}
	if (!options.has("console")) {
		declare_option("console", console_enabled, "Read commands from the terminal.");
	}
	if (!options.has("health_file")) {
		declare_option("health_file", String(), "Write the current time to this file every 5 seconds while the main loop runs (for container health checks).");
	}
	health_file_path = String(get_option("health_file")).strip_edges();
	health_warned = false;
	last_health_msec = 0;

	handled_signal_count = g_signal_count.get();
#if defined(UNIX_ENABLED)
	if (!g_handlers_installed) {
		for (int i = 0; i < 3; i++) {
			struct sigaction action;
			memset(&action, 0, sizeof(action));
			sigemptyset(&action.sa_mask);
			action.sa_handler = _signal_handler;
			sigaction(g_handled_signals[i], &action, &g_old_actions[i]);
		}
		g_handlers_installed = true;
	}
#elif defined(WINDOWS_ENABLED)
	if (!g_handlers_installed) {
		SetConsoleCtrlHandler(_ctrl_handler, TRUE);
		g_handlers_installed = true;
	}
#endif

	tree->connect(SNAME("process_frame"), callable_mp(this, &ServerRuntime::_poll));

#if defined(THREADS_ENABLED) && (defined(UNIX_ENABLED) || defined(WINDOWS_ENABLED))
	if (console_enabled && g_console_thread == nullptr) {
		g_console_stop.clear();
		g_console_ended.clear();
		g_console_detached = false;
		g_console_thread = memnew(Thread);
		g_console_thread->start(_console_reader, nullptr);
		console_started = true;
	}
#endif

	running = true;
	start_msec = OS::get_singleton()->get_ticks_msec();
	shutdown_requested_flag = false;
	last_idle_check_msec = 0;
	print_line(console_started ? "Server runtime ready. Type 'help' for the commands." : "Server runtime ready.");
	return true;
}

void ServerRuntime::stop() {
	if (!running) {
		return;
	}
	running = false;
	close_log();
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (tree && tree->is_connected(SNAME("process_frame"), callable_mp(this, &ServerRuntime::_poll))) {
		tree->disconnect(SNAME("process_frame"), callable_mp(this, &ServerRuntime::_poll));
	}
	if (idle_active) {
		Engine::get_singleton()->set_max_fps(normal_max_fps);
		idle_active = false;
	}

	if (g_console_thread) {
		g_console_stop.set();
#if defined(UNIX_ENABLED)
		g_console_thread->wait_to_finish();
		memdelete(g_console_thread);
#else
		// A blocking read on a Windows console cannot be woken up. A thread that is stuck there is left to the end of the process.
		if (g_console_ended.is_set()) {
			g_console_thread->wait_to_finish();
			memdelete(g_console_thread);
		}
#endif
		g_console_thread = nullptr;
		console_started = false;
	}

#if defined(UNIX_ENABLED)
	if (g_handlers_installed) {
		for (int i = 0; i < 3; i++) {
			sigaction(g_handled_signals[i], &g_old_actions[i], nullptr);
		}
		g_handlers_installed = false;
	}
#elif defined(WINDOWS_ENABLED)
	if (g_handlers_installed) {
		SetConsoleCtrlHandler(_ctrl_handler, FALSE);
		g_handlers_installed = false;
	}
#endif
}

void ServerRuntime::_force_quit(int p_exit_code) {
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (tree) {
		tree->quit(p_exit_code);
	}
}

void ServerRuntime::request_shutdown(const String &p_reason, int p_exit_code) {
	if (shutdown_requested_flag) {
		return;
	}
	shutdown_requested_flag = true;
	shutdown_msec = OS::get_singleton()->get_ticks_msec();
	shutdown_exit_code = p_exit_code;
	shutdown_reason = p_reason;
	print_line(vformat("Server is stopping (%s).", p_reason));

	OS::get_singleton()->set_exit_code(p_exit_code);
	emit_signal(SNAME("shutdown_requested"), p_reason, p_exit_code);

	// Behave like a closed window for games that already save in NOTIFICATION_WM_CLOSE_REQUEST.
	SceneTree *tree = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (tree && tree->get_root()) {
		tree->get_root()->propagate_notification(Node::NOTIFICATION_WM_CLOSE_REQUEST);
		tree->get_root()->emit_signal(SNAME("close_requested"));
	}
}

void ServerRuntime::_check_signals() {
	const int count = g_signal_count.get();
	if (count == handled_signal_count) {
		return;
	}
	handled_signal_count = count;
	const String name = _signal_name(g_last_signal.get());
	if (!shutdown_requested_flag) {
		request_shutdown(name, 0);
	} else {
		print_line(vformat("%s again: stopping at once.", name));
		_force_quit(130);
	}
}

void ServerRuntime::_process_console_lines() {
	LocalVector<String> lines;
	{
		MutexLock lock(g_console_mutex);
		lines = g_console_lines;
		g_console_lines.clear();
	}
	for (const String &line : lines) {
		const String out = execute(line);
		if (!out.is_empty()) {
			print_line(out);
		}
	}
}

void ServerRuntime::_update_idle_mode() {
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (now - last_idle_check_msec < 1000 && last_idle_check_msec != 0) {
		return;
	}
	last_idle_check_msec = now;
	bool has_peer;
	const int players = _get_connected_peer_count(has_peer);
	const bool want_idle = has_peer && players == 0 && idle_max_fps > 0 && !shutdown_requested_flag;
	if (want_idle && !idle_active) {
		normal_max_fps = Engine::get_singleton()->get_max_fps();
		Engine::get_singleton()->set_max_fps(idle_max_fps);
		idle_active = true;
	} else if (!want_idle && idle_active) {
		Engine::get_singleton()->set_max_fps(normal_max_fps);
		idle_active = false;
	}
}

void ServerRuntime::_write_health_file() {
	if (health_file_path.is_empty()) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (last_health_msec != 0 && now - last_health_msec < 5000) {
		return;
	}
	last_health_msec = now;
	bool has_peer;
	const int players = _get_connected_peer_count(has_peer);
	Ref<FileAccess> f = FileAccess::open(health_file_path, FileAccess::WRITE);
	if (f.is_null()) {
		if (!health_warned) {
			health_warned = true;
			WARN_PRINT(vformat("ServerRuntime: could not write the health file '%s'.", health_file_path));
		}
		return;
	}
	f->store_string(vformat("%d players=%d\n", (int64_t)Time::get_singleton()->get_unix_time_from_system(), players));
}

void ServerRuntime::_poll() {
	if (!running) {
		return;
	}
	_check_signals();
	_process_console_lines();
	_update_idle_mode();
	_write_health_file();
	// Output goes to a pipe in a container or under a service manager, where stdout is buffered in large blocks. Without this
	// "docker logs" would show nothing for minutes. A flush with an empty buffer costs no system call.
	fflush(stdout);
	if (shutdown_requested_flag && shutdown_grace_seconds > 0.0 && (OS::get_singleton()->get_ticks_msec() - shutdown_msec) / 1000.0 > shutdown_grace_seconds) {
		ERR_PRINT(vformat("ServerRuntime: the game did not finish within %.0f seconds after the stop request. Stopping now.", shutdown_grace_seconds));
		shutdown_requested_flag = true;
		shutdown_grace_seconds = 0.0; // Only once.
		_force_quit(1);
	}
}

void ServerRuntime::_on_main_started() {
	if (running || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	_ensure_config_loaded();
	const bool by_feature = ProjectSettings::get_singleton()->has_custom_feature("dedicated_server") || OS::get_singleton()->has_feature("dedicated_server");
	const bool by_flag = arg_values.has("server") && _truthy(arg_values["server"]);
	if (by_feature || by_flag) {
		start();
	}
}

void ServerRuntime::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start"), &ServerRuntime::start);
	ClassDB::bind_method(D_METHOD("stop"), &ServerRuntime::stop);
	ClassDB::bind_method(D_METHOD("is_running"), &ServerRuntime::is_running);
	ClassDB::bind_method(D_METHOD("get_uptime"), &ServerRuntime::get_uptime);

	ClassDB::bind_method(D_METHOD("log", "level", "message", "fields"), &ServerRuntime::log, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("open_log", "path", "format", "max_megabytes", "keep_files"), &ServerRuntime::open_log, DEFVAL("text"), DEFVAL(10), DEFVAL(5));
	ClassDB::bind_method(D_METHOD("close_log"), &ServerRuntime::close_log);
	ClassDB::bind_method(D_METHOD("is_log_open"), &ServerRuntime::is_log_open);

	ClassDB::bind_method(D_METHOD("request_shutdown", "reason", "exit_code"), &ServerRuntime::request_shutdown, DEFVAL("requested"), DEFVAL(0));
	ClassDB::bind_method(D_METHOD("is_shutdown_requested"), &ServerRuntime::is_shutdown_requested);

	ClassDB::bind_method(D_METHOD("register_command", "name", "callable", "help", "usage"), &ServerRuntime::register_command, DEFVAL(String()), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("unregister_command", "name"), &ServerRuntime::unregister_command);
	ClassDB::bind_method(D_METHOD("has_command", "name"), &ServerRuntime::has_command);
	ClassDB::bind_method(D_METHOD("get_command_names"), &ServerRuntime::get_command_names);
	ClassDB::bind_method(D_METHOD("execute", "line"), &ServerRuntime::execute);

	ClassDB::bind_method(D_METHOD("declare_option", "name", "default_value", "description"), &ServerRuntime::declare_option, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_option", "name", "default_value"), &ServerRuntime::get_option, DEFVAL(Variant()));
	ClassDB::bind_method(D_METHOD("has_option", "name"), &ServerRuntime::has_option);
	ClassDB::bind_method(D_METHOD("get_option_source", "name"), &ServerRuntime::get_option_source);
	ClassDB::bind_method(D_METHOD("get_options"), &ServerRuntime::get_options);
	ClassDB::bind_method(D_METHOD("reload_config"), &ServerRuntime::reload_config);
	ClassDB::bind_method(D_METHOD("get_config_file_path"), &ServerRuntime::get_config_file_path);
	ClassDB::bind_method(D_METHOD("get_player_count"), &ServerRuntime::get_player_count);

	ClassDB::bind_method(D_METHOD("set_env_prefix", "prefix"), &ServerRuntime::set_env_prefix);
	ClassDB::bind_method(D_METHOD("get_env_prefix"), &ServerRuntime::get_env_prefix);
	ClassDB::bind_method(D_METHOD("set_console_enabled", "enabled"), &ServerRuntime::set_console_enabled);
	ClassDB::bind_method(D_METHOD("is_console_enabled"), &ServerRuntime::is_console_enabled);
	ClassDB::bind_method(D_METHOD("set_idle_max_fps", "fps"), &ServerRuntime::set_idle_max_fps);
	ClassDB::bind_method(D_METHOD("get_idle_max_fps"), &ServerRuntime::get_idle_max_fps);
	ClassDB::bind_method(D_METHOD("set_shutdown_grace_seconds", "seconds"), &ServerRuntime::set_shutdown_grace_seconds);
	ClassDB::bind_method(D_METHOD("get_shutdown_grace_seconds"), &ServerRuntime::get_shutdown_grace_seconds);

	ClassDB::bind_method(D_METHOD("_on_main_started"), &ServerRuntime::_on_main_started);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "env_prefix"), "set_env_prefix", "get_env_prefix");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "console_enabled"), "set_console_enabled", "is_console_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "idle_max_fps", PROPERTY_HINT_RANGE, "0,240,1,or_greater"), "set_idle_max_fps", "get_idle_max_fps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shutdown_grace_seconds", PROPERTY_HINT_RANGE, "0,600,0.1,or_greater,suffix:s"), "set_shutdown_grace_seconds", "get_shutdown_grace_seconds");

	ADD_SIGNAL(MethodInfo("shutdown_requested", PropertyInfo(Variant::STRING, "reason"), PropertyInfo(Variant::INT, "exit_code")));
	ADD_SIGNAL(MethodInfo("command_executed", PropertyInfo(Variant::STRING, "line"), PropertyInfo(Variant::STRING, "output")));
}

ServerRuntime::ServerRuntime() {
	if (!singleton) {
		singleton = this;
	}
	_register_builtin_commands();
}

ServerRuntime::~ServerRuntime() {
	stop();
	if (singleton == this) {
		singleton = nullptr;
	}
}
