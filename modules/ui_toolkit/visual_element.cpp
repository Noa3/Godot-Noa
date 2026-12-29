/**************************************************************************/
/*  visual_element.cpp                                                    */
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

#include "visual_element.h"

#include "ui_style_engine.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/main/viewport.h"
#include "scene/scene_string_names.h"

using namespace UITK;

struct VisualElement::Item {
	Control *control = nullptr;
	Ref<UIComputedStyle> style;
	Size2 min_size;
	// What the element wants when its size is auto: its content including children with a definite width or height.
	Size2 preferred;
	// Along the main axis. margin_start/end are the margins on the main axis, cross_* on the cross axis.
	float margin_main_start = 0, margin_main_end = 0;
	float margin_cross_start = 0, margin_cross_end = 0;
	float base = 0;
	float min_main = 0;
	float max_main = (float)Math::INF;
	float main = 0;
	float cross = 0;
	bool cross_definite = false;
	float min_cross = 0;
	float max_cross = (float)Math::INF;
	AlignItems align = ALIGN_STRETCH;
	float outer_main() const { return main + margin_main_start + margin_main_end; }
	float outer_cross() const { return cross + margin_cross_start + margin_cross_end; }
};

static Ref<UIComputedStyle> default_style;

static Ref<UIComputedStyle> _default_style() {
	if (default_style.is_null()) {
		default_style.instantiate();
	}
	return default_style;
}

void VisualElement::cleanup() {
	default_style.unref();
}

const UIComputedStyle &VisualElement::_self_style() const {
	const Ref<UIComputedStyle> s = Element::get_displayed_style(this);
	if (s.is_valid()) {
		return *s.ptr();
	}
	return *_default_style().ptr();
}

VisualElement::VisualElement() {
	set_mouse_filter(MOUSE_FILTER_PASS);
}

void VisualElement::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			_queue_restyle();
		} break;

		case NOTIFICATION_SORT_CHILDREN: {
			_layout();
		} break;

		case NOTIFICATION_DRAW: {
			background.draw(this, Rect2(Point2(), get_size()));
		} break;
	}
}

void UIBackgroundPaint::set_style(const UIComputedStyle &p_style) {
	texture.unref();
	sliced_box.unref();
	if (!p_style.background_image.is_empty()) {
		String image_path = p_style.background_image;
		if (image_path.begins_with("resource://")) {
			image_path = resolve_resource_name(image_path);
		}
		if (!image_path.is_empty() && ResourceLoader::exists(image_path)) {
			texture = ResourceLoader::load(image_path);
		} else {
			WARN_PRINT(vformat("Background image '%s' not found.", p_style.background_image));
		}
	}
	tint = p_style.background_tint;
	size_mode = p_style.background_size_mode;
	for (int i = 0; i < 2; i++) {
		image_size[i] = p_style.background_size[i];
		position[i] = p_style.background_position[i];
		repeat[i] = p_style.background_repeat[i];
	}
	if (!p_style.background_position_set) {
		// CSS default would be 0% 0%; Unity centers an image that is not stretched, so center by default.
		position[0] = position[1] = Length::percent(50);
	}
	scale = p_style.background_scale;
	if (size_mode == BGSIZE_AUTO) {
		// background-position or -repeat without a background-size: an explicit -unity-background-scale-mode still decides the size.
		if (scale == BG_SCALE_TO_FIT) {
			size_mode = BGSIZE_CONTAIN;
		} else if (scale == BG_SCALE_AND_CROP) {
			size_mode = BGSIZE_COVER;
		}
	}
	border = Vector4(p_style.border_width[0], p_style.border_width[1], p_style.border_width[2], p_style.border_width[3]);

	const bool has_border = p_style.border_width[0] > 0 || p_style.border_width[1] > 0 || p_style.border_width[2] > 0 || p_style.border_width[3] > 0;
	const bool has_radius = p_style.border_radius[0] > 0 || p_style.border_radius[1] > 0 || p_style.border_radius[2] > 0 || p_style.border_radius[3] > 0;
	if (p_style.background_color.a > 0.0f || has_border) {
		Ref<StyleBoxFlat> flat;
		flat.instantiate();
		flat->set_bg_color(p_style.background_color);
		const Side sides[4] = { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM };
		for (int i = 0; i < 4; i++) {
			flat->set_border_width(sides[i], (int)Math::round(p_style.border_width[i]));
		}
		flat->set_border_color(p_style.border_color[0]);
		flat->set_corner_radius(CORNER_TOP_LEFT, (int)Math::round(p_style.border_radius[0]));
		flat->set_corner_radius(CORNER_TOP_RIGHT, (int)Math::round(p_style.border_radius[1]));
		flat->set_corner_radius(CORNER_BOTTOM_RIGHT, (int)Math::round(p_style.border_radius[2]));
		flat->set_corner_radius(CORNER_BOTTOM_LEFT, (int)Math::round(p_style.border_radius[3]));
		flat->set_anti_aliased(has_radius);
		box = flat;
	} else {
		box.unref();
	}

	int slice[4] = { p_style.slice[0], p_style.slice[1], p_style.slice[2], p_style.slice[3] };
	if (p_style.background_is_sprite && texture.is_valid() && !slice[0] && !slice[1] && !slice[2] && !slice[3] && !texture->get_path().is_empty() &&
			ProjectSettings::get_singleton()->has_setting("unity_import/sprite_borders")) {
		// Without slice values Unity uses the border of the sprite (Sprite Editor), which the Unity import keeps here.
		const Dictionary borders = ProjectSettings::get_singleton()->get_setting("unity_import/sprite_borders");
		const String source = texture->get_path();
		if (borders.has(source) && borders[source].get_type() == Variant::ARRAY) {
			const Array b = borders[source];
			for (int i = 0; i < 4 && i < b.size(); i++) {
				slice[i] = b[i];
			}
		}
	}
	if (texture.is_valid() && (slice[0] || slice[1] || slice[2] || slice[3])) {
		Ref<StyleBoxTexture> sliced;
		sliced.instantiate();
		sliced->set_texture(texture);
		sliced->set_texture_margin(SIDE_LEFT, slice[0]);
		sliced->set_texture_margin(SIDE_TOP, slice[1]);
		sliced->set_texture_margin(SIDE_RIGHT, slice[2]);
		sliced->set_texture_margin(SIDE_BOTTOM, slice[3]);
		sliced->set_modulate(tint);
		if (p_style.slice_tiled) {
			sliced->set_h_axis_stretch_mode(StyleBoxTexture::AXIS_STRETCH_MODE_TILE);
			sliced->set_v_axis_stretch_mode(StyleBoxTexture::AXIS_STRETCH_MODE_TILE);
		}
		sliced_box = sliced;
	}
}

