/**************************************************************************/
/*  sprite_editor.cpp                                                     */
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

#include "sprite_editor.h"

#include "../sprite_sheet.h"
#include "../sprite_slice.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_toaster.h"
#include "scene/2d/physics/collision_polygon_2d.h"
#include "scene/2d/physics/static_body_2d.h"
#include "scene/2d/sprite_2d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/separator.h"
#include "scene/gui/spin_box.h"
#include "scene/resources/atlas_texture.h"

namespace {

String get_sheet_path(const String &p_texture_path) {
	return p_texture_path.get_basename() + ".sheet.tres";
}

Ref<SpriteSlice> copy_slice(const Ref<SpriteSlice> &p_slice) {
	Ref<SpriteSlice> copy;
	copy.instantiate();
	copy->set_slice_name(p_slice->get_slice_name());
	copy->set_rect(p_slice->get_rect());
	copy->set_pivot(p_slice->get_pivot());
	copy->set_border(p_slice->get_border());
	copy->set_outline(p_slice->get_outline());
	return copy;
}

} // namespace

// The picture with the slices on it: zoom and pan, drawing, and all mouse handling.
class SpriteEditorCanvas : public Control {
	GDCLASS(SpriteEditorCanvas, Control);

public:
	enum Mode {
		MODE_RECT, // Create, move and resize slices.
		MODE_DETAIL, // Move the pivot and the 9-slice borders.
	};

private:
	enum DragKind {
		DRAG_NONE,
		DRAG_PAN,
		DRAG_CREATE,
		DRAG_MOVE,
		DRAG_RESIZE,
		DRAG_PIVOT,
		DRAG_BORDER,
	};

	enum Edge {
		EDGE_LEFT = 1,
		EDGE_TOP = 2,
		EDGE_RIGHT = 4,
		EDGE_BOTTOM = 8,
	};

	static constexpr real_t HANDLE_REACH = 6.0;

	Ref<SpriteSheet> sheet;
	Ref<Texture2D> texture;
	Size2i tex_size;
	real_t zoom = 1.0;
	Vector2 origin;
	bool needs_fit = true;
	int selected = -1;
	Mode mode = MODE_RECT;

	DragKind drag = DRAG_NONE;
	Vector2 drag_start_screen;
	Vector2i drag_start_px;
	Rect2i drag_start_rect;
	Vector2 drag_start_origin;
	int drag_edges = 0;
	int drag_border = 0;
	Rect2i create_rect;
	bool edit_started = false; // "edit_begin" was sent for the current drag.

	// Tells the window to remember the state before the first change of a drag.
	void _begin_edit() {
		if (!edit_started) {
			edit_started = true;
			emit_signal(SNAME("edit_begin"));
		}
	}

	Vector2 _to_screen(const Vector2 &p_image) const { return origin + p_image * zoom; }
	Vector2 _to_image(const Vector2 &p_screen) const { return (p_screen - origin) / zoom; }
	Vector2i _to_pixel(const Vector2 &p_screen) const {
		const Vector2 image = _to_image(p_screen);
		return Vector2i(Math::floor(image.x), Math::floor(image.y));
	}

	Rect2 _screen_rect(const Rect2i &p_rect) const {
		return Rect2(_to_screen(Vector2(p_rect.position)), Vector2(p_rect.size) * zoom);
	}

	int _hit_edges(const Point2 &p_pos, const Rect2i &p_rect) const {
		const Rect2 rect = _screen_rect(p_rect);
		if (!rect.grow(HANDLE_REACH).has_point(p_pos)) {
			return 0;
		}
		const real_t dl = Math::abs(p_pos.x - rect.position.x);
		const real_t dr = Math::abs(p_pos.x - rect.get_end().x);
		const real_t dt = Math::abs(p_pos.y - rect.position.y);
		const real_t db = Math::abs(p_pos.y - rect.get_end().y);
		int edges = 0;
		if (dl <= HANDLE_REACH && dl <= dr) {
			edges |= EDGE_LEFT;
		} else if (dr <= HANDLE_REACH) {
			edges |= EDGE_RIGHT;
		}
		if (dt <= HANDLE_REACH && dt <= db) {
			edges |= EDGE_TOP;
		} else if (db <= HANDLE_REACH) {
			edges |= EDGE_BOTTOM;
		}
		return edges;
	}

	int _slice_at(const Vector2i &p_pixel) const {
		int best = -1;
		int64_t best_area = 0;
		if (sheet.is_null()) {
			return best;
		}
		for (int i = 0; i < sheet->get_slice_count(); i++) {
			const Rect2i rect = sheet->get_slice(i)->get_rect();
			if (!rect.has_point(p_pixel)) {
				continue;
			}
			const int64_t area = (int64_t)rect.size.x * rect.size.y;
			if (best == -1 || area < best_area) {
				best = i;
				best_area = area;
			}
		}
		return best;
	}

	Vector2 _pivot_screen(const Ref<SpriteSlice> &p_slice) const {
		const Rect2i rect = p_slice->get_rect();
		return _to_screen(Vector2(rect.position) + p_slice->get_pivot() * Vector2(rect.size));
	}

	// Which border line is under the mouse: 0 left, 1 top, 2 right, 3 bottom, -1 none.
	int _hit_border(const Point2 &p_pos, const Ref<SpriteSlice> &p_slice) const {
		const Rect2i rect = p_slice->get_rect();
		const Vector4i border = p_slice->get_border();
		const Rect2 sr = _screen_rect(rect);
		const real_t left = sr.position.x + border.x * zoom;
		const real_t top = sr.position.y + border.y * zoom;
		const real_t right = sr.get_end().x - border.z * zoom;
		const real_t bottom = sr.get_end().y - border.w * zoom;
		const bool in_x = p_pos.x >= sr.position.x - HANDLE_REACH && p_pos.x <= sr.get_end().x + HANDLE_REACH;
		const bool in_y = p_pos.y >= sr.position.y - HANDLE_REACH && p_pos.y <= sr.get_end().y + HANDLE_REACH;
		real_t best = HANDLE_REACH + 1;
		int index = -1;
		if (in_y && Math::abs(p_pos.x - left) < best) {
			best = Math::abs(p_pos.x - left);
			index = 0;
		}
		if (in_x && Math::abs(p_pos.y - top) < best) {
			best = Math::abs(p_pos.y - top);
			index = 1;
		}
		if (in_y && Math::abs(p_pos.x - right) < best) {
			best = Math::abs(p_pos.x - right);
			index = 2;
		}
		if (in_x && Math::abs(p_pos.y - bottom) < best) {
			best = Math::abs(p_pos.y - bottom);
			index = 3;
		}
		return index;
	}

	void _set_zoom_around(real_t p_zoom, const Point2 &p_anchor) {
		p_zoom = CLAMP(p_zoom, 0.05, 64.0);
		const Vector2 anchor_image = _to_image(p_anchor);
		zoom = p_zoom;
		origin = p_anchor - anchor_image * zoom;
		queue_redraw();
	}

