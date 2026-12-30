/**************************************************************************/
/*  extension_catalog_dialog.cpp                                          */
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

#ifdef TOOLS_ENABLED

#include "extension_catalog_dialog.h"

#include "extension_catalog.h"
#include "package_lock.h"
#include "package_restorer.h"

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/tree.h"
#include "scene/main/http_request.h"

#define DEFAULT_CATALOG_URL "https://raw.githubusercontent.com/Noa3/Godot-Noa/master/misc/noa/extensions/catalog/"

void ExtensionCatalogDialog::_set_status(const String &p_text, bool p_ok) {
	status->set_text(p_text);
	status->add_theme_color_override(SceneStringName(font_color), p_ok ? Color(0.8, 0.8, 0.8) : Color(1, 0.5, 0.5));
}

// The project asks for packages (packages.wanted.json, written by the Unity import): load the catalog and ask once.
void ExtensionCatalogDialog::open_for_wanted(const PackedStringArray &p_ids) {
	wanted = p_ids;
	wanted_pending = true;
	open();
	_load_pressed();
}

void ExtensionCatalogDialog::_apply_wanted() {
	if (wanted.is_empty()) {
		return;
	}
	Dictionary bundle;
	bundle["id"] = "wanted_by_project";
	bundle["name"] = TTR("Packages the project asks for");
	bundle["kind"] = "bundle";
	bundle["version"] = String();
	bundle["description"] = String();
	bundle["includes"] = wanted;
	wanted.clear();
	entries.push_back(bundle);
	current = bundle;
	_prepare_install();
	entries.resize(entries.size() - 1);
}

void ExtensionCatalogDialog::open() {
	_fill_tree();
	popup_centered(Size2(720, 460) * EDSCALE);
}

void ExtensionCatalogDialog::_load_pressed() {
	String url = catalog_url->get_text().strip_edges();
	if (!url.ends_with("/")) {
		url += "/";
	}
	if (!ExtensionCatalog::is_allowed_download_url(url)) {
		_set_status(TTR("The catalog address must start with https://"), false);
		return;
	}
	base_url = url;
	entries.clear();
	_fill_tree();
	stage = STAGE_INDEX;
	http->set_download_file("");
	http->set_body_size_limit(1024 * 1024);
	const Error err = http->request(base_url + "index.json");
	if (err != OK) {
		stage = STAGE_IDLE;
		_set_status(TTR("Could not start the request."), false);
		return;
	}
	_set_status(TTR("Loading the catalog..."));
}

void ExtensionCatalogDialog::_next_entry() {
	if (pending_files.is_empty()) {
		stage = STAGE_IDLE;
		_fill_tree();
		_set_status(vformat(TTR("%d extensions available."), entries.size()));
		_apply_wanted();
		return;
	}
	const String file = pending_files[0];
	pending_files.remove_at(0);
	stage = STAGE_ENTRY;
	if (http->request(base_url + file) != OK) {
		stage = STAGE_IDLE;
		_set_status(TTR("Could not start the request."), false);
	}
}

void ExtensionCatalogDialog::_request_done(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body) {
	const Stage done = stage;
	stage = STAGE_IDLE;
	if (p_result != HTTPRequest::RESULT_SUCCESS || p_code != 200) {
		_set_status(vformat(TTR("The request failed (result %d, HTTP %d)."), p_result, p_code), false);
		return;
	}
	switch (done) {
		case STAGE_INDEX: {
			pending_files = ExtensionCatalog::parse_index(String::utf8((const char *)p_body.ptr(), p_body.size()));
			if (pending_files.is_empty()) {
				_set_status(TTR("The catalog is empty or not valid."), false);
				return;
			}
			_next_entry();
		} break;
		case STAGE_ENTRY: {
			Dictionary r = ExtensionCatalog::parse_entry(String::utf8((const char *)p_body.ptr(), p_body.size()));
			if (int(r["error"]) == OK) {
				entries.push_back(r["entry"]);
			}
			_next_entry();
		} break;
		case STAGE_DOWNLOAD: {
			const bool consent = current.has("requires_user_consent");
			Dictionary r = ExtensionCatalog::is_tool(current)
					? ExtensionCatalog::install_tool_archive(current, download_path, consent, ExtensionCatalog::get_host_key(), ExtensionCatalog::get_tools_dir())
					: ExtensionCatalog::install_archive(current, download_path, consent);
			DirAccess::remove_absolute(download_path);
			_fill_tree();
			_set_status(String(r["message"]), int(r["error"]) == OK);
		} break;
		default:
			break;
	}
}

void ExtensionCatalogDialog::_filter_changed() {
	_fill_tree();
}