void UIBackgroundPaint::draw(CanvasItem *p_item, const Rect2 &rect) const {
	if (sliced_box.is_valid()) {
		p_item->draw_style_box(sliced_box, rect);
	} else if (texture.is_valid()) {
		if (box.is_valid()) {
			p_item->draw_style_box(box, rect);
		}
		const Rect2 inner(Point2(border.x, border.y), rect.size - Size2(border.x + border.z, border.y + border.w));
		const Size2 tex = texture->get_size();
		if (inner.size.x > 0 && inner.size.y > 0 && tex.x > 0 && tex.y > 0 && size_mode != BGSIZE_NONE) {
			_draw_image(p_item, inner);
		} else if (inner.size.x > 0 && inner.size.y > 0 && tex.x > 0 && tex.y > 0) {
			switch (scale) {
				case BG_STRETCH_TO_FILL: {
					p_item->draw_texture_rect(texture, inner, false, tint);
				} break;
				case BG_SCALE_TO_FIT: {
					const float s = MIN(inner.size.x / tex.x, inner.size.y / tex.y);
					const Size2 sz = tex * s;
					p_item->draw_texture_rect(texture, Rect2(inner.position + (inner.size - sz) * 0.5f, sz), false, tint);
				} break;
				case BG_SCALE_AND_CROP: {
					const float s = MAX(inner.size.x / tex.x, inner.size.y / tex.y);
					const Size2 visible_size = inner.size / s;
					p_item->draw_texture_rect_region(texture, inner, Rect2((tex - visible_size) * 0.5f, visible_size), tint);
				} break;
			}
		}
	} else if (box.is_valid()) {
		p_item->draw_style_box(box, rect);
	}
}

// background-size, -position and -repeat. The image is placed inside the border box minus the border, repeated on the
// requested axes and cut off at the edge of the box, as in CSS.
// Size and top-left corner of the first image tile for background-size and -position; false when it would be empty.
bool UIBackgroundPaint::_image_geometry(const Rect2 &p_inner, Size2 &r_size, Vector2 &r_origin) const {
	const Size2 tex = texture->get_size();
	Size2 size = tex;
	switch (size_mode) {
		case BGSIZE_CONTAIN: {
			const float k = MIN(p_inner.size.x / tex.x, p_inner.size.y / tex.y);
			size = tex * k;
		} break;
		case BGSIZE_COVER: {
			const float k = MAX(p_inner.size.x / tex.x, p_inner.size.y / tex.y);
			size = tex * k;
		} break;
		case BGSIZE_LENGTH: {
			const bool w = image_size[0].is_definite();
			const bool h = image_size[1].is_definite();
			const float width = w ? image_size[0].resolve(p_inner.size.x) : 0.0f;
			const float height = h ? image_size[1].resolve(p_inner.size.y) : 0.0f;
			if (w && h) {
				size = Size2(width, height);
			} else if (w) {
				size = Size2(width, width * tex.y / tex.x);
			} else if (h) {
				size = Size2(height * tex.x / tex.y, height);
			}
		} break;
		default:
			break;
	}
	if (size.x < 1.0f || size.y < 1.0f) {
		return false;
	}
	// Position: a percentage aligns that point of the image with the same point of the box.
	const Vector2 free = p_inner.size - size;
	Vector2 origin = p_inner.position;
	origin.x += position[0].unit == Length::PERCENT ? free.x * position[0].value / 100.0f : position[0].resolve(0);
	origin.y += position[1].unit == Length::PERCENT ? free.y * position[1].value / 100.0f : position[1].resolve(0);
	r_size = size;
	r_origin = origin;
	return true;
}

