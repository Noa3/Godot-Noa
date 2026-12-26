/**************************************************************************/
/*  rust_support_plugin.cpp                                               */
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

#include "rust_support_plugin.h"

#include "core/config/project_settings.h"
#include "core/extension/gdextension_manager.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_toaster.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"

static const char *RUST_DIR = "res://rust";
static const char *RUST_MANIFEST = "res://rust/Cargo.toml";

static const char *CARGO_TOML_TEMPLATE = R"([package]
name = "{crate}"
version = "0.1.0"
edition = "2021"

[lib]
crate-type = ["cdylib"]

[dependencies]
# godot-rust (gdext), licensed under MPL-2.0: https://github.com/godot-rust/gdext
godot = "0.4"

[profile.release]
lto = true
strip = true
)";

static const char *LIB_RS_TEMPLATE = R"(use godot::prelude::*;

struct GameExtension;

#[gdextension]
unsafe impl ExtensionLibrary for GameExtension {}

/// Example node written in Rust. Add a "RustHello" node to a scene and run it.
#[derive(GodotClass)]
#[class(base=Node)]
pub struct RustHello {
    base: Base<Node>,
}

#[godot_api]
impl INode for RustHello {
    fn init(base: Base<Node>) -> Self {
        Self { base }
    }

    fn ready(&mut self) {
        godot_print!("Hello from Rust!");
    }
}
)";

static const char *GDEXTENSION_TEMPLATE = R"([configuration]
entry_symbol = "gdext_rust_init"
compatibility_minimum = 4.2
reloadable = true

[libraries]
linux.debug.x86_64 = "res://rust/target/debug/lib{crate}.so"
linux.release.x86_64 = "res://rust/target/release/lib{crate}.so"
linux.debug.arm64 = "res://rust/target/debug/lib{crate}.so"
linux.release.arm64 = "res://rust/target/release/lib{crate}.so"
windows.debug.x86_64 = "res://rust/target/debug/{crate}.dll"
windows.release.x86_64 = "res://rust/target/release/{crate}.dll"
windows.debug.arm64 = "res://rust/target/debug/{crate}.dll"
windows.release.arm64 = "res://rust/target/release/{crate}.dll"
macos.debug = "res://rust/target/debug/lib{crate}.dylib"
macos.release = "res://rust/target/release/lib{crate}.dylib"
)";

static const char *GITIGNORE_TEMPLATE = "/target\n";

static bool _write_text_file(const String &p_path, const String &p_text) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (f.is_null()) {
		return false;
	}
	f->store_string(p_text);
	return true;
}

// Keeps the (large) Cargo build folder out of the editor's file scan.
static void _ensure_target_ignored() {
	DirAccess::make_dir_recursive_absolute(String(RUST_DIR).path_join("target"));
	String ignore_file = String(RUST_DIR).path_join("target/.gdignore");
	if (!FileAccess::exists(ignore_file)) {
		_write_text_file(ignore_file, "");
	}
}

String RustSupportPlugin::_sanitize_crate_name(const String &p_name) {
	String out;
	for (int i = 0; i < p_name.length(); i++) {
		char32_t c = p_name[i];
		if (c >= 'A' && c <= 'Z') {
			c = c - 'A' + 'a';
		}
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
			out += c;
		} else if (c == '-' || c == ' ') {
			out += '_';
		}
	}
	if (out.is_empty() || (out[0] >= '0' && out[0] <= '9')) {
		out = "game_" + out;
	}
	return out;
}

String RustSupportPlugin::_default_crate_name() {
	String project_name = GLOBAL_GET("application/config/name");
	String name = _sanitize_crate_name(project_name);
	// A suffix avoids clashes with reserved crate names such as "test" or "core".
	return name + "_rust";
}

bool RustSupportPlugin::_is_rust_project() {
	return FileAccess::exists(RUST_MANIFEST);
}

String RustSupportPlugin::_find_gdextension_path() {
	Ref<DirAccess> da = DirAccess::open(RUST_DIR);
	if (da.is_null()) {
		return String();
	}
	da->list_dir_begin();
	String file = da->get_next();
	while (!file.is_empty()) {
		if (!da->current_is_dir() && file.get_extension() == "gdextension") {
			da->list_dir_end();
			return String(RUST_DIR).path_join(file);
		}
		file = da->get_next();
	}
	da->list_dir_end();
	return String();
}

// Looks for Cargo in PATH first. Programs started from a desktop launcher often miss
// ~/.cargo/bin, so that folder is tried as well.
String RustSupportPlugin::_find_cargo() {
	List<String> args;
	args.push_back("--version");
	String out;
	int code = -1;
	if (OS::get_singleton()->execute("cargo", args, &out, &code, true) == OK && code == 0) {
		return "cargo";
	}

	String home = OS::get_singleton()->get_environment("HOME");
	if (home.is_empty()) {
		home = OS::get_singleton()->get_environment("USERPROFILE");
	}
	if (!home.is_empty()) {
		String exe = home.path_join(".cargo/bin/cargo");
#ifdef WINDOWS_ENABLED
		exe += ".exe";
#endif
		if (FileAccess::exists(exe)) {
			out = String();
			code = -1;
			if (OS::get_singleton()->execute(exe, args, &out, &code, true) == OK && code == 0) {
				return exe;
			}
		}
	}
	return String();
}

