/**************************************************************************/
/*  texture_upscale_batch.h                                               */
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

#pragma once

#ifdef TOOLS_ENABLED

#include "core/templates/hash_map.h"
#include "scene/main/node.h"

#include "modules/texture_upscale/texture_upscaler.h"

// Editor only: enlarges picture files and saves the results as PNG files next to them (name_x2.png). It is the core of
// the "Upscale Textures" dialog and works without the dialog, for scripts and tests. Not part of exported games.
class TextureUpscaleBatch : public Node {
	GDCLASS(TextureUpscaleBatch, Node);

	TextureUpscaler *upscaler = nullptr;
	int scale = 2;
	TextureUpscaler::Kind kind = TextureUpscaler::KIND_COLOR;
	TextureUpscaler::Method method = TextureUpscaler::METHOD_FILTER_SHARPEN_GRAIN;
	bool tileable = false;
	bool running = false;

	PackedStringArray sources;
	HashMap<String, String> outputs;
	HashMap<String, String> errors;

	static String _free_output_path(const String &p_source, int p_scale);
	void _on_finished();

protected:
	static void _bind_methods();

public:
	static bool is_supported_file(const String &p_path);

	void set_scale(int p_scale) { scale = CLAMP(p_scale, 2, 8); }
	int get_scale() const { return scale; }
	void set_kind(TextureUpscaler::Kind p_kind) { kind = p_kind; }
	TextureUpscaler::Kind get_kind() const { return kind; }
	void set_method(TextureUpscaler::Method p_method) { method = p_method; }
	TextureUpscaler::Method get_method() const { return method; }
	void set_tileable(bool p_tileable) { tileable = p_tileable; }
	bool get_tileable() const { return tileable; }
	TextureUpscaler *get_upscaler() const { return upscaler; }

	void start(const PackedStringArray &p_paths);
	void cancel();
	bool is_running() const { return running; }
	float get_progress() const;
	String get_output_path(const String &p_path) const;
	String get_error(const String &p_path) const;
	PackedStringArray get_saved_paths() const;
	int get_failed_count() const { return errors.size(); }

	TextureUpscaleBatch();
};

#endif // TOOLS_ENABLED