Dictionary UIBackgroundPaint::debug_info(const Rect2 &p_rect) const {
	Dictionary d;
	d["has_image"] = texture.is_valid();
	d["scale_mode"] = (int)scale; // 0 stretch-to-fill, 1 scale-and-crop, 2 scale-to-fit
	d["size_mode"] = (int)size_mode;
	d["tint"] = tint;
	d["border"] = border;
	if (sliced_box.is_valid()) {
		d["slice"] = Vector4(sliced_box->get_texture_margin(SIDE_LEFT), sliced_box->get_texture_margin(SIDE_TOP), sliced_box->get_texture_margin(SIDE_RIGHT), sliced_box->get_texture_margin(SIDE_BOTTOM));
	}
	if (texture.is_valid()) {
		d["texture_size"] = texture->get_size();
		const Rect2 inner(Point2(border.x, border.y), p_rect.size - Size2(border.x + border.z, border.y + border.w));
		Size2 size;
		Vector2 origin;
		if (sliced_box.is_valid()) {
			d["image_rect"] = p_rect;
		} else if (size_mode != BGSIZE_NONE && _image_geometry(inner, size, origin)) {
			d["image_rect"] = Rect2(origin, size);
		} else if (scale == BG_SCALE_TO_FIT) {
			const float s = MIN(inner.size.x / texture->get_width(), inner.size.y / texture->get_height());
			const Size2 sz = texture->get_size() * s;
			d["image_rect"] = Rect2(inner.position + (inner.size - sz) * 0.5f, sz);
		} else {
			d["image_rect"] = inner;
		}
	}
	return d;
}

void UIBackgroundPaint::_draw_image(CanvasItem *p_item, const Rect2 &p_inner) const {
	Size2 size;
	Vector2 origin;
	if (!_image_geometry(p_inner, size, origin)) {
		return;
	}
	const Size2 tex = texture->get_size();
	int nx_before = 0, nx_after = 0, ny_before = 0, ny_after = 0;
	if (repeat[0]) {
		nx_before = (int)Math::ceil((origin.x - p_inner.position.x) / size.x);
		nx_after = (int)Math::ceil((p_inner.get_end().x - (origin.x + size.x)) / size.x);
	}
	if (repeat[1]) {
		ny_before = (int)Math::ceil((origin.y - p_inner.position.y) / size.y);
		ny_after = (int)Math::ceil((p_inner.get_end().y - (origin.y + size.y)) / size.y);
	}
	if ((nx_before + nx_after + 1) * (ny_before + ny_after + 1) > 4096) {
		return; // A tile size that small would stall the draw.
	}
	for (int ty = -ny_before; ty <= ny_after; ty++) {
		for (int tx = -nx_before; tx <= nx_after; tx++) {
			const Rect2 tile(origin + Vector2(tx * size.x, ty * size.y), size);
			const Rect2 visible = tile.intersection(p_inner);
			if (visible.size.x <= 0 || visible.size.y <= 0) {
				continue;
			}
			const Vector2 k = tex / size;
			const Rect2 source(Point2((visible.position.x - tile.position.x) * k.x, (visible.position.y - tile.position.y) * k.y), visible.size * k);
			p_item->draw_texture_rect_region(texture, visible, source, tint);
		}
	}
}

// Plain controls are drawn by Godot, and their own content (text, icon) is painted in their draw notification. The
// "draw" signal comes after that and would cover the text, so the background goes into an internal child that is
// drawn behind its parent.
class UIBackgroundLayer : public Control {
	GDCLASS(UIBackgroundLayer, Control);

protected:
	void _notification(int p_what) {
		if (p_what == NOTIFICATION_DRAW) {
			paint.draw(this, Rect2(Point2(), get_size()));
		}
	}

public:
	UIBackgroundPaint paint;
	UIBackgroundLayer() {
		set_mouse_filter(MOUSE_FILTER_IGNORE);
		set_draw_behind_parent(true);
		set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	}
};

