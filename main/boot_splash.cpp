/**************************************************************************/
/*  boot_splash.cpp                                                       */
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

#include "boot_splash.h"

#include "core/io/file_access.h"
#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/io/xml_parser.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"
#include "servers/rendering/rendering_server_types.h"

namespace {

// Animation timings in seconds.
constexpr float FADE_IN_TIME = 0.6;
constexpr float REVEAL_TIME = 1.0;
constexpr float PULSE_PERIOD = 1.8;
constexpr float SHIMMER_PERIOD = 2.6;
constexpr float SHIMMER_START_DELAY = 0.4;
// One frame every ~16 ms at most, so the splash never competes with the loading threads for the main thread.
constexpr uint64_t MIN_FRAME_USEC = 14000;
// Largest edge of a rasterised SVG. Keeps a "Cover" splash on a huge window from eating memory.
constexpr int MAX_SVG_EDGE = 8192;

uint64_t first_load_usec = 0; // Time the first load_image() took, for `--verbose`.

struct State {
	BootSplash::Settings settings;
	String svg_path;
	Ref<Image> source; // Image as handed over by the caller (RGBA8).
	bool source_is_current = false; // `source` is an SVG raster for the current window size.
	Ref<Image> logo; // Logo at the size it is drawn with.
	Size2i window;
	Vector2i logo_pos; // In window pixels.
	Rect2i bar_rect; // In window pixels, empty if there is no bar.
	Rect2i canvas; // Part of the window the frames cover (centred, so it can be drawn unstretched).

	uint64_t start_usec = 0;
	uint64_t last_draw_usec = 0;
	uint64_t last_progress_usec = 0;
	float loader_progress = 0.0;
	float external_progress = -1.0;
	float shown_progress = 0.0;
	float drawn_progress = -1.0;
	float opacity = 1.0; // Fade-out multiplier.
	bool settled_drawn = false;

	// Developer-provided animation (a script with `_get_frame(elapsed, progress) -> Image`).
	bool custom_tried = false;
	Ref<RefCounted> custom;

	Vector<Ref<Resource>> keep_alive;

