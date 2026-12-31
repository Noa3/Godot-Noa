/**************************************************************************/
/*  test_ui_toolkit.h                                                     */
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

#include "../ui_binding.h"
#include "../ui_document.h"
#include "../ui_list_view.h"
#include "../ui_min_max_slider.h"
#include "../ui_style.h"
#include "../ui_style_engine.h"
#include "../ui_transitions.h"
#include "../ui_tree_view.h"
#include "../uss_sheet.h"
#include "../visual_element.h"
#include "../visual_tree_asset.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/progress_bar.h"
#include "scene/gui/slider.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

using namespace UITK;

namespace TestUIToolkit {

static VisualElement *_box(VisualElement *p_parent, const String &p_style) {
	VisualElement *ve = memnew(VisualElement);
	Element::set_inline_style(ve, p_style);
	p_parent->add_child(ve);
	return ve;
}

static Ref<UIComputedStyle> _computed(Control *p_control) {
	return Element::get_style(p_control);
}

TEST_CASE("[UIToolkit] Values: lengths, colors and asset paths") {
	Length len;
	CHECK(parse_length("12px", len));
	CHECK(len.unit == Length::PX);
	CHECK(len.value == 12.0f);
	CHECK(parse_length("50%", len));
	CHECK(len.unit == Length::PERCENT);
	CHECK(len.resolve(200.0f) == 100.0f);
	CHECK(parse_length("auto", len));
	CHECK(len.unit == Length::AUTO);
	CHECK_FALSE(parse_length("12em", len));

	Color c;
	CHECK(parse_color("#ff0000", c));
	CHECK(c.is_equal_approx(Color(1, 0, 0)));
	CHECK(parse_color("rgba(0, 255, 0, 0.5)", c));
	CHECK(c.is_equal_approx(Color(0, 1, 0, 0.5)));
	CHECK(parse_color("white", c));
	CHECK(c.is_equal_approx(Color(1, 1, 1)));
	CHECK_FALSE(parse_color("notacolor", c));

	CHECK(resolve_asset_path("project://database/Assets/UI/main.uss?fileID=7433441132597879392&guid=abcdef&type=3#main", "res://x") == "res://Assets/UI/main.uss");
	CHECK(resolve_asset_path("project://database/Assets/My%20UI/Main%20Menu.png?fileID=2800000&guid=abcdef&type=3#Main%20Menu", "res://x") == "res://Assets/My UI/Main Menu.png");
	CHECK(resolve_asset_path("/Assets/UI/main.uss", "res://x") == "res://Assets/UI/main.uss");
	CHECK(resolve_asset_path("../img/a.png", "res://Assets/UI") == "res://Assets/img/a.png");
	CHECK(resolve_asset_path("res://a.png", "") == "res://a.png");
}

TEST_CASE("[UIToolkit] USS parsing") {
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse(R"(
		/* a comment { with brace } */
		Button, .primary > Label:hover { color: red; margin: 1px 2px 3px 4px; }
		#title.big { font-size: 20px !important; }
		:root { --accent: #00ff00; }
		.bad { width: banana; unknown-prop: 3px; }
	)");

	CHECK(sheet->get_rules().size() == 3); // .bad has no valid declaration left
	const Rule &first = sheet->get_rules()[0];
	REQUIRE(first.selectors.size() == 2);
	CHECK(first.selectors[0].parts.size() == 1);
	CHECK(first.selectors[0].parts[0].type == "Button");
	CHECK(first.selectors[1].parts.size() == 2);
	CHECK(first.selectors[1].combinators[0] == '>');
	CHECK(first.selectors[1].parts[1].states == STATE_HOVER);
	CHECK(first.declarations.size() == 2);

	const Rule &second = sheet->get_rules()[1];
	CHECK(second.selectors[0].parts[0].name == "title");
	CHECK(second.selectors[0].parts[0].classes[0] == "big");
	CHECK(second.declarations[0].important);
	CHECK(second.selectors[0].specificity > first.selectors[0].specificity);

	const PackedStringArray errors = sheet->get_errors();
	CHECK(errors.size() == 2);
	bool mentions_line = false;
	for (const String &e : errors) {
		mentions_line = mentions_line || e.contains(":6:");
	}
	CHECK_MESSAGE(mentions_line, "Errors carry the line of the declaration.");
}

TEST_CASE("[UIToolkit] Declarations") {
	UIComputedStyle s;
	DeclarationContext ctx;
	String error;
	CHECK(apply_declaration(s, "margin", "1px 2px 3px 4px", ctx, error));
	CHECK(s.margin[1].value == 1.0f); // top
	CHECK(s.margin[2].value == 2.0f); // right
	CHECK(s.margin[3].value == 3.0f); // bottom
	CHECK(s.margin[0].value == 4.0f); // left
	CHECK(apply_declaration(s, "flex", "1", ctx, error));
	CHECK(s.flex_grow == 1.0f);
	CHECK(s.flex_basis.unit == Length::PX);
	CHECK(apply_declaration(s, "border-radius", "4px", ctx, error));
	CHECK(s.border_radius[2] == 4.0f);
	CHECK(apply_declaration(s, "gap", "6px 8px", ctx, error));
	CHECK(s.row_gap == 6.0f);
	CHECK(s.column_gap == 8.0f);
	CHECK_FALSE(apply_declaration(s, "flex-direction", "diagonal", ctx, error));
	CHECK(error.contains("flex-direction"));

	HashMap<String, String> vars;
	vars["--x"] = "10px";
	String out;
	CHECK(substitute_variables("var(--x)", vars, out, error));
	CHECK(out == "10px");
	CHECK(substitute_variables("var(--y, 3px)", vars, out, error));
	CHECK(out == "3px");
	CHECK_FALSE(substitute_variables("var(--y)", vars, out, error));
}

TEST_CASE("[UIToolkit][SceneTree] UXML builds elements, classes and styles") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	const Error err = asset->parse(R"(
		<ui:UXML xmlns:ui="UnityEngine.UIElements" xmlns:uie="UnityEditor.UIElements">
			<ui:VisualElement name="panel" class="box wide" style="width: 200px; height: 100px;">
				<ui:Label name="title" text="Hello" class="big" />
				<ui:Button name="ok" text="OK" />
				<ui:ScrollView name="list">
					<ui:Label text="inside" />
				</ui:ScrollView>
			</ui:VisualElement>
		</ui:UXML>
	)");
	REQUIRE(err == OK);

	Control *root = asset->instantiate();
	REQUIRE(root != nullptr);
	Window *window = SceneTree::get_singleton()->get_root();
	window->add_child(root);

	Control *panel = StyleEngine::query(root, "#panel");
	REQUIRE(panel != nullptr);
	CHECK(Element::has_class(panel, "wide"));
	CHECK(Object::cast_to<VisualElement>(panel) != nullptr);

	Label *title = Object::cast_to<Label>(StyleEngine::query(root, "#title"));
	REQUIRE(title != nullptr);
	CHECK(title->get_text() == "Hello");
	CHECK(Object::cast_to<Button>(StyleEngine::query(root, "Button")) != nullptr);
	CHECK(StyleEngine::query_all(root, ".box Label").size() == 2);
	CHECK(StyleEngine::query_all(root, ".box > Label").size() == 1); // the second label sits inside the ScrollView

	Control *inside = StyleEngine::query(root, "#list Label");
	REQUIRE(inside != nullptr);
	CHECK(inside->get_parent() != nullptr);

	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] Cascade: specificity, inline, inheritance, variables, pseudo-classes") {
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse(R"(
		:root { --gap: 7px; --tint: #112233; }
		Label { color: #111111; }
		.a { color: #222222; margin-left: var(--gap); }
		#x { color: #333333; }
		.p { color: #444444; font-size: 30px; }
		Button { background-color: #000000; }
		Button:hover { background-color: #ffffff; }
	)");

	VisualElement *root = memnew(VisualElement);
	Element::set_root(root, true);
	Element::add_style_sheet(root, sheet);
	Element::add_class(root, "p");
	VisualElement *group = _box(root, "");
	Label *l1 = memnew(Label);
	group->add_child(l1);
	Label *l2 = memnew(Label);
	l2->add_child(memnew(Control));
	Element::add_class(l2, "a");
	Element::set_name(l2, "x");
	group->add_child(l2);
	Label *l3 = memnew(Label);
	Element::add_class(l3, "a");
	Element::set_inline_style(l3, "color: #555555");
	group->add_child(l3);
	Button *button = memnew(Button);
	group->add_child(button);

	SceneTree::get_singleton()->get_root()->add_child(root);
	StyleEngine::restyle(root);

	CHECK(_computed(l1)->color.is_equal_approx(Color::html("#111111")));
	CHECK_MESSAGE(_computed(l1)->font_size == 30.0f, "font-size is inherited from the root.");
	CHECK_MESSAGE(_computed(l2)->color.is_equal_approx(Color::html("#333333")), "An id beats a class.");
	CHECK(_computed(l2)->margin[0].value == 7.0f);
	CHECK_MESSAGE(_computed(l3)->color.is_equal_approx(Color::html("#555555")), "Inline style beats selectors.");

	CHECK(_computed(button)->background_color.is_equal_approx(Color::html("#000000")));
	Element::set_state_bit(button, STATE_HOVER, true);
	StyleEngine::restyle(button);
	CHECK(_computed(button)->background_color.is_equal_approx(Color::html("#ffffff")));
	Element::set_state_bit(button, STATE_HOVER, false);
	StyleEngine::restyle(button);
	CHECK(_computed(button)->background_color.is_equal_approx(Color::html("#000000")));

	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] Flex layout") {
	VisualElement *root = memnew(VisualElement);
	Window *window = SceneTree::get_singleton()->get_root();
	window->add_child(root);
	Element::set_inline_style(root, "flex-direction: row; width: 300px; height: 100px; padding: 10px");
	root->set_size(Size2(300, 100));

	VisualElement *a = _box(root, "width: 50px");
	VisualElement *b = _box(root, "flex-grow: 1");
	VisualElement *c = _box(root, "width: 50px; margin-left: 5px; height: 20px");
	StyleEngine::restyle(root);
	root->set_size(Size2(300, 100));
	SceneTree::get_singleton()->process(0);

	SUBCASE("Row, grow and padding") {
		CHECK(a->get_position().is_equal_approx(Point2(10, 10)));
		CHECK_MESSAGE(a->get_size().y == doctest::Approx(80), "align-items: stretch fills the cross axis inside the padding.");
		CHECK(b->get_position().x == doctest::Approx(60));
		// 280 content - 50 - 50 - 5 margin = 175
		CHECK(b->get_size().x == doctest::Approx(175));
		CHECK(c->get_position().x == doctest::Approx(10 + 50 + 175 + 5));
		CHECK_MESSAGE(c->get_size().y == doctest::Approx(20), "A fixed height is not stretched.");
	}

	SUBCASE("justify-content and align-items") {
		Element::set_inline_style(root, "flex-direction: row; width: 300px; height: 100px; justify-content: center; align-items: center");
		Element::set_inline_style(b, "width: 40px; height: 10px");
		StyleEngine::restyle(root);
		root->set_size(Size2(300, 100));
		SceneTree::get_singleton()->process(0);
		// a 50 + b 40 + c (5 + 50) = 145 wide, centered in 300.
		CHECK(a->get_position().x == doctest::Approx((300 - 145) / 2.0));
		CHECK(b->get_position().y == doctest::Approx(45));
	}

	SUBCASE("Column is the default, gap, reverse") {
		Element::set_inline_style(root, "width: 100px; height: 300px; gap: 10px");
		Element::set_inline_style(a, "height: 20px");
		Element::set_inline_style(b, "height: 30px");
		Element::set_inline_style(c, "height: 40px");
		StyleEngine::restyle(root);
		root->set_size(Size2(100, 300));
		SceneTree::get_singleton()->process(0);
		CHECK(a->get_position().y == doctest::Approx(0));
		CHECK(b->get_position().y == doctest::Approx(30));
		CHECK(c->get_position().y == doctest::Approx(70));
		CHECK_MESSAGE(b->get_size().x == doctest::Approx(100), "stretch in a column fills the width.");

		Element::set_inline_style(root, "width: 100px; height: 300px; flex-direction: column-reverse");
		StyleEngine::restyle(root);
		root->set_size(Size2(100, 300));
		SceneTree::get_singleton()->process(0);
		CHECK(a->get_position().y == doctest::Approx(280));
		CHECK(c->get_position().y == doctest::Approx(210));
	}

	SUBCASE("Shrink") {
		Element::set_inline_style(root, "flex-direction: row; width: 100px; height: 100px");
		Element::set_inline_style(a, "width: 80px");
		Element::set_inline_style(b, "width: 80px");
		Element::set_inline_style(c, "width: 40px");
		StyleEngine::restyle(root);
		root->set_size(Size2(100, 100));
		SceneTree::get_singleton()->process(0);
		// 200 wanted, 100 available: shrink 100 by base size weights 80:80:40.
		CHECK(a->get_size().x == doctest::Approx(80 - 40));
		CHECK(c->get_size().x == doctest::Approx(40 - 20));
	}

	SUBCASE("Wrap") {
		Element::set_inline_style(root, "flex-direction: row; flex-wrap: wrap; width: 100px; height: 200px");
		Element::set_inline_style(a, "width: 60px; height: 20px");
		Element::set_inline_style(b, "width: 60px; height: 20px");
		Element::set_inline_style(c, "width: 30px; height: 20px");
		StyleEngine::restyle(root);
		root->set_size(Size2(100, 200));
		SceneTree::get_singleton()->process(0);
		CHECK(b->get_position().is_equal_approx(Point2(0, 20)));
		CHECK(c->get_position().is_equal_approx(Point2(60, 20)));
	}

	SUBCASE("Absolute position and display none") {
		Element::set_inline_style(root, "width: 300px; height: 100px");
		Element::set_inline_style(a, "position: absolute; right: 10px; bottom: 5px; width: 40px; height: 20px");
		Element::set_inline_style(b, "display: none");
		Element::set_inline_style(c, "height: 30px");
		StyleEngine::restyle(root);
		root->set_size(Size2(300, 100));
		SceneTree::get_singleton()->process(0);
		CHECK(a->get_position().is_equal_approx(Point2(250, 75)));
		CHECK(a->get_size().is_equal_approx(Size2(40, 20)));
		CHECK_FALSE(b->is_visible());
		CHECK_MESSAGE(c->get_position().y == doctest::Approx(0), "Absolute and hidden children take no space.");
	}

	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] An auto-sized container grows to its children with a fixed size") {
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Element::set_inline_style(root, "width: 200px; height: 400px; align-items: flex-start");
	VisualElement *panel = _box(root, "padding: 5px");
	VisualElement *a = _box(panel, "height: 30px");
	VisualElement *b = _box(panel, "height: 40px");
	VisualElement *row = _box(panel, "flex-direction: row; width: 120px");
	VisualElement *c = _box(row, "height: 50px; width: 60px");
	StyleEngine::restyle(root);
	root->set_size(Size2(200, 400));
	SceneTree::get_singleton()->process(0);

	CHECK_MESSAGE(a->get_size().y == doctest::Approx(30), "A child with a fixed height is not squeezed by the auto-sized parent.");
	CHECK(b->get_size().y == doctest::Approx(40));
	CHECK(c->get_size().y == doctest::Approx(50));
	CHECK_MESSAGE(panel->get_size().y == doctest::Approx(5 + 30 + 40 + 50 + 5), "The container height is the sum of its children's heights.");
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] A ProgressBar and a Label keep a fixed height in a column") {
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse(".player { width: 320px; padding: 12px 16px; }\n.bar { height: 16px; margin: 3px 0; background-color: rgba(0, 0, 0, 0.55); border-radius: 8px; }");
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse("<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:VisualElement class=\"player\"><ui:Label text=\"Ada\"/><ui:ProgressBar name=\"hp\" class=\"bar\" value=\"50\"/><ui:ProgressBar name=\"mana\" class=\"bar\" value=\"20\"/></ui:VisualElement></ui:UXML>") == OK);
	VisualElement *root = asset->instantiate();
	REQUIRE(root != nullptr);
	Element::add_style_sheet(root, sheet);
	SceneTree::get_singleton()->get_root()->add_child(root);
	StyleEngine::restyle(root);
	root->set_size(Size2(400, 300));
	SceneTree::get_singleton()->process(0);
	Control *hp = StyleEngine::query(root, "#hp");
	REQUIRE(hp != nullptr);
	CHECK(Element::get_style(hp)->height.value == doctest::Approx(16));
	CHECK(hp->get_size().y == doctest::Approx(16));
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] UIDocument builds the tree and scales") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse(R"(<ui:UXML xmlns:ui="UnityEngine.UIElements"><ui:Label name="hello" text="Hi" /></ui:UXML>)") == OK);

	Ref<PanelSettings> settings;
	settings.instantiate();
	settings->set_scale_mode(PanelSettings::SCALE_WITH_SCREEN_SIZE);
	settings->set_reference_resolution(Vector2i(1000, 500));
	settings->set_screen_match_mode(PanelSettings::MATCH_WIDTH_OR_HEIGHT);
	settings->set_match(0.0f);
	CHECK(settings->compute_scale(Size2(2000, 500)) == doctest::Approx(2.0));
	settings->set_match(1.0f);
	CHECK(settings->compute_scale(Size2(2000, 500)) == doctest::Approx(1.0));

	UIDocument *doc = memnew(UIDocument);
	doc->set_visual_tree_asset(asset);
	doc->set_panel_settings(settings);
	SceneTree::get_singleton()->get_root()->add_child(doc);
	doc->set_size(Size2(800, 600));
	doc->rebuild();
	REQUIRE(doc->get_root_visual_element() != nullptr);
	CHECK(StyleEngine::query(doc->get_root_visual_element(), "#hello") != nullptr);
	memdelete(doc);
}

TEST_CASE("[UIToolkit][SceneTree] ListView survives its children being freed") {
	// A script can call Clear() or Remove on a list. The internal viewport and scroll bar are children like any other, so
	// they are freed while the list lives on, and the next layout pass must not read them.
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Element::set_inline_style(root, "width: 200px; height: 100px");
	root->set_size(Size2(200, 100));
	ListView *list = memnew(ListView);
	Element::set_inline_style(list, "height: 100px");
	list->set_fixed_item_height(20);
	root->add_child(list);
	Array items;
	for (int i = 0; i < 100; i++) {
		items.push_back(vformat("item %d", i));
	}
	list->set_items_source(items);
	StyleEngine::restyle(root);
	root->set_size(Size2(200, 100));
	SceneTree::get_singleton()->process(0);
	SceneTree::get_singleton()->process(0);
	REQUIRE(list->get_item_element(0) != nullptr);

	SUBCASE("Children freed at once") {
		while (list->get_child_count() > 0) {
			Node *child = list->get_child(0);
			list->remove_child(child);
			memdelete(child);
		}
		// Measuring, laying out and input right after, before anything could rebuild the parts.
		CHECK(list->get_minimum_size().y >= 20.0f);
		root->set_size(Size2(200, 100));
		list->set_size(Size2(200, 90));
		list->notification(Container::NOTIFICATION_SORT_CHILDREN);
		SceneTree::get_singleton()->process(0);
		SceneTree::get_singleton()->process(0);
		list->scroll_to_item(50);
		SceneTree::get_singleton()->process(0);
	}

	SUBCASE("Children removed and queued for deletion, like the C# Clear()") {
		while (list->get_child_count() > 0) {
			Node *child = list->get_child(0);
			list->remove_child(child);
			child->queue_free();
		}
		CHECK(list->get_minimum_size().y >= 20.0f);
		SceneTree::get_singleton()->process(0);
		SceneTree::get_singleton()->process(0);
		SceneTree::get_singleton()->process(0);
	}

	SUBCASE("Children only removed, then added back") {
		Vector<Node *> parts;
		while (list->get_child_count() > 0) {
			Node *child = list->get_child(0);
			list->remove_child(child);
			parts.push_back(child);
		}
		SceneTree::get_singleton()->process(0);
		SceneTree::get_singleton()->process(0);
		for (Node *part : parts) {
			if (part->get_parent() == nullptr) {
				memdelete(part);
			}
		}
	}

	// The list works again: new rows are bound and it scrolls.
	root->set_size(Size2(200, 100));
	SceneTree::get_singleton()->process(0);
	SceneTree::get_singleton()->process(0);
	list->scroll_to_item(0);
	SceneTree::get_singleton()->process(0);
	Label *first = Object::cast_to<Label>(list->get_item_element(0));
	REQUIRE(first != nullptr);
	CHECK(first->get_text() == "item 0");
	list->scroll_to_item(60);
	SceneTree::get_singleton()->process(0);
	CHECK(list->get_item_element(60) != nullptr);
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] UIDocument emits rebuilt for every new tree") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse(R"(<ui:UXML xmlns:ui="UnityEngine.UIElements"><ui:Label name="hello" text="Hi" /></ui:UXML>)") == OK);
	UIDocument *doc = memnew(UIDocument);
	doc->set_visual_tree_asset(asset);
	SceneTree::get_singleton()->get_root()->add_child(doc);
	SIGNAL_WATCH(doc, "rebuilt");
	doc->rebuild();
	Array expected;
	expected.push_back(Array());
	SIGNAL_CHECK("rebuilt", expected);
	SIGNAL_UNWATCH(doc, "rebuilt");
	memdelete(doc);
}