void UIBackgroundPaint::attach(Control *p_control, const UIComputedStyle &p_style) {
	static const StringName key = "_uitk_background";
	UIBackgroundLayer *layer = nullptr;
	if (p_control->has_meta(key)) {
		layer = Object::cast_to<UIBackgroundLayer>(ObjectDB::get_instance(ObjectID((uint64_t)(int64_t)p_control->get_meta(key))));
	}
	if (p_style.background_image.is_empty()) {
		if (layer != nullptr) {
			layer->paint = UIBackgroundPaint(); // The style lost its image.
			layer->queue_redraw();
		}
		return;
	}
	if (layer == nullptr) {
		layer = memnew(UIBackgroundLayer);
		p_control->add_child(layer, false, Node::INTERNAL_MODE_FRONT);
		p_control->set_meta(key, (int64_t)layer->get_instance_id());
	}
	layer->paint.set_style(p_style);
	layer->queue_redraw();
}

void VisualElement::_style_changed(const UIComputedStyle &p_style) {
	background.set_style(p_style);
	update_minimum_size();
	queue_sort();
	queue_redraw();
}

Dictionary VisualElement::get_debug_style() const {
	Dictionary d = background.debug_info(Rect2(Point2(), get_size()));
	d["rect"] = Rect2(get_position(), get_size());
	d["global_rect"] = get_global_rect();
	d["visible"] = is_visible_in_tree();
	return d;
}

void VisualElement::request_layout() {
	queue_sort();
}

void VisualElement::_measure_children(Vector<Item> &r_items, Vector<Item> &r_absolute, const UIComputedStyle &p_self, float p_content_width, float p_content_height) const {
	const bool row = p_self.flex_direction == DIR_ROW || p_self.flex_direction == DIR_ROW_REVERSE;
	const float main_basis = row ? p_content_width : p_content_height;
	const float cross_basis = row ? p_content_height : p_content_width;
	for (int i = 0; i < get_child_count(); i++) {
		Control *c = Object::cast_to<Control>(get_child(i));
		if (c == nullptr || c->is_set_as_top_level() || !c->is_visible()) {
			continue;
		}
		Item item;
		item.control = c;
		item.style = Element::get_displayed_style(c);
		if (item.style.is_null()) {
			item.style = _default_style();
		}
		const UIComputedStyle &s = *item.style.ptr();
		item.min_size = c->get_combined_minimum_size();
		item.preferred = item.min_size;
		if (const VisualElement *ve = Object::cast_to<VisualElement>(c)) {
			item.preferred = item.preferred.max(ve->get_preferred_size());
		}
		if (s.position == POSITION_ABSOLUTE) {
			r_absolute.push_back(item);
			continue;
		}
		// Percent margins are relative to the container's width in CSS.
		const float ml = s.margin_px(0, p_content_width), mt = s.margin_px(1, p_content_width);
		const float mr = s.margin_px(2, p_content_width), mb = s.margin_px(3, p_content_width);
		item.margin_main_start = row ? ml : mt;
		item.margin_main_end = row ? mr : mb;
		item.margin_cross_start = row ? mt : ml;
		item.margin_cross_end = row ? mb : mr;

		const Length &main_len = row ? s.width : s.height;
		const Length &cross_len = row ? s.height : s.width;
		const Length &min_main_len = row ? s.min_width : s.min_height;
		const Length &max_main_len = row ? s.max_width : s.max_height;
		const Length &min_cross_len = row ? s.min_height : s.min_width;
		const Length &max_cross_len = row ? s.max_height : s.max_width;
		const float min_content_main = row ? item.preferred.x : item.preferred.y;
		const float min_content_cross = row ? item.preferred.y : item.preferred.x;

		if (s.flex_basis.is_definite()) {
			item.base = s.flex_basis.resolve(main_basis);
		} else if (main_len.is_definite()) {
			item.base = main_len.resolve(main_basis);
		} else {
			item.base = min_content_main;
		}
		item.min_main = min_main_len.is_definite() ? min_main_len.resolve(main_basis) : 0.0f;
		item.max_main = max_main_len.is_definite() ? max_main_len.resolve(main_basis) : (float)Math::INF;
		item.main = CLAMP(item.base, item.min_main, MAX(item.min_main, item.max_main));

		item.min_cross = min_cross_len.is_definite() ? min_cross_len.resolve(cross_basis) : 0.0f;
		item.max_cross = max_cross_len.is_definite() ? max_cross_len.resolve(cross_basis) : (float)Math::INF;
		item.cross_definite = cross_len.is_definite();
		item.cross = item.cross_definite ? cross_len.resolve(cross_basis) : min_content_cross;
		item.cross = CLAMP(item.cross, item.min_cross, MAX(item.min_cross, item.max_cross));
		item.align = s.align_self != ALIGN_AUTO ? s.align_self : p_self.align_items;
		r_items.push_back(item);
	}
}