	// For `--verbose`: how smooth was the splash?
	uint32_t frames = 0;
	uint64_t last_pump_usec = 0;
	uint64_t longest_gap_usec = 0; // Longest time between two calls of pump(): how long the main thread was busy elsewhere.
	uint64_t loaded_usec = 0; // When the background loading was done.
} *state = nullptr;

float _smoothstep(float p_t) {
	p_t = CLAMP(p_t, 0.0f, 1.0f);
	return p_t * p_t * (3.0f - 2.0f * p_t);
}

Ref<Image> _to_rgba8(const Ref<Image> &p_image) {
	Ref<Image> img = p_image;
	if (img.is_null() || img->is_empty()) {
		return Ref<Image>();
	}
	if (img->is_compressed()) {
		img = img->duplicate();
		if (img->decompress() != OK) {
			return Ref<Image>();
		}
	} else if (img->get_format() != Image::FORMAT_RGBA8) {
		img = img->duplicate();
	} else {
		return img;
	}
	img->convert(Image::FORMAT_RGBA8);
	return img;
}

bool _is_continuous(BootSplash::Animation p_animation) {
	return p_animation == BootSplash::ANIMATION_PULSE || p_animation == BootSplash::ANIMATION_SHIMMER;
}

float _one_shot_duration(BootSplash::Animation p_animation) {
	switch (p_animation) {
		case BootSplash::ANIMATION_FADE_IN:
			return FADE_IN_TIME;
		case BootSplash::ANIMATION_REVEAL:
			return REVEAL_TIME;
		default:
			return 0.0;
	}
}

void _layout() {
	State &s = *state;
	s.window = DisplayServer::get_singleton()->window_get_size();
	if (s.window.x <= 0 || s.window.y <= 0) {
		return;
	}

	if (!s.svg_path.is_empty()) {
		RSE::SplashStretchMode mode = s.settings.stretch_mode;
		Ref<Image> img;
		if (s.source_is_current) {
			// The caller has just rasterised it for this window size.
			img = s.source;
			mode = RSE::SPLASH_STRETCH_MODE_DISABLED;
			s.source_is_current = false;
		} else {
			img = _to_rgba8(BootSplash::load_image(s.svg_path, s.window, mode, s.settings.use_filter));
		}
		if (img.is_valid()) {
			s.logo = img;
			// A rasterised SVG is already at its final size and centred, an image from the baked fallback is not.
			if (mode != RSE::SPLASH_STRETCH_MODE_DISABLED) {
				Rect2 rect = RenderingServerTypes::get_splash_stretched_screen_rect(img->get_size(), s.window, mode);
				Ref<Image> scaled = img->duplicate();
				scaled->resize(MAX(1, int(rect.size.x)), MAX(1, int(rect.size.y)), s.settings.use_filter ? Image::INTERPOLATE_LANCZOS : Image::INTERPOLATE_NEAREST);
				s.logo = scaled;
			}
			Rect2 rect = RenderingServerTypes::get_splash_stretched_screen_rect(s.logo->get_size(), s.window, RSE::SPLASH_STRETCH_MODE_DISABLED);
			s.logo_pos = Vector2i(rect.position);
		}
	} else if (s.source.is_valid()) {
		Rect2 rect = RenderingServerTypes::get_splash_stretched_screen_rect(s.source->get_size(), s.window, s.settings.stretch_mode);
		Vector2i size = Vector2i(MAX(1, int(rect.size.x)), MAX(1, int(rect.size.y)));
		if (size == Vector2i(s.source->get_size())) {
			s.logo = s.source;
		} else {
			size = size.min(Vector2i(MAX_SVG_EDGE, MAX_SVG_EDGE));
			Ref<Image> scaled = s.source->duplicate();
			scaled->resize(size.x, size.y, s.settings.use_filter ? Image::INTERPOLATE_LANCZOS : Image::INTERPOLATE_NEAREST);
			s.logo = scaled;
		}
		s.logo_pos = Vector2i(rect.position);
	}

	// Progress bar below the logo's centre line, in window space.
	s.bar_rect = Rect2i();
	if (s.settings.progress_bar) {
		int bar_w = CLAMP(int(s.window.x * 0.32), 160, 640);
		bar_w = MIN(bar_w, s.window.x);
		int bar_h = CLAMP(int(Math::round(s.window.y * 0.006)), 3, 8);
		bar_h = MIN(bar_h, s.window.y);
		int bar_y = CLAMP(int(s.window.y * 0.9), 0, s.window.y - bar_h);
		s.bar_rect = Rect2i((s.window.x - bar_w) / 2, bar_y, bar_w, bar_h);
	}

	// The frames cover the logo and the bar; the area is centred so it can be drawn unstretched.
	Rect2i covered = Rect2i(0, 0, 0, 0);
	bool have = false;
	if (s.logo.is_valid()) {
		covered = Rect2i(s.logo_pos, s.logo->get_size()).intersection(Rect2i(Vector2i(), s.window));
		have = covered.size.x > 0 && covered.size.y > 0;
	}
	if (s.bar_rect.size.x > 0) {
		covered = have ? covered.merge(s.bar_rect) : s.bar_rect;
		have = true;
	}
	if (!have) {
		s.canvas = Rect2i(Vector2i(), s.window);
		return;
	}
	int mx = MAX(0, MIN(covered.position.x, s.window.x - (covered.position.x + covered.size.x)));
	int my = MAX(0, MIN(covered.position.y, s.window.y - (covered.position.y + covered.size.y)));
	s.canvas = Rect2i(mx, my, MAX(1, s.window.x - 2 * mx), MAX(1, s.window.y - 2 * my));
}

inline int _blend(int p_dst, int p_src, int p_alpha) {
	// p_alpha is 0..255.
	return p_dst + (((p_src - p_dst) * p_alpha * 257) >> 16);
}

Ref<Image> _compose(float p_time, float p_progress) {
	const State &s = *state;
	const int cw = s.canvas.size.x;
	const int ch = s.canvas.size.y;

	Vector<uint8_t> buffer;
	buffer.resize(size_t(cw) * ch * 4);
	uint8_t *dst = buffer.ptrw();

	const uint8_t bg[3] = { uint8_t(CLAMP(int(Math::round(s.settings.bg_color.r * 255.0f)), 0, 255)),
		uint8_t(CLAMP(int(Math::round(s.settings.bg_color.g * 255.0f)), 0, 255)),
		uint8_t(CLAMP(int(Math::round(s.settings.bg_color.b * 255.0f)), 0, 255)) };
	{
		const uint32_t px = uint32_t(bg[0]) | (uint32_t(bg[1]) << 8) | (uint32_t(bg[2]) << 16) | (0xFFu << 24);
		uint32_t *p32 = reinterpret_cast<uint32_t *>(dst);
		const size_t count = size_t(cw) * ch;
		for (size_t i = 0; i < count; i++) {
			p32[i] = px;
		}
	}

	if (s.logo.is_valid()) {
		const BootSplash::Animation anim = s.settings.animation;
		const int lw = s.logo->get_width();
		const int lh = s.logo->get_height();

		// Whole-logo opacity.
		float opacity = s.opacity;
		if (anim == BootSplash::ANIMATION_FADE_IN) {
			opacity *= _smoothstep(p_time / FADE_IN_TIME);
		} else if (anim == BootSplash::ANIMATION_PULSE) {
			opacity *= 0.78f + 0.22f * Math::cos(p_time * Math::TAU / PULSE_PERIOD);
		}
		const int base_alpha = CLAMP(int(Math::round(opacity * 256.0f)), 0, 256);

		// Reveal: soft wipe from left to right, per column.
		Vector<int> column_alpha;
		if (anim == BootSplash::ANIMATION_REVEAL) {
			column_alpha.resize(lw);
			const float edge = 0.14f;
			const float wipe = _smoothstep(p_time / REVEAL_TIME) * (1.0f + edge);
			for (int x = 0; x < lw; x++) {
				float xn = float(x) / MAX(1, lw - 1);
				column_alpha.write[x] = CLAMP(int(Math::round(256.0f * CLAMP((wipe - xn) / edge, 0.0f, 1.0f))), 0, 256);
			}
		}

		// Shimmer: a soft diagonal band of light crossing the logo.
		const bool shimmer = anim == BootSplash::ANIMATION_SHIMMER;
		int band_pos = 0;
		int band_half = 1;
		int skew_div = 3;
		Vector<int> band_lut;
		if (shimmer) {
			band_half = MAX(8, lw / 9);
			const int span = lw + lh / skew_div + 2 * band_half;
			const float phase = p_time < SHIMMER_START_DELAY ? -1.0f : Math::fmod(p_time - SHIMMER_START_DELAY, SHIMMER_PERIOD) / SHIMMER_PERIOD;
			band_pos = phase < 0.0f ? -2 * band_half : int(phase * (1.0f + 0.0f) * span) - band_half;
			band_lut.resize(band_half + 1);
			for (int i = 0; i <= band_half; i++) {
				float k = 1.0f - float(i) / band_half;
				band_lut.write[i] = int(255.0f * 0.6f * k * k * (3.0f - 2.0f * k));
			}
		}

		const uint8_t *src = s.logo->ptr();
		const int logo_x = s.logo_pos.x - s.canvas.position.x;
		const int logo_y = s.logo_pos.y - s.canvas.position.y;
		const int y0 = MAX(0, -logo_y);
		const int y1 = MIN(lh, ch - logo_y);
		const int x0 = MAX(0, -logo_x);
		const int x1 = MIN(lw, cw - logo_x);

		if (base_alpha > 0) {
			for (int y = y0; y < y1; y++) {
				const uint8_t *srow = src + (size_t(y) * lw + x0) * 4;
				uint8_t *drow = dst + (size_t(y + logo_y) * cw + (x0 + logo_x)) * 4;
				for (int x = x0; x < x1; x++, srow += 4, drow += 4) {
					int a = srow[3];
					if (a == 0) {
						continue;
					}
					a = (a * base_alpha) >> 8;
					if (column_alpha.size() > 0) {
						a = (a * column_alpha[x]) >> 8;
					}
					if (a == 0) {
						continue;
					}
					int r = srow[0], g = srow[1], b = srow[2];
					if (shimmer) {
						int d = Math::abs(x + y / skew_div - band_pos - band_half);
						if (d < band_half) {
							int glow = band_lut[d];
							r += ((255 - r) * glow) >> 8;
							g += ((255 - g) * glow) >> 8;
							b += ((255 - b) * glow) >> 8;
						}
					}
					drow[0] = _blend(drow[0], r, a);
					drow[1] = _blend(drow[1], g, a);
					drow[2] = _blend(drow[2], b, a);
				}
			}
		}
	}

	if (s.bar_rect.size.x > 0) {
		const Rect2i bar = Rect2i(s.bar_rect.position - s.canvas.position, s.bar_rect.size);
		const int fill_w = CLAMP(int(Math::round(bar.size.x * CLAMP(p_progress, 0.0f, 1.0f))), 0, bar.size.x);
		const Color c = s.settings.progress_bar_color;
		const int bar_alpha = CLAMP(int(Math::round(c.a * s.opacity * 255.0f)), 0, 255);
		const int track_alpha = bar_alpha * 46 / 255; // 18 % of the bar colour as the track.
		const int cr = CLAMP(int(Math::round(c.r * 255.0f)), 0, 255);
		const int cg = CLAMP(int(Math::round(c.g * 255.0f)), 0, 255);
		const int cb = CLAMP(int(Math::round(c.b * 255.0f)), 0, 255);
		for (int y = MAX(0, bar.position.y); y < MIN(ch, bar.position.y + bar.size.y); y++) {
			uint8_t *row = dst + size_t(y) * cw * 4;
			for (int x = MAX(0, bar.position.x); x < MIN(cw, bar.position.x + bar.size.x); x++) {
				const int a = (x - bar.position.x) < fill_w ? bar_alpha : track_alpha;
				uint8_t *px = row + x * 4;
				px[0] = _blend(px[0], cr, a);
				px[1] = _blend(px[1], cg, a);
				px[2] = _blend(px[2], cb, a);
			}
		}
	}

	Ref<Image> out;
	out.instantiate();
	out->set_data(cw, ch, false, Image::FORMAT_RGBA8, buffer);
	return out;
}

void _present(const Ref<Image> &p_frame) {
	if (p_frame.is_null()) {
		return;
	}
	// The frame already has the exact size of the area it covers and is centred: draw it 1:1, no filtering.
	RenderingServer::get_singleton()->set_boot_image_with_stretch(p_frame, state->settings.bg_color, RSE::SPLASH_STRETCH_MODE_DISABLED, false);
}

Ref<RefCounted> _make_custom(const String &p_path) {
	if (p_path.is_empty()) {
		return Ref<RefCounted>();
	}
	Ref<Script> script = ResourceLoader::load(p_path);
	if (script.is_null()) {
		ERR_PRINT(vformat("Boot splash: could not load the animation script '%s'.", p_path));
		return Ref<RefCounted>();
	}
	if (!ClassDB::is_parent_class(script->get_instance_base_type(), "RefCounted")) {
		ERR_PRINT(vformat("Boot splash: the animation script '%s' must extend RefCounted.", p_path));
		return Ref<RefCounted>();
	}
	Ref<RefCounted> obj = Ref<RefCounted>(Object::cast_to<RefCounted>(ClassDB::instantiate(script->get_instance_base_type())));
	if (obj.is_null()) {
		return Ref<RefCounted>();
	}
	obj->set_script(script);
	return obj;
}

void _draw_frame(float p_time, float p_progress) {
	State &s = *state;
	s.frames++;
	if (!s.custom_tried) {
		// Scripts are only usable once the languages are initialised, which happens after the first picture.
		if (!s.settings.custom_script.is_empty() && ScriptServer::are_languages_initialized()) {
			s.custom_tried = true;
			s.custom = _make_custom(s.settings.custom_script);
		}
	}
	if (s.custom.is_valid()) {
		Variant frame = s.custom->call("_get_frame", p_time, p_progress);
		Ref<Image> img = frame;
		if (img.is_valid() && !img->is_empty()) {
			RenderingServer::get_singleton()->set_boot_image_with_stretch(img, s.settings.bg_color, s.settings.stretch_mode, s.settings.use_filter);
			return;
		}
	}
	_present(_compose(p_time, p_progress));
}

// Script-based `ResourceFormatLoader`s are not safe to call from several loading threads at once (a game with one
// crashed in testing when the main scene was loaded with sub-threads). Such projects load without sub-threads.
bool _has_script_resource_loaders() {
	LocalVector<StringName> classes;
	ScriptServer::get_global_class_list(classes);
	for (const StringName &name : classes) {
		if (ScriptServer::get_global_class_native_base(name) == StringName("ResourceFormatLoader")) {
			return true;
		}
	}
	return false;
}

float _current_target() {
	return state->external_progress >= 0.0f ? state->external_progress : state->loader_progress;
}

} // namespace