TEST_CASE("[UIToolkit][SceneTree] UIDocument survives a script freeing its root element") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse(R"(<ui:UXML xmlns:ui="UnityEngine.UIElements"><ui:Label name="hello" text="Hi" /></ui:UXML>)") == OK);
	UIDocument *doc = memnew(UIDocument);
	doc->set_visual_tree_asset(asset);
	SceneTree::get_singleton()->get_root()->add_child(doc);
	doc->set_size(Size2(800, 600));
	doc->rebuild();
	VisualElement *first_root = doc->get_root_visual_element();
	REQUIRE(first_root != nullptr);
	doc->remove_child(first_root);
	memdelete(first_root);
	CHECK(doc->get_root_visual_element() == nullptr);
	doc->set_data_source(Variant());
	doc->set_size(Size2(640, 480));
	doc->rebuild();
	REQUIRE(doc->get_root_visual_element() != nullptr);
	CHECK(StyleEngine::query(doc->get_root_visual_element(), "#hello") != nullptr);
	memdelete(doc);
}

#ifdef TOOLS_ENABLED
static Variant _double_it(const Variant &p_value) {
	return double(p_value) * 2.0;
}

static int list_selection_emitted = 0;
static void _count_selection_signal(const PackedInt32Array &) {
	list_selection_emitted++;
}