	void _select(int p_index) {
		if (selected != p_index) {
			selected = p_index;
			emit_signal(SNAME("selection_changed"), selected);
		}
		queue_redraw();
	}

	void _edited() {
		emit_signal(SNAME("slice_edited"));
		queue_redraw();
	}

	void _update_drag(const Point2 &p_pos) {
		const Vector2 delta_screen = p_pos - drag_start_screen;
		const Vector2i delta = Vector2i(Math::round(delta_screen.x / zoom), Math::round(delta_screen.y / zoom));
		switch (drag) {
			case DRAG_PAN: {
				origin = drag_start_origin + delta_screen;
				queue_redraw();
			} break;
			case DRAG_CREATE: {
				const Vector2i now = _to_pixel(p_pos).clamp(Vector2i(), tex_size);
				const Vector2i a = drag_start_px.clamp(Vector2i(), tex_size);
				create_rect = Rect2i(a.min(now), (now - a).abs());
				queue_redraw();
			} break;
			case DRAG_MOVE: {
				ERR_FAIL_INDEX(selected, sheet->get_slice_count());
				if (delta == Vector2i()) {
					break;
				}
				_begin_edit();
				Rect2i rect = drag_start_rect;
				rect.position += delta;
				rect.position = rect.position.clamp(Vector2i(), (tex_size - rect.size).max(Vector2i()));
				sheet->get_slice(selected)->set_rect(rect);
				_edited();
			} break;
			case DRAG_RESIZE: {
				ERR_FAIL_INDEX(selected, sheet->get_slice_count());
				if (delta == Vector2i()) {
					break;
				}
				_begin_edit();
				int l = drag_start_rect.position.x;
				int t = drag_start_rect.position.y;
				int r = drag_start_rect.get_end().x;
				int b = drag_start_rect.get_end().y;
				if (drag_edges & EDGE_LEFT) {
					l = CLAMP(l + delta.x, 0, r - 1);
				}
				if (drag_edges & EDGE_RIGHT) {
					r = CLAMP(r + delta.x, l + 1, tex_size.x);
				}
				if (drag_edges & EDGE_TOP) {
					t = CLAMP(t + delta.y, 0, b - 1);
				}
				if (drag_edges & EDGE_BOTTOM) {
					b = CLAMP(b + delta.y, t + 1, tex_size.y);
				}
				sheet->get_slice(selected)->set_rect(Rect2i(l, t, r - l, b - t));
				_edited();
			} break;
			case DRAG_PIVOT: {
				ERR_FAIL_INDEX(selected, sheet->get_slice_count());
				if (delta_screen.length() < 1.0) {
					break;
				}
				_begin_edit();
				Ref<SpriteSlice> slice = sheet->get_slice(selected);
				const Rect2i rect = slice->get_rect();
				const Vector2 image = _to_image(p_pos);
				Vector2 pivot = (image - Vector2(rect.position)) / Vector2(rect.size).max(Vector2(1, 1));
				// Snap to the corners, edges and center when close, as pixel art usually wants.
				const real_t snap = 6.0 / (zoom * MAX(1, MAX(rect.size.x, rect.size.y)));
				for (int axis = 0; axis < 2; axis++) {
					const real_t stops[3] = { 0.0, 0.5, 1.0 };
					for (const real_t stop : stops) {
						if (Math::abs(pivot[axis] - stop) <= snap) {
							pivot[axis] = stop;
						}
					}
				}
				slice->set_pivot(pivot);
				_edited();
			} break;
			case DRAG_BORDER: {
				ERR_FAIL_INDEX(selected, sheet->get_slice_count());
				if (delta_screen.length() < 1.0) {
					break;
				}
				_begin_edit();
				Ref<SpriteSlice> slice = sheet->get_slice(selected);
				const Rect2i rect = slice->get_rect();
				const Vector2i pixel = _to_pixel(p_pos);
				Vector4i border = slice->get_border();
				switch (drag_border) {
					case 0:
						border.x = CLAMP(pixel.x - rect.position.x, 0, MAX(0, rect.size.x - border.z));
						break;
					case 1:
						border.y = CLAMP(pixel.y - rect.position.y, 0, MAX(0, rect.size.y - border.w));
						break;
					case 2:
						border.z = CLAMP(rect.get_end().x - pixel.x, 0, MAX(0, rect.size.x - border.x));
						break;
					default:
						border.w = CLAMP(rect.get_end().y - pixel.y, 0, MAX(0, rect.size.y - border.y));
						break;
				}
				slice->set_border(border);
				_edited();
			} break;
			default:
				break;
		}
	}

	void _finish_drag() {
		if (drag == DRAG_CREATE && create_rect.size.x >= 2 && create_rect.size.y >= 2 && sheet.is_valid()) {
			int n = sheet->get_slice_count();
			String name;
			do {
				name = "sprite_" + itos(n++);
			} while (sheet->find_slice(name).is_valid());
			emit_signal(SNAME("edit_begin"));
			Ref<SpriteSlice> slice;
			slice.instantiate();
			slice->set_slice_name(name);
			slice->set_rect(create_rect);
			sheet->add_slice(slice);
			emit_signal(SNAME("slices_changed"));
			_select(sheet->get_slice_count() - 1);
		}
		drag = DRAG_NONE;
		edit_started = false;
		create_rect = Rect2i();
		queue_redraw();
	}

protected:
	static void _bind_methods() {
		ADD_SIGNAL(MethodInfo("selection_changed", PropertyInfo(Variant::INT, "index")));
		ADD_SIGNAL(MethodInfo("slice_edited"));
		ADD_SIGNAL(MethodInfo("edit_begin"));
		ADD_SIGNAL(MethodInfo("undo_requested"));
		ADD_SIGNAL(MethodInfo("redo_requested"));
		ADD_SIGNAL(MethodInfo("slices_changed"));
	}