const char *BootSplash::get_baked_image_path() {
	return "res://.godot/boot_splash_baked.png";
}

Size2 BootSplash::get_svg_size(const Vector<uint8_t> &p_svg) {
	Ref<XMLParser> parser;
	parser.instantiate();
	if (parser->open_buffer(p_svg) != OK) {
		return Size2();
	}
	while (parser->read() == OK) {
		if (parser->get_node_type() != XMLParser::NODE_ELEMENT || parser->get_node_name() != "svg") {
			continue;
		}
		const String w = parser->get_named_attribute_value_safe("width");
		const String h = parser->get_named_attribute_value_safe("height");
		if (!w.is_empty() && !h.is_empty() && !w.contains_char('%') && !h.contains_char('%')) {
			Size2 size = Size2(w.to_float(), h.to_float());
			if (size.x > 0 && size.y > 0) {
				return size;
			}
		}
		const PackedStringArray box = parser->get_named_attribute_value_safe("viewBox").replace(",", " ").split_spaces();
		if (box.size() == 4) {
			Size2 size = Size2(box[2].to_float(), box[3].to_float());
			if (size.x > 0 && size.y > 0) {
				return size;
			}
		}
		break;
	}
	return Size2();
}

Ref<Image> BootSplash::load_image(const String &p_path, const Size2i &p_window_size, RSE::SplashStretchMode &r_stretch_mode, bool p_filter) {
	const uint64_t load_begin_usec = OS::get_singleton()->get_ticks_usec();
	Ref<Image> img;
	img.instantiate();

	if (p_path.get_extension().to_lower() != "svg") {
		if (ImageLoader::load_image(p_path, img) != OK) {
			return Ref<Image>();
		}
		return img;
	}

	float scale = 1.0;
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_path);
	const Size2 svg_size = bytes.is_empty() ? Size2() : get_svg_size(bytes);
	if (svg_size.x > 0 && svg_size.y > 0 && r_stretch_mode != RSE::SPLASH_STRETCH_MODE_DISABLED && p_window_size.x > 0 && p_window_size.y > 0) {
		const Rect2 rect = RenderingServerTypes::get_splash_stretched_screen_rect(svg_size, p_window_size, r_stretch_mode);
		scale = rect.size.x / svg_size.x;
	}
	if (svg_size.x > 0 && svg_size.y > 0) {
		scale = MIN(scale, float(MAX_SVG_EDGE) / MAX(svg_size.x, svg_size.y));
	}

	// Sharp at the real window size. Fails quietly if the SVG module is not in this build.
	if (ImageLoader::load_image(p_path, img, Ref<FileAccess>(), ImageFormatLoader::FLAG_NONE, scale) == OK && !img->is_empty()) {
		r_stretch_mode = RSE::SPLASH_STRETCH_MODE_DISABLED; // Already at the final size.
		if (!first_load_usec) {
			first_load_usec = OS::get_singleton()->get_ticks_usec() - load_begin_usec;
		}
		return img;
	}

	// Slim builds leave the SVG module out: use the picture that the exporter baked.
	img.instantiate();
	if (ImageLoader::load_image(get_baked_image_path(), img) == OK && !img->is_empty()) {
		return img;
	}
	return Ref<Image>();
}