TEST_CASE("[UIToolkit][SceneTree] ListView virtualizes rows and keeps a selection") {
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Element::set_inline_style(root, "width: 200px; height: 100px");
	root->set_size(Size2(200, 100));

	ListView *list = memnew(ListView);
	Element::set_inline_style(list, "height: 100px");
	list->set_fixed_item_height(20);
	root->add_child(list);
	Array items;
	for (int i = 0; i < 1000; i++) {
		items.push_back(vformat("item %d", i));
	}
	list->set_items_source(items);
	StyleEngine::restyle(root);
	root->set_size(Size2(200, 100));
	SceneTree::get_singleton()->process(0);
	SceneTree::get_singleton()->process(0);

	// 100 px / 20 px = 5 rows in view; a few more exist for scrolling, nowhere near 1000.
	int row_count = 0;
	for (int i = 0; i < 1000; i++) {
		if (list->get_item_element(i) != nullptr) {
			row_count++;
		}
	}
	CHECK(row_count >= 5);
	CHECK(row_count <= 8);

	Label *first = Object::cast_to<Label>(list->get_item_element(0));
	REQUIRE(first != nullptr);
	CHECK(first->get_text() == "item 0");
	CHECK(list->get_item_element(500) == nullptr);

	SUBCASE("Scrolling binds the rows of the new range and reuses the controls") {
		list->scroll_to_item(500);
		SceneTree::get_singleton()->process(0);
		Label *shown = Object::cast_to<Label>(list->get_item_element(500));
		REQUIRE(shown != nullptr);
		CHECK(shown->get_text() == "item 500");
		CHECK(list->get_item_element(0) == nullptr);
		CHECK(list->get_item_element(499) != nullptr);
		// The last row of the list can be reached.
		list->scroll_to_item(999);
		SceneTree::get_singleton()->process(0);
		CHECK(Object::cast_to<Label>(list->get_item_element(999))->get_text() == "item 999");
		CHECK(Object::cast_to<Control>(list->get_item_element(999)->get_parent())->get_position().y + 20 <= 100.5f);
	}

	SUBCASE("Selection: single, multiple, signal, style class") {
		list_selection_emitted = 0;
		list->connect("selection_changed", callable_mp_static(&_count_selection_signal));
		list->set_selected_index(2);
		CHECK(list->get_selected_index() == 2);
		CHECK(list_selection_emitted == 1);
		Control *wrapper = Object::cast_to<Control>(list->get_item_element(2)->get_parent());
		CHECK(Element::has_class(wrapper, "unity-collection-view__item--selected"));

		list->set_selected_index(3);
		CHECK(list->get_selected_indices().size() == 1);
		CHECK_FALSE(Element::has_class(wrapper, "unity-collection-view__item--selected"));

		list->set_selection_type(ListView::SELECTION_MULTIPLE);
		PackedInt32Array pick;
		pick.push_back(1);
		pick.push_back(4);
		list->set_selected_indices(pick);
		CHECK(list->get_selected_indices() == pick);

		list->set_selection_type(ListView::SELECTION_NONE);
		CHECK(list->get_selected_indices().is_empty());
	}

	SUBCASE("Items changed: refresh_items rebinds, a shorter list drops the selection") {
		list->set_selected_index(900);
		items.resize(10);
		items[0] = "changed";
		list->refresh_items();
		SceneTree::get_singleton()->process(0);
		CHECK(list->get_selected_indices().is_empty());
		CHECK(Object::cast_to<Label>(list->get_item_element(0))->get_text() == "changed");
		CHECK(list->get_item_element(10) == nullptr);
	}

	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] ListView from UXML with an item template") {
	Ref<VisualTreeAsset> item;
	item.instantiate();
	item->parse_text("<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Label name=\"entry\" text=\"x\"/></ui:UXML>");
	REQUIRE(item->get_errors().is_empty());

	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	asset->parse_text("<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:ListView name=\"list\" fixed-item-height=\"30\" selection-type=\"Multiple\" show-alternating-row-backgrounds=\"ContentOnly\" style=\"height: 90px\"/></ui:UXML>");
	REQUIRE(asset->get_errors().is_empty());

	VisualElement *root = asset->instantiate();
	SceneTree::get_singleton()->get_root()->add_child(root);
	ListView *list = Object::cast_to<ListView>(root->query("#list"));
	REQUIRE(list != nullptr);
	CHECK(list->get_fixed_item_height() == doctest::Approx(30));
	CHECK(list->get_selection_type() == ListView::SELECTION_MULTIPLE);
	CHECK(list->get_show_alternating_row_backgrounds());

	list->set_item_template(item);
	Array items;
	items.push_back("a");
	items.push_back("b");
	items.push_back("c");
	list->set_items_source(items);
	StyleEngine::restyle(root);
	root->set_size(Size2(200, 200));
	SceneTree::get_singleton()->process(0);
	SceneTree::get_singleton()->process(0);

	Control *row1 = list->get_item_element(1);
	REQUIRE(row1 != nullptr);
	CHECK_MESSAGE(row1->get_parent_control()->get_size().y == doctest::Approx(30), "rows have the fixed height");
	CHECK(Element::has_class(Object::cast_to<Control>(row1->get_parent()), "unity-collection-view__item--alternative-background"));
	CHECK_FALSE(Element::has_class(Object::cast_to<Control>(list->get_item_element(0)->get_parent()), "unity-collection-view__item--alternative-background"));
	CHECK(Element::get_name(Object::cast_to<Control>(row1->get_child(0))) == "entry");

	memdelete(root);
}

