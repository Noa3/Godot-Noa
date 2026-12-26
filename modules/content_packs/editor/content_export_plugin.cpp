/**************************************************************************/
/*  content_export_plugin.cpp                                             */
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

#include "content_export_plugin.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/editor_export_preset.h"
#include "editor/file_system/editor_paths.h"

static Vector<uint8_t> _utf8_bytes(const String &p_text) {
	const CharString cs = p_text.utf8();
	Vector<uint8_t> out;
	out.resize(cs.length());
	memcpy(out.ptrw(), cs.get_data(), cs.length());
	return out;
}

static bool _write_bytes(const String &p_path, const Vector<uint8_t> &p_bytes) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	if (f.is_null()) {
		return false;
	}
	f->store_buffer(p_bytes.ptr(), p_bytes.size());
	return true;
}

void ContentExportPlugin::_message(const Ref<EditorExportPlatform> &p_platform, EditorExportPlatform::ExportMessageType p_type, const String &p_text) const {
	if (p_platform.is_valid()) {
		p_platform->add_message(p_type, TTR("Content Packs"), p_text);
	}
}

void ContentExportPlugin::_get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const {
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_BASE_URL), ""));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::STRING, OPTION_KEY, PROPERTY_HINT_GLOBAL_FILE, "*.pem,*.key"), ""));
	r_options->push_back(EditorExportPlatform::ExportOption(PropertyInfo(Variant::BOOL, OPTION_ALLOW_CODE), false));
}

// Where the signing key lives when the developer did not pick a file: outside the project, so that it is never exported
// or committed by accident.
String ContentExportPlugin::_make_key_path(const Ref<EditorExportPreset> &p_preset) const {
	const String custom = String(p_preset->get(OPTION_KEY)).strip_edges();
	if (!custom.is_empty()) {
		return custom;
	}
	const String project = ProjectSettings::get_singleton()->get_resource_path();
	const String id = String::num_uint64(project.hash64(), 16) + "_" + String(GLOBAL_GET("application/config/name")).validate_filename().left(24);
	return EditorPaths::get_singleton()->get_data_dir().path_join("content_packs").path_join(id).path_join("signing_key.pem");
}

bool ContentExportPlugin::_load_or_create_key(const Ref<EditorExportPreset> &p_preset, const Ref<EditorExportPlatform> &p_platform) {
	const String path = _make_key_path(p_preset);
	if (FileAccess::exists(path)) {
		private_key = FileAccess::get_file_as_string(path);
		public_key = ContentSecurity::public_from_private(private_key);
		if (public_key.is_empty()) {
			_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, vformat(TTR("The signing key \"%s\" could not be read."), path));
			return false;
		}
		key_note = vformat(TTR("Signing key: %s"), path);
		return true;
	}
	String err;
	private_key = ContentSecurity::generate_private_key(err);
	if (private_key.is_empty()) {
		_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Could not make a signing key: ") + err);
		return false;
	}
	DirAccess::make_dir_recursive_absolute(path.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
	if (f.is_null()) {
		_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, vformat(TTR("Could not save the signing key to \"%s\"."), path));
		return false;
	}
	f->store_string(private_key);
	f.unref();
	public_key = ContentSecurity::public_from_private(private_key);
	key_note = vformat(TTR("A new signing key was made: %s. Keep a copy of it safe and secret: games that were published with it only accept content signed by the same key."), path);
	return true;
}

void ContentExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	active = false;
	blocked = false;
	plan = ContentAnalyzer::Result();
	private_key = String();
	public_key = String();
	key_note = String();

	const Ref<EditorExportPreset> preset = get_export_preset();
	const Ref<EditorExportPlatform> platform = get_export_platform();
	if (preset.is_null() || platform.is_null()) {
		return;
	}
	groups_path = ContentGroups::get_default_path();
	groups = ContentGroups::load_default();
	if (groups.is_null() || groups->get_groups().is_empty()) {
		return;
	}

	ContentAnalyzer::Options options;
	options.platform_name = platform->get_os_name();
	options.allow_code = bool(preset->get(OPTION_ALLOW_CODE));
	options.local_supported = options.platform_name == "Windows" || options.platform_name == "Linux";
	plan = ContentAnalyzer::analyze(groups, options);

	for (const String &w : plan.warnings) {
		_message(platform, EditorExportPlatform::EXPORT_MESSAGE_WARNING, w);
	}
	if (!plan.errors.is_empty()) {
		for (const String &e : plan.errors) {
			_message(platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, e);
		}
		// The export must not go on with a broken setup: no file is exported, so it ends with an error.
		blocked = true;
		return;
	}

	base_url = String(preset->get(OPTION_BASE_URL)).strip_edges();
	bool has_remote = false;
	for (const ContentAnalyzer::PackInfo &p : plan.packs) {
		has_remote = has_remote || p.delivery == ContentGroup::DELIVERY_REMOTE_PACK;
	}
	if (has_remote && base_url.is_empty()) {
		_message(platform, EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("There is a Remote Pack group but no download address. Set \"Content Packs > Base Url\" in the export options, otherwise the game cannot download it."));
	}

	created = int64_t(OS::get_singleton()->get_unix_time());
	{
		Ref<Crypto> crypto = Crypto::create();
		Vector<uint8_t> rnd;
		if (crypto.is_valid()) {
			rnd = crypto->generate_random_bytes(12);
		}
		build_id = ContentSecurity::sha256_hex(rnd).left(16);
	}

	if (plan.has_packs() && !_load_or_create_key(preset, platform)) {
		blocked = true;
		return;
	}

	active = true;

	Dictionary config;
	config["format"] = ContentCatalog::FORMAT;
	config["base_url"] = base_url;
	config["public_key"] = public_key;
	config["local_dir"] = "content";
	add_file(CONFIG_PACK_PATH, _utf8_bytes(JSON::stringify(config, "\t", true, true)), false);

	if (!plan.has_packs()) {
		// Only addresses in the main pack: the catalog goes in it too, nothing to sign.
		add_file(CATALOG_PACK_PATH, _utf8_bytes(_make_catalog().to_json()), false);
	}
}

void ContentExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if (blocked) {
		skip();
		return;
	}
	if (!active) {
		return;
	}
	if (p_path == groups_path) {
		skip(); // The addresses are in the catalog; the file is only for the editor.
		return;
	}
	const Ref<EditorExportPlatform> platform = get_export_platform();
	if (platform.is_valid() && platform->get_current_extra_pack().is_empty() && plan.owners.has(p_path)) {
		skip(); // Goes into a pack of its own.
	}
}

ContentCatalog ContentExportPlugin::_make_catalog() const {
	ContentCatalog c;
	c.build_id = build_id;
	c.created = created;
	c.game_version = String(GLOBAL_GET("application/config/version"));
	for (int i = 0; i < groups->get_groups().size(); i++) {
		Ref<ContentGroup> g = groups->get_groups()[i];
		if (g.is_null() || !plan.delivery.has(g->get_group_name())) {
			continue;
		}
		ContentCatalog::Group cg;
		cg.name = g->get_group_name();
		cg.delivery = plan.delivery[cg.name];
		for (const ContentAnalyzer::PackInfo &p : plan.packs) {
			if (p.name == cg.name) {
				Vector<String> req;
				for (const String &r : p.requires_groups) {
					req.push_back(r);
				}
				req.sort();
				cg.requires_groups = req;
			}
		}
		c.groups.push_back(cg);
	}
	for (const ContentGroups::Item &item : plan.items) {
		ContentCatalog::Entry e;
		e.address = item.address;
		e.path = item.path;
		e.group = item.group;
		e.labels = item.labels;
		e.type = ResourceLoader::get_resource_type(item.path);
		c.entries.push_back(e);
	}
	c.reindex();
	return c;
}

void ContentExportPlugin::_export_extra_packs(const Ref<EditorExportPlatform> &p_platform, bool p_debug, const String &p_path) {
	if (!active || !plan.has_packs()) {
		return;
	}
	const Ref<EditorExportPreset> preset = get_export_preset();
	const String base_dir = p_path.get_base_dir();
	const String local_dir = base_dir.path_join("content");
	const String server_dir = base_dir.path_join(p_path.get_file().get_basename() + ".content-server");

	ContentCatalog catalog = _make_catalog();
	bool any_local = false;
	bool any_remote = false;

	for (const ContentAnalyzer::PackInfo &pack : plan.packs) {
		const bool remote = pack.delivery == ContentGroup::DELIVERY_REMOTE_PACK;
		const String dir = remote ? server_dir : local_dir;
		any_local = any_local || !remote;
		any_remote = any_remote || remote;

		const String tmp = dir.path_join(pack.name + ".building.pck");
		Error err = p_platform->save_extra_pack(preset, p_debug, pack.name, pack.files, tmp);
		if (err != OK) {
			_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, vformat(TTR("Could not write the pack of the group \"%s\"."), pack.name));
			DirAccess::remove_absolute(tmp);
			return;
		}
		const String sha = FileAccess::get_sha256(tmp);
		Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::READ);
		const int64_t size = f.is_valid() ? int64_t(f->get_length()) : 0;
		f.unref();
		const String file_name = vformat("%s-%s.pck", pack.name, sha.left(12));
		DirAccess::remove_absolute(dir.path_join(file_name));
		if (DirAccess::rename_absolute(tmp, dir.path_join(file_name)) != OK) {
			_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, vformat(TTR("Could not store the pack \"%s\"."), file_name));
			return;
		}
		for (int gi = 0; gi < catalog.groups.size(); gi++) {
			if (catalog.groups[gi].name == pack.name) {
				ContentCatalog::Group &g = catalog.groups.write[gi];
				g.file = file_name;
				g.size = size;
				g.sha256 = sha;
			}
		}
	}

	const Vector<uint8_t> json = _utf8_bytes(catalog.to_json());
	String sign_error;
	const Vector<uint8_t> signature = ContentSecurity::sign(json, private_key, sign_error);
	if (signature.is_empty()) {
		_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Could not sign the catalog: ") + sign_error);
		return;
	}
	for (const String &dir : Vector<String>({ any_local ? local_dir : String(), any_remote ? server_dir : String() })) {
		if (dir.is_empty()) {
			continue;
		}
		DirAccess::make_dir_recursive_absolute(dir);
		if (!_write_bytes(dir.path_join("catalog.json"), json) || !_write_bytes(dir.path_join("catalog.json.sig"), signature)) {
			_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_ERROR, vformat(TTR("Could not write the catalog to \"%s\"."), dir));
			return;
		}
	}

	String summary = ContentAnalyzer::make_report(plan);
	summary += "\n\n";
	if (any_local) {
		summary += vformat(TTR("Local packs and catalog: %s (ship this folder next to the game)."), local_dir) + "\n";
	}
	if (any_remote) {
		summary += vformat(TTR("Remote packs and catalog: %s (put the files on your server at %s)."), server_dir, base_url.is_empty() ? TTR("the download address") : base_url) + "\n";
	}
	summary += key_note + "\n";
	_write_bytes(base_dir.path_join(p_path.get_file().get_basename() + ".content-report.txt"), _utf8_bytes(summary));
	_message(p_platform, EditorExportPlatform::EXPORT_MESSAGE_INFO, summary.strip_edges());
}

void ContentExportPlugin::_export_end() {
	active = false;
	plan = ContentAnalyzer::Result();
	groups.unref();
	private_key = String();
}