bool BootSplash::begin(const Settings &p_settings, const Ref<Image> &p_image, const String &p_svg_path, bool p_image_is_final) {
	ERR_FAIL_COND_V(state != nullptr, false);
#ifdef WEB_ENABLED
	return false;
#else
	const bool wanted = p_settings.animation != ANIMATION_NONE || p_settings.progress_bar || !p_settings.custom_script.is_empty() || p_settings.fade_out_msec > 0;
	if (!wanted || !p_settings.window_is_opaque || p_image.is_null() || p_image->is_empty()) {
		print_verbose(vformat("Boot splash: not live (wanted %s, opaque window %s, image %s).", wanted, p_settings.window_is_opaque, p_image.is_valid() && !p_image->is_empty()));
		return false;
	}
	Ref<Image> source = _to_rgba8(p_image);
	if (source.is_null()) {
		return false;
	}

	state = memnew(State);
	state->settings = p_settings;
	state->svg_path = p_svg_path;
	state->source = source;
	state->source_is_current = !p_svg_path.is_empty() && p_image_is_final;
	state->start_usec = OS::get_singleton()->get_ticks_usec();
	_layout();
	if (state->window.x <= 0 || state->window.y <= 0 || state->logo.is_null()) {
		// Window not ready (minimised?) or nothing to draw: fall back to the plain still picture.
		print_verbose(vformat("Boot splash: not live (window %s, logo %s).", Size2(state->window), state->logo.is_valid()));
		memdelete(state);
		state = nullptr;
		return false;
	}
	// First picture: the animation's first state, so nothing jumps when it starts moving.
	_draw_frame(0.0f, 0.0f);
	state->last_draw_usec = OS::get_singleton()->get_ticks_usec();
	state->drawn_progress = 0.0f;
	return true;
#endif
}

