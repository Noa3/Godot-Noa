/**************************************************************************/
/*  texture_upscale_batch.cpp                                             */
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

#include "texture_upscale_batch.h"

#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/resources/texture.h"

bool TextureUpscaleBatch::is_supported_file(const String &p_path) {
	const String extension = p_path.get_extension().to_lower();
	return extension == "png" || extension == "jpg" || extension == "jpeg" || extension == "webp" || extension == "bmp" || extension == "tga";
}

// name_x2.png, or name_x2_2.png and so on if that exists: nothing is ever overwritten.
String TextureUpscaleBatch::_free_output_path(const String &p_source, int p_scale) {
	const String base = p_source.get_basename() + "_x" + itos(p_scale);
	String path = base + ".png";
	for (int i = 2; FileAccess::exists(path); i++) {
		path = base + "_" + itos(i) + ".png";
	}
	return path;
}

void TextureUpscaleBatch::start(const PackedStringArray &p_paths) {
	ERR_FAIL_COND_MSG(running, "TextureUpscaleBatch: already running.");
	ERR_FAIL_COND_MSG(!is_inside_tree(), "TextureUpscaleBatch: add the node to the scene tree before calling start().");
	sources.clear();
	outputs.clear();
	errors.clear();
	for (const String &path : p_paths) {
		if (!is_supported_file(path)) {
			errors[path] = "Not a supported picture file (png, jpg, webp, bmp, tga).";
		} else {
			sources.push_back(path);
		}
	}
	if (sources.is_empty()) {
		call_deferred("_on_finished");
		running = true;
		return;
	}
	upscaler->set_kind(kind);
	upscaler->set_scale(scale);
	upscaler->set_method(method);
	upscaler->set_tileable(tileable);
	upscaler->set_restore_original_size(false);
	upscaler->set_compress(false); // The files are plain PNG.
	upscaler->set_use_cache(false);
	upscaler->set_load_source_files(true); // The picture file itself, not its lossy imported copy.
	running = true;
	upscaler->start(sources);
}

void TextureUpscaleBatch::cancel() {
	if (running && upscaler->is_running()) {
		upscaler->cancel();
	}
}

void TextureUpscaleBatch::_on_finished() {
	for (const String &path : sources) {
		Ref<Texture2D> texture = upscaler->get_result(path);
		if (texture.is_null()) {
			errors[path] = upscaler->get_error(path);
			continue;
		}
		Ref<Image> image = texture->get_image();
		if (image.is_null() || image->is_empty()) {
			errors[path] = "The result could not be read back.";
			continue;
		}
		image->clear_mipmaps();
		if (image->is_compressed() && image->decompress() != OK) {
			errors[path] = "The result could not be decompressed.";
			continue;
		}
		const String output = _free_output_path(path, scale);
		if (image->save_png(output) != OK) {
			errors[path] = "The file " + output + " could not be written.";
			continue;
		}
		outputs[path] = output;
	}
	running = false;
	emit_signal("finished");
}

float TextureUpscaleBatch::get_progress() const {
	return running ? upscaler->get_progress() : 1.0f;
}

String TextureUpscaleBatch::get_output_path(const String &p_path) const {
	const String *output = outputs.getptr(p_path);
	return output ? *output : String();
}

String TextureUpscaleBatch::get_error(const String &p_path) const {
	const String *error = errors.getptr(p_path);
	return error ? *error : String();
}

PackedStringArray TextureUpscaleBatch::get_saved_paths() const {
	PackedStringArray saved;
	for (const KeyValue<String, String> &entry : outputs) {
		saved.push_back(entry.value);
	}
	return saved;
}

void TextureUpscaleBatch::_bind_methods() {
	ClassDB::bind_static_method("TextureUpscaleBatch", D_METHOD("is_supported_file", "path"), &TextureUpscaleBatch::is_supported_file);
	ClassDB::bind_method(D_METHOD("set_scale", "scale"), &TextureUpscaleBatch::set_scale);
	ClassDB::bind_method(D_METHOD("get_scale"), &TextureUpscaleBatch::get_scale);
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &TextureUpscaleBatch::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &TextureUpscaleBatch::get_kind);
	ClassDB::bind_method(D_METHOD("set_method", "method"), &TextureUpscaleBatch::set_method);
	ClassDB::bind_method(D_METHOD("get_method"), &TextureUpscaleBatch::get_method);
	ClassDB::bind_method(D_METHOD("set_tileable", "enable"), &TextureUpscaleBatch::set_tileable);
	ClassDB::bind_method(D_METHOD("get_tileable"), &TextureUpscaleBatch::get_tileable);
	ClassDB::bind_method(D_METHOD("get_upscaler"), &TextureUpscaleBatch::get_upscaler);
	ClassDB::bind_method(D_METHOD("start", "paths"), &TextureUpscaleBatch::start);
	ClassDB::bind_method(D_METHOD("cancel"), &TextureUpscaleBatch::cancel);
	ClassDB::bind_method(D_METHOD("is_running"), &TextureUpscaleBatch::is_running);
	ClassDB::bind_method(D_METHOD("get_progress"), &TextureUpscaleBatch::get_progress);
	ClassDB::bind_method(D_METHOD("get_output_path", "path"), &TextureUpscaleBatch::get_output_path);
	ClassDB::bind_method(D_METHOD("get_error", "path"), &TextureUpscaleBatch::get_error);
	ClassDB::bind_method(D_METHOD("get_saved_paths"), &TextureUpscaleBatch::get_saved_paths);
	ClassDB::bind_method(D_METHOD("get_failed_count"), &TextureUpscaleBatch::get_failed_count);
	ClassDB::bind_method(D_METHOD("_on_finished"), &TextureUpscaleBatch::_on_finished);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "scale", PROPERTY_HINT_RANGE, "2,8,1"), "set_scale", "get_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Color,Data,Normal"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "method", PROPERTY_HINT_ENUM, "Filter,Filter + Sharpen,Filter + Sharpen + Grain"), "set_method", "get_method");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tileable"), "set_tileable", "get_tileable");

	ADD_SIGNAL(MethodInfo("finished"));
}

TextureUpscaleBatch::TextureUpscaleBatch() {
	upscaler = memnew(TextureUpscaler);
	add_child(upscaler, false, INTERNAL_MODE_FRONT);
	upscaler->connect("finished", callable_mp(this, &TextureUpscaleBatch::_on_finished));
}

#endif // TOOLS_ENABLED
