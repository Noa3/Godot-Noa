/**************************************************************************/
/*  boot_splash.h                                                         */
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

#include "core/io/image.h"
#include "core/math/color.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"
#include "servers/rendering/rendering_server_enums.h"

// Godot-Noa: the boot splash as one piece.
//
// Without options nothing changes: `Main::setup_boot_logo()` draws one still image and the
// game loads behind a frozen window. With an animation preset, a progress bar, a custom
// animation script or a fade-out set in `application/boot_splash/*`, the splash stays on
// screen and keeps moving while the autoloads and the main scene load on worker threads.
//
// Everything here runs on the main thread only. Other systems (start-up order, shader
// warm-up) can report progress with `set_progress()` and let the splash redraw with `pump()`.
class BootSplash {
public:
	enum Animation {
		ANIMATION_NONE,
		ANIMATION_FADE_IN,
		ANIMATION_PULSE,
		ANIMATION_REVEAL,
		ANIMATION_SHIMMER,
		ANIMATION_MAX,
	};

	struct Settings {
		Animation animation = ANIMATION_NONE;
		bool progress_bar = false;
		Color progress_bar_color = Color(1, 1, 1, 0.9);
		int fade_out_msec = 0;
		String custom_script;
		bool use_filter = true;
		RSE::SplashStretchMode stretch_mode = RSE::SPLASH_STRETCH_MODE_KEEP;
		Color bg_color;
		// The window is a normal opaque one. Animated frames are composed on the CPU and are always opaque.
		bool window_is_opaque = true;
	};

	// Where a baked copy of an SVG splash is stored by the exporter. Used when the SVG module is not in the build.
	static const char *get_baked_image_path();

	// Size of an SVG file's root element in pixels (width/height, else viewBox). Returns (0, 0) if unknown.
	static Size2 get_svg_size(const Vector<uint8_t> &p_svg);

	// Loads the splash image for `p_path` (.svg is rasterised for the real window size, anything else goes
	// through ImageLoader). `r_stretch_mode` may be changed: a rasterised SVG already has its final size.
	static Ref<Image> load_image(const String &p_path, const Size2i &p_window_size, RSE::SplashStretchMode &r_stretch_mode, bool p_filter);

	// Starts the splash session with the image that `Main::setup_boot_logo()` loaded. Returns true if the splash
	// is live (animated and/or kept up while loading); then the first picture was already drawn here.
	// `p_svg_path` is set when the image came from an SVG; `p_image_is_final` says it was rasterised for the current window size.
	static bool begin(const Settings &p_settings, const Ref<Image> &p_image, const String &p_svg_path, bool p_image_is_final);

	static bool is_live();

	// Redraws the splash. Cheap when nothing changed or when called again within one frame.
	static void pump(bool p_force = false);

	// Progress 0..1 shown by the bar. A negative value goes back to the loader's own progress.
	static void set_progress(float p_fraction);

	// Loads the given resources on worker threads, keeps the splash moving until they are ready and keeps the
	// loaded resources alive until `finish()`. Does nothing unless the splash is live.
	static void load_in_background(const Vector<String> &p_paths);

	// Ends the session: optional fade-out, then all memory of the splash is released.
	static void finish();
};