bool BootSplash::is_live() {
	return state != nullptr;
}

void BootSplash::set_progress(float p_fraction) {
	if (!state) {
		return;
	}
	state->external_progress = p_fraction < 0.0f ? -1.0f : CLAMP(p_fraction, 0.0f, 1.0f);
}

void BootSplash::pump(bool p_force) {
	if (!state) {
		return;
	}
	State &s = *state;
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	if (s.last_pump_usec) {
		s.longest_gap_usec = MAX(s.longest_gap_usec, now - s.last_pump_usec);
	}
	s.last_pump_usec = now;
	if (!p_force && now - s.last_draw_usec < MIN_FRAME_USEC) {
		return;
	}

	const Size2i win = DisplayServer::get_singleton()->window_get_size();
	if (win.x <= 0 || win.y <= 0) {
		return; // Minimised.
	}
	bool relayout = win != s.window;
	if (relayout) {
		_layout();
	}

	// Ease the bar toward the real progress so it moves smoothly even when the loader reports in steps.
	const float dt = MIN(0.1f, (now - (s.last_progress_usec ? s.last_progress_usec : s.start_usec)) / 1000000.0f);
	s.last_progress_usec = now;
	const float target = _current_target();
	if (target > s.shown_progress) {
		s.shown_progress = MIN(target, s.shown_progress + (target - s.shown_progress) * (1.0f - Math::exp(-dt * 9.0f)) + dt * 0.02f);
	} else {
		s.shown_progress = target;
	}

	const float t = (now - s.start_usec) / 1000000.0f;
	const bool animating = _is_continuous(s.settings.animation) || t < _one_shot_duration(s.settings.animation) + 0.05f || !s.settings.custom_script.is_empty();
	const bool progress_changed = s.settings.progress_bar && Math::abs(s.shown_progress - s.drawn_progress) > 0.0005f;
	if (!p_force && !relayout && !animating && !progress_changed && s.settled_drawn) {
		return;
	}
	s.settled_drawn = !animating;

	_draw_frame(t, s.shown_progress);
	s.drawn_progress = s.shown_progress;
	s.last_draw_usec = OS::get_singleton()->get_ticks_usec();
}