	void _notification(int p_what) {
		switch (p_what) {
			case NOTIFICATION_RESIZED: {
				needs_fit = needs_fit || tex_size == Size2i();
			} break;
			case NOTIFICATION_DRAW: {
				draw_rect(Rect2(Point2(), get_size()), Color(0.11, 0.11, 0.12));
				if (texture.is_null()) {
					return;
				}
				if (needs_fit && get_size().x > 1 && get_size().y > 1) {
					fit();
					needs_fit = false;
				}
				const Rect2 image_rect(origin, Vector2(tex_size) * zoom);
				draw_texture_rect(get_editor_theme_icon(SNAME("Checkerboard")), image_rect, true);
				draw_texture_rect(texture, image_rect, false);
				draw_rect(image_rect.grow(1), Color(1, 1, 1, 0.25), false);

				if (sheet.is_null()) {
					return;
				}
				const Color normal_color(0.25, 0.75, 1.0, 0.95);
				const Color selected_color(1.0, 0.8, 0.2, 1.0);
				for (int i = 0; i < sheet->get_slice_count(); i++) {
					const Rect2 sr = _screen_rect(sheet->get_slice(i)->get_rect());
					draw_rect(sr, Color(0, 0, 0, 0.6), false, 3.0);
					draw_rect(sr, i == selected ? selected_color : normal_color, false, 1.0);
				}
				if (drag == DRAG_CREATE) {
					draw_rect(_screen_rect(create_rect), Color(1, 1, 1, 0.9), false, 1.0);
				}

				if (selected >= 0 && selected < sheet->get_slice_count()) {
					Ref<SpriteSlice> slice = sheet->get_slice(selected);
					const Rect2 sr = _screen_rect(slice->get_rect());
					if (mode == MODE_RECT) {
						const Vector2 corners[8] = {
							sr.position, Vector2(sr.position.x + sr.size.x * 0.5, sr.position.y), Vector2(sr.get_end().x, sr.position.y),
							Vector2(sr.position.x, sr.position.y + sr.size.y * 0.5), Vector2(sr.get_end().x, sr.position.y + sr.size.y * 0.5),
							Vector2(sr.position.x, sr.get_end().y), Vector2(sr.position.x + sr.size.x * 0.5, sr.get_end().y), sr.get_end()
						};
						for (const Vector2 &c : corners) {
							draw_rect(Rect2(c - Vector2(3, 3), Vector2(6, 6)), Color(0, 0, 0, 0.8));
							draw_rect(Rect2(c - Vector2(2, 2), Vector2(4, 4)), selected_color);
						}
					} else {
						const Vector4i border = slice->get_border();
						const Color border_color(0.3, 1.0, 0.4, 1.0);
						const real_t left = sr.position.x + border.x * zoom;
						const real_t top = sr.position.y + border.y * zoom;
						const real_t right = sr.get_end().x - border.z * zoom;
						const real_t bottom = sr.get_end().y - border.w * zoom;
						draw_line(Vector2(left, sr.position.y), Vector2(left, sr.get_end().y), border_color, 1.0);
						draw_line(Vector2(right, sr.position.y), Vector2(right, sr.get_end().y), border_color, 1.0);
						draw_line(Vector2(sr.position.x, top), Vector2(sr.get_end().x, top), border_color, 1.0);
						draw_line(Vector2(sr.position.x, bottom), Vector2(sr.get_end().x, bottom), border_color, 1.0);

						const Vector2 pivot = _pivot_screen(slice);
						draw_circle(pivot, 6, Color(0, 0, 0, 0.8));
						draw_circle(pivot, 4.5, Color(1, 0.3, 0.3));
						draw_line(pivot - Vector2(9, 0), pivot + Vector2(9, 0), Color(1, 0.3, 0.3), 1.0);
						draw_line(pivot - Vector2(0, 9), pivot + Vector2(0, 9), Color(1, 0.3, 0.3), 1.0);

						const PackedVector2Array outline = slice->get_outline();
						if (outline.size() > 1) {
							const Vector2 base = Vector2(slice->get_rect().position);
							PackedVector2Array points;
							for (const Vector2 &p : outline) {
								points.push_back(_to_screen(base + p));
							}
							points.push_back(points[0]);
							draw_polyline(points, Color(0.9, 0.4, 1.0), 1.0);
						}
					}
				}
			} break;
		}
	}

public:
	void set_data(const Ref<SpriteSheet> &p_sheet, const Ref<Texture2D> &p_texture) {
		sheet = p_sheet;
		texture = p_texture;
		tex_size = texture.is_valid() ? Size2i(texture->get_width(), texture->get_height()) : Size2i();
		selected = -1;
		needs_fit = true;
		queue_redraw();
	}

	void set_mode(Mode p_mode) {
		mode = p_mode;
		queue_redraw();
	}

	int get_selected() const { return selected; }
	void select(int p_index) { _select(p_index); }
	real_t get_zoom() const { return zoom; }

	void fit() {
		if (tex_size.x <= 0 || tex_size.y <= 0) {
			return;
		}
		const Size2 available = get_size() - Size2(24, 24);
		zoom = CLAMP(MIN(available.x / tex_size.x, available.y / tex_size.y), 0.05, 64.0);
		// Whole numbers keep pixel art crisp when zooming in.
		if (zoom > 1.0) {
			zoom = Math::floor(zoom);
		}
		origin = (get_size() - Vector2(tex_size) * zoom) * 0.5;
		queue_redraw();
	}

	virtual CursorShape get_cursor_shape(const Point2 &p_pos = Point2i()) const override {
		if (sheet.is_null() || selected < 0 || selected >= sheet->get_slice_count()) {
			return CURSOR_ARROW;
		}
		Ref<SpriteSlice> slice = sheet->get_slice(selected);
		if (mode == MODE_RECT) {
			const int edges = _hit_edges(p_pos, slice->get_rect());
			if (edges == (EDGE_LEFT | EDGE_TOP) || edges == (EDGE_RIGHT | EDGE_BOTTOM)) {
				return CURSOR_FDIAGSIZE;
			}
			if (edges == (EDGE_RIGHT | EDGE_TOP) || edges == (EDGE_LEFT | EDGE_BOTTOM)) {
				return CURSOR_BDIAGSIZE;
			}
			if (edges & (EDGE_LEFT | EDGE_RIGHT)) {
				return CURSOR_HSIZE;
			}
			if (edges & (EDGE_TOP | EDGE_BOTTOM)) {
				return CURSOR_VSIZE;
			}
		} else {
			if (_pivot_screen(slice).distance_to(p_pos) <= 8.0) {
				return CURSOR_MOVE;
			}
			const int border = _hit_border(p_pos, slice);
			if (border == 0 || border == 2) {
				return CURSOR_HSIZE;
			}
			if (border == 1 || border == 3) {
				return CURSOR_VSIZE;
			}
		}
		return CURSOR_ARROW;
	}