// Runs on a worker thread so the editor stays responsive during the build.
void RustSupportPlugin::_build_thread_func(void *p_self) {
	RustSupportPlugin *self = static_cast<RustSupportPlugin *>(p_self);

	String cargo = _find_cargo();
	if (cargo.is_empty()) {
		self->build_cargo_missing = true;
	} else {
		List<String> args;
		args.push_back("build");
		if (self->build_release) {
			args.push_back("--release");
		}
		args.push_back("--manifest-path");
		args.push_back(self->build_manifest);
		args.push_back("--message-format=short");
		args.push_back("--color");
		args.push_back("never");

		String output;
		int code = -1;
		Error err = OS::get_singleton()->execute(cargo, args, &output, &code, true);
		self->build_output = output;
		self->build_exit_code = (err == OK) ? code : -1;
	}

	callable_mp(self, &RustSupportPlugin::_build_finished).call_deferred();
}

void RustSupportPlugin::_start_build(bool p_release) {
	if (building) {
		return;
	}
	if (!_is_rust_project()) {
		EditorToaster::get_singleton()->popup_str(TTR("No Rust project found. Use Project > Tools > Set Up Rust Project first."), EditorToaster::SEVERITY_WARNING);
		return;
	}

	_ensure_target_ignored();

	building = true;
	build_release = p_release;
	build_cargo_missing = false;
	build_exit_code = -1;
	build_output = String();
	build_manifest = ProjectSettings::get_singleton()->globalize_path(RUST_MANIFEST);
	_update_ui();

	EditorNode::get_log()->add_message(p_release ? TTR("Rust: building (release)...") : TTR("Rust: building (debug)..."), EditorLog::MSG_TYPE_EDITOR);
	build_thread.start(_build_thread_func, this);
}

void RustSupportPlugin::_log_build_output(const String &p_output, int &r_errors, int &r_warnings) {
	const Vector<String> lines = p_output.split("\n");
	for (const String &raw : lines) {
		String line = raw.strip_edges();
		if (line.is_empty()) {
			continue;
		}
		// Short format: "src/lib.rs:12:5: error[E0425]: message" or "error: could not compile ...".
		bool is_error = line.begins_with("error") || line.contains(": error");
		bool is_warning = !is_error && (line.begins_with("warning") || line.contains(": warning"));
		if (is_error) {
			if (!line.begins_with("error: could not compile")) {
				r_errors++;
			}
			EditorNode::get_log()->add_message("Rust: " + line, EditorLog::MSG_TYPE_ERROR);
		} else if (is_warning) {
			r_warnings++;
			EditorNode::get_log()->add_message("Rust: " + line, EditorLog::MSG_TYPE_WARNING);
		} else if (line.begins_with("Compiling") || line.begins_with("Finished") || line.begins_with("Updating") || line.begins_with("Downloaded")) {
			EditorNode::get_log()->add_message("Rust: " + line, EditorLog::MSG_TYPE_STD);
		}
	}
}

void RustSupportPlugin::_build_finished() {
	if (build_thread.is_started()) {
		build_thread.wait_to_finish();
	}
	building = false;
	_update_ui();

	if (build_cargo_missing) {
		const String msg = TTR("Rust: Cargo was not found. Install Rust from https://rustup.rs and restart the editor.");
		EditorNode::get_log()->add_message(msg, EditorLog::MSG_TYPE_ERROR);
		EditorToaster::get_singleton()->popup_str(msg, EditorToaster::SEVERITY_ERROR);
		return;
	}

	int errors = 0;
	int warnings = 0;
	_log_build_output(build_output, errors, warnings);

	if (build_exit_code != 0) {
		const String msg = vformat(TTR("Rust build failed (%d errors). See the Output panel."), errors);
		EditorToaster::get_singleton()->popup_str(msg, EditorToaster::SEVERITY_ERROR);
		return;
	}

	EditorNode::get_log()->add_message(TTR("Rust: build finished."), EditorLog::MSG_TYPE_EDITOR);
	_reload_library();
	if (warnings > 0) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Rust build finished with %d warnings."), warnings), EditorToaster::SEVERITY_WARNING);
	} else {
		EditorToaster::get_singleton()->popup_str(TTR("Rust build finished."), EditorToaster::SEVERITY_INFO);
	}
}

void RustSupportPlugin::_reload_library() {
	const String path = _find_gdextension_path();
	if (path.is_empty()) {
		return;
	}
	GDExtensionManager *manager = GDExtensionManager::get_singleton();
	if (manager->is_extension_loaded(path)) {
		// Hot reload: the library file changed, so the manager swaps it in place.
		manager->reload_extensions();
		return;
	}

	GDExtensionManager::LoadStatus status = manager->load_extension(path);
	if (status == GDExtensionManager::LOAD_STATUS_OK) {
		manager->emit_signal("extensions_reloaded");
		EditorNode::get_log()->add_message(TTR("Rust: library loaded."), EditorLog::MSG_TYPE_EDITOR);
	} else if (status == GDExtensionManager::LOAD_STATUS_NEEDS_RESTART) {
		EditorToaster::get_singleton()->popup_str(TTR("Restart the editor to load the Rust library."), EditorToaster::SEVERITY_WARNING);
	} else {
		EditorNode::get_log()->add_message(vformat(TTR("Rust: could not load %s."), path), EditorLog::MSG_TYPE_ERROR);
	}
}