void ExtensionCatalogDialog::_fill_tree() {
	tree->clear();
	TreeItem *root = tree->create_item();
	Dictionary installed;
	for (const Variant &v : ExtensionCatalog::list_extensions()) {
		installed[Dictionary(v)["id"]] = v;
	}
	// Tools are installed once for the editor, not per project.
	Dictionary installed_tools;
	for (const Variant &v : ExtensionCatalog::list_tools(ExtensionCatalog::get_tools_dir())) {
		installed_tools[Dictionary(v)["id"]] = Dictionary(v)["version"];
	}
	const int mode = filter->get_selected(); // 0 all, 1 installed, 2 not installed, 3 updates
	const String query = search->get_text();
	HashMap<String, TreeItem *> groups;
	PackedStringArray order = ExtensionCatalog::get_categories();
	order.push_back("Other");
	for (const Dictionary &e : entries) {
		const bool tool = ExtensionCatalog::is_tool(e);
		const bool bundle = String(e["kind"]) == "bundle";
		const bool is_installed = tool ? (installed_tools.has(e["id"]) && installed_tools[e["id"]] == e["version"]) : installed.has(e["id"]);
		const bool has_update = !tool && !bundle && installed.has(e["id"]) && String(Dictionary(installed[e["id"]])["version"]) != String(e["version"]) && !String(e["version"]).is_empty();
		if ((mode == 1 && !is_installed) || (mode == 2 && is_installed) || (mode == 3 && !has_update) || !ExtensionCatalog::matches_query(e, query)) {
			continue;
		}
		const String group = ExtensionCatalog::get_group(e);
		if (!groups.has(group)) {
			groups[group] = nullptr;
		}
		TreeItem *&parent = groups[group];
		if (!parent) {
			parent = tree->create_item(root);
			parent->set_text(0, TTR(group));
			parent->set_selectable(0, false);
			parent->set_selectable(1, false);
			parent->set_selectable(2, false);
		}
		TreeItem *item = tree->create_item(parent);
		String name = String(e["name"]);
		if (tool) {
			name = vformat(TTR("%s (tool)"), name);
		} else if (bundle) {
			name = vformat(TTR("%s (bundle)"), name);
		}
		item->set_text(0, name);
		item->set_text(1, e["version"]);
		item->set_text(2, has_update ? TTR("Update available") : (is_installed ? TTR("Installed") : (bundle ? TTR("Bundle") : TTR("Not installed"))));
		String tip = String(e["description"]);
		const PackedStringArray renderers = e.get("renderers", PackedStringArray());
		if (!renderers.is_empty()) {
			tip += "\n" + vformat(TTR("Renderers: %s"), String(", ").join(renderers));
		}
		if (int64_t(e.get("size_bytes", int64_t(-1))) >= 0) {
			tip += "\n" + vformat(TTR("Download: %s"), String::humanize_size(int64_t(e["size_bytes"])));
		}
		item->set_tooltip_text(0, tip);
		item->set_metadata(0, e["id"]);
	}
	// Groups in a fixed order, not in the order the entries came.
	for (int i = order.size() - 1; i >= 0; i--) {
		if (groups.has(order[i]) && groups[order[i]]) {
			groups[order[i]]->move_before(root->get_first_child());
		}
	}
	// Installed extensions that the loaded catalog does not list.
	if (mode == 0 || mode == 1) {
		for (const Variant &k : installed.keys()) {
			bool listed = false;
			for (const Dictionary &e : entries) {
				listed = listed || e["id"] == k;
			}
			if (!listed && query.is_empty()) {
				TreeItem *item = tree->create_item(root);
				item->set_text(0, Dictionary(installed[k])["name"]);
				item->set_text(1, Dictionary(installed[k])["version"]);
				item->set_text(2, TTR("Installed"));
				item->set_metadata(0, k);
			}
		}
	}
}

void ExtensionCatalogDialog::_install_pressed() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		_set_status(TTR("Select an extension first."), false);
		return;
	}
	for (const Dictionary &e : entries) {
		if (e["id"] == item->get_metadata(0)) {
			current = e;
		}
	}
	if (current.is_empty() || current["id"] != item->get_metadata(0)) {
		_set_status(TTR("This extension is not in the loaded catalog."), false);
		return;
	}
	_prepare_install();
}