void BootSplash::load_in_background(const Vector<String> &p_paths) {
#ifdef THREADS_ENABLED
	if (!state) {
		return;
	}
	// With sub-threads the loader reports real progress and loads a scene's dependencies in parallel.
	const bool sub_threads = !_has_script_resource_loaders();
	const uint64_t load_start_usec = OS::get_singleton()->get_ticks_usec();
	Vector<String> requested;
	for (const String &path : p_paths) {
		if (path.is_empty() || requested.has(path)) {
			continue;
		}
		if (ResourceLoader::load_threaded_request(path, "", sub_threads) == OK) {
			requested.push_back(path);
		}
	}
	if (requested.is_empty()) {
		return;
	}

	while (true) {
		float sum = 0.0;
		bool all_done = true;
		for (const String &path : requested) {
			float p = 0.0;
			const ResourceLoader::ThreadLoadStatus status = ResourceLoader::load_threaded_get_status(path, &p);
			if (status == ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
				all_done = false;
				sum += CLAMP(p, 0.0f, 1.0f);
			} else {
				sum += 1.0f;
			}
		}
		// Loading is most of the wait; instantiating the scenes and running their `_ready()` is the rest.
		float fraction = sum / requested.size();
		if (!sub_threads) {
			// Without sub-threads the loader reports no progress for a scene's dependencies: creep toward the end
			// (the bar never lies about being done; it jumps to the end when the loading is).
			const float elapsed = (OS::get_singleton()->get_ticks_usec() - load_start_usec) / 1000000.0f;
			fraction = MAX(fraction, 0.9f * (1.0f - Math::exp(-elapsed / 3.0f)));
		}
		state->loader_progress = 0.9f * fraction;
		pump();
		if (all_done) {
			break;
		}
#if defined(WINDOWS_ENABLED) || defined(MACOS_ENABLED)
		// Keeps the window responsive. On Linux this is left out on purpose (processing events before the main
		// loop exists is not safe on Wayland, and X11 windows do not need it).
		DisplayServer::get_singleton()->process_events();
#endif
		OS::get_singleton()->delay_usec(1000);
	}

	state->loaded_usec = OS::get_singleton()->get_ticks_usec();

	// Collect the results. Holding the references keeps them in the cache until the caller has used them.
	for (const String &path : requested) {
		Ref<Resource> res = ResourceLoader::load_threaded_get(path);
		if (res.is_valid()) {
			state->keep_alive.push_back(res);
		}
	}
#endif
}