TEST_CASE("[UIToolkit] Binding paths") {
	Dictionary player;
	player["name"] = "Ada";
	Array inventory;
	Dictionary sword;
	sword["id"] = 7;
	inventory.push_back(sword);
	player["items"] = inventory;
	Dictionary root;
	root["player"] = player;

	Variant value;
	CHECK(UITK::Binding::get_path_value(root, "player.name", value));
	CHECK(String(value) == "Ada");
	CHECK(UITK::Binding::get_path_value(root, "player.items[0].id", value));
	CHECK(int(value) == 7);
	CHECK_FALSE(UITK::Binding::get_path_value(root, "player.items[3].id", value));
	CHECK_FALSE(UITK::Binding::get_path_value(root, "player.nope", value));
	CHECK(UITK::Binding::get_path_value(root, "", value));

	CHECK(UITK::Binding::set_path_value(root, "player.items[0].id", 9));
	CHECK(int(sword["id"]) == 9);
	CHECK(UITK::Binding::set_path_value(root, "player.name", "Bo"));
	CHECK(String(player["name"]) == "Bo");
	CHECK_FALSE(UITK::Binding::set_path_value(root, "player.items[5]", 1));
}

TEST_CASE("[UIToolkit][SceneTree] Data binding from UXML: modes, inherited source and paths") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	asset->parse_text(R"(<ui:UXML xmlns:ui="UnityEngine.UIElements">
		<ui:VisualElement data-source-path="player">
			<ui:Label name="who"><Bindings><ui:DataBinding property="text" data-source-path="name" binding-mode="ToTarget"/></Bindings></ui:Label>
			<ui:Slider name="vol" low-value="0" high-value="10"><Bindings><ui:DataBinding property="value" data-source-path="volume"/></Bindings></ui:Slider>
			<ui:TextField name="field"><Bindings><ui:DataBinding property="value" data-source-path="name" binding-mode="TwoWay"/></Bindings></ui:TextField>
			<ui:Toggle name="flag"><Bindings><ui:DataBinding property="value" data-source-path="muted" binding-mode="ToSource"/></Bindings></ui:Toggle>
			<ui:Label name="once"><Bindings><ui:DataBinding property="text" data-source-path="name" binding-mode="ToTargetOnce"/></Bindings></ui:Label>
			<ui:VisualElement name="bar" style="width: 10px"><Bindings><ui:DataBinding property="style.width" data-source-path="volume" binding-mode="ToTarget"/></Bindings></ui:VisualElement>
		</ui:VisualElement>
	</ui:UXML>)");
	REQUIRE(asset->get_errors().is_empty());

	Dictionary player;
	player["name"] = "Ada";
	player["volume"] = 4.0;
	player["muted"] = false;
	Dictionary model;
	model["player"] = player;

	VisualElement *root = asset->instantiate();
	UITK::Binding::set_data_source(root, model);
	SceneTree::get_singleton()->get_root()->add_child(root);
	UITK::Binding::update(root);

	Label *who = Object::cast_to<Label>(root->query("#who"));
	HSlider *vol = Object::cast_to<HSlider>(root->query("#vol"));
	LineEdit *field = Object::cast_to<LineEdit>(root->query("#field"));
	CheckBox *flag = Object::cast_to<CheckBox>(root->query("#flag"));
	Label *once = Object::cast_to<Label>(root->query("#once"));
	Control *bar = Object::cast_to<Control>(root->query("#bar"));
	REQUIRE((who && vol && field && flag && once && bar));

	CHECK_MESSAGE(who->get_text() == "Ada", "the source path is the parent's 'player' + 'name'");
	CHECK(vol->get_value() == doctest::Approx(4.0));
	CHECK(field->get_text() == "Ada");
	CHECK(once->get_text() == "Ada");

	SUBCASE("Source to target") {
		player["name"] = "Bo";
		player["volume"] = 7.0;
		UITK::Binding::update(root);
		CHECK(who->get_text() == "Bo");
		CHECK(field->get_text() == "Bo");
		CHECK(vol->get_value() == doctest::Approx(7.0));
		CHECK_MESSAGE(once->get_text() == "Ada", "ToTargetOnce does not follow later changes");
		StyleEngine::restyle(root);
		CHECK(Element::get_style(bar)->width.value == doctest::Approx(7.0));
	}

	SUBCASE("Target to source (TwoWay and ToSource), ToTarget ignores edits") {
		field->set_text("Cy");
		flag->set_pressed(true);
		who->set_text("edited locally");
		UITK::Binding::update(root);
		CHECK(String(player["name"]) == "Cy");
		CHECK(bool(player["muted"]) == true);
		CHECK_MESSAGE(who->get_text() == "edited locally", "ToTarget only writes when the source changes");
		UITK::Binding::update(root);
		CHECK_MESSAGE(who->get_text() == "Cy", "the label follows the source that the text field changed");
		who->set_text("edited again");
		UITK::Binding::update(root);
		CHECK_MESSAGE(who->get_text() == "edited again", "the edit made to the target does not bounce back");
		player["name"] = "Di";
		UITK::Binding::update(root);
		CHECK(who->get_text() == "Di");
		CHECK(field->get_text() == "Di");
	}

	SUBCASE("A new data source replaces the old one") {
		Dictionary other_player;
		other_player["name"] = "Zed";
		other_player["volume"] = 1.0;
		other_player["muted"] = true;
		Dictionary other;
		other["player"] = other_player;
		UITK::Binding::set_data_source(root, other);
		UITK::Binding::update(root);
		// The hashes differ from the last values, so the target follows; the old source is not written.
		CHECK(who->get_text() == "Zed");
		CHECK(String(player["name"]) == "Ada");
	}

	const ObjectID root_id = root->get_instance_id();
	memdelete(root);
	CHECK(UITK::Binding::get_binding_count(root_id) == 0);
}