	virtual void gui_input(const Ref<InputEvent> &p_event) override {
		if (texture.is_null() || sheet.is_null()) {
			return;
		}
		Ref<InputEventMouseButton> mb = p_event;
		if (mb.is_valid()) {
			const Point2 pos = mb->get_position();
			if (mb->is_pressed() && (mb->get_button_index() == MouseButton::WHEEL_UP || mb->get_button_index() == MouseButton::WHEEL_DOWN)) {
				const real_t factor = 1.15 * MAX(1.0, mb->get_factor());
				_set_zoom_around(mb->get_button_index() == MouseButton::WHEEL_UP ? zoom * factor : zoom / factor, pos);
				accept_event();
				return;
			}
			if (mb->get_button_index() == MouseButton::MIDDLE || mb->get_button_index() == MouseButton::RIGHT) {
				if (mb->is_pressed()) {
					drag = DRAG_PAN;
					drag_start_screen = pos;
					drag_start_origin = origin;
				} else if (drag == DRAG_PAN) {
					drag = DRAG_NONE;
				}
				accept_event();
				return;
			}
			if (mb->get_button_index() == MouseButton::LEFT) {
				if (!mb->is_pressed()) {
					if (drag != DRAG_NONE) {
						_finish_drag();
						accept_event();
					}
					return;
				}
				grab_focus();
				edit_started = false;
				drag_start_screen = pos;
				drag_start_px = _to_pixel(pos);

				if (mode == MODE_RECT) {
					if (selected >= 0 && selected < sheet->get_slice_count()) {
						const int edges = _hit_edges(pos, sheet->get_slice(selected)->get_rect());
						if (edges != 0) {
							drag = DRAG_RESIZE;
							drag_edges = edges;
							drag_start_rect = sheet->get_slice(selected)->get_rect();
							accept_event();
							return;
						}
					}
					const int hit = _slice_at(drag_start_px);
					if (hit >= 0) {
						_select(hit);
						drag = DRAG_MOVE;
						drag_start_rect = sheet->get_slice(hit)->get_rect();
					} else {
						_select(-1);
						drag = DRAG_CREATE;
						create_rect = Rect2i();
					}
				} else {
					if (selected >= 0 && selected < sheet->get_slice_count()) {
						Ref<SpriteSlice> slice = sheet->get_slice(selected);
						if (_pivot_screen(slice).distance_to(pos) <= 8.0) {
							drag = DRAG_PIVOT;
							accept_event();
							return;
						}
						const int border = _hit_border(pos, slice);
						if (border >= 0) {
							drag = DRAG_BORDER;
							drag_border = border;
							accept_event();
							return;
						}
					}
					_select(_slice_at(drag_start_px));
				}
				accept_event();
			}
			return;
		}

		Ref<InputEventMouseMotion> mm = p_event;
		if (mm.is_valid()) {
			if (drag != DRAG_NONE) {
				_update_drag(mm->get_position());
				accept_event();
			}
			return;
		}

		Ref<InputEventKey> k = p_event;
		if (k.is_valid() && k->is_pressed() && k->is_command_or_control_pressed() && !k->is_echo()) {
			if (k->get_keycode() == Key::Z) {
				emit_signal(k->is_shift_pressed() ? SNAME("redo_requested") : SNAME("undo_requested"));
				accept_event();
				return;
			}
			if (k->get_keycode() == Key::Y) {
				emit_signal(SNAME("redo_requested"));
				accept_event();
				return;
			}
		}
		if (k.is_valid() && k->is_pressed() && k->get_keycode() == Key::KEY_DELETE && selected >= 0 && selected < sheet->get_slice_count()) {
			emit_signal(SNAME("edit_begin"));
			sheet->remove_slice(selected);
			selected = -1;
			emit_signal(SNAME("slices_changed"));
			emit_signal(SNAME("selection_changed"), -1);
			queue_redraw();
			accept_event();
		}
	}

	SpriteEditorCanvas() {
		set_clip_contents(true);
		set_focus_mode(FOCUS_CLICK);
		set_texture_filter(TEXTURE_FILTER_NEAREST);
		set_custom_minimum_size(Size2(320, 240));
		set_h_size_flags(Control::SIZE_EXPAND_FILL);
		set_v_size_flags(Control::SIZE_EXPAND_FILL);
	}
};

// The window itself: toolbar, slice list, canvas and the properties of the selected slice.
class SpriteEditorWindow : public ConfirmationDialog {
	GDCLASS(SpriteEditorWindow, ConfirmationDialog);

	String texture_path;
	String sheet_path;
	Ref<Texture2D> texture;
	Ref<SpriteSheet> existing; // The sheet file as it is on disk, if there is one.
	Ref<SpriteSheet> working; // What is edited; only written on Apply.

	SpriteEditorCanvas *canvas = nullptr;
	ItemList *list = nullptr;
	Button *rect_mode_button = nullptr;
	Button *detail_mode_button = nullptr;

	LineEdit *name_edit = nullptr;
	SpinBox *pos_x = nullptr;
	SpinBox *pos_y = nullptr;
	SpinBox *size_x = nullptr;
	SpinBox *size_y = nullptr;
	OptionButton *pivot_preset = nullptr;
	SpinBox *pivot_x = nullptr;
	SpinBox *pivot_y = nullptr;
	SpinBox *border_l = nullptr;
	SpinBox *border_t = nullptr;
	SpinBox *border_r = nullptr;
	SpinBox *border_b = nullptr;
	SpinBox *outline_alpha = nullptr;
	SpinBox *outline_detail = nullptr;
	Button *outline_button = nullptr;
	Button *outline_all_button = nullptr;
	Button *remove_button = nullptr;
	Button *add_sprite_button = nullptr;
	CheckBox *add_collision = nullptr;
	Vector<Control *> panel_controls;
	bool updating_panel = false;

	// Undo: whole-sheet snapshots. Sprite sheets are small, so this is simple and robust.
	struct SliceState {
		String name;
		Rect2i rect;
		Vector2 pivot;
		Vector4i border;
		PackedVector2Array outline;
	};
	struct Snapshot {
		Vector<SliceState> slices;
		int selected = -1;
	};
	Vector<Snapshot> undo_stack;
	Vector<Snapshot> redo_stack;
	int last_edit_group = -1;
	uint64_t last_edit_time = 0;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;

	Snapshot _capture() const {
		Snapshot snapshot;
		for (int i = 0; i < working->get_slice_count(); i++) {
			Ref<SpriteSlice> slice = working->get_slice(i);
			SliceState state;
			state.name = slice->get_slice_name();
			state.rect = slice->get_rect();
			state.pivot = slice->get_pivot();
			state.border = slice->get_border();
			state.outline = slice->get_outline();
			snapshot.slices.push_back(state);
		}
		snapshot.selected = canvas->get_selected();
		return snapshot;
	}

	void _restore(const Snapshot &p_snapshot) {
		working->clear_slices();
		for (const SliceState &state : p_snapshot.slices) {
			Ref<SpriteSlice> slice;
			slice.instantiate();
			slice->set_slice_name(state.name);
			slice->set_rect(state.rect);
			slice->set_pivot(state.pivot);
			slice->set_border(state.border);
			slice->set_outline(state.outline);
			working->add_slice(slice);
		}
		canvas->select(p_snapshot.selected < working->get_slice_count() ? p_snapshot.selected : -1);
		_refresh_list();
		_refresh_panel();
		canvas->queue_redraw();
	}

	void _update_undo_buttons() {
		undo_button->set_disabled(undo_stack.is_empty());
		redo_button->set_disabled(redo_stack.is_empty());
	}

	// Remembers the state before a change. Changes of the same kind that follow each other
	// quickly (typing in a number field) count as one step.
	void _push_undo(int p_group = -1) {
		const uint64_t now = OS::get_singleton()->get_ticks_msec();
		if (p_group >= 0 && p_group == last_edit_group && now - last_edit_time < 800 && !undo_stack.is_empty()) {
			last_edit_time = now;
			return;
		}
		last_edit_group = p_group;
		last_edit_time = now;
		undo_stack.push_back(_capture());
		if (undo_stack.size() > 200) {
			undo_stack.remove_at(0);
		}
		redo_stack.clear();
		_update_undo_buttons();
	}

	void _undo() {
		if (undo_stack.is_empty()) {
			return;
		}
		redo_stack.push_back(_capture());
		const Snapshot snapshot = undo_stack[undo_stack.size() - 1];
		undo_stack.resize(undo_stack.size() - 1);
		last_edit_group = -1;
		_restore(snapshot);
		_update_undo_buttons();
	}