// The size the element takes when nothing else decides: like the minimum size, but children with a fixed width or height
// count with it (the minimum lets them shrink, the preferred size is what an auto-sized container grows to).
Size2 VisualElement::get_preferred_size() const {
	const UIComputedStyle &self = _self_style();
	const bool row = self.flex_direction == DIR_ROW || self.flex_direction == DIR_ROW_REVERSE;
	Vector<Item> items, absolute;
	_measure_children(items, absolute, self, 0, 0);
	const float main_gap = row ? self.column_gap : self.row_gap;
	float main = 0, cross = 0;
	for (int i = 0; i < items.size(); i++) {
		const Item &it = items[i];
		// item.base and item.cross hold the definite size or the content size of the child.
		const float item_main = it.base + it.margin_main_start + it.margin_main_end;
		const float item_cross = it.cross + it.margin_cross_start + it.margin_cross_end;
		if (self.flex_wrap != WRAP_NONE) {
			main = MAX(main, item_main);
		} else {
			main += item_main + (i > 0 ? main_gap : 0);
		}
		cross = MAX(cross, item_cross);
	}
	Size2 size = row ? Size2(main, cross) : Size2(cross, main);
	size.x += self.padding_px(0, 0) + self.padding_px(2, 0) + self.border_width[0] + self.border_width[2];
	size.y += self.padding_px(1, 0) + self.padding_px(3, 0) + self.border_width[1] + self.border_width[3];
	return size.max(get_minimum_size());
}

Size2 VisualElement::get_minimum_size() const {
	const UIComputedStyle &self = _self_style();
	const bool row = self.flex_direction == DIR_ROW || self.flex_direction == DIR_ROW_REVERSE;
	Vector<Item> items, absolute;
	// Percentages cannot be resolved without a size; they count as zero here.
	_measure_children(items, absolute, self, 0, 0);
	const float main_gap = row ? self.column_gap : self.row_gap;
	// The minimum is what the content needs, not what the children ask for with width/height: a child with a fixed
	// width may still shrink (flex-shrink) down to its own content minimum, as in CSS.
	float main = 0, cross = 0;
	for (int i = 0; i < items.size(); i++) {
		const Item &it = items[i];
		const float item_main = (row ? it.min_size.x : it.min_size.y) + it.margin_main_start + it.margin_main_end;
		const float item_cross = (row ? it.min_size.y : it.min_size.x) + it.margin_cross_start + it.margin_cross_end;
		if (self.flex_wrap != WRAP_NONE) {
			main = MAX(main, item_main);
		} else {
			main += item_main + (i > 0 ? main_gap : 0);
		}
		cross = MAX(cross, item_cross);
	}
	Size2 size = row ? Size2(main, cross) : Size2(cross, main);
	size.x += self.padding_px(0, 0) + self.padding_px(2, 0) + self.border_width[0] + self.border_width[2];
	size.y += self.padding_px(1, 0) + self.padding_px(3, 0) + self.border_width[1] + self.border_width[3];
	if (self.min_width.is_definite()) {
		size.x = MAX(size.x, self.min_width.resolve(0));
	}
	if (self.min_height.is_definite()) {
		size.y = MAX(size.y, self.min_height.resolve(0));
	}
	return size;
}