TEST_CASE("[UIToolkit][SceneTree] Binding from code, converters, and bound ListView rows") {
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Label *label = memnew(Label);
	root->add_child(label);
	ProgressBar *bar = memnew(ProgressBar);
	root->add_child(bar);

	Dictionary model;
	model["hp"] = 30;
	model["max"] = 120;
	UITK::Binding::set_data_source(root, model);
	UITK::Binding::add_binding(label, "text", "hp", UITK::Binding::MODE_TO_TARGET);
	UITK::Binding::add_binding(bar, "value", "hp", UITK::Binding::MODE_TO_TARGET, callable_mp_static(&_double_it));
	UITK::Binding::update(root);
	CHECK(label->get_text() == "30");
	CHECK(bar->get_value() == doctest::Approx(60));
	CHECK(UITK::Binding::get_binding_count(label) == 1);

	model["hp"] = 45;
	UITK::Binding::update(root);
	CHECK(label->get_text() == "45");
	CHECK(bar->get_value() == doctest::Approx(90));

	UITK::Binding::clear_bindings(label);
	model["hp"] = 50;
	UITK::Binding::update(root);
	CHECK_MESSAGE(label->get_text() == "45", "cleared bindings stop");

	Ref<VisualTreeAsset> row;
	row.instantiate();
	row->parse_text(R"(<ui:UXML xmlns:ui="UnityEngine.UIElements"><ui:Label name="n"><Bindings><ui:DataBinding property="text" data-source-path="name"/></Bindings></ui:Label></ui:UXML>)");
	REQUIRE(row->get_errors().is_empty());
	ListView *list = memnew(ListView);
	Element::set_inline_style(list, "height: 60px");
	list->set_fixed_item_height(20);
	list->set_item_template(row);
	root->add_child(list);
	Array items;
	for (int i = 0; i < 50; i++) {
		Dictionary item;
		item["name"] = vformat("entry %d", i);
		items.push_back(item);
	}
	list->set_items_source(items);
	StyleEngine::restyle(root);
	root->set_size(Size2(200, 200));
	SceneTree::get_singleton()->process(0);
	SceneTree::get_singleton()->process(0);
	Control *first = list->get_item_element(0);
	REQUIRE(first != nullptr);
	Label *n = Object::cast_to<Label>(first->find_child("n", true, false));
	REQUIRE(n != nullptr);
	CHECK_MESSAGE(n->get_text() == "entry 0", "each row's bindings read from its own item");

	Dictionary changed = items[0];
	changed["name"] = "renamed";
	SceneTree::get_singleton()->process(0);
	CHECK_MESSAGE(n->get_text() == "renamed", "a change inside an item reaches the row");

	list->scroll_to_item(40);
	SceneTree::get_singleton()->process(0);
	Control *shown = list->get_item_element(40);
	REQUIRE(shown != nullptr);
	CHECK(Object::cast_to<Label>(shown->find_child("n", true, false))->get_text() == "entry 40");

	memdelete(root);
}

TEST_CASE("[UIToolkit] Transform, transition and text declarations") {
	UIComputedStyle s;
	DeclarationContext ctx;
	String error;
	CHECK(apply_declaration(s, "translate", "10px 20%", ctx, error));
	CHECK(s.translate[0].unit == Length::PX);
	CHECK(s.translate[1].unit == Length::PERCENT);
	CHECK(apply_declaration(s, "rotate", "0.25turn", ctx, error));
	CHECK(s.rotate == doctest::Approx(90.0));
	CHECK(apply_declaration(s, "rotate", "3.14159rad", ctx, error));
	CHECK(s.rotate == doctest::Approx(180.0).epsilon(0.001));
	CHECK(apply_declaration(s, "scale", "1.5", ctx, error));
	CHECK(s.scale[1] == 1.5f);
	CHECK(apply_declaration(s, "scale", "2 3", ctx, error));
	CHECK(s.scale[0] == 2.0f);
	CHECK(s.scale[1] == 3.0f);
	CHECK(apply_declaration(s, "transform-origin", "left top", ctx, error));
	CHECK(s.transform_origin[0].value == 0.0f);
	CHECK(apply_declaration(s, "transform-origin", "10px 50%", ctx, error));
	CHECK(s.transform_origin[0].unit == Length::PX);
	CHECK_FALSE(apply_declaration(s, "rotate", "sideways", ctx, error));

	CHECK(apply_declaration(s, "transition", "opacity 0.3s ease-out 100ms, scale 200ms linear", ctx, error));
	const Vector<Transition> t = s.get_transitions();
	REQUIRE(t.size() == 2);
	CHECK(t[0].property == "opacity");
	CHECK(t[0].duration == doctest::Approx(0.3));
	CHECK(t[0].delay == doctest::Approx(0.1));
	CHECK(t[0].easing == "ease-out");
	CHECK(t[1].property == "scale");
	CHECK(t[1].duration == doctest::Approx(0.2));
	CHECK(apply_declaration(s, "transition-property", "all", ctx, error));
	CHECK(apply_declaration(s, "transition-duration", "1s", ctx, error));
	CHECK(s.get_transitions().size() == 1);
	CHECK(s.get_transitions()[0].property == "all");
	CHECK(s.get_transitions()[0].duration == doctest::Approx(1.0));
	CHECK_FALSE(apply_declaration(s, "transition-timing-function", "wobbly", ctx, error));

	CHECK(apply_declaration(s, "text-shadow", "2px 3px 1px #000000", ctx, error));
	CHECK(s.text_shadow_offset == Vector2(2, 3));
	CHECK(s.text_shadow_color.a == 1.0f);
	CHECK(apply_declaration(s, "-unity-text-outline", "2px red", ctx, error));
	CHECK(s.text_outline_width == 2.0f);
	CHECK(apply_declaration(s, "text-overflow", "ellipsis", ctx, error));
	CHECK(s.text_overflow_ellipsis);

	CHECK(Transitions::ease("linear", 0.25f) == doctest::Approx(0.25));
	CHECK(Transitions::ease("ease", 0.0f) == doctest::Approx(0.0).epsilon(0.01));
	CHECK(Transitions::ease("ease", 1.0f) == doctest::Approx(1.0).epsilon(0.01));
	CHECK(Transitions::ease("ease-in", 0.5f) < 0.5f);
	CHECK(Transitions::ease("ease-out", 0.5f) > 0.5f);
	CHECK(Transitions::ease("ease-out-bounce", 1.0f) == doctest::Approx(1.0));
	CHECK(Transitions::ease("cubic-bezier(0,0,1,1)", 0.3f) == doctest::Approx(0.3).epsilon(0.01));
}

TEST_CASE("[UIToolkit] background-size, -position and -repeat declarations") {
	UIComputedStyle s;
	DeclarationContext ctx;
	String error;
	CHECK(s.background_size_mode == BGSIZE_NONE);
	CHECK(apply_declaration(s, "background-size", "cover", ctx, error));
	CHECK(s.background_size_mode == BGSIZE_COVER);
	CHECK(apply_declaration(s, "background-size", "contain", ctx, error));
	CHECK(s.background_size_mode == BGSIZE_CONTAIN);
	CHECK(apply_declaration(s, "background-size", "32px 16px", ctx, error));
	CHECK(s.background_size_mode == BGSIZE_LENGTH);
	CHECK(s.background_size[0].value == 32.0f);
	CHECK(s.background_size[1].value == 16.0f);
	CHECK(apply_declaration(s, "background-size", "50%", ctx, error));
	CHECK(s.background_size[0].unit == Length::PERCENT);
	CHECK_FALSE(s.background_size[1].is_definite());
	CHECK_FALSE(apply_declaration(s, "background-size", "huge", ctx, error));

	// Only a reference to the sprite (fileID 21300000) uses the sprite border; one to the texture does not.
	CHECK(apply_declaration(s, "background-image", "url(\"project://database/Assets/UI/Logo.png?fileID=2800000&guid=0123#Logo\")", ctx, error));
	CHECK_FALSE(s.background_is_sprite);
	CHECK(apply_declaration(s, "background-image", "url(\"project://database/Assets/UI/Logo.png?fileID=21300000&guid=0123#Logo\")", ctx, error));
	CHECK(s.background_is_sprite);

	CHECK(apply_declaration(s, "background-position", "left top", ctx, error));
	CHECK(s.background_position_set);
	CHECK(s.background_position[0].value == 0.0f);
	CHECK(s.background_position[1].value == 0.0f);
	CHECK(apply_declaration(s, "background-position", "right bottom", ctx, error));
	CHECK(s.background_position[0].value == 100.0f);
	CHECK(s.background_position[1].value == 100.0f);
	CHECK(apply_declaration(s, "background-position", "10px 20px", ctx, error));
	CHECK(s.background_position[0].unit == Length::PX);
	CHECK(s.background_position[1].value == 20.0f);
	CHECK(apply_declaration(s, "background-position", "bottom left", ctx, error)); // keywords may come in either order
	CHECK(s.background_position[0].value == 0.0f);
	CHECK(s.background_position[1].value == 100.0f);
	CHECK(apply_declaration(s, "background-position-x", "25%", ctx, error));
	CHECK(s.background_position[0].value == 25.0f);
	CHECK(s.background_position[1].value == 100.0f);
	CHECK_FALSE(apply_declaration(s, "background-position", "left right", ctx, error));
	// The form Unity itself writes: a keyword with an offset from that edge.
	CHECK(apply_declaration(s, "background-position-x", "left 0", ctx, error));
	CHECK(s.background_position[0].value == 0.0f);
	CHECK(apply_declaration(s, "background-position-y", "top 0", ctx, error));
	CHECK(s.background_position[1].value == 0.0f);
	CHECK(apply_declaration(s, "background-position-x", "left 12px", ctx, error));
	CHECK(s.background_position[0].unit == Length::PX);
	CHECK(s.background_position[0].value == 12.0f);
	CHECK(apply_declaration(s, "background-position-x", "right 0", ctx, error));
	CHECK(s.background_position[0].value == 100.0f);
	CHECK(apply_declaration(s, "background-position-y", "center", ctx, error));
	CHECK(s.background_position[1].value == 50.0f);
	CHECK(apply_declaration(s, "background-position", "left 4px top 8px", ctx, error));
	CHECK(s.background_position[0].value == 4.0f);
	CHECK(s.background_position[1].value == 8.0f);

	CHECK(apply_declaration(s, "-unity-slice-type", "tiled", ctx, error));
	CHECK(s.slice_tiled);
	CHECK(apply_declaration(s, "-unity-slice-type", "sliced", ctx, error));
	CHECK_FALSE(s.slice_tiled);
	CHECK_FALSE(apply_declaration(s, "-unity-slice-type", "round", ctx, error));

	CHECK(apply_declaration(s, "background-repeat", "repeat-x", ctx, error));
	CHECK(s.background_repeat[0]);
	CHECK_FALSE(s.background_repeat[1]);
	CHECK(apply_declaration(s, "background-repeat", "repeat", ctx, error));
	CHECK(s.background_repeat[1]);
	CHECK(apply_declaration(s, "background-repeat", "no-repeat repeat", ctx, error));
	CHECK_FALSE(s.background_repeat[0]);
	CHECK(s.background_repeat[1]);
	CHECK_FALSE(apply_declaration(s, "background-repeat", "sometimes", ctx, error));

	UIComputedStyle copy;
	copy.copy_from(s);
	CHECK(copy.background_repeat[1]);
	CHECK(copy.background_position[1].value == 8.0f);
}