	void _redo() {
		if (redo_stack.is_empty()) {
			return;
		}
		undo_stack.push_back(_capture());
		const Snapshot snapshot = redo_stack[redo_stack.size() - 1];
		redo_stack.resize(redo_stack.size() - 1);
		last_edit_group = -1;
		_restore(snapshot);
		_update_undo_buttons();
	}

	void _on_edit_begin() {
		_push_undo();
	}

	ConfirmationDialog *grid_dialog = nullptr;
	SpinBox *grid_cell_x = nullptr;
	SpinBox *grid_cell_y = nullptr;
	SpinBox *grid_offset_x = nullptr;
	SpinBox *grid_offset_y = nullptr;
	SpinBox *grid_padding_x = nullptr;
	SpinBox *grid_padding_y = nullptr;
	CheckBox *grid_skip_empty = nullptr;
	LineEdit *grid_prefix = nullptr;
	CheckBox *grid_replace = nullptr;

	ConfirmationDialog *auto_dialog = nullptr;
	SpinBox *auto_alpha = nullptr;
	SpinBox *auto_min_size = nullptr;
	SpinBox *auto_merge = nullptr;
	LineEdit *auto_prefix = nullptr;
	CheckBox *auto_replace = nullptr;

	static SpinBox *_make_spin(double p_min, double p_max, double p_step, double p_value = 0) {
		SpinBox *spin = memnew(SpinBox);
		spin->set_min(p_min);
		spin->set_max(p_max);
		spin->set_step(p_step);
		spin->set_value(p_value);
		spin->set_allow_greater(false);
		spin->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		return spin;
	}

	static void _add_row(GridContainer *p_grid, const String &p_label, Control *p_a, Control *p_b = nullptr) {
		Label *label = memnew(Label);
		label->set_text(p_label);
		p_grid->add_child(label);
		if (p_b) {
			HBoxContainer *box = memnew(HBoxContainer);
			box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			box->add_child(p_a);
			box->add_child(p_b);
			p_grid->add_child(box);
		} else {
			p_grid->add_child(p_a);
		}
	}

	Ref<SpriteSlice> _selected_slice() const {
		const int index = canvas->get_selected();
		if (working.is_valid() && index >= 0 && index < working->get_slice_count()) {
			return working->get_slice(index);
		}
		return Ref<SpriteSlice>();
	}

	void _refresh_list() {
		const int keep = canvas->get_selected();
		list->clear();
		for (int i = 0; i < working->get_slice_count(); i++) {
			list->add_item(working->get_slice(i)->get_slice_name());
		}
		if (keep >= 0 && keep < list->get_item_count()) {
			list->select(keep);
		}
	}

	void _refresh_panel() {
		updating_panel = true;
		Ref<SpriteSlice> slice = _selected_slice();
		for (Control *control : panel_controls) {
			BaseButton *button = Object::cast_to<BaseButton>(control);
			LineEdit *line = Object::cast_to<LineEdit>(control);
			SpinBox *spin = Object::cast_to<SpinBox>(control);
			OptionButton *option = Object::cast_to<OptionButton>(control);
			if (button) {
				button->set_disabled(slice.is_null());
			} else if (line) {
				line->set_editable(slice.is_valid());
			} else if (spin) {
				spin->set_editable(slice.is_valid());
			} else if (option) {
				option->set_disabled(slice.is_null());
			}
		}
		if (slice.is_valid()) {
			const Rect2i rect = slice->get_rect();
			const Vector2 pivot = slice->get_pivot();
			const Vector4i border = slice->get_border();
			name_edit->set_text(slice->get_slice_name());
			pos_x->set_value_no_signal(rect.position.x);
			pos_y->set_value_no_signal(rect.position.y);
			size_x->set_value_no_signal(rect.size.x);
			size_y->set_value_no_signal(rect.size.y);
			pivot_x->set_value_no_signal(pivot.x);
			pivot_y->set_value_no_signal(pivot.y);
			border_l->set_value_no_signal(border.x);
			border_t->set_value_no_signal(border.y);
			border_r->set_value_no_signal(border.z);
			border_b->set_value_no_signal(border.w);
			pivot_preset->select(_preset_for(pivot));
			if (canvas->get_selected() < list->get_item_count()) {
				list->select(canvas->get_selected());
			}
		} else {
			name_edit->set_text(String());
			list->deselect_all();
		}
		add_sprite_button->set_disabled(slice.is_null() || EditorInterface::get_singleton()->get_edited_scene_root() == nullptr);
		updating_panel = false;
	}

	// Pivot presets: row-major 3x3 (top left first), then "Custom".
	static int _preset_for(const Vector2 &p_pivot) {
		for (int y = 0; y < 3; y++) {
			for (int x = 0; x < 3; x++) {
				if (p_pivot.is_equal_approx(Vector2(x * 0.5, y * 0.5))) {
					return y * 3 + x;
				}
			}
		}
		return 9;
	}

	void _on_selection_changed(int p_index) {
		_refresh_panel();
	}

	void _on_slice_edited() {
		_refresh_panel();
	}

	void _on_slices_changed() {
		_refresh_list();
		_refresh_panel();
	}

	void _on_list_selected(int p_index) {
		canvas->select(p_index);
	}

	void _on_name_submitted(const String &p_text) {
		Ref<SpriteSlice> slice = _selected_slice();
		if (updating_panel || slice.is_null()) {
			return;
		}
		const String name = p_text.strip_edges();
		Ref<SpriteSlice> other = working->find_slice(name);
		if (name.is_empty() || (other.is_valid() && other != slice)) {
			EditorToaster::get_singleton()->popup_str(TTR("A slice needs a name that no other slice has."), EditorToaster::SEVERITY_WARNING);
			name_edit->set_text(slice->get_slice_name());
			return;
		}
		_push_undo();
		slice->set_slice_name(name);
		_refresh_list();
	}

	void _on_name_focus_exited() {
		_on_name_submitted(name_edit->get_text());
	}

	void _on_rect_changed() {
		Ref<SpriteSlice> slice = _selected_slice();
		if (updating_panel || slice.is_null()) {
			return;
		}
		const Size2i tex_size(texture->get_width(), texture->get_height());
		Rect2i rect(Vector2i(pos_x->get_value(), pos_y->get_value()), Vector2i(size_x->get_value(), size_y->get_value()));
		rect.size = rect.size.max(Vector2i(1, 1)).min(tex_size);
		rect.position = rect.position.clamp(Vector2i(), tex_size - rect.size);
		_push_undo(1);
		slice->set_rect(rect);
		canvas->queue_redraw();
		_refresh_panel();
	}

	void _on_pivot_changed() {
		Ref<SpriteSlice> slice = _selected_slice();
		if (updating_panel || slice.is_null()) {
			return;
		}
		_push_undo(2);
		slice->set_pivot(Vector2(pivot_x->get_value(), pivot_y->get_value()));
		canvas->queue_redraw();
		_refresh_panel();
	}

