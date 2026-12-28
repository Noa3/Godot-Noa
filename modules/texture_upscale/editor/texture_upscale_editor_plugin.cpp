/**************************************************************************/
/*  texture_upscale_editor_plugin.cpp                                     */
/**************************************************************************/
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

#include "texture_upscale_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_toaster.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/check_box.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/option_button.h"

#include "modules/texture_upscale/editor/texture_upscale_batch.h"

void TextureUpscaleContextMenuPlugin::get_options(const OptionsData &p_data) {
	// The base version remembers the data: the menu hands it to the item's callback when the item is activated.
	EditorContextMenuPlugin::get_options(p_data);
	PackedStringArray selected;
	if (p_data.has("selected_files")) {
		selected = p_data["selected_files"];
	}
	PackedStringArray pictures;
	for (const String &path : selected) {
		if (!path.ends_with("/") && TextureUpscaleBatch::is_supported_file(path)) {
			pictures.push_back(path);
		}
	}
	if (pictures.is_empty() || open_dialog.is_null()) {
		return;
	}
	add_context_menu_item(TTR("Upscale Textures..."), open_dialog, Ref<Texture2D>());
}

void TextureUpscaleEditorPlugin::_build_dialog() {
	dialog = memnew(ConfirmationDialog);
	dialog->set_title(TTR("Upscale Textures"));
	dialog->set_ok_button_text(TTR("Upscale"));
	dialog->connect("confirmed", callable_mp(this, &TextureUpscaleEditorPlugin::_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);

	VBoxContainer *box = memnew(VBoxContainer);
	dialog->add_child(box);

	files_label = memnew(Label);
	files_label->set_custom_minimum_size(Size2(420, 0) * EDSCALE);
	files_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	box->add_child(files_label);

	scale_option = memnew(OptionButton);
	for (int s : { 2, 4, 8 }) {
		scale_option->add_item(vformat(TTR("%dx larger"), s), s);
	}
	box->add_child(scale_option);

	kind_option = memnew(OptionButton);
	kind_option->add_item(TTR("Color picture (albedo, emission, UI)"), TextureUpscaler::KIND_COLOR);
	kind_option->add_item(TTR("Data map (roughness, metallic, masks)"), TextureUpscaler::KIND_DATA);
	kind_option->add_item(TTR("Normal map"), TextureUpscaler::KIND_NORMAL);
	box->add_child(kind_option);

	method_option = memnew(OptionButton);
	method_option->add_item(TTR("Smooth filter only"), TextureUpscaler::METHOD_FILTER);
	method_option->add_item(TTR("Filter and sharpen"), TextureUpscaler::METHOD_FILTER_SHARPEN);
	method_option->add_item(TTR("Filter, sharpen and fine grain"), TextureUpscaler::METHOD_FILTER_SHARPEN_GRAIN);
	method_option->select(2);
	box->add_child(method_option);

	tileable_check = memnew(CheckBox);
	tileable_check->set_text(TTR("Seamless (edges wrap around, for tiling textures)"));
	box->add_child(tileable_check);

	status_label = memnew(Label);
	status_label->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	box->add_child(status_label);

	batch = memnew(TextureUpscaleBatch);
	dialog->add_child(batch);
	batch->connect("finished", callable_mp(this, &TextureUpscaleEditorPlugin::_batch_finished));
}

void TextureUpscaleEditorPlugin::_open(const PackedStringArray &p_paths) {
	if (!dialog) {
		_build_dialog();
	}
	if (batch->is_running()) {
		return;
	}
	current_paths = p_paths;
	files_label->set_text(vformat(TTR("%d picture file(s). The results are saved as new PNG files next to the originals (name_x2.png); the originals are not changed."), (int)p_paths.size()));
	status_label->set_text("");
	dialog->get_ok_button()->set_disabled(false);
	dialog->popup_centered();
}

// The menu hands over what it was built from: the dictionary of the context (key "selected_files"), or a list of paths.
void TextureUpscaleEditorPlugin::_open_with_paths(const Variant &p_data) {
	Variant list = p_data;
	if (p_data.get_type() == Variant::DICTIONARY) {
		Dictionary dictionary = p_data;
		list = dictionary.get("selected_files", PackedStringArray());
	}
	PackedStringArray pictures;
	if (list.get_type() == Variant::PACKED_STRING_ARRAY || list.get_type() == Variant::ARRAY) {
		Array all = list;
		for (int i = 0; i < all.size(); i++) {
			const String path = all[i];
			if (!path.ends_with("/") && TextureUpscaleBatch::is_supported_file(path)) {
				pictures.push_back(path);
			}
		}
	}
	if (!pictures.is_empty()) {
		_open(pictures);
	}
}

void TextureUpscaleEditorPlugin::_open_from_tools_menu() {
	PackedStringArray pictures;
	for (const String &path : EditorInterface::get_singleton()->get_selected_paths()) {
		if (!path.ends_with("/") && TextureUpscaleBatch::is_supported_file(path)) {
			pictures.push_back(path);
		}
	}
	if (pictures.is_empty()) {
		EditorNode::get_singleton()->show_warning(TTR("Select picture files (png, jpg, webp, bmp, tga) in the FileSystem dock first."), TTR("Upscale Textures"));
		return;
	}
	_open(pictures);
}

void TextureUpscaleEditorPlugin::_confirmed() {
	// The dialog closes on OK; the work goes on in the background and a message says how it ended.
	batch->set_scale(scale_option->get_selected_id());
	batch->set_kind((TextureUpscaler::Kind)kind_option->get_selected_id());
	batch->set_method((TextureUpscaler::Method)method_option->get_selected_id());
	batch->set_tileable(tileable_check->is_pressed());
	batch->start(current_paths);
	// A toast, not a popup: the popup of the finished message must not collide with this one.
	EditorToaster::get_singleton()->popup_str(TTR("Upscaling started. A message tells you when the files are ready."), EditorToaster::SEVERITY_INFO);
}

void TextureUpscaleEditorPlugin::_batch_finished() {
	const int saved = batch->get_saved_paths().size();
	String text = vformat(TTR("%d file(s) saved."), saved);
	if (batch->get_failed_count() > 0) {
		text += "\n" + vformat(TTR("%d file(s) could not be upscaled:"), batch->get_failed_count());
		for (const String &path : current_paths) {
			const String error = batch->get_error(path);
			if (!error.is_empty()) {
				text += "\n" + path + ": " + error;
			}
		}
	}
	if (saved > 0 && EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->scan();
	}
	EditorNode::get_singleton()->show_warning(text, TTR("Upscale Textures"));
}

void TextureUpscaleEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			add_tool_menu_item(TTR("Upscale Textures..."), callable_mp(this, &TextureUpscaleEditorPlugin::_open_from_tools_menu));
			context_plugin.instantiate();
			context_plugin->set_open_callback(callable_mp(this, &TextureUpscaleEditorPlugin::_open_with_paths));
			add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, context_plugin);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			remove_tool_menu_item(TTR("Upscale Textures..."));
			if (context_plugin.is_valid()) {
				remove_context_menu_plugin(context_plugin);
				context_plugin.unref();
			}
			if (dialog) {
				dialog->queue_free();
				dialog = nullptr;
				batch = nullptr;
			}
		} break;
	}
}

void TextureUpscaleEditorPlugin::register_classes() {
	GDREGISTER_CLASS(TextureUpscaleContextMenuPlugin);
	GDREGISTER_CLASS(TextureUpscaleEditorPlugin);
}

#endif // TOOLS_ENABLED