// The consent question for `current`: the entry, what it depends on and the members of a bundle.
void ExtensionCatalogDialog::_prepare_install() {
	String text;
	String title = TTR("Install extension");
	if (ExtensionCatalog::is_tool(current)) {
		const Dictionary download = ExtensionCatalog::get_tool_download(current, ExtensionCatalog::get_host_key());
		if (download.is_empty()) {
			_set_status(vformat(TTR("%s has no download for this computer (%s)."), String(current["name"]), ExtensionCatalog::get_host_key()), false);
			return;
		}
		text = vformat(TTR("Download %s %s from:\n%s\n\nThe file is checked against the SHA-256 of the catalog. The tool is installed once for the editor in:\n%s\nIt is not part of your project and is never exported with your game."), current["name"], current["version"], download["url"], ExtensionCatalog::get_tools_dir().path_join(String(current["id"])).path_join(String(current["version"])));
		title = TTR("Install tool");
		pending_install.clear();
	} else {
		// The entry, what it depends on and the members of a bundle, minus what the project has already.
		// An installed entry whose catalog version differs is not "had": installing it again updates it.
		PackedStringArray have;
		bool updating = false;
		for (const Variant &v : ExtensionCatalog::list_extensions()) {
			const Dictionary installed = v;
			if (installed["id"] == current["id"] && String(current["kind"]) != "bundle" && !String(current["version"]).is_empty() && String(installed["version"]) != String(current["version"])) {
				updating = true;
				continue;
			}
			have.push_back(installed["id"]);
		}
		Array catalog;
		for (const Dictionary &e : entries) {
			catalog.push_back(e);
		}
		const Dictionary plan = ExtensionCatalog::resolve_install(current, catalog, have);
		pending_install = plan["entries"];
		if (pending_install.is_empty()) {
			if (wanted_pending) {
				wanted_pending = false;
				PackageLock::remove_wanted_file();
			}
			_set_status(TTR("Nothing to install: everything is in the project already."), false);
			return;
		}
		String needs;
		for (const Dictionary e : pending_install) {
			text += vformat(TTR("%s %s\n  %s\n"), e["name"], e["version"], e["download_url"]);
			if (e.has("requires_user_consent")) {
				needs += String(Dictionary(e["requires_user_consent"])["text"]) + "\n\n";
			}
		}
		text = vformat(TTR("Download %d package(s) (%s):"), pending_install.size(), String::humanize_size(int64_t(plan["bytes"])) + (int(plan["unknown_sizes"]) > 0 ? TTR(" + unknown") : String())) + "\n" + text;
		text += TTR("\nThe files are checked against the SHA-256 of the catalog. Plugins are not enabled automatically.");
		if (updating) {
			title = TTR("Update extension");
			text += "\n" + TTR("An update replaces the installed folder. If the folder has local changes, the old one is moved to .godot/package_backups/ first.");
		}
		if (!PackedStringArray(plan["unknown"]).is_empty()) {
			text += "\n" + vformat(TTR("Not in this catalog (skipped): %s"), String(", ").join(plan["unknown"]));
		}
		if (!PackedStringArray(plan["tools"]).is_empty()) {
			text += "\n" + vformat(TTR("Tools are installed one by one, not here: %s"), String(", ").join(plan["tools"]));
		}
		text = needs + text;
		bool consent_needed = !needs.is_empty();
		consent_dialog->set_ok_button_text(consent_needed ? TTR("I agree, install") : (updating ? TTR("Update") : TTR("Install")));
		consent_dialog->set_title(title);
		consent_text->set_text(text);
		consent_dialog->popup_centered(Size2(560, 320) * EDSCALE);
		return;
	}
	if (current.has("requires_user_consent")) {
		Dictionary c = current["requires_user_consent"];
		title = String(c["title"]).is_empty() ? title : String(c["title"]);
		text = String(c["text"]) + "\n\n" + text;
		consent_dialog->set_ok_button_text(TTR("I agree, install"));
	} else {
		consent_dialog->set_ok_button_text(TTR("Install"));
	}
	consent_dialog->set_title(title);
	consent_text->set_text(text);
	consent_dialog->popup_centered(Size2(560, 320) * EDSCALE);
}

void ExtensionCatalogDialog::_consent_confirmed() {
	if (!pending_install.is_empty()) {
		if (!restorer->is_running()) {
			_set_status(TTR("Downloading..."));
			restorer->start_entries(pending_install);
		}
		return;
	}
	_start_download();
}

void ExtensionCatalogDialog::_install_finished(const Dictionary &p_result) {
	pending_install.clear();
	if (wanted_pending && int(p_result["error"]) == OK) {
		wanted_pending = false;
		PackageLock::remove_wanted_file();
	}
	_fill_tree();
	_set_status(String(p_result["message"]), int(p_result["error"]) == OK);
}

void ExtensionCatalogDialog::_start_download() {
	DirAccess::make_dir_recursive_absolute(OS::get_singleton()->get_cache_path());
	download_path = OS::get_singleton()->get_cache_path().path_join("godot_noa_ext_" + itos(Time::get_singleton()->get_ticks_usec()) + ".zip");
	stage = STAGE_DOWNLOAD;
	http->set_download_file(download_path);
	http->set_body_size_limit(1024 * 1024 * 1024);
	const String url = ExtensionCatalog::is_tool(current) ? String(ExtensionCatalog::get_tool_download(current, ExtensionCatalog::get_host_key()).get("url", String())) : String(current["download_url"]);
	if (http->request(url) != OK) {
		stage = STAGE_IDLE;
		_set_status(TTR("Could not start the download."), false);
		return;
	}
	_set_status(vformat(TTR("Downloading %s..."), current["name"]));
}