	void _on_pivot_preset(int p_index) {
		Ref<SpriteSlice> slice = _selected_slice();
		if (updating_panel || slice.is_null() || p_index >= 9) {
			return;
		}
		_push_undo();
		slice->set_pivot(Vector2((p_index % 3) * 0.5, (p_index / 3) * 0.5));
		canvas->queue_redraw();
		_refresh_panel();
	}

	void _on_border_changed() {
		Ref<SpriteSlice> slice = _selected_slice();
		if (updating_panel || slice.is_null()) {
			return;
		}
		const Rect2i rect = slice->get_rect();
		Vector4i border(border_l->get_value(), border_t->get_value(), border_r->get_value(), border_b->get_value());
		border.x = MIN(border.x, rect.size.x);
		border.z = MIN(border.z, rect.size.x - border.x);
		border.y = MIN(border.y, rect.size.y);
		border.w = MIN(border.w, rect.size.y - border.y);
		_push_undo(3);
		slice->set_border(border);
		canvas->queue_redraw();
		_refresh_panel();
	}

	void _on_generate_outline(bool p_all) {
		_push_undo();
		if (p_all) {
			for (int i = 0; i < working->get_slice_count(); i++) {
				working->generate_outline(i, outline_alpha->get_value(), outline_detail->get_value());
			}
		} else if (canvas->get_selected() >= 0) {
			working->generate_outline(canvas->get_selected(), outline_alpha->get_value(), outline_detail->get_value());
		}
		canvas->queue_redraw();
	}

	void _on_remove_slice() {
		const int index = canvas->get_selected();
		if (index < 0 || index >= working->get_slice_count()) {
			return;
		}
		_push_undo();
		working->remove_slice(index);
		canvas->select(-1);
		_on_slices_changed();
	}

	void _on_mode(int p_mode) {
		canvas->set_mode(SpriteEditorCanvas::Mode(p_mode));
		rect_mode_button->set_pressed_no_signal(p_mode == SpriteEditorCanvas::MODE_RECT);
		detail_mode_button->set_pressed_no_signal(p_mode == SpriteEditorCanvas::MODE_DETAIL);
	}

	void _on_grid_confirmed() {
		_push_undo();
		const int count = working->slice_grid(Vector2i(grid_cell_x->get_value(), grid_cell_y->get_value()), Vector2i(grid_offset_x->get_value(), grid_offset_y->get_value()), Vector2i(grid_padding_x->get_value(), grid_padding_y->get_value()), grid_skip_empty->is_pressed(), grid_prefix->get_text(), grid_replace->is_pressed());
		canvas->select(-1);
		_on_slices_changed();
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Cut %d slices by grid."), count));
	}

	void _on_auto_confirmed() {
		_push_undo();
		const int count = working->slice_automatic(auto_alpha->get_value(), auto_min_size->get_value(), auto_merge->get_value(), auto_prefix->get_text(), auto_replace->is_pressed());
		canvas->select(-1);
		_on_slices_changed();
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Found %d slices."), count));
	}

	void _on_clear() {
		_push_undo();
		working->clear_slices();
		canvas->select(-1);
		_on_slices_changed();
	}

	// Puts the selected slice into the open scene as a ready sprite (pivot as origin),
	// optionally inside a StaticBody2D with the outline as its collision.
	void _on_add_sprite() {
		Ref<SpriteSlice> slice = _selected_slice();
		Node *root = EditorInterface::get_singleton()->get_edited_scene_root();
		if (slice.is_null() || !root) {
			return;
		}
		Node *target_parent = root;
		const List<Node *> selection = EditorInterface::get_singleton()->get_selection()->get_top_selected_node_list();
		if (!selection.is_empty()) {
			target_parent = selection.front()->get();
		}
		const String slice_name = slice->get_slice_name();
		Sprite2D *sprite = working->create_sprite(slice_name);
		ERR_FAIL_NULL(sprite);

		Node *added = sprite;
		const PackedVector2Array outline = slice->get_outline();
		if (add_collision->is_pressed() && outline.size() >= 3) {
			StaticBody2D *body = memnew(StaticBody2D);
			body->set_name(slice_name);
			sprite->set_name("Sprite2D");
			CollisionPolygon2D *polygon = memnew(CollisionPolygon2D);
			polygon->set_name("CollisionPolygon2D");
			// The body's origin is the pivot, like the sprite's.
			const Vector2 shift = slice->get_pivot() * Vector2(slice->get_rect().size);
			PackedVector2Array points;
			for (const Vector2 &p : outline) {
				points.push_back(p - shift);
			}
			polygon->set_polygon(points);
			body->add_child(sprite);
			body->add_child(polygon);
			added = body;
		}

		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Add Sprite from Sprite Editor"));
		undo_redo->add_do_method(target_parent, "add_child", added, true);
		undo_redo->add_do_method(added, "set_owner", root);
		undo_redo->add_do_method(sprite, "set_owner", root);
		undo_redo->add_do_reference(added);
		undo_redo->add_undo_method(target_parent, "remove_child", added);
		undo_redo->commit_action();
		if (added != sprite) {
			// The collision node can only be owned once it is in the tree.
			Node *polygon = added->get_child(1);
			polygon->set_owner(root);
		}
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Added \"%s\" to the scene."), slice_name));
	}

	void _apply() {
		Ref<SpriteSheet> target = existing;
		if (target.is_null()) {
			target.instantiate();
		}
		target->set_texture(texture);
		target->clear_slices();
		for (int i = 0; i < working->get_slice_count(); i++) {
			target->add_slice(copy_slice(working->get_slice(i)));
		}
		const Error err = ResourceSaver::save(target, sheet_path);
		if (err != OK) {
			EditorToaster::get_singleton()->popup_str(vformat(TTR("Could not save \"%s\"."), sheet_path), EditorToaster::SEVERITY_ERROR);
			return;
		}
		if (EditorFileSystem::get_singleton()) {
			EditorFileSystem::get_singleton()->update_file(sheet_path);
		}
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Saved %d slices to \"%s\"."), working->get_slice_count(), sheet_path));
		hide();
		queue_free();
	}

	void _cancel() {
		queue_free();
	}

	void _build_slice_dialogs() {
		grid_dialog = memnew(ConfirmationDialog);
		grid_dialog->set_title(TTR("Slice by Grid"));
		add_child(grid_dialog);
		GridContainer *grid = memnew(GridContainer);
		grid->set_columns(2);
		grid_dialog->add_child(grid);
		grid_cell_x = _make_spin(1, 8192, 1, 32);
		grid_cell_y = _make_spin(1, 8192, 1, 32);
		grid_offset_x = _make_spin(0, 8192, 1);
		grid_offset_y = _make_spin(0, 8192, 1);
		grid_padding_x = _make_spin(0, 1024, 1);
		grid_padding_y = _make_spin(0, 1024, 1);
		_add_row(grid, TTR("Cell Size"), grid_cell_x, grid_cell_y);
		_add_row(grid, TTR("Offset"), grid_offset_x, grid_offset_y);
		_add_row(grid, TTR("Padding"), grid_padding_x, grid_padding_y);
		grid_prefix = memnew(LineEdit);
		grid_prefix->set_text("sprite");
		grid_prefix->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		_add_row(grid, TTR("Name Prefix"), grid_prefix);
		grid_skip_empty = memnew(CheckBox);
		grid_skip_empty->set_text(TTR("Skip empty cells"));
		grid_skip_empty->set_pressed(true);
		_add_row(grid, String(), grid_skip_empty);
		grid_replace = memnew(CheckBox);
		grid_replace->set_text(TTR("Replace existing slices"));
		grid_replace->set_pressed(true);
		_add_row(grid, String(), grid_replace);
		grid_dialog->connect(SceneStringName(confirmed), callable_mp(this, &SpriteEditorWindow::_on_grid_confirmed));

		auto_dialog = memnew(ConfirmationDialog);
		auto_dialog->set_title(TTR("Slice Automatically"));
		add_child(auto_dialog);
		GridContainer *agrid = memnew(GridContainer);
		agrid->set_columns(2);
		auto_dialog->add_child(agrid);
		auto_alpha = _make_spin(0, 1, 0.01, 0.05);
		auto_min_size = _make_spin(1, 1024, 1, 4);
		auto_merge = _make_spin(0, 256, 1, 0);
		_add_row(agrid, TTR("Alpha Threshold"), auto_alpha);
		_add_row(agrid, TTR("Minimum Size"), auto_min_size);
		_add_row(agrid, TTR("Merge Distance"), auto_merge);
		auto_prefix = memnew(LineEdit);
		auto_prefix->set_text("sprite");
		auto_prefix->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		_add_row(agrid, TTR("Name Prefix"), auto_prefix);
		auto_replace = memnew(CheckBox);
		auto_replace->set_text(TTR("Replace existing slices"));
		auto_replace->set_pressed(true);
		_add_row(agrid, String(), auto_replace);
		auto_dialog->connect(SceneStringName(confirmed), callable_mp(this, &SpriteEditorWindow::_on_auto_confirmed));
	}