void RustSupportPlugin::_show_setup_dialog() {
	if (_is_rust_project()) {
		EditorToaster::get_singleton()->popup_str(TTR("This project already has a Rust project in res://rust."), EditorToaster::SEVERITY_WARNING);
		return;
	}
	crate_name_edit->set_text(_default_crate_name());
	setup_dialog->popup_centered();
	crate_name_edit->grab_focus();
}

void RustSupportPlugin::_create_project() {
	const String crate = _sanitize_crate_name(crate_name_edit->get_text());
	if (_is_rust_project()) {
		return;
	}

	if (DirAccess::make_dir_recursive_absolute(String(RUST_DIR).path_join("src")) != OK) {
		EditorToaster::get_singleton()->popup_str(TTR("Could not create res://rust."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	bool ok = true;
	ok &= _write_text_file(RUST_MANIFEST, String(CARGO_TOML_TEMPLATE).replace("{crate}", crate));
	ok &= _write_text_file(String(RUST_DIR).path_join("src/lib.rs"), LIB_RS_TEMPLATE);
	ok &= _write_text_file(String(RUST_DIR).path_join(".gitignore"), GITIGNORE_TEMPLATE);
	ok &= _write_text_file(String(RUST_DIR).path_join(crate + ".gdextension"), String(GDEXTENSION_TEMPLATE).replace("{crate}", crate));
	_ensure_target_ignored();

	if (!ok) {
		EditorToaster::get_singleton()->popup_str(TTR("Could not write all Rust project files."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	EditorFileSystem::get_singleton()->scan();
	_update_ui();
	EditorNode::get_log()->add_message(vformat(TTR("Rust: project created in res://rust (crate \"%s\"). Press the Rust button in the toolbar to build it."), crate), EditorLog::MSG_TYPE_EDITOR);
	EditorToaster::get_singleton()->popup_str(TTR("Rust project created. Press the Rust button to build it."), EditorToaster::SEVERITY_INFO);
}

void RustSupportPlugin::_update_ui() {
	build_button->set_visible(_is_rust_project());
	build_button->set_disabled(building);
	build_button->set_text(building ? TTR("Rust: building...") : TTR("Rust Build"));
}

void RustSupportPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			EditorFileSystem::get_singleton()->connect("filesystem_changed", callable_mp(this, &RustSupportPlugin::_update_ui));
			_update_ui();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			// A running build is waited for, so Cargo is never cut off mid-write.
			if (build_thread.is_started()) {
				build_thread.wait_to_finish();
			}
		} break;
	}
}

RustSupportPlugin::RustSupportPlugin() {
	build_button = memnew(Button);
	build_button->set_text(TTR("Rust Build"));
	build_button->set_tooltip_text(TTR("Build the Rust project in res://rust with Cargo (debug). A release build is in Project > Tools."));
	build_button->set_visible(false);
	build_button->connect(SceneStringName(pressed), callable_mp(this, &RustSupportPlugin::_start_build).bind(false));
	add_control_to_container(CONTAINER_TOOLBAR, build_button);

	setup_dialog = memnew(ConfirmationDialog);
	setup_dialog->set_title(TTR("Set Up Rust Project"));
	setup_dialog->set_ok_button_text(TTR("Create"));
	setup_dialog->connect("confirmed", callable_mp(this, &RustSupportPlugin::_create_project));

	VBoxContainer *vbox = memnew(VBoxContainer);
	setup_dialog->add_child(vbox);

	setup_info = memnew(Label);
	setup_info->set_text(TTR("Creates a Cargo project in res://rust with a godot-rust (gdext) example class and a .gdextension file.\nRust is not part of the engine; it is built with Cargo and loaded as a GDExtension.\ngodot-rust is licensed under MPL-2.0. Cargo (rustup.rs) must be installed."));
	vbox->add_child(setup_info);

	Label *name_label = memnew(Label);
	name_label->set_text(TTR("Crate name:"));
	vbox->add_child(name_label);

	crate_name_edit = memnew(LineEdit);
	vbox->add_child(crate_name_edit);

	EditorNode::get_singleton()->get_gui_base()->add_child(setup_dialog);

	add_tool_menu_item(TTR("Set Up Rust Project..."), callable_mp(this, &RustSupportPlugin::_show_setup_dialog));
	add_tool_menu_item(TTR("Build Rust Project (Release)"), callable_mp(this, &RustSupportPlugin::_start_build).bind(true));
}

RustSupportPlugin::~RustSupportPlugin() {
	if (build_thread.is_started()) {
		build_thread.wait_to_finish();
	}
}
