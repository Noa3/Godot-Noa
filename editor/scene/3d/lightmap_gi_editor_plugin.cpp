/**************************************************************************/
/*  lightmap_gi_editor_plugin.cpp                                         */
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

#include "lightmap_gi_editor_plugin.h"

#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/gui/editor_toaster.h"
#include "editor/settings/editor_settings.h"
#include "scene/3d/lightmap_gi.h"
#include "scene/main/scene_tree.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

#include "modules/modules_enabled.gen.h" // For lightmapper_rd.

void LightmapGIEditorPlugin::_bake_select_file(const String &p_file) {
	if (lightmap) {
		LightmapGI::BakeError err = LightmapGI::BAKE_ERROR_OK;
		const uint64_t time_started = OS::get_singleton()->get_ticks_msec();
		if (background.running) {
			EditorNode::get_singleton()->show_warning(TTR("A lightmap bake is already running."));
			return;
		}
		if (get_tree()->get_edited_scene_root()) {
			Ref<LightmapGIData> lightmapGIData = lightmap->get_light_data();

			if (lightmapGIData.is_valid()) {
				String path = lightmapGIData->get_path();
				if (!path.is_resource_file()) {
					int srpos = path.find("::");
					if (srpos != -1) {
						String base = path.substr(0, srpos);
						if (ResourceLoader::get_resource_type(base) == "PackedScene") {
							if (!get_tree()->get_edited_scene_root() || get_tree()->get_edited_scene_root()->get_scene_file_path() != base) {
								err = LightmapGI::BAKE_ERROR_FOREIGN_DATA;
							}
						} else {
							if (FileAccess::exists(base + ".import")) {
								err = LightmapGI::BAKE_ERROR_FOREIGN_DATA;
							}
						}
					}
				} else {
					if (FileAccess::exists(path + ".import")) {
						err = LightmapGI::BAKE_ERROR_FOREIGN_DATA;
					}
				}
			}

			if (err == LightmapGI::BAKE_ERROR_OK) {
				Node *root = get_tree()->get_edited_scene_root() == lightmap ? Object::cast_to<Node>(lightmap) : lightmap->get_parent();
				if (bool(EDITOR_GET("filesystem/tools/lightmap_gi/bake_in_background"))) {
					_start_background_bake(lightmap, root, p_file);
					return;
				}
				err = lightmap->bake(root, p_file, bake_func_step);
			}
		} else {
			err = LightmapGI::BAKE_ERROR_NO_SCENE_ROOT;
		}

		bake_func_end(time_started);
		_handle_bake_result(lightmap, err);
	}
}