protected:
	static void _bind_methods() {}

public:
	void setup(const String &p_texture_path) {
		texture_path = p_texture_path;
		sheet_path = get_sheet_path(p_texture_path);
		texture = ResourceLoader::load(texture_path);
		set_title(vformat(TTR("Sprite Editor: %s"), texture_path.get_file()));
		set_ok_button_text(TTR("Apply"));
		get_ok_button()->set_tooltip_text(vformat(TTR("Save the slices to %s."), sheet_path));
		set_hide_on_ok(false);

		working.instantiate();
		working->set_texture(texture);
		if (ResourceLoader::exists(sheet_path, "SpriteSheet")) {
			existing = ResourceLoader::load(sheet_path, "SpriteSheet", ResourceFormatLoader::CACHE_MODE_REUSE);
			if (existing.is_valid()) {
				for (int i = 0; i < existing->get_slice_count(); i++) {
					working->add_slice(copy_slice(existing->get_slice(i)));
				}
			}
		}

		VBoxContainer *root = memnew(VBoxContainer);
		add_child(root);

		HBoxContainer *toolbar = memnew(HBoxContainer);
		root->add_child(toolbar);
		rect_mode_button = memnew(Button);
		rect_mode_button->set_toggle_mode(true);
		rect_mode_button->set_pressed(true);
		rect_mode_button->set_text(TTR("Slices"));
		rect_mode_button->set_tooltip_text(TTR("Drag on empty space to cut a new slice. Drag a slice to move it, drag its handles to resize it. Delete removes it."));
		rect_mode_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_mode).bind(int(SpriteEditorCanvas::MODE_RECT)));
		toolbar->add_child(rect_mode_button);
		detail_mode_button = memnew(Button);
		detail_mode_button->set_toggle_mode(true);
		detail_mode_button->set_text(TTR("Pivot & Borders"));
		detail_mode_button->set_tooltip_text(TTR("Drag the red pivot and the green 9-slice border lines of the selected slice."));
		detail_mode_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_mode).bind(int(SpriteEditorCanvas::MODE_DETAIL)));
		toolbar->add_child(detail_mode_button);
		toolbar->add_child(memnew(VSeparator));

		undo_button = memnew(Button);
		undo_button->set_text(TTR("Undo"));
		undo_button->set_tooltip_text(TTR("Undo the last change in this window (Ctrl+Z in the picture)."));
		undo_button->set_disabled(true);
		undo_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_undo));
		toolbar->add_child(undo_button);
		redo_button = memnew(Button);
		redo_button->set_text(TTR("Redo"));
		redo_button->set_tooltip_text(TTR("Redo (Ctrl+Shift+Z or Ctrl+Y in the picture)."));
		redo_button->set_disabled(true);
		redo_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_redo));
		toolbar->add_child(redo_button);
		toolbar->add_child(memnew(VSeparator));

		_build_slice_dialogs();
		Button *grid_button = memnew(Button);
		grid_button->set_text(TTR("Slice by Grid..."));
		grid_button->connect(SceneStringName(pressed), callable_mp((Window *)grid_dialog, &Window::popup_centered).bind(Size2i()));
		toolbar->add_child(grid_button);
		Button *auto_button = memnew(Button);
		auto_button->set_text(TTR("Slice Automatically..."));
		auto_button->connect(SceneStringName(pressed), callable_mp((Window *)auto_dialog, &Window::popup_centered).bind(Size2i()));
		toolbar->add_child(auto_button);
		Button *clear_button = memnew(Button);
		clear_button->set_text(TTR("Clear Slices"));
		clear_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_clear));
		toolbar->add_child(clear_button);
		toolbar->add_child(memnew(VSeparator));
		Button *fit_button = memnew(Button);
		fit_button->set_text(TTR("Fit"));
		toolbar->add_child(fit_button);

		HBoxContainer *body = memnew(HBoxContainer);
		body->set_v_size_flags(Control::SIZE_EXPAND_FILL);
		root->add_child(body);

		list = memnew(ItemList);
		list->set_custom_minimum_size(Size2(150, 0));
		list->connect(SceneStringName(item_selected), callable_mp(this, &SpriteEditorWindow::_on_list_selected));
		body->add_child(list);

		canvas = memnew(SpriteEditorCanvas);
		canvas->set_data(working, texture);
		canvas->connect("selection_changed", callable_mp(this, &SpriteEditorWindow::_on_selection_changed));
		canvas->connect("slice_edited", callable_mp(this, &SpriteEditorWindow::_on_slice_edited));
		canvas->connect("slices_changed", callable_mp(this, &SpriteEditorWindow::_on_slices_changed));
		canvas->connect("edit_begin", callable_mp(this, &SpriteEditorWindow::_on_edit_begin));
		canvas->connect("undo_requested", callable_mp(this, &SpriteEditorWindow::_undo));
		canvas->connect("redo_requested", callable_mp(this, &SpriteEditorWindow::_redo));
		body->add_child(canvas);
		fit_button->connect(SceneStringName(pressed), callable_mp(canvas, &SpriteEditorCanvas::fit));

		VBoxContainer *panel = memnew(VBoxContainer);
		panel->set_custom_minimum_size(Size2(250, 0));
		body->add_child(panel);

		GridContainer *grid = memnew(GridContainer);
		grid->set_columns(2);
		panel->add_child(grid);

		const int max_x = texture.is_valid() ? texture->get_width() : 8192;
		const int max_y = texture.is_valid() ? texture->get_height() : 8192;
		name_edit = memnew(LineEdit);
		name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		name_edit->connect(SceneStringName(text_submitted), callable_mp(this, &SpriteEditorWindow::_on_name_submitted));
		name_edit->connect(SceneStringName(focus_exited), callable_mp(this, &SpriteEditorWindow::_on_name_focus_exited));
		_add_row(grid, TTR("Name"), name_edit);
		pos_x = _make_spin(0, max_x, 1);
		pos_y = _make_spin(0, max_y, 1);
		_add_row(grid, TTR("Position"), pos_x, pos_y);
		size_x = _make_spin(1, max_x, 1, 1);
		size_y = _make_spin(1, max_y, 1, 1);
		_add_row(grid, TTR("Size"), size_x, size_y);

		pivot_preset = memnew(OptionButton);
		const char *preset_names[] = { "Top Left", "Top", "Top Right", "Left", "Center", "Right", "Bottom Left", "Bottom", "Bottom Right", "Custom" };
		for (const char *preset : preset_names) {
			pivot_preset->add_item(TTR(String(preset)));
		}
		pivot_preset->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		pivot_preset->connect(SceneStringName(item_selected), callable_mp(this, &SpriteEditorWindow::_on_pivot_preset));
		_add_row(grid, TTR("Pivot"), pivot_preset);
		pivot_x = _make_spin(-4, 5, 0.01, 0.5);
		pivot_y = _make_spin(-4, 5, 0.01, 0.5);
		pivot_x->set_allow_greater(true);
		pivot_x->set_allow_lesser(true);
		pivot_y->set_allow_greater(true);
		pivot_y->set_allow_lesser(true);
		_add_row(grid, TTR("Pivot X/Y"), pivot_x, pivot_y);

		border_l = _make_spin(0, max_x, 1);
		border_t = _make_spin(0, max_y, 1);
		border_r = _make_spin(0, max_x, 1);
		border_b = _make_spin(0, max_y, 1);
		_add_row(grid, TTR("Border L/T"), border_l, border_t);
		_add_row(grid, TTR("Border R/B"), border_r, border_b);

		outline_alpha = _make_spin(0, 1, 0.01, 0.1);
		outline_detail = _make_spin(0.1, 16, 0.1, 2.0);
		_add_row(grid, TTR("Outline Alpha/Detail"), outline_alpha, outline_detail);
		outline_button = memnew(Button);
		outline_button->set_text(TTR("Generate Outline"));
		outline_button->set_tooltip_text(TTR("Trace the visible pixels of the selected slice. The outline is used as collision when adding the sprite to the scene."));
		outline_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_generate_outline).bind(false));
		panel->add_child(outline_button);
		outline_all_button = memnew(Button);
		outline_all_button->set_text(TTR("Generate Outline for All"));
		outline_all_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_generate_outline).bind(true));
		panel->add_child(outline_all_button);
		remove_button = memnew(Button);
		remove_button->set_text(TTR("Remove Slice"));
		remove_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_remove_slice));
		panel->add_child(remove_button);

		panel->add_child(memnew(HSeparator));
		add_sprite_button = memnew(Button);
		add_sprite_button->set_text(TTR("Add Sprite to Scene"));
		add_sprite_button->set_tooltip_text(TTR("Add the selected slice as a Sprite2D whose origin is the pivot. It goes under the selected node, or the scene root."));
		add_sprite_button->connect(SceneStringName(pressed), callable_mp(this, &SpriteEditorWindow::_on_add_sprite));
		panel->add_child(add_sprite_button);
		add_collision = memnew(CheckBox);
		add_collision->set_text(TTR("With collision from outline"));
		add_collision->set_tooltip_text(TTR("Wrap the sprite in a StaticBody2D with a CollisionPolygon2D made from the outline."));
		panel->add_child(add_collision);

		panel_controls = { name_edit, pos_x, pos_y, size_x, size_y, pivot_preset, pivot_x, pivot_y, border_l, border_t, border_r, border_b, outline_alpha, outline_detail, outline_button, remove_button, add_collision };

		for (SpinBox *spin : { pos_x, pos_y, size_x, size_y }) {
			spin->connect("value_changed", callable_mp(this, &SpriteEditorWindow::_on_rect_changed).unbind(1));
		}
		for (SpinBox *spin : { pivot_x, pivot_y }) {
			spin->connect("value_changed", callable_mp(this, &SpriteEditorWindow::_on_pivot_changed).unbind(1));
		}
		for (SpinBox *spin : { border_l, border_t, border_r, border_b }) {
			spin->connect("value_changed", callable_mp(this, &SpriteEditorWindow::_on_border_changed).unbind(1));
		}

		connect(SceneStringName(confirmed), callable_mp(this, &SpriteEditorWindow::_apply));
		connect("canceled", callable_mp(this, &SpriteEditorWindow::_cancel));

		_refresh_list();
		_refresh_panel();
	}

	SpriteEditorWindow() {
		set_exclusive(false);
	}
};