TEST_CASE("[UIToolkit][SceneTree] Field labels, MinMaxSlider and TreeView from UXML") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse(R"(
		<ui:UXML xmlns:ui="UnityEngine.UIElements">
			<ui:TextField name="who" label="Name" value="Ada" />
			<ui:Slider name="vol" label="Volume" low-value="0" high-value="10" value="3" />
			<ui:IntegerField name="count" label="Count" value="4" />
			<ui:TextField name="plain" value="x" />
			<ui:MinMaxSlider name="range" label="Range" low-limit="0" high-limit="100" min-value="20" max-value="60" />
			<ui:TreeView name="tree" fixed-item-height="20" style="height: 100px;" />
		</ui:UXML>
	)") == OK);
	Control *root = asset->instantiate();
	REQUIRE(root != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);

	LineEdit *who = Object::cast_to<LineEdit>(StyleEngine::query(root, "#who"));
	REQUIRE(who != nullptr);
	CHECK(who->get_text() == "Ada");
	Control *row = Object::cast_to<Control>(who->get_parent());
	REQUIRE(row != nullptr);
	CHECK(Element::has_class(row, "unity-base-field"));
	CHECK(Element::get_type(row) == "BaseField");
	CHECK(Element::has_class(who, "unity-base-field__input"));
	Label *caption = Object::cast_to<Label>(StyleEngine::query(row, ".unity-base-field__label"));
	REQUIRE(caption != nullptr);
	CHECK(caption->get_text() == "Name");
	CHECK(Object::cast_to<HSlider>(StyleEngine::query(root, "#vol")) != nullptr);
	CHECK(Object::cast_to<Label>(StyleEngine::query(root, "#vol")) == nullptr);
	CHECK(StyleEngine::query_all(root, ".unity-base-field").size() == 4);
	LineEdit *plain = Object::cast_to<LineEdit>(StyleEngine::query(root, "#plain"));
	REQUIRE(plain != nullptr);
	CHECK_FALSE(Element::has_class(plain->get_parent_control(), "unity-base-field"));

	MinMaxSlider *range = Object::cast_to<MinMaxSlider>(StyleEngine::query(root, "#range"));
	REQUIRE(range != nullptr);
	CHECK(range->get_value() == Vector2(20, 60));
	CHECK(range->get_low_limit() == 0.0f);
	CHECK(range->get_high_limit() == 100.0f);
	// Values stay inside the limits and the thumbs never cross.
	range->set_value(Vector2(-5, 500));
	CHECK(range->get_value() == Vector2(0, 100));
	range->set_value(Vector2(70, 30));
	CHECK(range->get_value() == Vector2(30, 70));
	range->set_min_value(90);
	CHECK(range->get_min_value() == 70.0f);

	TreeView *tree = Object::cast_to<TreeView>(StyleEngine::query(root, "#tree"));
	REQUIRE(tree != nullptr);
	CHECK(Element::get_type(tree) == "TreeView");
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] MinMaxSlider reacts to the mouse") {
	MinMaxSlider *slider = memnew(MinMaxSlider);
	SceneTree::get_singleton()->get_root()->add_child(slider);
	slider->set_size(Size2(212, 20));
	slider->set_low_limit(0);
	slider->set_high_limit(100);
	slider->set_value(Vector2(25, 75));
	SIGNAL_WATCH(slider, "value_changed");
	// The track runs from x=6 to x=206 for 0..100, so one unit is 2 px.
	auto button = [&](float p_x, bool p_pressed) {
		Ref<InputEventMouseButton> ev;
		ev.instantiate();
		ev->set_button_index(MouseButton::LEFT);
		ev->set_pressed(p_pressed);
		ev->set_position(Point2(p_x, 10));
		slider->gui_input(ev);
	};
	auto motion = [&](float p_x) {
		Ref<InputEventMouseMotion> ev;
		ev.instantiate();
		ev->set_position(Point2(p_x, 10));
		slider->gui_input(ev);
	};
	button(56, true); // the low thumb is at 6 + 25 * 2 = 56
	motion(106); // 50
	button(106, false);
	CHECK(slider->get_value().x == doctest::Approx(50.0).epsilon(0.02));
	CHECK(slider->get_value().y == 75.0f);
	button(206, true); // the high thumb is at 6 + 75 * 2 = 156, a click on the free track moves the nearer thumb
	button(206, false);
	CHECK(slider->get_value().y == doctest::Approx(100.0));
	CHECK_FALSE(SignalWatcher::get_singleton()->check_false("value_changed"));
	SIGNAL_DISCARD("value_changed");
	motion(10); // no button held: nothing moves
	CHECK(slider->get_value().x == doctest::Approx(50.0).epsilon(0.02));
	SIGNAL_CHECK_FALSE("value_changed");
	SIGNAL_UNWATCH(slider, "value_changed");
	memdelete(slider);
}