void LightmapGIEditorPlugin::_handle_bake_result(LightmapGI *p_lightmap, LightmapGI::BakeError p_error) {
	if (p_error == LightmapGI::BAKE_ERROR_OK) {
		// Learn how fast this machine is, for the time estimate of the Lighting window.
		const LightmapBakeEstimate::Scan scan = LightmapBakeEstimate::scan(p_lightmap->get_parent() ? p_lightmap->get_parent() : get_tree()->get_edited_scene_root());
		const double predicted = LightmapBakeEstimate::atlas_texels(scan, LightmapBakeEstimate::settings_from(p_lightmap));
		const LightmapBakeEstimate::Calibration calibration = LightmapBakeEstimate::calibrate(p_lightmap->get_last_bake_stats(), get_calibration(), predicted);
		Ref<FileAccess> f = FileAccess::open(_get_calibration_path(), FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(JSON::stringify(calibration.to_dictionary(), "\t"));
		}
	}

	switch (p_error) {
		case LightmapGI::BAKE_ERROR_NO_SAVE_PATH: {
			String scene_path = p_lightmap->get_scene_file_path();
			if (scene_path.is_empty() && p_lightmap->get_owner()) {
				scene_path = p_lightmap->get_owner()->get_scene_file_path();
			}
			if (scene_path.is_empty()) {
				EditorNode::get_singleton()->show_warning(TTR("Can't determine a save path for lightmap images.\nSave your scene and try again."));
				break;
			}
			scene_path = scene_path.get_basename() + ".lmbake";

			file_dialog->set_current_path(scene_path);
			file_dialog->popup_file_dialog();
		} break;
		case LightmapGI::BAKE_ERROR_NO_MESHES: {
			EditorNode::get_singleton()->show_warning(
					TTR("No meshes with lightmapping support to bake. Make sure they contain UV2 data and their Global Illumination property is set to Static.") +
					String::utf8("\n\n•  ") + TTR("To import a scene with lightmapping support, set Meshes > Light Baking to Static Lightmaps in the Import dock.") +
					String::utf8("\n•  ") + TTR("To enable lightmapping support on a primitive mesh, edit the PrimitiveMesh resource in the inspector and check Add UV2.") +
					String::utf8("\n•  ") + TTR("To enable lightmapping support on a CSG mesh, select the root CSG node and choose CSG > Bake Mesh Instance at the top of the 3D editor viewport.\nSelect the generated MeshInstance3D node and choose Mesh > Unwrap UV2 for Lightmap/AO at the top of the 3D editor viewport."));
		} break;
		case LightmapGI::BAKE_ERROR_CANT_CREATE_IMAGE: {
			EditorNode::get_singleton()->show_warning(TTR("Failed creating lightmap images. Make sure the lightmap destination path is writable."));
		} break;
		case LightmapGI::BAKE_ERROR_NO_SCENE_ROOT: {
			EditorNode::get_singleton()->show_warning(TTR("No editor scene root found."));
		} break;
		case LightmapGI::BAKE_ERROR_FOREIGN_DATA: {
			EditorNode::get_singleton()->show_warning(TTR("Lightmap data is not local to the scene."));
		} break;
		case LightmapGI::BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL: {
			EditorNode::get_singleton()->show_warning(TTR("Maximum texture size is too small for the lightmap images.\nWhile this can be fixed by increasing the maximum texture size, it is recommended you split the scene into more objects instead."));
		} break;
		case LightmapGI::BAKE_ERROR_LIGHTMAP_TOO_SMALL: {
			EditorNode::get_singleton()->show_warning(TTR("Failed creating lightmap images. Make sure all meshes to bake have the Lightmap Size Hint property set high enough, and the LightmapGI's Texel Scale value is not too low."));
		} break;
		case LightmapGI::BAKE_ERROR_ATLAS_TOO_SMALL: {
			EditorNode::get_singleton()->show_warning(TTR("Failed fitting a lightmap image into an atlas. This should never happen and should be reported."));
		} break;
		case LightmapGI::BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT: {
			EditorNode::get_singleton()->show_warning(TTR("The lightmap images exceed the maximum texture size supported by the rendering device used for baking.\nDecrease the supersampling factor or the texel scale, or split the scene into more objects."));
		} break;
		default: {
		} break;
	}
}

bool LightmapGIEditorPlugin::is_baking() {
	return singleton && singleton->background.running;
}

void LightmapGIEditorPlugin::get_bake_progress(float &r_progress, String &r_step) {
	r_progress = 0.0;
	r_step = String();
	if (singleton) {
		MutexLock lock(singleton->background.mutex);
		r_progress = singleton->background.progress;
		r_step = singleton->background.step_text;
	}
}

void LightmapGIEditorPlugin::cancel_bake() {
	if (singleton && singleton->background.running) {
		singleton->background.cancel.set();
		singleton->_update_bake_button();
	}
}

bool LightmapGIEditorPlugin::_background_step(float p_progress, const String &p_description, void *p_self, bool p_refresh) {
	// Runs on the bake thread and on the main thread (the parts of the bake that read and write the scene).
	LightmapGIEditorPlugin *self = static_cast<LightmapGIEditorPlugin *>(p_self);
	{
		MutexLock lock(self->background.mutex);
		self->background.progress = p_progress;
		if (p_refresh) {
			self->background.step_text = p_description;
		}
	}
	return self->background.cancel.is_set();
}

void LightmapGIEditorPlugin::_background_thread(void *p_self) {
	LightmapGIEditorPlugin *self = static_cast<LightmapGIEditorPlugin *>(p_self);
	BackgroundBake &b = self->background;
	LightmapGI *gi = Object::cast_to<LightmapGI>(ObjectDB::get_instance(b.lightmap_id));
	if (gi) {
		b.result = gi->bake(b.root, b.path, _background_step, self);
	} else {
		b.result = LightmapGI::BAKE_ERROR_USER_ABORTED;
	}
	b.finished.set();
}