void ExtensionCatalogDialog::_remove_pressed() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		_set_status(TTR("Select an extension first."), false);
		return;
	}
	bool is_tool = false;
	for (const Variant &v : ExtensionCatalog::list_tools(ExtensionCatalog::get_tools_dir())) {
		is_tool = is_tool || Dictionary(v)["id"] == item->get_metadata(0);
	}
	Dictionary r = is_tool ? ExtensionCatalog::remove_tool(item->get_metadata(0), ExtensionCatalog::get_tools_dir()) : ExtensionCatalog::remove_extension(item->get_metadata(0));
	_fill_tree();
	_set_status(String(r["message"]), int(r["error"]) == OK);
}

ExtensionCatalogDialog::ExtensionCatalogDialog() {
	set_title(TTR("Extensions"));
	set_ok_button_text(TTR("Close"));

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	HBoxContainer *top = memnew(HBoxContainer);
	vb->add_child(top);
	catalog_url = memnew(LineEdit);
	catalog_url->set_text(DEFAULT_CATALOG_URL);
	catalog_url->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	catalog_url->set_tooltip_text(TTR("Address of the catalog folder (needs an index.json). Only https:// addresses are accepted."));
	top->add_child(catalog_url);
	Button *load = memnew(Button(TTR("Load Catalog")));
	load->connect(SceneStringName(pressed), callable_mp(this, &ExtensionCatalogDialog::_load_pressed));
	top->add_child(load);

	HBoxContainer *find = memnew(HBoxContainer);
	vb->add_child(find);
	search = memnew(LineEdit);
	search->set_placeholder(TTR("Search"));
	search->set_clear_button_enabled(true);
	search->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search->connect(SceneStringName(text_changed), callable_mp(this, &ExtensionCatalogDialog::_filter_changed).unbind(1));
	find->add_child(search);
	filter = memnew(OptionButton);
	filter->add_item(TTR("All"));
	filter->add_item(TTR("Installed"));
	filter->add_item(TTR("Not installed"));
	filter->add_item(TTR("Updates"));
	filter->connect(SceneStringName(item_selected), callable_mp(this, &ExtensionCatalogDialog::_filter_changed).unbind(1));
	find->add_child(filter);

	HBoxContainer *buttons = memnew(HBoxContainer);
	vb->add_child(buttons);
	Button *install = memnew(Button(TTR("Install...")));
	install->set_tooltip_text(TTR("Shows what the extension needs your agreement for, then downloads and installs it."));
	install->connect(SceneStringName(pressed), callable_mp(this, &ExtensionCatalogDialog::_install_pressed));
	buttons->add_child(install);
	Button *remove = memnew(Button(TTR("Remove")));
	remove->connect(SceneStringName(pressed), callable_mp(this, &ExtensionCatalogDialog::_remove_pressed));
	buttons->add_child(remove);

	tree = memnew(Tree);
	tree->set_columns(3);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTR("Extension"));
	tree->set_column_title(1, TTR("Version"));
	tree->set_column_title(2, TTR("Status"));
	tree->set_column_expand(1, false);
	tree->set_column_expand(2, false);
	tree->set_column_custom_minimum_width(1, 90 * EDSCALE);
	tree->set_column_custom_minimum_width(2, 110 * EDSCALE);
	tree->set_hide_root(true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(tree);

	status = memnew(Label);
	status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	status->set_custom_minimum_size(Size2(0, 40) * EDSCALE);
	vb->add_child(status);

	http = memnew(HTTPRequest);
	http->set_use_threads(true);
	http->connect("request_completed", callable_mp(this, &ExtensionCatalogDialog::_request_done));
	add_child(http);

	restorer = memnew(PackageRestorer);
	restorer->connect("finished", callable_mp(this, &ExtensionCatalogDialog::_install_finished));
	add_child(restorer);

	consent_dialog = memnew(ConfirmationDialog);
	consent_text = memnew(RichTextLabel);
	consent_text->set_custom_minimum_size(Size2(520, 240) * EDSCALE);
	consent_text->set_selection_enabled(true);
	consent_dialog->add_child(consent_text);
	consent_dialog->connect(SceneStringName(confirmed), callable_mp(this, &ExtensionCatalogDialog::_consent_confirmed));
	add_child(consent_dialog);
}

#endif // TOOLS_ENABLED