TEST_CASE("[UIToolkit][SceneTree] TreeView expands, collapses and keeps the selection") {
	TreeView *tree = memnew(TreeView);
	SceneTree::get_singleton()->get_root()->add_child(tree);
	tree->set_size(Size2(200, 200));
	Array leaf_a, leaf_b, root_children;
	{
		Dictionary a;
		a["id"] = 11;
		a["data"] = "Sword";
		Dictionary b;
		b["id"] = 12;
		b["data"] = "Shield";
		leaf_a.push_back(a);
		leaf_a.push_back(b);
		Dictionary c;
		c["data"] = "Potion";
		leaf_b.push_back(c);
		Dictionary gear;
		gear["id"] = 1;
		gear["data"] = "Gear";
		gear["children"] = leaf_a;
		Dictionary consumables;
		consumables["id"] = 2;
		consumables["data"] = "Consumables";
		consumables["children"] = leaf_b;
		root_children.push_back(gear);
		root_children.push_back(consumables);
	}
	tree->set_root_items(root_children);
	SceneTree::get_singleton()->process(0);
	// Collapsed: only the two top-level rows.
	CHECK(tree->get_items_source().size() == 2);
	REQUIRE_MESSAGE(tree->get_item_element(0) != nullptr, "Rows are created for the visible items.");
	Label *first = Object::cast_to<Label>(tree->get_item_element(0)->get_child(2));
	REQUIRE(first != nullptr);
	CHECK(first->get_text() == "Gear");
	CHECK(tree->get_id_for_index(1) == 2);
	CHECK(tree->has_children(1));
	CHECK_FALSE(tree->has_children(11));

	SIGNAL_WATCH(tree, "item_expanded_changed");
	tree->expand_item(1);
	CHECK(tree->is_expanded(1));
	CHECK(tree->get_items_source().size() == 4);
	CHECK(tree->get_data_for_index(1) == "Sword");
	CHECK(tree->get_depth_for_index(1) == 1);
	CHECK(tree->get_index_for_id(2) == 3);
	CHECK(tree->get_parent_id(12) == 1);

	tree->set_selected_id(2);
	CHECK(tree->get_selected_id() == 2);
	tree->collapse_item(1);
	CHECK(tree->get_items_source().size() == 2);
	CHECK_MESSAGE(tree->get_selected_id() == 2, "The selection follows the item, not the row index.");
	CHECK(tree->get_selected_index() == 1);
	{
		Array args, opened, closed;
		opened.push_back(1);
		opened.push_back(true);
		closed.push_back(1);
		closed.push_back(false);
		args.push_back(opened);
		args.push_back(closed);
		SIGNAL_CHECK("item_expanded_changed", args);
	}
	SIGNAL_UNWATCH(tree, "item_expanded_changed");

	// An item below a collapsed parent is opened by selecting it.
	tree->set_selected_id(12);
	CHECK(tree->is_expanded(1));
	CHECK(tree->get_selected_id() == 12);
	// An id that was generated for the item without one does not collide with explicit ids.
	const int potion = tree->get_id_for_index(tree->get_items_source().size() - 1);
	tree->expand_all();
	CHECK(tree->get_items_source().size() == 5);
	CHECK(tree->get_id_for_index(4) != 1);
	CHECK(tree->get_id_for_index(4) != 11);
	(void)potion;
	tree->collapse_all();
	CHECK(tree->get_items_source().size() == 2);
	memdelete(tree);
}

TEST_CASE("[UIToolkit][SceneTree] Transforms apply after layout and do not move siblings") {
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Element::set_inline_style(root, "flex-direction: row; width: 300px; height: 100px");
	VisualElement *a = _box(root, "width: 50px; height: 50px; translate: 10px 5px; scale: 2; rotate: 90deg");
	VisualElement *b = _box(root, "width: 50px; height: 50px");
	StyleEngine::restyle(root);
	root->set_size(Size2(300, 100));
	SceneTree::get_singleton()->process(0);

	CHECK(a->get_position().x == doctest::Approx(10));
	CHECK(a->get_position().y == doctest::Approx(5));
	CHECK(a->get_scale().x == doctest::Approx(2));
	CHECK(a->get_rotation() == doctest::Approx(Math::PI / 2).epsilon(0.001));
	CHECK_MESSAGE(a->get_pivot_offset().is_equal_approx(Vector2(25, 25)), "The origin defaults to the center.");
	CHECK_MESSAGE(b->get_position().x == doctest::Approx(50), "The sibling stays where the layout put it.");
	CHECK(b->get_scale().x == doctest::Approx(1));

	Element::set_inline_style(a, "width: 50px; height: 50px");
	StyleEngine::restyle(root);
	SceneTree::get_singleton()->process(0);
	CHECK(a->get_position().x == doctest::Approx(0));
	CHECK(a->get_rotation() == doctest::Approx(0));
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] Transitions animate to the target and land on it") {
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse(".box { opacity: 1; transition: opacity 0.2s linear, translate 0.2s linear; }\n.box:hover { opacity: 0.2; translate: 100px 0; }");
	Element::add_style_sheet(root, sheet);
	VisualElement *box = _box(root, "width: 50px; height: 50px");
	Element::add_class(box, "box");
	StyleEngine::restyle(root);
	root->set_size(Size2(300, 100));
	SceneTree::get_singleton()->process(0);
	CHECK(box->get_modulate().a == doctest::Approx(1));
	CHECK_FALSE(Transitions::is_animating(box));

	Element::set_state_bit(box, STATE_HOVER, true);
	StyleEngine::restyle(box);
	CHECK(Transitions::is_animating(box));
	CHECK_MESSAGE(box->get_modulate().a > 0.9f, "The animation starts at the old value.");
	const Ref<UIComputedStyle> target = Element::get_style(box);
	CHECK_MESSAGE(target->opacity == doctest::Approx(0.2), "The computed style is the target, the displayed one is interpolated.");

	OS::get_singleton()->delay_usec(100000);
	Transitions::tick();
	const float mid = box->get_modulate().a;
	CHECK(mid < 0.9f);
	CHECK(mid > 0.2f);

	OS::get_singleton()->delay_usec(150000);
	Transitions::tick();
	CHECK(box->get_modulate().a == doctest::Approx(0.2));
	CHECK_FALSE(Transitions::is_animating(box));
	SceneTree::get_singleton()->process(0);
	CHECK(box->get_position().x == doctest::Approx(100));

	// Hover ends: it animates back, and a new hover in the middle restarts from the current value.
	Element::set_state_bit(box, STATE_HOVER, false);
	StyleEngine::restyle(box);
	CHECK(Transitions::is_animating(box));
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] State pseudo-classes work for elements created in code") {
	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse("Button { opacity: 1; }\nButton:focus { opacity: 0.5; }");
	Element::add_style_sheet(root, sheet);
	Button *button = memnew(Button);
	Element::set_type(button, "Button");
	button->set_focus_mode(Control::FOCUS_ALL);
	root->add_child(button);
	StyleEngine::restyle(root);
	root->set_size(Size2(100, 100));
	CHECK(button->get_modulate().a == doctest::Approx(1));
	button->grab_focus();
	SceneTree::get_singleton()->process(0);
	CHECK_MESSAGE(button->get_modulate().a == doctest::Approx(0.5), "focus_entered restyles the element.");
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] A plain Button draws its background image and keeps a transparent Godot box") {
	Ref<Image> img = Image::create_empty(8, 8, false, Image::FORMAT_RGBA8);
	img->fill(Color(1, 0, 0, 1));
	const String path = "user://uitk_button_frame.tres";
	CHECK(ResourceSaver::save(ImageTexture::create_from_image(img), path) == OK);

	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse("Button { background-image: url(\"" + path + "\"); background-color: #336699; border-width: 2px; }\nLabel { background-color: #ff0000; }");
	Element::add_style_sheet(root, sheet);
	Button *button = memnew(Button);
	Element::set_type(button, "Button");
	root->add_child(button);
	Label *label = memnew(Label);
	Element::set_type(label, "Label");
	root->add_child(label);
	StyleEngine::restyle(root);

	CHECK_MESSAGE(button->has_meta("_uitk_background"), "The control paints the image itself.");
	CHECK(button->get_child_count(false) == 0);
	CHECK_MESSAGE(button->get_child_count(true) == 1, "Through an internal child drawn behind the button, so the text stays on top.");
	CHECK(Object::cast_to<Control>(button->get_child(0, true))->is_draw_behind_parent_enabled());
	const Ref<StyleBoxFlat> normal = button->get_theme_stylebox("normal");
	REQUIRE(normal.is_valid());
	CHECK_MESSAGE(normal->get_bg_color().a == 0.0f, "The Godot box does not cover the image.");
	CHECK(normal->get_content_margin(SIDE_LEFT) >= 2.0f);
	CHECK_MESSAGE(!label->has_meta("_uitk_background"), "No image, nothing attached.");
	memdelete(root);
}

TEST_CASE("[UIToolkit][SceneTree] A 2:1 picture with scale-to-fit, sliced type without slices and left/top position is fitted") {
	Ref<Image> img = Image::create_empty(64, 32, false, Image::FORMAT_RGBA8);
	img->fill(Color(0, 1, 0, 1));
	const String path = "user://uitk_logo_2to1.tres";
	CHECK(ResourceSaver::save(ImageTexture::create_from_image(img), path) == OK);

	VisualElement *root = memnew(VisualElement);
	SceneTree::get_singleton()->get_root()->add_child(root);
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse(String("VisualElement { background-image: url(\"") + path + "\"); -unity-background-scale-mode: scale-to-fit; -unity-slice-type: sliced; background-position-x: left 0; background-position-y: top 0; }");
	Element::add_style_sheet(root, sheet);
	Element::set_type(root, "VisualElement");
	StyleEngine::restyle(root);
	root->set_size(Size2(1000, 416.9f));
	const Dictionary info = root->get_debug_style();
	CHECK(bool(info["has_image"]));
	CHECK_FALSE(info.has("slice")); // all slice values are 0: the normal scale mode applies
	const Rect2 image = info["image_rect"];
	CHECK(image.position.x == doctest::Approx(0.0f));
	CHECK(image.position.y == doctest::Approx(0.0f));
	CHECK(image.size.x == doctest::Approx(833.8f).epsilon(0.001));
	CHECK(image.size.y == doctest::Approx(416.9f).epsilon(0.001));
	memdelete(root);
}