void SpriteEditorContextMenu::_open_editor(const Dictionary &p_data) {
	const PackedStringArray files = p_data.get("selected_files", PackedStringArray());
	if (files.size() != 1) {
		return;
	}
	SpriteEditorWindow *window = memnew(SpriteEditorWindow);
	EditorNode::get_singleton()->get_gui_base()->add_child(window);
	window->setup(files[0]);
	window->popup_centered_ratio(0.8);
}

void SpriteEditorContextMenu::_bind_methods() {
	// Callable from scripts so the window can be opened in automated checks.
	ClassDB::bind_method(D_METHOD("open_editor", "data"), &SpriteEditorContextMenu::_open_editor);
}

void SpriteEditorContextMenu::get_options(const OptionsData &p_data) {
	const PackedStringArray files = p_data.get("selected_files", PackedStringArray());
	if (files.size() != 1) {
		return;
	}
	const String type = ResourceLoader::get_resource_type(files[0]);
	if (type.is_empty() || !ClassDB::is_parent_class(type, "Texture2D")) {
		return;
	}
	add_context_menu_item(TTR("Sprite Editor..."), callable_mp(this, &SpriteEditorContextMenu::_open_editor), EditorNode::get_singleton()->get_editor_theme()->get_icon(SNAME("Sprite2D"), EditorStringName(EditorIcons)));
}

void SpriteEditorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(SpriteEditorCanvas);
	GDREGISTER_ABSTRACT_CLASS(SpriteEditorWindow);
	GDREGISTER_CLASS(SpriteEditorContextMenu);
}

SpriteEditorPlugin::SpriteEditorPlugin() {
	context_menu.instantiate();
	add_context_menu_plugin(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, context_menu);
}

SpriteEditorPlugin::~SpriteEditorPlugin() {
	remove_context_menu_plugin(context_menu);
}

#endif // TOOLS_ENABLED
