/**************************************************************************/
/*  server_runtime.h                                                      */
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

#include "core/object/object.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"

class SceneTree;

// Runtime help for games that run as a dedicated server: clean stop on SIGTERM/Ctrl+C, typed console commands,
// settings from command line, environment and file. The `ServerRuntime` singleton.
class ServerRuntime : public Object {
	GDCLASS(ServerRuntime, Object);

public:
	struct Command {
		Callable callable;
		String help;
		String usage;
		bool builtin = false;
	};

	struct Option {
		Variant default_value;
		String description;
		bool declared = false;
	};

	enum ConfigSource {
		SOURCE_DEFAULT,
		SOURCE_FILE,
		SOURCE_ENVIRONMENT,
		SOURCE_COMMAND_LINE,
	};

private:
	static ServerRuntime *singleton;

	bool running = false;
	bool console_enabled = true;
	bool console_started = false;
	uint64_t start_msec = 0;

	// Stopping.
	bool shutdown_requested_flag = false;
	uint64_t shutdown_msec = 0;
	double shutdown_grace_seconds = 30.0;
	int shutdown_exit_code = 0;
	String shutdown_reason;
	int handled_signal_count = 0;

	// Idle mode.
	int idle_max_fps = 10;
	bool idle_active = false;
	int normal_max_fps = 0;
	uint64_t last_idle_check_msec = 0;

	// Health file (for container health checks).
	String health_file_path;
	uint64_t last_health_msec = 0;
	bool health_warned = false;
	void _write_health_file();

	// Commands.
	HashMap<String, Command> commands;

	// Settings.
	HashMap<String, Option> options;
	String env_prefix = "SERVER_";
	bool config_loaded = false;
	HashMap<String, String> arg_values;
	HashMap<String, String> file_values;
	HashMap<String, String> env_cache;
	String config_file_path;

	void _poll();
	void _check_signals();
	void _process_console_lines();
	void _update_idle_mode();
	void _force_quit(int p_exit_code);
	void _register_builtin_commands();
	void _ensure_config_loaded();
	bool _lookup(const String &p_name, String &r_value, ConfigSource &r_source);
	Variant _convert(const String &p_text, const Variant &p_like) const;
	static bool _is_secret_name(const String &p_name);
	String _cmd_help(const PackedStringArray &p_args);
	String _cmd_status(const PackedStringArray &p_args);
	String _cmd_config(const PackedStringArray &p_args);
	String _cmd_players(const PackedStringArray &p_args);
	String _cmd_kick(const PackedStringArray &p_args);
	String _cmd_quit(const PackedStringArray &p_args);
	int _get_connected_peer_count(bool &r_has_peer) const;

protected:
	static void _bind_methods();

public:
	static ServerRuntime *get_singleton() { return singleton; }

	// Splits a line like `kick 12 "too slow"` at spaces, respecting double quotes and backslash escapes.
	static PackedStringArray split_command_line(const String &p_line);
	// Reads `--name=value`, `--name value` and `--flag` into a map of normalized names (dashes become underscores).
	static void parse_arguments(const Vector<String> &p_args, HashMap<String, String> &r_values);

	bool start();
	void stop();
	bool is_running() const { return running; }
	double get_uptime() const;

	// Writes a line to the console and to the server log: `[time] [LEVEL] message key=value`.
	// Levels: debug, info, warn, error. Everything the engine prints (print(), push_warning(), push_error(), script errors)
	// goes to the server log, too, when `server_log` is set.
	void log(const String &p_level, const String &p_message, const Dictionary &p_fields = Dictionary());
	// Only the file, not the console (for tests and bulk output). Not exposed to scripts.
	void write_log_only(const String &p_level, const String &p_message, const Dictionary &p_fields = Dictionary());
	// Starts or stops the server log file. Called by start() with the options; scripts can call it, too.
	bool open_log(const String &p_path, const String &p_format = "text", int p_max_megabytes = 10, int p_keep_files = 5);
	void close_log();
	bool is_log_open() const;

	void request_shutdown(const String &p_reason = "requested", int p_exit_code = 0);
	bool is_shutdown_requested() const { return shutdown_requested_flag; }

	void register_command(const String &p_name, const Callable &p_callable, const String &p_help = String(), const String &p_usage = String());
	void unregister_command(const String &p_name);
	bool has_command(const String &p_name) const;
	PackedStringArray get_command_names() const;
	String execute(const String &p_line);

	void declare_option(const String &p_name, const Variant &p_default, const String &p_description = String());
	Variant get_option(const String &p_name, const Variant &p_default = Variant());
	bool has_option(const String &p_name);
	String get_option_source(const String &p_name);
	Dictionary get_options();
	void reload_config();
	void set_env_prefix(const String &p_prefix);
	String get_env_prefix() const { return env_prefix; }
	String get_config_file_path();

	void set_console_enabled(bool p_enabled);
	bool is_console_enabled() const { return console_enabled; }
	void set_idle_max_fps(int p_fps);
	int get_idle_max_fps() const { return idle_max_fps; }
	void set_shutdown_grace_seconds(double p_seconds);
	double get_shutdown_grace_seconds() const { return shutdown_grace_seconds; }
	int get_player_count() const;

	// Called by Main once the autoloads exist. Starts the runtime when this is a dedicated server.
	void _on_main_started();

	ServerRuntime();
	~ServerRuntime();
};