TEST_CASE("[UIToolkit] Saving keeps the original text of everything that was not edited") {
	const String source = String("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n") +
			"<engine:UXML xmlns:engine=\"UnityEngine.UIElements\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" xsi:noNamespaceSchemaLocation=\"../UIElementsSchema/UIElements.xsd\">\n" +
			"    <!-- header -->\n" +
			"    <Style src=\"a.uss\" />\n" +
			"    <engine:VisualElement name=\"a\"   class=\"x\">\n" +
			"        <engine:Label text=\"Hi\" /><engine:Label text=\"Two\" />\n" +
			"        <Bindings><engine:DataBinding property=\"text\" /></Bindings>\n" +
			"    </engine:VisualElement>\n" +
			"</engine:UXML>\n";
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse(source) == OK);
	REQUIRE(asset->get_node_count() == 7);
	CHECK_MESSAGE(asset->serialize() == source, "Nothing edited: the text comes back byte for byte.");

	asset->set_node_attribute(3, "text", "Hello & <you>");
	CHECK(asset->serialize() == source.replace("text=\"Hi\"", "text=\"Hello &amp; &lt;you&gt;\""));

	asset->set_node_attribute(3, "text", "Hi");
	CHECK_MESSAGE(asset->serialize() == source, "Editing back to the old value leaves no trace.");

	asset->set_node_attribute(4, "name", "second");
	CHECK(asset->serialize() == source.replace("<engine:Label text=\"Two\" />", "<engine:Label text=\"Two\" name=\"second\" />"));
	asset->set_node_attribute(4, "name", "");

	asset->set_node_attribute(2, "class", "");
	CHECK(asset->serialize() == source.replace("name=\"a\"   class=\"x\">", "name=\"a\">"));
	asset->set_node_attribute(2, "class", "x");

	// A new element is written like its neighbours: same prefix, same indentation, on its own line.
	const int button = asset->add_node(2, "Button", 2);
	asset->set_node_attribute(button, "text", "Go");
	CHECK(asset->serialize() == source.replace("        <Bindings>", "        <engine:Button text=\"Go\" />\n        <Bindings>"));

	// Removing an element takes its text with it and leaves the rest alone.
	asset->remove_node(button);
	asset->remove_node(5);
	CHECK(asset->serialize() == source.replace("        <Bindings><engine:DataBinding property=\"text\" /></Bindings>\n", ""));

	// An element without children gets some, and loses them again.
	Ref<VisualTreeAsset> second;
	second.instantiate();
	REQUIRE(second->parse(source) == OK);
	const int child = second->add_node(3, "Label");
	second->set_node_attribute(child, "text", "in");
	const String grown = second->serialize();
	CHECK(grown.contains("<engine:Label text=\"Hi\">\n            <engine:Label text=\"in\" />\n        </engine:Label>"));
	Ref<VisualTreeAsset> reread;
	reread.instantiate();
	REQUIRE(reread->parse(grown) == OK);
	CHECK(reread->get_node_count() == 8);
	second->remove_node(child);
	CHECK_MESSAGE(second->serialize() == source, "Children that were added and removed again leave the element as it was.");
}

TEST_CASE("[UIToolkit] Editing a UXML asset and writing it back") {
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse("<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:VisualElement name=\"a\" class=\"x y\"><ui:Label text=\"Hi &amp; bye\"/></ui:VisualElement></ui:UXML>") == OK);
	CHECK(asset->get_node_count() == 3);

	const int box = asset->add_node(0, "VisualElement");
	const int button = asset->add_node(box, "Button");
	asset->set_node_attribute(button, "text", "Go \"now\" <1>");
	asset->set_node_attribute(button, "style", "width: 10px; color: red;");
	CHECK(asset->get_nodes()[button].get_attribute("text") == "Go \"now\" <1>");
	CHECK(asset->is_in_subtree(button, 0));
	CHECK(asset->is_in_subtree(button, box));
	CHECK_FALSE(asset->is_in_subtree(box, button));

	// Writing the text and reading it again gives the same tree.
	const String text = asset->serialize();
	Ref<VisualTreeAsset> again;
	again.instantiate();
	REQUIRE(again->parse(text) == OK);
	CHECK(again->get_node_count() == asset->get_node_count());
	CHECK(again->serialize() == text);
	CHECK(again->get_nodes()[1].get_attribute("class") == "x y");
	CHECK(again->get_nodes()[2].get_attribute("text") == "Hi & bye");
	CHECK(again->get_nodes()[button].get_attribute("text") == "Go \"now\" <1>");

	// An empty value removes the attribute.
	asset->set_node_attribute(button, "text", "");
	CHECK_FALSE(asset->get_nodes()[button].has_attribute("text"));

	// Duplicate copies the subtree right behind the original.
	const int before = asset->get_node_count();
	const int copy = asset->duplicate_node(box);
	CHECK(asset->get_node_count() == before + 2);
	CHECK(asset->get_nodes()[0].children.find(copy) == asset->get_nodes()[0].children.find(box) + 1);
	CHECK(asset->get_nodes()[copy].children.size() == 1);

	// Move: into another parent, never into itself.
	CHECK(asset->move_node(button, 1, -1) == button);
	CHECK(asset->get_nodes()[button].parent == 1);
	ERR_PRINT_OFF;
	CHECK(asset->move_node(1, button, -1) == -1);
	ERR_PRINT_ON;

	// Remove takes the subtree along and renumbers the rest.
	const int count = asset->get_node_count();
	asset->remove_node(1);
	CHECK(asset->get_node_count() == count - 3);
	Ref<VisualTreeAsset> check;
	check.instantiate();
	CHECK(check->parse(asset->serialize()) == OK);
	CHECK(check->get_node_count() == asset->get_node_count());
}

TEST_CASE("[UIToolkit][SceneTree] Picking metadata and matching rules") {
	Ref<StyleSheet> sheet;
	sheet.instantiate();
	sheet->parse(".big { font-size: 30px; }\n#t { color: #00ff00; }\nLabel { color: red; }");
	Ref<VisualTreeAsset> asset;
	asset.instantiate();
	REQUIRE(asset->parse("<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Label name=\"t\" class=\"big\" text=\"x\" style=\"opacity: 0.5;\"/></ui:UXML>") == OK);
	VisualElement *root = asset->instantiate();
	REQUIRE(root != nullptr);
	Element::add_style_sheet(root, sheet);
	StyleEngine::restyle(root);
	SceneTree::get_singleton()->get_root()->add_child(root);

	Control *label = StyleEngine::query(root, "#t");
	REQUIRE(label != nullptr);
	CHECK((int)label->get_meta(VisualTreeAsset::META_NODE) == 1);
	CHECK((uint64_t)label->get_meta(VisualTreeAsset::META_ASSET) == (uint64_t)asset->get_instance_id());

	const Array rules = StyleEngine::get_matching_rules(label);
	REQUIRE(rules.size() == 4);
	// Weakest first: type, class, name, then the inline style.
	CHECK(Dictionary(rules[0])["selector"] == "Label");
	CHECK(Dictionary(rules[1])["selector"] == ".big");
	CHECK(Dictionary(rules[2])["selector"] == "#t");
	CHECK(Dictionary(rules[3])["selector"] == "element.style");
	CHECK(String(Dictionary(rules[2])["source"]).ends_with(":2"));
	memdelete(root);
}
TEST_CASE("[UIToolkit] resource() finds a file below any Resources folder") {
	const String dir = "res://__resource_probe/Assets/Resources/UI";
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (da->make_dir_recursive(dir) != OK) {
		return; // Read-only project folder.
	}
	{
		Ref<FileAccess> f = FileAccess::open(dir + "/Backdrop.png", FileAccess::WRITE);
		f->store_8(0);
	}
	CHECK(resolve_resource_name("resource://UI/Backdrop") == dir + "/Backdrop.png");
	CHECK(resolve_resource_name("resource://ui/backdrop.png") == dir + "/Backdrop.png");
	CHECK(resolve_resource_name("resource://UI/Missing").is_empty());
	da->remove(dir + "/Backdrop.png");
	da->remove("res://__resource_probe/Assets/Resources/UI");
	da->remove("res://__resource_probe/Assets/Resources");
	da->remove("res://__resource_probe/Assets");
	da->remove("res://__resource_probe");
}

#endif // TOOLS_ENABLED

} // namespace TestUIToolkit