void BootSplash::finish() {
	if (!state) {
		return;
	}
	State &s = *state;
	s.external_progress = 1.0f;
	s.loader_progress = 1.0f;
	s.shown_progress = 1.0f;

	if (s.settings.fade_out_msec > 0) {
		const uint64_t begin = OS::get_singleton()->get_ticks_usec();
		const uint64_t duration = uint64_t(s.settings.fade_out_msec) * 1000;
		while (true) {
			const uint64_t now = OS::get_singleton()->get_ticks_usec();
			const uint64_t elapsed = now - begin;
			if (elapsed >= duration) {
				break;
			}
			s.opacity = 1.0f - _smoothstep(float(elapsed) / float(duration));
			_draw_frame((now - s.start_usec) / 1000000.0f, 1.0f);
			s.last_draw_usec = OS::get_singleton()->get_ticks_usec();
#if defined(WINDOWS_ENABLED) || defined(MACOS_ENABLED)
			DisplayServer::get_singleton()->process_events();
#endif
			OS::get_singleton()->delay_usec(1000);
		}
		s.opacity = 0.0f;
		_draw_frame((OS::get_singleton()->get_ticks_usec() - s.start_usec) / 1000000.0f, 1.0f);
	}

	if (OS::get_singleton()->is_stdout_verbose()) {
		const uint64_t now = OS::get_singleton()->get_ticks_usec();
		print_line(vformat("Boot splash: %d frames in %.2f s (first picture at %.0f ms%s), longest time the splash could not be updated %.0f ms, background loading done %s.",
				s.frames, (now - s.start_usec) / 1000000.0, s.start_usec / 1000.0, first_load_usec ? vformat(", SVG rasterised in %.1f ms", first_load_usec / 1000.0) : String(), s.longest_gap_usec / 1000.0,
				s.loaded_usec ? vformat("%.2f s after the splash appeared", (s.loaded_usec - s.start_usec) / 1000000.0) : String("(nothing was loaded in the background)")));
	}

	memdelete(state);
	state = nullptr;
}