void VisualElement::_layout() {
	if (layout_in_progress) {
		return;
	}
	layout_in_progress = true;

	const UIComputedStyle &self = _self_style();
	const Size2 size = get_size();
	const float bl = self.border_width[0], bt = self.border_width[1], br = self.border_width[2], bb = self.border_width[3];
	const float pl = self.padding_px(0, size.x), pt = self.padding_px(1, size.x), pr = self.padding_px(2, size.x), pb = self.padding_px(3, size.x);
	const Rect2 content(Point2(bl + pl, bt + pt), Size2(MAX(0.0f, size.x - bl - pl - br - pr), MAX(0.0f, size.y - bt - pt - bb - pb)));

	const bool row = self.flex_direction == DIR_ROW || self.flex_direction == DIR_ROW_REVERSE;
	const bool reverse = self.flex_direction == DIR_ROW_REVERSE || self.flex_direction == DIR_COLUMN_REVERSE;
	const float main_avail = row ? content.size.x : content.size.y;
	const float cross_avail = row ? content.size.y : content.size.x;
	const float main_gap = row ? self.column_gap : self.row_gap;
	const float cross_gap = row ? self.row_gap : self.column_gap;

	Vector<Item> items, absolute;
	_measure_children(items, absolute, self, content.size.x, content.size.y);

	// Split into lines.
	Vector<Vector<int>> lines;
	{
		Vector<int> line;
		float line_main = 0;
		for (int i = 0; i < items.size(); i++) {
			const float outer = items[i].main + items[i].margin_main_start + items[i].margin_main_end;
			const float with_gap = line.is_empty() ? outer : outer + main_gap;
			if (self.flex_wrap != WRAP_NONE && !line.is_empty() && line_main + with_gap > main_avail + 0.01f) {
				lines.push_back(line);
				line = Vector<int>();
				line_main = 0;
			}
			line_main += line.is_empty() ? outer : outer + main_gap;
			line.push_back(i);
		}
		if (!line.is_empty()) {
			lines.push_back(line);
		}
	}

	// Resolve flexible lengths, find the cross size of every line.
	Vector<float> line_cross;
	for (const Vector<int> &line : lines) {
		float total = main_gap * (line.size() - 1);
		float grow = 0, shrink_weighted = 0;
		for (int idx : line) {
			total += items[idx].outer_main();
			grow += items[idx].style->flex_grow;
			shrink_weighted += items[idx].style->flex_shrink * items[idx].base;
		}
		const float free = main_avail - total;
		if (free > 0 && grow > 0) {
			for (int idx : line) {
				Item &it = items.write[idx];
				it.main = MIN(it.main + free * it.style->flex_grow / grow, MAX(it.min_main, it.max_main));
			}
		} else if (free < 0 && shrink_weighted > 0) {
			for (int idx : line) {
				Item &it = items.write[idx];
				it.main = MAX(it.min_main, MAX(0.0f, it.main + free * (it.style->flex_shrink * it.base) / shrink_weighted));
			}
		}
		float cross = 0;
		for (int idx : line) {
			cross = MAX(cross, items[idx].outer_cross());
		}
		line_cross.push_back(self.flex_wrap == WRAP_NONE ? cross_avail : cross);
	}

	// Distribute extra cross space between lines.
	float lines_total = cross_gap * MAX(0, lines.size() - 1);
	for (float c : line_cross) {
		lines_total += c;
	}
	float cross_cursor = 0;
	float extra_between = 0;
	if (self.flex_wrap != WRAP_NONE && lines.size() > 0) {
		const float rest = cross_avail - lines_total;
		if (rest > 0) {
			switch (self.align_content) {
				case ALIGN_FLEX_END:
					cross_cursor = rest;
					break;
				case ALIGN_CENTER:
					cross_cursor = rest / 2;
					break;
				case ALIGN_STRETCH:
					for (int i = 0; i < line_cross.size(); i++) {
						line_cross.write[i] += rest / lines.size();
					}
					break;
				default:
					break;
			}
		}
	}
	(void)extra_between;

	Vector<int> line_order;
	for (int i = 0; i < lines.size(); i++) {
		line_order.push_back(self.flex_wrap == WRAP_WRAP_REVERSE ? lines.size() - 1 - i : i);
	}

	for (int li : line_order) {
		const Vector<int> &line = lines[li];
		const float lc = line_cross[li];

		float used = main_gap * (line.size() - 1);
		for (int idx : line) {
			used += items[idx].outer_main();
		}
		const float rest = MAX(0.0f, main_avail - used);
		float main_cursor = 0, extra = 0;
		switch (self.justify_content) {
			case JUSTIFY_FLEX_END:
				main_cursor = rest;
				break;
			case JUSTIFY_CENTER:
				main_cursor = rest / 2;
				break;
			case JUSTIFY_SPACE_BETWEEN:
				extra = line.size() > 1 ? rest / (line.size() - 1) : 0;
				break;
			case JUSTIFY_SPACE_AROUND:
				extra = rest / line.size();
				main_cursor = extra / 2;
				break;
			case JUSTIFY_SPACE_EVENLY:
				extra = rest / (line.size() + 1);
				main_cursor = extra;
				break;
			default:
				break;
		}

		for (int idx : line) {
			Item &it = items.write[idx];
			// Cross size and offset.
			float cross_size = it.cross;
			if (it.align == ALIGN_STRETCH && !it.cross_definite) {
				cross_size = CLAMP(lc - it.margin_cross_start - it.margin_cross_end, it.min_cross, MAX(it.min_cross, it.max_cross));
			}
			float cross_offset = 0;
			const float room = lc - (cross_size + it.margin_cross_start + it.margin_cross_end);
			if (it.align == ALIGN_FLEX_END) {
				cross_offset = room;
			} else if (it.align == ALIGN_CENTER) {
				cross_offset = room / 2;
			}

			float main_pos = main_cursor + it.margin_main_start;
			if (reverse) {
				main_pos = main_avail - main_pos - it.main;
			}
			const float cross_pos = cross_cursor + cross_offset + it.margin_cross_start;
			const Rect2 rect = row ? Rect2(content.position + Point2(main_pos, cross_pos), Size2(it.main, cross_size)) : Rect2(content.position + Point2(cross_pos, main_pos), Size2(cross_size, it.main));
			_fit_child(it.control, rect);
			_apply_transform(it.control, *it.style.ptr(), rect.size);
			main_cursor += it.outer_main() + main_gap + extra;
		}
		cross_cursor += lc + cross_gap;
	}

	// Absolutely positioned children: relative to the padding box (inside the border).
	const Rect2 padding_box(Point2(bl, bt), Size2(MAX(0.0f, size.x - bl - br), MAX(0.0f, size.y - bt - bb)));
	for (const Item &it : absolute) {
		const UIComputedStyle &s = *it.style.ptr();
		const float left = s.inset[0].resolve(padding_box.size.x, (float)Math::NaN), top = s.inset[1].resolve(padding_box.size.y, (float)Math::NaN);
		const float right = s.inset[2].resolve(padding_box.size.x, (float)Math::NaN), bottom = s.inset[3].resolve(padding_box.size.y, (float)Math::NaN);
		float w = s.width.is_definite() ? s.width.resolve(padding_box.size.x) : it.min_size.x;
		float h = s.height.is_definite() ? s.height.resolve(padding_box.size.y) : it.min_size.y;
		if (!s.width.is_definite() && !Math::is_nan(left) && !Math::is_nan(right)) {
			w = MAX(it.min_size.x, padding_box.size.x - left - right);
		}
		if (!s.height.is_definite() && !Math::is_nan(top) && !Math::is_nan(bottom)) {
			h = MAX(it.min_size.y, padding_box.size.y - top - bottom);
		}
		float x = content.position.x - padding_box.position.x;
		float y = content.position.y - padding_box.position.y;
		if (!Math::is_nan(left)) {
			x = left;
		} else if (!Math::is_nan(right)) {
			x = padding_box.size.x - right - w;
		}
		if (!Math::is_nan(top)) {
			y = top;
		} else if (!Math::is_nan(bottom)) {
			y = padding_box.size.y - bottom - h;
		}
		_fit_child(it.control, Rect2(padding_box.position + Point2(x, y), Size2(w, h)));
		_apply_transform(it.control, s, Size2(w, h));
	}

	layout_in_progress = false;
}