void LightmapGIEditorPlugin::_start_background_bake(LightmapGI *p_lightmap, Node *p_root, const String &p_file) {
	p_lightmap->set_progressive_preview(bool(EDITOR_GET("filesystem/tools/lightmap_gi/bake_preview")));
	background.cancel.clear();
	background.finished.clear();
	background.progress = 0.0;
	background.step_text = TTR("Starting");
	background.time_started = OS::get_singleton()->get_ticks_msec();
	background.lightmap_id = p_lightmap->get_instance_id();
	background.path = p_file;
	background.root = p_root;
	p_lightmap->acquire_background_bake();
	background.running = true;
	background.thread.start(_background_thread, this);
	set_process(true);
	_update_bake_button();
}

void LightmapGIEditorPlugin::_finish_background_bake() {
	background.thread.wait_to_finish();
	background.running = false;
	set_process(false);
	_update_bake_button();
	bake_func_end(background.time_started);
	LightmapGI *gi = Object::cast_to<LightmapGI>(ObjectDB::get_instance(background.lightmap_id));
	if (!gi) {
		// The node was deleted or its scene closed while baking; nothing was written.
		print_verbose("Lightmap bake note: the node was removed while baking.");
		EditorToaster::get_singleton()->popup_str(TTR("The lightmap bake was discarded because its scene was closed or the node was removed."), EditorToaster::SEVERITY_WARNING);
		return;
	}
	const String note = gi->get_last_bake_note();
	if (!note.is_empty()) {
		print_verbose("Lightmap bake note: " + note);
	}
	if (background.result == LightmapGI::BAKE_ERROR_USER_ABORTED && !note.is_empty()) {
		EditorToaster::get_singleton()->popup_str(note, EditorToaster::SEVERITY_WARNING);
		return;
	}
	_handle_bake_result(gi, background.result);
	if (background.result == LightmapGI::BAKE_ERROR_OK && !note.is_empty()) {
		EditorToaster::get_singleton()->popup_str(note, EditorToaster::SEVERITY_WARNING);
	}
}

void LightmapGIEditorPlugin::_update_bake_button() {
	if (!background.running) {
		bake->set_text(TTR("Bake Lightmaps"));
		bake->set_tooltip_text(String());
		return;
	}
	float progress;
	String step;
	get_bake_progress(progress, step);
	if (background.cancel.is_set()) {
		bake->set_text(TTR("Canceling..."));
	} else {
		bake->set_text(vformat(TTR("Baking %d %% (click to cancel)"), int(progress * 100.0)));
	}
	bake->set_tooltip_text(step);
}

void LightmapGIEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PROCESS: {
			if (!background.running) {
				break;
			}
			LightmapGI::run_main_thread_jobs();
			if (background.finished.is_set()) {
				_finish_background_bake();
			} else {
				_update_bake_button();
			}
		} break;
	}
}

void LightmapGIEditorPlugin::_bake() {
	if (background.running) {
		// The same button cancels a bake that is running.
		cancel_bake();
		return;
	}
	_bake_select_file("");
}

LightmapGIEditorPlugin *LightmapGIEditorPlugin::singleton = nullptr;

String LightmapGIEditorPlugin::_get_calibration_path() {
	return EditorPaths::get_singleton()->get_config_dir().path_join("lightmap_bake_calibration.json");
}

LightmapBakeEstimate::Calibration LightmapGIEditorPlugin::get_calibration() {
	Ref<FileAccess> f = FileAccess::open(_get_calibration_path(), FileAccess::READ);
	if (f.is_null()) {
		return LightmapBakeEstimate::Calibration();
	}
	const Variant v = JSON::parse_string(f->get_as_text());
	return v.get_type() == Variant::DICTIONARY ? LightmapBakeEstimate::Calibration::from_dictionary(v) : LightmapBakeEstimate::Calibration();
}

void LightmapGIEditorPlugin::bake_lightmap(LightmapGI *p_lightmap) {
	ERR_FAIL_NULL(singleton);
	ERR_FAIL_NULL(p_lightmap);
	singleton->lightmap = p_lightmap;
	singleton->_bake();
}

void LightmapGIEditorPlugin::edit(Object *p_object) {
	LightmapGI *s = Object::cast_to<LightmapGI>(p_object);
	if (!s) {
		return;
	}

	lightmap = s;
}

bool LightmapGIEditorPlugin::handles(Object *p_object) const {
	return p_object->is_class("LightmapGI");
}

void LightmapGIEditorPlugin::make_visible(bool p_visible) {
	if (p_visible) {
		bake->show();
	} else {
		bake->hide();
	}
}

EditorProgress *LightmapGIEditorPlugin::tmp_progress = nullptr;

bool LightmapGIEditorPlugin::bake_func_step(float p_progress, const String &p_description, void *, bool p_refresh) {
	if (!tmp_progress) {
		tmp_progress = memnew(EditorProgress("bake_lightmaps", TTR("Bake Lightmaps"), 1000, true));
		ERR_FAIL_NULL_V(tmp_progress, false);
	}
	return tmp_progress->step(p_description, p_progress * 1000, p_refresh);
}

void LightmapGIEditorPlugin::bake_func_end(uint64_t p_time_started) {
	if (tmp_progress != nullptr) {
		memdelete(tmp_progress);
		tmp_progress = nullptr;
	}

	const int time_taken = OS::get_singleton()->get_ticks_msec() - p_time_started;
	print_line(vformat("Done baking lightmaps in %02d:%02d:%02d.%02d.", time_taken / 3'600'000, (time_taken % 3'600'000) / 60'000, (time_taken % 60'000) / 1000, (time_taken % 1000) / 10));
	// Request attention in case the user was doing something else.
	// Baking lightmaps is likely the editor task that can take the most time,
	// so only request the attention for baking lightmaps.
	DisplayServer::get_singleton()->window_request_attention();
}

void LightmapGIEditorPlugin::_bind_methods() {
	ClassDB::bind_method("_bake", &LightmapGIEditorPlugin::_bake);
}

LightmapGIEditorPlugin::~LightmapGIEditorPlugin() {
	if (background.running) {
		// The bake thread may be waiting for the main thread: serve it while it winds down.
		background.cancel.set();
		while (!background.finished.is_set()) {
			LightmapGI::run_main_thread_jobs();
			OS::get_singleton()->delay_usec(2000);
		}
		background.thread.wait_to_finish();
		background.running = false;
	}
	if (singleton == this) {
		singleton = nullptr;
	}
}

LightmapGIEditorPlugin::LightmapGIEditorPlugin() {
	singleton = this;
	EDITOR_DEF("filesystem/tools/lightmap_gi/bake_in_background", true);
	EDITOR_DEF("filesystem/tools/lightmap_gi/bake_preview", true);
	bake = memnew(Button);
	bake->set_theme_type_variation(SceneStringName(FlatButton));
	// TODO: Rework this as a dedicated toolbar control so we can hook into theme changes and update it
	// when the editor theme updates.
	bake->set_button_icon(EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("Bake"), EditorStringName(EditorIcons)));
	bake->set_text(TTR("Bake Lightmaps"));

#ifdef MODULE_LIGHTMAPPER_RD_ENABLED
	// Disable lightmap baking if not supported on the current GPU.
	if (!DisplayServer::get_singleton()->can_create_rendering_device()) {
		bake->set_disabled(true);
		bake->set_tooltip_text(vformat(TTR("Lightmap baking is not supported on this GPU (%s)."), RenderingServer::get_singleton()->get_video_adapter_name()));
	}
#else
	// Disable lightmap baking if the module is disabled at compile-time.
	bake->set_disabled(true);
#if defined(ANDROID_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	bake->set_tooltip_text(vformat(TTR("Lightmaps cannot be baked on %s."), OS::get_singleton()->get_name()));
#else
	bake->set_tooltip_text(TTR("Lightmaps cannot be baked, as the `lightmapper_rd` module was disabled at compile-time."));
#endif
#endif // MODULE_LIGHTMAPPER_RD_ENABLED

	bake->hide();
	bake->connect(SceneStringName(pressed), Callable(this, "_bake"));
	add_control_to_container(CONTAINER_SPATIAL_EDITOR_MENU, bake);
	lightmap = nullptr;

	file_dialog = memnew(EditorFileDialog);
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->add_filter("*.lmbake", TTR("LightMap Bake"));
	file_dialog->set_title(TTR("Select lightmap bake file:"));
	file_dialog->connect("file_selected", callable_mp(this, &LightmapGIEditorPlugin::_bake_select_file));
	bake->add_child(file_dialog);
}