// Godot's own controls (ProgressBar, sliders) ask the container not to stretch them vertically and then ignore the height
// they are given. Inside a flex container the style decides the size, so every child fills the rect.
void VisualElement::_fit_child(Control *p_control, const Rect2 &p_rect) {
	if (!(p_control->get_h_size_flags() & SIZE_FILL)) {
		p_control->set_h_size_flags(p_control->get_h_size_flags() | SIZE_FILL);
	}
	if (!(p_control->get_v_size_flags() & SIZE_FILL)) {
		p_control->set_v_size_flags(p_control->get_v_size_flags() | SIZE_FILL);
	}
	fit_child_in_rect(p_control, p_rect);
}

// `translate`, `rotate`, `scale` and `transform-origin` move and turn the element after layout, so siblings stay where they
// are, like in Unity. Godot's fit_child_in_rect has just reset rotation and scale.
void VisualElement::_apply_transform(Control *p_control, const UIComputedStyle &p_style, const Size2 &p_size) {
	const bool moved = p_style.translate[0].value != 0.0f || p_style.translate[1].value != 0.0f;
	if (!moved && p_style.rotate == 0.0f && p_style.scale[0] == 1.0f && p_style.scale[1] == 1.0f) {
		return;
	}
	if (moved) {
		p_control->set_position(p_control->get_position() + Vector2(p_style.translate[0].resolve(p_size.x), p_style.translate[1].resolve(p_size.y)));
	}
	p_control->set_pivot_offset(Vector2(p_style.transform_origin[0].resolve(p_size.x, p_size.x * 0.5f), p_style.transform_origin[1].resolve(p_size.y, p_size.y * 0.5f)));
	p_control->set_rotation(Math::deg_to_rad(p_style.rotate));
	p_control->set_scale(Vector2(p_style.scale[0], p_style.scale[1]));
}

void VisualElement::_queue_restyle() {
	if (restyle_queued) {
		return;
	}
	restyle_queued = true;
	callable_mp(this, &VisualElement::_do_restyle).call_deferred();
}

void VisualElement::_do_restyle() {
	restyle_queued = false;
	if (is_inside_tree()) {
		StyleEngine::restyle(this);
	}
}

void VisualElement::_element_state_changed(uint64_t p_object_id, int p_state_bit, bool p_on) {
	Control *c = Object::cast_to<Control>(ObjectDB::get_instance(ObjectID(p_object_id)));
	if (c == nullptr || !c->is_inside_tree()) {
		return;
	}
	if ((Element::get_state(c) & (uint32_t)p_state_bit) == (p_on ? (uint32_t)p_state_bit : 0u)) {
		return;
	}
	Element::set_state_bit(c, p_state_bit, p_on);
	StyleEngine::restyle(c);
}

void VisualElement::_element_toggled(bool p_on, uint64_t p_object_id) {
	_element_state_changed(p_object_id, STATE_CHECKED, p_on);
}

void VisualElement::set_element_name(const String &p_name) {
	Element::set_name(this, p_name);
	_queue_restyle();
}

String VisualElement::get_element_name() const {
	return Element::get_name(this);
}

void VisualElement::set_classes(const PackedStringArray &p_classes) {
	Element::set_classes(this, p_classes);
	_queue_restyle();
}

PackedStringArray VisualElement::get_classes() const {
	return Element::get_classes(this);
}

void VisualElement::set_inline_style(const String &p_style) {
	Element::set_inline_style(this, p_style);
	_queue_restyle();
}

String VisualElement::get_inline_style() const {
	return Element::get_inline_style(this);
}

void VisualElement::set_style_sheets(const TypedArray<StyleSheet> &p_sheets) {
	Element::set_style_sheets(this, p_sheets);
	_queue_restyle();
}

TypedArray<StyleSheet> VisualElement::get_style_sheets() const {
	return Element::get_style_sheets(this);
}

void VisualElement::add_to_class_list(const String &p_class) {
	Element::add_class(this, p_class);
	_queue_restyle();
}

void VisualElement::remove_from_class_list(const String &p_class) {
	Element::remove_class(this, p_class);
	_queue_restyle();
}

bool VisualElement::class_list_contains(const String &p_class) const {
	return Element::has_class(this, p_class);
}

void VisualElement::toggle_in_class_list(const String &p_class) {
	if (Element::has_class(this, p_class)) {
		remove_from_class_list(p_class);
	} else {
		add_to_class_list(p_class);
	}
}

Control *VisualElement::query(const String &p_selector) {
	return StyleEngine::query(this, p_selector);
}

TypedArray<Control> VisualElement::query_all(const String &p_selector) {
	return StyleEngine::query_all(this, p_selector);
}

void VisualElement::set_style_property(const String &p_property, const String &p_value) {
	Element::set_inline_property(this, p_property, p_value);
	_queue_restyle();
}

void VisualElement::refresh_styles() {
	StyleEngine::restyle(this);
}

void VisualElement::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_debug_style"), &VisualElement::get_debug_style);
	ClassDB::bind_method(D_METHOD("set_element_name", "name"), &VisualElement::set_element_name);
	ClassDB::bind_method(D_METHOD("get_element_name"), &VisualElement::get_element_name);
	ClassDB::bind_method(D_METHOD("set_classes", "classes"), &VisualElement::set_classes);
	ClassDB::bind_method(D_METHOD("get_classes"), &VisualElement::get_classes);
	ClassDB::bind_method(D_METHOD("set_inline_style", "style"), &VisualElement::set_inline_style);
	ClassDB::bind_method(D_METHOD("get_inline_style"), &VisualElement::get_inline_style);
	ClassDB::bind_method(D_METHOD("set_style_sheets", "style_sheets"), &VisualElement::set_style_sheets);
	ClassDB::bind_method(D_METHOD("get_style_sheets"), &VisualElement::get_style_sheets);

	ClassDB::bind_method(D_METHOD("add_to_class_list", "class_name"), &VisualElement::add_to_class_list);
	ClassDB::bind_method(D_METHOD("remove_from_class_list", "class_name"), &VisualElement::remove_from_class_list);
	ClassDB::bind_method(D_METHOD("class_list_contains", "class_name"), &VisualElement::class_list_contains);
	ClassDB::bind_method(D_METHOD("toggle_in_class_list", "class_name"), &VisualElement::toggle_in_class_list);
	ClassDB::bind_method(D_METHOD("query", "selector"), &VisualElement::query);
	ClassDB::bind_method(D_METHOD("query_all", "selector"), &VisualElement::query_all);
	ClassDB::bind_method(D_METHOD("set_style_property", "property", "value"), &VisualElement::set_style_property);
	ClassDB::bind_method(D_METHOD("refresh_styles"), &VisualElement::refresh_styles);
	ClassDB::bind_method(D_METHOD("request_layout"), &VisualElement::request_layout);
	ClassDB::bind_method(D_METHOD("_element_state_changed", "object_id", "state_bit", "on"), &VisualElement::_element_state_changed);
	ClassDB::bind_method(D_METHOD("_element_toggled", "on", "object_id"), &VisualElement::_element_toggled);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "element_name"), "set_element_name", "get_element_name");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "classes"), "set_classes", "get_classes");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "inline_style", PROPERTY_HINT_MULTILINE_TEXT), "set_inline_style", "get_inline_style");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "style_sheets", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("StyleSheet")), "set_style_sheets", "get_style_sheets");
}
