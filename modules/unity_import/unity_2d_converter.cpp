/**************************************************************************/
/*  unity_2d_converter.cpp                                                */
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

#include "unity_2d_converter.h"

#include "scene/2d/physics/animatable_body_2d.h"

#include "unity_animation_converter.h"
#include "unity_import_report.h"
#include "unity_meta_settings.h"
#include "unity_package_scripts.h"
#include "unity_project.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/resource_loader.h"
#include "core/object/class_db.h"
#include "core/templates/pair.h"
#include "scene/2d/audio_stream_player_2d.h"
#include "scene/2d/camera_2d.h"
#include "scene/2d/canvas_modulate.h"
#include "scene/2d/light_2d.h"
#include "scene/2d/light_occluder_2d.h"
#include "scene/2d/physics/collision_object_2d.h"
#include "scene/2d/physics/collision_polygon_2d.h"
#include "scene/2d/physics/collision_shape_2d.h"
#include "scene/2d/physics/physics_body_2d.h"
#include "scene/2d/physics/rigid_body_2d.h"
#include "scene/2d/remote_transform_2d.h"
#include "scene/2d/sprite_2d.h"
#include "scene/3d/audio_stream_player_3d.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_object_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/control.h"
#include "scene/gui/nine_patch_rect.h"
#include "scene/main/canvas_item.h"
#include "scene/main/canvas_layer.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/bit_map.h"
#include "scene/resources/canvas_item_material.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/shader.h"

HashMap<String, String> Unity2DConverter::test_guid_paths;
HashMap<String, Ref<Texture2D>> Unity2DConverter::test_textures;
HashMap<int64_t, String> Unity2DConverter::test_sorting_layers;
bool Unity2DConverter::test_linear_color_space = false;

static const char *STASH_META = "_unity_2d";

bool Unity2DConverter::is_2d_component(const UnityYAML::Document &p_component) {
	const String &t = p_component.type_name;
	return t == "Animator" || t == "SortingGroup" || t == "SpriteRenderer" || t == "SpriteMask" || t == "Tilemap" || t == "TilemapRenderer" || t == "TilemapCollider2D" || t == "Grid" || UnityPhysicsConverter::is_joint_2d(t) || UnityPhysicsConverter::is_handled_2d_class(p_component.class_id);
}

void Unity2DConverter::stash(Node3D *p_node, const UnityYAML::Document &p_component, int p_layer) {
	Array list = p_node->get_meta(STASH_META, Array());
	Dictionary d;
	d["class_id"] = p_component.class_id;
	d["file_id"] = p_component.file_id;
	d["type_name"] = p_component.type_name;
	d["data"] = p_component.data;
	list.push_back(d);
	p_node->set_meta(STASH_META, list);
	p_node->set_meta("_unity_layer", p_layer);
}

bool Unity2DConverter::has_2d(const Node *p_root) {
	if (p_root->has_meta(STASH_META)) {
		// An Animator alone does not make a scene 2D.
		Array list = p_root->get_meta(STASH_META);
		for (int i = 0; i < list.size(); i++) {
			const String type_name = Dictionary(list[i]).get("type_name", "");
			if (type_name != "Animator" && type_name != "SortingGroup") {
				return true;
			}
		}
	}
	for (int i = 0; i < p_root->get_child_count(); i++) {
		if (has_2d(p_root->get_child(i))) {
			return true;
		}
	}
	return false;
}

bool Unity2DConverter::has_3d_content(const Node *p_root) {
	if (Object::cast_to<MeshInstance3D>(p_root)) {
		return true;
	}
	for (int i = 0; i < p_root->get_child_count(); i++) {
		if (has_3d_content(p_root->get_child(i))) {
			return true;
		}
	}
	return false;
}

void Unity2DConverter::clear_stash(Node *p_root) {
	if (p_root->has_meta(STASH_META)) {
		Array list = p_root->get_meta(STASH_META);
		for (int i = 0; i < list.size(); i++) {
			if (String(Dictionary(list[i]).get("type_name", "")) == "Animator") {
				UnityImportReport::count("component:Animator");
			}
		}
		p_root->remove_meta(STASH_META);
	}
	if (p_root->has_meta("_unity_layer")) {
		p_root->remove_meta("_unity_layer");
	}
	for (int i = 0; i < p_root->get_child_count(); i++) {
		clear_stash(p_root->get_child(i));
	}
}

String Unity2DConverter::path_for_guid(const String &p_guid) {
	const String *t = test_guid_paths.getptr(p_guid);
	return t ? *t : UnityProject::get_path(p_guid);
}

static String _guid_path(const String &p_guid) {
	return Unity2DConverter::path_for_guid(p_guid);
}

Ref<Texture2D> Unity2DConverter::sprite_texture(const SpriteInfo &p_info) {
	if (!p_info.found || p_info.texture.is_null()) {
		return Ref<Texture2D>();
	}
	const Rect2i full(Vector2i(), Vector2i(p_info.texture->get_width(), p_info.texture->get_height()));
	if (p_info.rect == full) {
		return p_info.texture;
	}
	Ref<AtlasTexture> at;
	at.instantiate();
	at->set_atlas(p_info.texture);
	at->set_region(Rect2(p_info.rect));
	return at;
}

static Dictionary _importer(const Dictionary &p_meta) {
	for (const Variant &key : p_meta.get_key_list()) {
		if (String(key).ends_with("Importer") && p_meta[key].get_type() == Variant::DICTIONARY) {
			return p_meta[key];
		}
	}
	return Dictionary();
}

Unity2DConverter::SpriteInfo Unity2DConverter::resolve_sprite(const Variant &p_sprite_ref, UnityPhysicsConverter::Host *p_host) {
	SpriteInfo info;
	if (p_sprite_ref.get_type() != Variant::DICTIONARY) {
		return info;
	}
	Dictionary ref = p_sprite_ref;
	const String guid = ref.get("guid", "");
	const int64_t file_id = UnityYAML::to_int(ref.get("fileID", 0));
	if (guid.is_empty() || file_id == 0) {
		return info;
	}
	info.texture_path = _guid_path(guid);
	if (info.texture_path.is_empty()) {
		if (guid.begins_with("0000000000000000")) {
			// Unity's built-in resources (default UI sprites, Knob, Checkmark...) are not files of the project.
			UnityImportReport::count("builtin:Unity's built-in sprite has no file in the project and stays empty");
			return info;
		}
		if (p_host) {
			p_host->warn("Sprite with GUID " + guid + " was not found in the project.");
		}
		return info;
	}
	const Ref<Texture2D> *override_tex = test_textures.getptr(info.texture_path);
	if (override_tex) {
		info.texture = *override_tex;
	} else {
		info.texture = ResourceLoader::load(info.texture_path, "Texture2D");
	}
	if (info.texture.is_null()) {
		if (p_host) {
			p_host->warn("Sprite texture could not be loaded (not imported yet?): " + info.texture_path);
		}
		return info;
	}
	const Vector2i tex_size = Vector2i(info.texture->get_width(), info.texture->get_height());

	Dictionary importer = _importer(UnityProject::get_meta(info.texture_path));
	{
		Variant ts = importer.get("textureSettings", Variant());
		info.point_filter = ts.get_type() == Variant::DICTIONARY && Dictionary(ts).has("filterMode") && UnityYAML::to_int(Dictionary(ts)["filterMode"], 1) == 0;
	}
	info.pixels_per_unit = UnityYAML::to_float(importer.get("spritePixelsToUnits", 100.0), 100.0);
	if (info.pixels_per_unit <= 0) {
		info.pixels_per_unit = 100.0;
	}
	// Maximum Texture Size shrinks the image, Unity's rects, borders and pixels per unit stay in the pixels of the source image:
	// everything is scaled by the ratio between the texture and its source.
	Vector2i src_size = tex_size;
	Vector2 sc(1, 1);
	{
		const int64_t limit = UnityMetaSettings::effective_max_texture_size(importer);
		if (limit > 0 && MAX(tex_size.x, tex_size.y) <= limit) {
			const Vector2i s = UnityMetaSettings::source_image_size(info.texture_path);
			if (s.x > tex_size.x || s.y > tex_size.y) {
				src_size = s;
				sc = Vector2(tex_size.x / (real_t)s.x, tex_size.y / (real_t)s.y);
				info.pixels_per_unit *= sc.x;
				UnityImportReport::count("texture:sprite sheet shrunk by Maximum Texture Size " + itos(limit) + " (rects scaled): " + UnityImportReport::mark(info.texture_path.get_file()) + " " + itos(s.x) + "x" + itos(s.y) + " -> " + itos(tex_size.x) + "x" + itos(tex_size.y));
			}
		}
	}
	info.rect = Rect2i(Vector2i(), tex_size);
	info.found = true;

	// Single sprite: the whole texture, pivot from the importer. Multiple: one entry of spriteSheet.sprites.
	Dictionary sheet = importer.get("spriteSheet", Dictionary());
	Variant sprites_v = sheet.get("sprites", Array());
	const int mode = (int)UnityYAML::to_int(importer.get("spriteMode", 1), 1);
	if (mode == 2 && sprites_v.get_type() == Variant::ARRAY) {
		Array sprites = sprites_v;
		const String wanted_name = UnityProject::get_sub_asset_name(info.texture_path, file_id);
		bool matched = false;
		for (int i = 0; i < sprites.size() && !matched; i++) {
			if (sprites[i].get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary s = sprites[i];
			const bool by_id = UnityYAML::to_int(s.get("internalID", 0)) == file_id;
			const bool by_name = !wanted_name.is_empty() && String(s.get("name", "")) == wanted_name;
			if (!by_id && !by_name) {
				continue;
			}
			matched = true;
			info.name = s.get("name", "");
			Dictionary r = s.get("rect", Dictionary());
			// Rects are floats in Unity (sheets sliced by hand or by a scale have fractional edges): round outwards to whole pixels so
			// the edge pixels are not cut off.
			const double fx = UnityYAML::to_float(r.get("x", 0.0), 0.0) * sc.x;
			const double fy = UnityYAML::to_float(r.get("y", 0.0), 0.0) * sc.y;
			const double fw = UnityYAML::to_float(r.get("width", src_size.x), src_size.x) * sc.x;
			const double fh = UnityYAML::to_float(r.get("height", src_size.y), src_size.y) * sc.y;
			// Unity's rect origin is bottom-left.
			const int left = (int)Math::floor(fx + 1e-4);
			const int top = (int)Math::floor(tex_size.y - (fy + fh) + 1e-4);
			const int right = (int)Math::ceil(fx + fw - 1e-4);
			const int bottom = (int)Math::ceil(tex_size.y - fy - 1e-4);
			info.rect = Rect2i(left, top, MAX(1, right - left), MAX(1, bottom - top)).intersection(Rect2i(Vector2i(), tex_size));
			const int alignment = (int)UnityYAML::to_int(s.get("alignment", 0));
			info.pivot = alignment == 9 ? UnityYAML::to_vector2(s.get("pivot", Variant()), Vector2(0.5, 0.5)) : Vector2(0.5, 0.5);
			if (alignment != 9) {
				static const Vector2 ALIGN[9] = { Vector2(0.5, 0.5), Vector2(0, 1), Vector2(0.5, 1), Vector2(1, 1), Vector2(0, 0.5), Vector2(1, 0.5), Vector2(0, 0), Vector2(0.5, 0), Vector2(1, 0) };
				info.pivot = ALIGN[CLAMP(alignment, 0, 8)];
			}
			Dictionary b = s.get("border", Dictionary());
			info.border = Vector4i((int)Math::round(UnityYAML::to_float(b.get("x", 0)) * sc.x), (int)Math::round(UnityYAML::to_float(b.get("y", 0)) * sc.y), (int)Math::round(UnityYAML::to_float(b.get("z", 0)) * sc.x), (int)Math::round(UnityYAML::to_float(b.get("w", 0)) * sc.y));
		}
		if (!matched && p_host) {
			p_host->warn("Sprite " + itos(file_id) + " was not found in the sprite sheet of " + UnityImportReport::mark(info.texture_path.get_file()) + "; the whole texture is used.");
		}
	} else {
		const int alignment = (int)UnityYAML::to_int(importer.get("spriteAlignment", 0));
		if (alignment == 9) {
			info.pivot = UnityYAML::to_vector2(importer.get("spritePivot", Variant()), Vector2(0.5, 0.5));
		} else {
			static const Vector2 ALIGN[9] = { Vector2(0.5, 0.5), Vector2(0, 1), Vector2(0.5, 1), Vector2(1, 1), Vector2(0, 0.5), Vector2(1, 0.5), Vector2(0, 0), Vector2(0.5, 0), Vector2(1, 0) };
			info.pivot = ALIGN[CLAMP(alignment, 0, 8)];
		}
		Dictionary b = importer.get("spriteBorder", Dictionary());
		if (!b.is_empty()) {
			info.border = Vector4i((int)Math::round(UnityYAML::to_float(b.get("x", 0)) * sc.x), (int)Math::round(UnityYAML::to_float(b.get("y", 0)) * sc.y), (int)Math::round(UnityYAML::to_float(b.get("z", 0)) * sc.x), (int)Math::round(UnityYAML::to_float(b.get("w", 0)) * sc.y));
		}
	}
	return info;
}

namespace {

struct Ctx {
	UnityPhysicsConverter::Host *host = nullptr;
	UnityPhysicsConverter *physics = nullptr;
	HashMap<int64_t, String> layers; // Sorting layer unique id to name.
	struct PendingShape {
		Node2D *shape = nullptr;
		Node2D *owner_node = nullptr; // The object the shape belongs to.
		Node2D *body = nullptr; // The Rigidbody2D node it has to be attached to.
		uint32_t layer = 0; // The collision layer and mask of the object the shape came from.
		uint32_t mask = 0;
	};
	Vector<PendingShape> pending_shapes;
	// URP 2D lighting: lit sprites are the texture times the sum of all lights, and Global lights are an even base brightness.
	Color global_light = Color(0, 0, 0, 1);
	bool has_global_light = false;
	int point_lights = 0;
	bool has_camera = false;
	bool linear_color_space = false;
	// A Sorting Group on an ancestor: its members sort among themselves by layer, then order (dense ranks, used as relative Z);
	// against the outside the group is one unit on its own layer and order.
	bool group_active = false;
	HashMap<int64_t, int> group_ranks;
	HashMap<int64_t, int> layer_index; // Sorting layer id to its place in the layer list, back to front.
	HashMap<int64_t, Node2D *> bodies; // Rigidbody2D component file id to the body node.
	struct PendingJoint {
		UnityPhysicsConverter::Joint2DInfo info;
		Node2D *owner = nullptr;
	};
	Vector<PendingJoint> joints;
	struct PendingAnimator {
		Node2D *node = nullptr;
		Dictionary data;
	};
	Vector<PendingAnimator> animators;
	Vector<Pair<Node *, Dictionary>> ui_animators; // Animators of Control nodes (PendingAnimator holds a Node2D).
};

Transform2D _global_of(const Node2D *p_node) {
	Transform2D t = p_node->get_transform();
	const Node2D *p = Object::cast_to<Node2D>(p_node->get_parent());
	while (p) {
		t = p->get_transform() * t;
		p = Object::cast_to<Node2D>(p->get_parent());
	}
	return t;
}

UnityYAML::Document _doc_from(const Dictionary &p_stash) {
	UnityYAML::Document d;
	d.class_id = (int)UnityYAML::to_int(p_stash.get("class_id", 0));
	d.file_id = UnityYAML::to_int(p_stash.get("file_id", 0));
	d.type_name = p_stash.get("type_name", "");
	d.data = p_stash.get("data", Dictionary());
	return d;
}

int64_t _sort_key(const Ctx &p_ctx, int64_t p_layer_id, int p_order) {
	const int *index = p_ctx.layer_index.getptr(p_layer_id & 0xFFFFFFFFLL);
	return int64_t(index ? *index : 0) * 1000000 + CLAMP(p_order, -499999, 499999);
}

// The keys of everything that sorts inside a group: the renderers below the node, and nested groups as one member each.
void _collect_group_keys(const Ctx &p_ctx, const Node *p_node, Vector<int64_t> &r_keys, bool p_is_root) {
	if (p_node->has_meta(STASH_META)) {
		Array list = p_node->get_meta(STASH_META);
		for (int i = 0; i < list.size(); i++) {
			const Dictionary entry = list[i];
			const String type = entry.get("type_name", "");
			const Dictionary data = entry.get("data", Dictionary());
			if (type == "SortingGroup" && !p_is_root) {
				r_keys.push_back(_sort_key(p_ctx, UnityYAML::to_int(data.get("m_SortingLayerID", 0)), (int)UnityYAML::to_int(data.get("m_SortingOrder", 0))));
				return;
			}
			if (type == "SpriteRenderer" || type == "TilemapRenderer") {
				r_keys.push_back(_sort_key(p_ctx, UnityYAML::to_int(data.get("m_SortingLayerID", 0)), (int)UnityYAML::to_int(data.get("m_SortingOrder", 0))));
			}
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_group_keys(p_ctx, p_node->get_child(i), r_keys, false);
	}
}

void _apply_sorting(Ctx &p_ctx, CanvasItem *p_item, const Dictionary &p_renderer) {
	const int order = (int)UnityYAML::to_int(p_renderer.get("m_SortingOrder", 0));
	// Scene files store the ID as a signed 32 bit number, the TagManager lists the same value as unsigned.
	const int64_t id = UnityYAML::to_int(p_renderer.get("m_SortingLayerID", 0)) & 0xFFFFFFFFLL;
	if (p_ctx.group_active) {
		// Below a Sorting Group the members only sort among themselves (the group node carries layer and order against the
		// outside): the rank of their layer and order becomes a Z index relative to the group.
		if (const int *rank = p_ctx.group_ranks.getptr(_sort_key(p_ctx, id, order))) {
			p_item->set_z_index(*rank);
		}
		return;
	}
	const String *name = p_ctx.layers.getptr(id);
	if (name) {
		p_item->set_sorting_layer(StringName(*name));
		p_item->set_order_in_layer(CLAMP(order, -511, 511));
	} else if (order != 0) {
		// No TagManager: the order alone is the best approximation.
		p_item->set_z_index(CLAMP(order, -4096, 4096));
	}
}

// A sprite whose material is one of Unity's unlit sprite materials ignores the 2D lights (and so the Global light's base).
void _apply_unlit(CanvasItem *p_item, const Dictionary &p_renderer) {
	Variant mats = p_renderer.get("m_Materials", Variant());
	if (mats.get_type() != Variant::ARRAY || Array(mats).is_empty() || Array(mats)[0].get_type() != Variant::DICTIONARY) {
		return;
	}
	const String guid = Dictionary(Array(mats)[0]).get("guid", "");
	bool unlit = guid == "0000000000000000f000000000000000" || guid == "9dfc825aed78fcd4ba02077103263b40";
	if (!unlit && !guid.is_empty()) {
		unlit = UnityProject::get_path(guid).get_file().to_lower().contains("unlit");
	}
	if (unlit) {
		Ref<CanvasItemMaterial> mat;
		mat.instantiate();
		mat->set_light_mode(CanvasItemMaterial::LIGHT_MODE_UNSHADED);
		p_item->set_material(mat);
		UnityImportReport::count("converted:Unlit sprite material -> CanvasItemMaterial unshaded");
	}
}

// A sprite that is visible only inside (1) or only outside (2) of Sprite Masks gets a shader that reads the picture of the
// masks, which the C# layer draws (UnitySpriteMasks). Without that layer inside-sprites stay hidden and outside-sprites are drawn.
void _apply_mask_interaction(CanvasItem *p_item, const Dictionary &p_data, bool p_unlit = false) {
	const int interaction = (int)UnityYAML::to_int(p_data.get("m_MaskInteraction", 0), 0);
	if (interaction != 1 && interaction != 2) {
		return;
	}
	Ref<Shader> shader;
	shader.instantiate();
	String code = "shader_type canvas_item;\n";
	if (p_unlit) {
		code += "render_mode unshaded;\n";
	}
	code += "uniform sampler2D mask_tex : filter_nearest;\nuniform bool mask_ready = false;\nuniform float cutoff = 0.2;\n";
	code += "void fragment() {\n\tfloat inside = mask_ready ? step(cutoff, texture(mask_tex, SCREEN_UV).a) : 0.0;\n";
	code += interaction == 1 ? "\tCOLOR.a *= inside;\n}\n" : "\tCOLOR.a *= 1.0 - inside;\n}\n";
	shader->set_code(code);
	Ref<ShaderMaterial> mat;
	mat.instantiate();
	mat->set_shader(shader);
	p_item->set_material(mat);
	p_item->set_meta("unity_mask_interaction", interaction);
	UnityImportReport::count(interaction == 1 ? "converted:SpriteRenderer visible inside Sprite Masks (shader)" : "converted:SpriteRenderer visible outside Sprite Masks (shader)");
}

// A Sprite Mask: a hidden sprite whose picture the C# layer draws into the mask view. Custom ranges are not converted.
CanvasItem *_make_sprite_mask(Ctx &p_ctx, const UnityYAML::Document &p_doc) {
	Unity2DConverter::SpriteInfo si = Unity2DConverter::resolve_sprite(p_doc.data.get("m_Sprite", Variant()), p_ctx.host);
	Sprite2D *sp = memnew(Sprite2D);
	sp->set_name("Sprite Mask");
	if (si.found) {
		sp->set_texture(Unity2DConverter::sprite_texture(si));
		sp->set_offset(Vector2((0.5 - si.pivot.x) * si.rect.size.x, (si.pivot.y - 0.5) * si.rect.size.y));
		const real_t s = Unity2DConverter::PIXELS_PER_UNIT / si.pixels_per_unit;
		sp->set_scale(Vector2(s, s));
	}
	sp->set_visible(false);
	Dictionary info;
	info["alpha_cutoff"] = UnityYAML::to_float(p_doc.data.get("m_MaskAlphaCutoff", p_doc.data.get("m_AlphaCutoff", 0.2)), 0.2);
	info["enabled"] = UnityYAML::to_int(p_doc.data.get("m_Enabled", 1), 1) != 0;
	sp->set_meta("unity_sprite_mask", info);
	if (UnityYAML::to_int(p_doc.data.get("m_IsCustomRangeActive", 0), 0) != 0) {
		UnityImportReport::count("component:SpriteMask custom range (ignored, the mask affects all sprites)");
	}
	UnityImportReport::count("converted:SpriteMask (drawn into a mask view at run time, needs the C# layer)");
	return sp;
}

// Draw mode Sliced (1) and Tiled (2): a NinePatchRect of the size set on the SpriteRenderer.
CanvasItem *_make_nine_patch(Ctx &p_ctx, const UnityYAML::Document &p_doc, const Unity2DConverter::SpriteInfo &p_info, int p_draw_mode) {
	NinePatchRect *np = memnew(NinePatchRect);
	np->set_name("Sprite");
	np->set_texture(p_info.texture);
	np->set_region_rect(Rect2(p_info.rect));
	const Vector2 size_units = UnityYAML::to_vector2(p_doc.data.get("m_Size", Variant()), Vector2(p_info.rect.size) / p_info.pixels_per_unit);
	np->set_size(size_units * p_info.pixels_per_unit);
	const real_t s = Unity2DConverter::PIXELS_PER_UNIT / p_info.pixels_per_unit;
	np->set_scale(Vector2(s, s));
	// The pivot of the sprite stays at the object's origin.
	np->set_position(-size_units * Unity2DConverter::PIXELS_PER_UNIT * Vector2(p_info.pivot.x, 1.0 - p_info.pivot.y));
	const bool tiled_center = UnityYAML::to_int(p_doc.data.get("m_SpriteTileMode", 0)) != 0;
	if (p_draw_mode == 1) {
		np->set_patch_margin(SIDE_LEFT, p_info.border.x);
		np->set_patch_margin(SIDE_BOTTOM, p_info.border.y);
		np->set_patch_margin(SIDE_RIGHT, p_info.border.z);
		np->set_patch_margin(SIDE_TOP, p_info.border.w);
	}
	const NinePatchRect::AxisStretchMode mode = (p_draw_mode == 2 || tiled_center) ? NinePatchRect::AXIS_STRETCH_MODE_TILE : NinePatchRect::AXIS_STRETCH_MODE_STRETCH;
	np->set_h_axis_stretch_mode(mode);
	np->set_v_axis_stretch_mode(mode);
	np->set_modulate(UnityYAML::to_color(p_doc.data.get("m_Color", Variant())));
	if (p_info.point_filter) {
		np->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
		UnityImportReport::count("converted:Point filter mode -> texture_filter Nearest");
	}
	if (UnityYAML::to_int(p_doc.data.get("m_Enabled", 1), 1) == 0) {
		np->set_visible(false);
	}
	_apply_mask_interaction(np, p_doc.data, false);
	_apply_sorting(p_ctx, np, p_doc.data);
	_apply_unlit(np, p_doc.data);
	return np;
}

CanvasItem *_make_sprite(Ctx &p_ctx, const UnityYAML::Document &p_doc) {
	Unity2DConverter::SpriteInfo si = Unity2DConverter::resolve_sprite(p_doc.data.get("m_Sprite", Variant()), p_ctx.host);
	const int draw_mode = (int)UnityYAML::to_int(p_doc.data.get("m_DrawMode", 0));
	if (draw_mode != 0 && si.found) {
		return _make_nine_patch(p_ctx, p_doc, si, draw_mode);
	}
	Sprite2D *sp = memnew(Sprite2D);
	sp->set_name("Sprite");
	if (si.found) {
		sp->set_texture(Unity2DConverter::sprite_texture(si));
		sp->set_offset(Vector2((0.5 - si.pivot.x) * si.rect.size.x, (si.pivot.y - 0.5) * si.rect.size.y));
		const real_t s = Unity2DConverter::PIXELS_PER_UNIT / si.pixels_per_unit;
		sp->set_scale(Vector2(s, s));
	}
	sp->set_flip_h(UnityYAML::to_int(p_doc.data.get("m_FlipX", 0)) != 0);
	sp->set_flip_v(UnityYAML::to_int(p_doc.data.get("m_FlipY", 0)) != 0);
	sp->set_modulate(UnityYAML::to_color(p_doc.data.get("m_Color", Variant())));
	if (si.point_filter) {
		sp->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
		UnityImportReport::count("converted:Point filter mode -> texture_filter Nearest");
	}
	if (UnityYAML::to_int(p_doc.data.get("m_Enabled", 1), 1) == 0) {
		sp->set_visible(false);
	}
	_apply_sorting(p_ctx, sp, p_doc.data);
	_apply_unlit(sp, p_doc.data);
	_apply_mask_interaction(sp, p_doc.data, sp->get_material().is_valid());
	return sp;
}

// Tiles as TileMapLayer. Everything about TileSet is called by name so the importer also builds without the tilemap module.
// Animators of user interface objects (a Control with the Animator stashed on it) get their clips like any other animated object.
void _collect_ui_animators(Ctx &p_ctx, Node *p_node) {
	if (Object::cast_to<Control>(p_node) && p_node->has_meta(STASH_META)) {
		Array list = p_node->get_meta(STASH_META);
		for (int i = 0; i < list.size(); i++) {
			Dictionary entry = list[i];
			if (String(entry.get("type_name", "")) == "Animator") {
				p_ctx.ui_animators.push_back({ p_node, entry.get("data", Dictionary()) });
				break;
			}
		}
		p_node->remove_meta(STASH_META);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_ui_animators(p_ctx, p_node->get_child(i));
	}
}

Node2D *_make_tilemap(Ctx &p_ctx, const UnityYAML::Document &p_tm, const UnityYAML::Document *p_renderer, const UnityYAML::Document *p_collider, bool p_composite, const Vector2 &p_cell, int p_layer) {
	if (!ClassDB::can_instantiate("TileMapLayer") || !ClassDB::can_instantiate("TileSet") || !ClassDB::can_instantiate("TileSetAtlasSource")) {
		p_ctx.host->warn("Tilemap needs the tilemap module, which is not in this build; skipped.");
		UnityImportReport::count("component:Tilemap");
		return nullptr;
	}
	Array tiles = p_tm.data.get("m_Tiles", Array());
	Array sprite_array = p_tm.data.get("m_TileSpriteArray", Array());
	Array asset_array = p_tm.data.get("m_TileAssetArray", Array());
	Array color_array = p_tm.data.get("m_TileColorArray", Array());
	Array matrix_array = p_tm.data.get("m_TileMatrixArray", Array());

	Object *layer = ClassDB::instantiate("TileMapLayer");
	Object *tile_set = ClassDB::instantiate("TileSet");
	Node2D *layer_node = Object::cast_to<Node2D>(layer);
	layer_node->set_name("Tilemap");

	// Tile size in pixels of the first sprite's texture; the layer is scaled to Unity's world size.
	real_t ppu = 0;
	Vector2i tile_px(16, 16);
	HashMap<int, Unity2DConverter::SpriteInfo> sprites; // Sprite array index to info.
	HashMap<int, int> source_of; // Sprite array index to TileSet source id.
	bool rule_tiles = false;

	auto sprite_ref_at = [&](int p_index) -> Variant {
		if (p_index < 0 || p_index >= sprite_array.size() || sprite_array[p_index].get_type() != Variant::DICTIONARY) {
			return Variant();
		}
		return Dictionary(sprite_array[p_index]).get("m_Data", Variant());
	};

	// Pass 1: sprites and their sources.
	for (int i = 0; i < tiles.size(); i++) {
		if (tiles[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary second = Dictionary(tiles[i]).get("second", Dictionary());
		const int si_index = (int)UnityYAML::to_int(second.get("m_TileSpriteIndex", -1), -1);
		if (si_index < 0 || sprites.has(si_index)) {
			continue;
		}
		Unity2DConverter::SpriteInfo info = Unity2DConverter::resolve_sprite(sprite_ref_at(si_index), p_ctx.host);
		sprites[si_index] = info;
		if (!info.found) {
			continue;
		}
		if (ppu <= 0) {
			ppu = info.pixels_per_unit;
			tile_px = Vector2i(MAX(1, Math::round(p_cell.x * ppu)), MAX(1, Math::round(p_cell.y * ppu)));
		}
	}
	if (ppu <= 0) {
		ppu = 100.0;
		tile_px = Vector2i(MAX(1, Math::round(p_cell.x * ppu)), MAX(1, Math::round(p_cell.y * ppu)));
	}
	tile_set->set("tile_size", tile_px);
	if (p_collider) {
		tile_set->call("add_physics_layer");
		tile_set->call("set_physics_layer_collision_layer", 0, UnityPhysicsConverter::layer_bit(p_layer));
		tile_set->call("set_physics_layer_collision_mask", 0, UnityPhysicsConverter::collision_mask(p_layer, true));
	}

	HashMap<String, int> alternatives; // Variant key to alternative id.
	HashMap<int, Object *> source_objects;
	HashSet<int> sources_with_base;
	bool point_filter_set = false;
	PackedVector2Array cell_polygon;
	{
		const Vector2 h = Vector2(tile_px) * 0.5;
		cell_polygon.push_back(Vector2(-h.x, -h.y));
		cell_polygon.push_back(Vector2(h.x, -h.y));
		cell_polygon.push_back(Vector2(h.x, h.y));
		cell_polygon.push_back(Vector2(-h.x, h.y));
	}

	// Collision shapes of Sprite-type tiles: the sprite's physics shape from its .meta, else the outline of its alpha.
	HashMap<int, Vector<PackedVector2Array>> outlines;
	auto sprite_outline = [&](int p_sprite_index, const Unity2DConverter::SpriteInfo &p_info) -> const Vector<PackedVector2Array> & {
		if (outlines.has(p_sprite_index)) {
			return outlines[p_sprite_index];
		}
		Vector<PackedVector2Array> polys;
		// Explicit shape from the importer (points in units relative to the pivot, y up).
		Dictionary importer = _importer(UnityProject::get_meta(p_info.texture_path));
		Dictionary sheet = importer.get("spriteSheet", Dictionary());
		Variant shape_v = Variant();
		Array entries = sheet.get("sprites", Array());
		for (int e = 0; e < entries.size(); e++) {
			Dictionary entry = entries[e];
			if (String(entry.get("name", "")) == p_info.name && !p_info.name.is_empty()) {
				shape_v = entry.get("physicsShape", Variant());
			}
		}
		if (shape_v.get_type() != Variant::ARRAY || Array(shape_v).is_empty()) {
			shape_v = sheet.get("physicsShape", Variant());
		}
		if (shape_v.get_type() == Variant::ARRAY) {
			Array paths = shape_v;
			for (int pi = 0; pi < paths.size(); pi++) {
				if (paths[pi].get_type() != Variant::ARRAY) {
					continue;
				}
				PackedVector2Array poly;
				for (const Variant &pt : Array(paths[pi])) {
					const Vector2 v = UnityYAML::to_vector2(pt);
					poly.push_back(Vector2(v.x, -v.y) * p_info.pixels_per_unit);
				}
				if (poly.size() >= 3) {
					polys.push_back(poly);
				}
			}
		}
		if (polys.is_empty() && p_info.texture.is_valid()) {
			// Unity generates the outline at runtime; trace the opaque pixels instead.
			Ref<Image> img = p_info.texture->get_image();
			if (img.is_valid() && !img->is_empty()) {
				if (img->is_compressed()) {
					img->decompress();
				}
				Ref<Image> region = img->get_region(Rect2i(p_info.rect));
				Ref<BitMap> bm;
				bm.instantiate();
				bm->create_from_image_alpha(region, 0.1);
				Vector<Vector<Vector2>> traced = bm->clip_opaque_to_polygons(Rect2i(Vector2i(), p_info.rect.size), 1.5);
				const Vector2 pivot_px = Vector2(p_info.pivot.x * p_info.rect.size.x, (1.0 - p_info.pivot.y) * p_info.rect.size.y);
				for (const Vector<Vector2> &tp : traced) {
					PackedVector2Array poly;
					for (const Vector2 &v : tp) {
						poly.push_back(v - pivot_px);
					}
					if (poly.size() >= 3) {
						polys.push_back(poly);
					}
				}
			}
		}
		outlines[p_sprite_index] = polys;
		return outlines[p_sprite_index];
	};

	auto setup_tile_data = [&](Object *p_td, const Unity2DConverter::SpriteInfo &p_info, bool p_transpose, bool p_flip_h, bool p_flip_v, const Color &p_color, const Vector<PackedVector2Array> *p_collision, bool p_cell_box) {
		const Vector2 origin = Vector2((p_info.pivot.x - 0.5) * p_info.rect.size.x, (0.5 - p_info.pivot.y) * p_info.rect.size.y);
		p_td->set("texture_origin", Vector2i(Math::round(origin.x), Math::round(origin.y)));
		p_td->set("transpose", p_transpose);
		p_td->set("flip_h", p_flip_h);
		p_td->set("flip_v", p_flip_v);
		p_td->set("modulate", p_color);
		int n = 0;
		if (p_cell_box) {
			p_td->call("add_collision_polygon", 0);
			p_td->call("set_collision_polygon_points", 0, n++, cell_polygon);
		}
		if (p_collision) {
			for (const PackedVector2Array &poly : *p_collision) {
				p_td->call("add_collision_polygon", 0);
				p_td->call("set_collision_polygon_points", 0, n++, poly);
			}
		}
	};

	struct AssetInfo {
		int collider = 1; // Unity's Tile default: Sprite.
	};
	HashMap<int, AssetInfo> asset_infos;
	auto asset_info = [&](int p_asset_index) -> AssetInfo {
		if (asset_infos.has(p_asset_index)) {
			return asset_infos[p_asset_index];
		}
		AssetInfo info;
		if (p_asset_index >= 0 && p_asset_index < asset_array.size() && asset_array[p_asset_index].get_type() == Variant::DICTIONARY) {
			Variant ref = Dictionary(asset_array[p_asset_index]).get("m_Data", Variant());
			if (ref.get_type() == Variant::DICTIONARY) {
				const String path = _guid_path(String(Dictionary(ref).get("guid", "")));
				if (!path.is_empty()) {
					Vector<UnityYAML::Document> docs;
					if (UnityYAML::parse_file(path, docs) == OK && !docs.is_empty()) {
						Dictionary d = docs[0].data;
						if (d.has("m_ColliderType")) {
							info.collider = (int)UnityYAML::to_int(d["m_ColliderType"], 1);
						}
						if (d.has("m_TilingRules") || d.has("m_DefaultSprite")) {
							rule_tiles = true;
						}
					}
				}
			}
		}
		asset_infos[p_asset_index] = info;
		return info;
	};

	// Animated cells: frames laid out as a strip in a generated texture, one source per distinct animation.
	HashMap<Vector2i, Dictionary> animated_cells;
	{
		Array anim = p_tm.data.get("m_AnimatedTiles", Array());
		for (int i = 0; i < anim.size(); i++) {
			Dictionary a = anim[i];
			Dictionary f = a.get("first", Dictionary());
			animated_cells[Vector2i((int)UnityYAML::to_int(f.get("x", 0)), (int)UnityYAML::to_int(f.get("y", 0)))] = a.get("second", Dictionary());
		}
	}
	HashMap<String, int> animated_sources;
	HashMap<String, Unity2DConverter::SpriteInfo> animated_first;
	auto animated_source = [&](const Dictionary &p_anim, Unity2DConverter::SpriteInfo &r_first) -> int {
		Array frames = p_anim.get("m_AnimatedSprites", Array());
		String key;
		for (int i = 0; i < frames.size(); i++) {
			key += String(Dictionary(frames[i]).get("guid", "")) + ":" + itos(UnityYAML::to_int(Dictionary(frames[i]).get("fileID", 0))) + ",";
		}
		key += String::num(UnityYAML::to_float(p_anim.get("m_AnimationSpeed", 1.0)));
		if (animated_sources.has(key)) {
			r_first = animated_first[key];
			return animated_sources[key];
		}
		Vector<Ref<Image>> images;
		Unity2DConverter::SpriteInfo first;
		for (int i = 0; i < frames.size(); i++) {
			Unity2DConverter::SpriteInfo si = Unity2DConverter::resolve_sprite(frames[i], p_ctx.host);
			if (!si.found) {
				return -1;
			}
			if (i == 0) {
				first = si;
			}
			Ref<Image> img = si.texture->get_image();
			if (img.is_null() || img->is_empty() || si.rect.size != first.rect.size) {
				return -1;
			}
			if (img->is_compressed()) {
				img->decompress();
			}
			img->convert(Image::FORMAT_RGBA8);
			images.push_back(img->get_region(Rect2i(si.rect)));
		}
		if (images.size() < 2) {
			return -1;
		}
		Ref<Image> strip = Image::create_empty(first.rect.size.x * images.size(), first.rect.size.y, false, Image::FORMAT_RGBA8);
		for (int i = 0; i < images.size(); i++) {
			strip->blit_rect(images[i], Rect2i(Vector2i(), first.rect.size), Vector2i(first.rect.size.x * i, 0));
		}
		Object *src = ClassDB::instantiate("TileSetAtlasSource");
		src->set("texture", ImageTexture::create_from_image(strip));
		src->set("texture_region_size", first.rect.size);
		src->call("create_tile", Vector2i(0, 0));
		src->call("set_tile_animation_frames_count", Vector2i(0, 0), images.size());
		src->call("set_tile_animation_speed", Vector2i(0, 0), MAX(0.01, UnityYAML::to_float(p_anim.get("m_AnimationSpeed", 1.0), 1.0)));
		const int id = tile_set->call("add_source", src);
		animated_sources[key] = id;
		animated_first[key] = first;
		r_first = first;
		return id;
	};

	// Pass 2: sources and cells.
	int placed = 0;
	int animated_placed = 0;
	for (int i = 0; i < tiles.size(); i++) {
		if (tiles[i].get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary tile = tiles[i];
		Dictionary first = tile.get("first", Dictionary());
		Dictionary second = tile.get("second", Dictionary());
		const Vector2i unity_cell((int)UnityYAML::to_int(first.get("x", 0)), (int)UnityYAML::to_int(first.get("y", 0)));
		const int sprite_index = (int)UnityYAML::to_int(second.get("m_TileSpriteIndex", -1), -1);

		// Matrix: Unity's y-up 2D part to Godot's transpose / flip flags (transpose first, then the flips).
		bool transpose = false;
		bool flip_h = false;
		bool flip_v = false;
		const int matrix_index = (int)UnityYAML::to_int(second.get("m_TileMatrixIndex", -1), -1);
		if (matrix_index >= 0 && matrix_index < matrix_array.size() && matrix_array[matrix_index].get_type() == Variant::DICTIONARY) {
			Dictionary m = Dictionary(matrix_array[matrix_index]).get("m_Data", Dictionary());
			// y-down matrix: [[e00, -e01], [-e10, e11]].
			const int m00 = (int)Math::round(UnityYAML::to_float(m.get("e00", 1.0), 1.0));
			const int m01 = (int)Math::round(-UnityYAML::to_float(m.get("e01", 0.0)));
			const int m10 = (int)Math::round(-UnityYAML::to_float(m.get("e10", 0.0)));
			const int m11 = (int)Math::round(UnityYAML::to_float(m.get("e11", 1.0), 1.0));
			if (m00 != 0 && m11 != 0 && m01 == 0 && m10 == 0) {
				flip_h = m00 < 0;
				flip_v = m11 < 0;
			} else if (m00 == 0 && m11 == 0 && m01 != 0 && m10 != 0) {
				transpose = true;
				flip_h = m01 < 0;
				flip_v = m10 < 0;
			} else {
				p_ctx.host->warn("Tilemap tile with a matrix that is not a flip or a 90 degree rotation was drawn without it.");
			}
		}
		Color color = Color(1, 1, 1, 1);
		const int color_index = (int)UnityYAML::to_int(second.get("m_TileColorIndex", -1), -1);
		if (color_index >= 0 && color_index < color_array.size()) {
			color = UnityYAML::to_color(color_array[color_index]);
		}
		const int asset_index = (int)UnityYAML::to_int(second.get("m_TileIndex", -1), -1);
		int collider = 0;
		if (p_collider) {
			collider = asset_info(asset_index).collider;
		}

		int source_id = -1;
		Unity2DConverter::SpriteInfo info;
		String variant_base;
		const Vector<PackedVector2Array> *shape_polys = nullptr;
		if (animated_cells.has(unity_cell)) {
			source_id = animated_source(animated_cells[unity_cell], info);
			if (source_id >= 0) {
				variant_base = "anim";
				animated_placed++;
			}
		}
		if (source_id < 0) {
			if (sprite_index < 0 || !sprites.has(sprite_index) || !sprites[sprite_index].found) {
				continue;
			}
			info = sprites[sprite_index];
			if (info.point_filter && !point_filter_set) {
				layer->set("texture_filter", (int)CanvasItem::TEXTURE_FILTER_NEAREST);
				point_filter_set = true;
				UnityImportReport::count("converted:Point filter mode -> texture_filter Nearest");
			}
			if (!source_of.has(sprite_index)) {
				Object *new_src = ClassDB::instantiate("TileSetAtlasSource");
				new_src->set("texture", Unity2DConverter::sprite_texture(info));
				new_src->set("texture_region_size", info.rect.size);
				new_src->call("create_tile", Vector2i(0, 0));
				source_of[sprite_index] = tile_set->call("add_source", new_src);
			}
			source_id = source_of[sprite_index];
			if (collider == 1) {
				const Vector<PackedVector2Array> &polys = sprite_outline(sprite_index, info);
				shape_polys = polys.is_empty() ? nullptr : &polys;
			}
		}
		Object *src = source_objects.has(source_id) ? source_objects[source_id] : nullptr;
		if (!src) {
			src = tile_set->call("get_source", source_id);
			source_objects[source_id] = src;
		}
		const bool cell_box = collider == 2 || (collider == 1 && !shape_polys);
		const String key = vformat("%d/%s/%d/%d/%d/%s/%d", source_id, variant_base, (int)transpose, (int)flip_h, (int)flip_v, color.to_html(true), collider);
		int alt = 0;
		if (!alternatives.has(key)) {
			// The first variant of a source reuses alternative 0, later ones get their own id. Flips and transposing are only
			// allowed on alternative tiles, so a flipped first variant gets an alternative and leaves alternative 0 free.
			if (!transpose && !flip_h && !flip_v && !sources_with_base.has(source_id)) {
				sources_with_base.insert(source_id);
			} else {
				alt = src->call("create_alternative_tile", Vector2i(0, 0));
			}
			alternatives[key] = alt;
			Object *td = src->call("get_tile_data", Vector2i(0, 0), alt);
			setup_tile_data(td, info, transpose, flip_h, flip_v, color, shape_polys, cell_box);
		} else {
			alt = alternatives[key];
		}
		layer->call("set_cell", Vector2i(unity_cell.x, -unity_cell.y - 1), source_id, Vector2i(0, 0), alt);
		placed++;
	}
	if (animated_placed > 0) {
		UnityImportReport::count("tilemap:animated tiles", animated_placed);
	}

	layer->set("tile_set", tile_set);
	const real_t s = Unity2DConverter::PIXELS_PER_UNIT / ppu;
	layer_node->set_scale(Vector2(s, s));
	if (p_composite) {
		layer->set("physics_quadrant_size", 32);
	}
	if (p_collider && UnityYAML::to_int(p_collider->data.get("m_Enabled", 1), 1) == 0) {
		// A TilemapCollider2D that is switched off: the cells keep their collision shapes, the layer does not use them
		// until a script enables the collider (TilemapCollider2D.enabled).
		layer->set("collision_enabled", false);
		layer_node->set_meta("unity_collider_enabled", false);
		UnityImportReport::count("component:disabled tilemap colliders (kept switched off, a script can enable them)");
	}
	if (p_renderer) {
		_apply_sorting(p_ctx, layer_node, p_renderer->data);
	}
	layer_node->set_modulate(UnityYAML::to_color(p_tm.data.get("m_Color", Variant())));
	// Tile Anchor: where the sprite pivot of a tile sits in its cell (0.5, 0.5 = centred, the layout used above).
	if (p_tm.data.get("m_TileAnchor", Variant()).get_type() == Variant::DICTIONARY) {
		const Vector2 anchor = UnityYAML::to_vector2(p_tm.data["m_TileAnchor"], Vector2(0.5, 0.5));
		if (!anchor.is_equal_approx(Vector2(0.5, 0.5))) {
			layer_node->set_position(Vector2((anchor.x - 0.5) * p_cell.x, -(anchor.y - 0.5) * p_cell.y) * Unity2DConverter::PIXELS_PER_UNIT);
			UnityImportReport::count("tilemap:Tile Anchor other than the cell centre (layer moved by the difference)");
		}
	}
	if (UnityYAML::to_int(p_tm.data.get("m_TileOrientation", 0)) != 0) {
		UnityImportReport::count("warning:Tilemap tile orientation other than XY is not applied");
	}
	if (p_renderer) {
		// Individual mode sorts every tile on its own (with the sprites around it) instead of the chunk as a whole.
		if (UnityYAML::to_int(p_renderer->data.get("m_Mode", 0)) == 1) {
			layer_node->set_y_sort_enabled(true);
			UnityImportReport::count("tilemap:Individual sort mode became y sort (other objects sort with it when their common parent has y sort on)");
		}
		if (UnityYAML::to_int(p_renderer->data.get("m_SortOrder", 0)) != 0) {
			UnityImportReport::count("warning:Tilemap Renderer Sort Order other than Bottom Left is not applied");
		}
	}
	if (rule_tiles) {
		UnityImportReport::count("converted:Rule Tile cells (the sprites Unity chose at save time are baked in; the map looks as in Unity)");
		UnityImportReport::count("warning:Rule Tile rules are not attached: tiles painted at runtime are not re-resolved");
		p_ctx.host->warn("Rule tiles on a Tilemap: the sprites chosen at save time were converted, so the map looks as in Unity; the rules are not attached, so cells changed at runtime are not re-resolved.");
	}
	UnityImportReport::count("tilemap:tiles", placed);
	if (!tiles.is_empty() && placed == 0) {
		UnityImportReport::count("warning:Tilemap with " + itos(tiles.size()) + " listed tiles became a tilemap without tiles");
	}
	return layer_node;
}

const UnityPackageScripts::Entry *package_script_of_doc(const UnityYAML::Document &p_doc) {
	Variant script = p_doc.data.get("m_Script", Variant());
	if (script.get_type() != Variant::DICTIONARY) {
		return nullptr;
	}
	return UnityPackageScripts::find(String(Dictionary(script).get("guid", "")));
}

// The 2D light of Unity's Universal render pipeline (Light2D script) as a Godot 2D light: a radial texture of the outer radius for
// point lights, a DirectionalLight2D for global lights. Shape lights are approximated by a point light over their extent.
Node2D *_make_light_2d(Ctx &p_ctx, const UnityYAML::Document &p_doc, const String &p_object) {
	const Dictionary &d = p_doc.data;
	const int type = (int)UnityYAML::to_int(d.get("m_LightType", 3), 3); // 0 Parametric, 1 Freeform, 2 Sprite, 3 Point, 4 Global.
	const Color color = UnityYAML::to_color(d.get("m_Color", Variant()));
	const real_t intensity = UnityYAML::to_float(d.get("m_Intensity", 1.0), 1.0);
	// Serialized names as in the URP package (Light2D.cs): m_ShadowsEnabled (formerly m_ShadowIntensityEnabled), m_ShadowIntensity.
	const bool shadows = UnityYAML::to_float(d.get("m_ShadowIntensity", 0.75), 0.75) > 0.0 && UnityYAML::to_int(d.get("m_ShadowsEnabled", d.get("m_ShadowIntensityEnabled", 1)), 1) != 0;
	Node2D *result = nullptr;
	if (type == 4) {
		// An even brightness for everything lit: Godot's CanvasModulate is the same base term (it multiplies lit sprites and
		// leaves unshaded ones alone). Several Global lights add up.
		if (UnityYAML::to_int(d.get("m_Enabled", 1), 1) != 0) {
			p_ctx.global_light.r += color.r * intensity;
			p_ctx.global_light.g += color.g * intensity;
			p_ctx.global_light.b += color.b * intensity;
			p_ctx.has_global_light = true;
		}
		UnityImportReport::count("converted:Light2D (Global) -> CanvasModulate");
		return nullptr;
	} else {
		real_t outer = UnityYAML::to_float(d.get("m_PointLightOuterRadius", 1.0), 1.0);
		real_t inner = UnityYAML::to_float(d.get("m_PointLightInnerRadius", 0.0), 0.0);
		if (type != 3) {
			// Shape lights: the extent of the shape path plus the falloff.
			real_t extent = 0;
			Variant path = d.get("m_ShapePath", Variant());
			if (path.get_type() == Variant::ARRAY) {
				Array arr = path;
				for (int i = 0; i < arr.size(); i++) {
					const Vector3 pt = UnityYAML::to_vector3(arr[i]);
					extent = MAX(extent, Vector2(pt.x, pt.y).length());
				}
			}
			if (type == 0) {
				// A parametric light is a regular polygon of this radius (its path may not be saved).
				extent = MAX(extent, (real_t)UnityYAML::to_float(d.get("m_ShapeLightParametricRadius", 0.0), 0.0));
			}
			outer = extent + UnityYAML::to_float(d.get("m_ShapeLightFalloffSize", 0.5), 0.5);
			inner = 0;
			p_ctx.host->warn("Light2D '" + p_object + "' is a shape light; it is approximated by a point light over its extent.");
		}
		outer = MAX(outer, 0.01);
		PointLight2D *pl = memnew(PointLight2D);
		Ref<Gradient> grad;
		grad.instantiate();
		// Falloff Strength shapes the curve between the inner and the outer radius: 0.5 is a straight ramp (as before), higher
		// values fall off faster, lower ones keep the light bright longer.
		const real_t falloff = CLAMP((real_t)UnityYAML::to_float(d.get("m_FalloffIntensity", 0.5), 0.5), 0.0, 1.0);
		const real_t curve = Math::pow((real_t)2.0, (falloff - 0.5) * 2.0);
		const real_t start = CLAMP(inner / outer, 0.0, 0.99);
		Vector<float> offsets;
		Vector<Color> colors;
		const int steps = Math::is_equal_approx(curve, (real_t)1.0) ? 1 : 8;
		for (int i = 0; i <= steps; i++) {
			const real_t t = (real_t)i / steps;
			offsets.push_back(start + (1.0 - start) * t);
			const real_t v = Math::pow(1.0 - t, curve);
			colors.push_back(Color(v, v, v, 1));
		}
		grad->set_offsets(offsets);
		grad->set_colors(colors);
		Ref<GradientTexture2D> tex;
		tex.instantiate();
		tex->set_gradient(grad);
		tex->set_fill(GradientTexture2D::FILL_RADIAL);
		tex->set_fill_from(Vector2(0.5, 0.5));
		tex->set_fill_to(Vector2(1.0, 0.5));
		tex->set_width(256);
		tex->set_height(256);
		pl->set_texture(tex);
		pl->set_texture_scale(outer * Unity2DConverter::PIXELS_PER_UNIT / 128.0);
		pl->set_color(color);
		pl->set_energy(intensity);
		pl->set_shadow_enabled(shadows);
		const real_t softness = UnityYAML::to_float(d.get("m_ShadowSoftness", 0.3), 0.3);
		if (shadows && softness > 0.0) {
			pl->set_shadow_filter(softness > 0.6 ? Light2D::SHADOW_FILTER_PCF13 : Light2D::SHADOW_FILTER_PCF5);
			pl->set_shadow_smooth(softness * 4.0);
		}
		if (UnityYAML::to_int(d.get("m_BlendStyleIndex", 0)) != 0) {
			UnityImportReport::count("warning:Light2D blend style other than the first (Multiply) is drawn like Multiply");
		}
		if (Variant(d.get("m_ApplyToSortingLayers", Array())).get_type() == Variant::ARRAY && Array(d.get("m_ApplyToSortingLayers", Array())).size() > 0) {
			UnityImportReport::count("warning:Light2D Target Sorting Layers are not used (the light affects all layers)");
		}
		if (UnityYAML::to_int(d.get("m_UseNormalMap", 0)) != 0) {
			UnityImportReport::count("warning:Light2D normal map lighting is not applied");
		}
		const real_t cone = UnityYAML::to_float(d.get("m_PointLightOuterAngle", 360.0), 360.0);
		if (type == 3 && cone < 359.0) {
			p_ctx.host->warn("Light2D '" + p_object + "' has an outer angle of " + String::num(cone) + "; it lights all around.");
		}
		result = pl;
		UnityImportReport::count(type == 3 ? "converted:Light2D (Point) -> PointLight2D" : "converted:Light2D (shape light, approximated) -> PointLight2D");
	}
	p_ctx.point_lights++;
	result->set_name("Light2D");
	if (UnityYAML::to_int(d.get("m_Enabled", 1), 1) == 0) {
		result->set_visible(false);
	}
	return result;
}

// ShadowCaster2D: the shape path becomes a LightOccluder2D polygon.
Node2D *_make_shadow_caster_2d(Ctx &p_ctx, const UnityYAML::Document &p_doc, const String &p_object) {
	const Dictionary &d = p_doc.data;
	if (UnityYAML::to_int(d.get("m_CastsShadows", 1), 1) == 0) {
		return nullptr;
	}
	PackedVector2Array poly;
	Variant path = d.get("m_ShapePath", Variant());
	if (path.get_type() == Variant::ARRAY) {
		Array arr = path;
		for (int i = 0; i < arr.size(); i++) {
			const Vector3 pt = UnityYAML::to_vector3(arr[i]);
			poly.push_back(Vector2(pt.x, -pt.y) * Unity2DConverter::PIXELS_PER_UNIT);
		}
	}
	if (poly.size() < 3) {
		p_ctx.host->warn("ShadowCaster2D on '" + p_object + "' has no shape path (it follows the renderer outline in Unity); skipped.");
		UnityImportReport::count("component:ShadowCaster2D without a shape path");
		return nullptr;
	}
	LightOccluder2D *occ = memnew(LightOccluder2D);
	Ref<OccluderPolygon2D> shape;
	shape.instantiate();
	shape->set_polygon(poly);
	occ->set_occluder_polygon(shape);
	occ->set_name("ShadowCaster2D");
	UnityImportReport::count("converted:ShadowCaster2D -> LightOccluder2D");
	return occ;
}

Node2D *_convert_node(Ctx &p_ctx, const Node3D *p_node, Vector2 p_grid_cell, const Transform2D &p_parent_bake, int p_depth, Node2D *p_body_ancestor);

// World objects that sit below UI objects (a portrait with its camera below a holder Control) are converted like the rest of
// the scene: they become 2D nodes in place of the 3D ones.
static void _convert_world_below_ui(Ctx &p_ctx, Node *p_ui, Vector2 p_grid_cell, int p_depth) {
	for (int i = 0; i < p_ui->get_child_count(); i++) {
		Node *child = p_ui->get_child(i);
		if (Node3D *world = Object::cast_to<Node3D>(child)) {
			Node2D *c2 = _convert_node(p_ctx, world, p_grid_cell, Transform2D(), p_depth + 1, nullptr);
			p_ui->remove_child(world);
			if (c2) {
				p_ui->add_child(c2, true);
				p_ui->move_child(c2, i);
			} else {
				i--;
			}
			memdelete(world);
			continue;
		}
		_convert_world_below_ui(p_ctx, child, p_grid_cell, p_depth);
	}
}

Node2D *_convert_node(Ctx &p_ctx, const Node3D *p_node, Vector2 p_grid_cell, const Transform2D &p_parent_bake, int p_depth, Node2D *p_body_ancestor) {
	if (Object::cast_to<CollisionShape3D>(p_node) || Object::cast_to<Light3D>(p_node) || p_node->is_class("LightmapGI") || p_node->is_class("LightmapProbe")) {
		UnityImportReport::count(vformat("component:%s in a 2D scene", p_node->get_class()));
		return nullptr;
	}
	if (p_depth > 200) {
		return nullptr;
	}

	Vector<UnityYAML::Document> docs;
	if (p_node->has_meta(STASH_META)) {
		Array list = p_node->get_meta(STASH_META);
		for (int i = 0; i < list.size(); i++) {
			docs.push_back(_doc_from(list[i]));
		}
	}
	Vector<const UnityYAML::Document *> phys;
	const UnityYAML::Document *grid = nullptr;
	const UnityYAML::Document *tilemap = nullptr;
	const UnityYAML::Document *tm_renderer = nullptr;
	const UnityYAML::Document *tm_collider = nullptr;
	const UnityYAML::Document *animator = nullptr;
	const UnityYAML::Document *sorting_group = nullptr;
	bool composite = false;
	Vector<const UnityYAML::Document *> sprites;
	Vector<const UnityYAML::Document *> sprite_masks;
	Vector<const UnityYAML::Document *> light_docs;
	Vector<const UnityYAML::Document *> caster_docs;
	Vector<const UnityYAML::Document *> joint_docs;
	int64_t body_file_id = 0;
	for (int i = 0; i < docs.size(); i++) {
		const UnityYAML::Document *d = &docs[i];
		if (UnityPhysicsConverter::is_joint_2d(d->type_name)) {
			joint_docs.push_back(d);
		} else if (UnityPhysicsConverter::is_handled_2d_class(d->class_id)) {
			phys.push_back(d);
			if (d->class_id == UnityPhysicsConverter::CLASS_RIGIDBODY_2D) {
				body_file_id = d->file_id;
			}
			composite = composite || d->class_id == UnityPhysicsConverter::CLASS_COMPOSITE_COLLIDER_2D;
		} else if (d->type_name == "Grid") {
			grid = d;
		} else if (d->type_name == "Tilemap") {
			tilemap = d;
		} else if (d->type_name == "TilemapRenderer") {
			tm_renderer = d;
		} else if (d->type_name == "TilemapCollider2D") {
			tm_collider = d;
		} else if (d->type_name == "SpriteRenderer") {
			sprites.push_back(d);
		} else if (d->type_name == "SpriteMask") {
			sprite_masks.push_back(d);
		} else if (d->type_name == "Animator") {
			animator = d;
		} else if (d->type_name == "SortingGroup") {
			sorting_group = d;
		} else if (const UnityPackageScripts::Entry *known = package_script_of_doc(*d)) {
			if (String(known->name) == "Light2D") {
				light_docs.push_back(d);
			} else if (String(known->name) == "ShadowCaster2D") {
				caster_docs.push_back(d);
			}
		}
	}
	// RAII: the group applies to this object and everything below it.
	struct GroupScope {
		Ctx &ctx;
		bool saved_active;
		HashMap<int64_t, int> saved_ranks;
		GroupScope(Ctx &p_ctx, const UnityYAML::Document *p_group, const Node *p_node) :
				ctx(p_ctx), saved_active(p_ctx.group_active), saved_ranks(p_ctx.group_ranks) {
			if (p_group) {
				Vector<int64_t> keys;
				_collect_group_keys(ctx, p_node, keys, true);
				keys.sort();
				ctx.group_active = true;
				ctx.group_ranks.clear();
				int rank = 0;
				for (int i = 0; i < keys.size(); i++) {
					if (i > 0 && keys[i] == keys[i - 1]) {
						continue;
					}
					ctx.group_ranks[keys[i]] = rank++;
				}
			}
		}
		~GroupScope() {
			ctx.group_active = saved_active;
			ctx.group_ranks = saved_ranks;
		}
	} group_scope(p_ctx, sorting_group, p_node);
	if (grid) {
		Vector3 cs = UnityYAML::to_vector3(grid->data.get("m_CellSize", Variant()), Vector3(1, 1, 1));
		p_grid_cell = Vector2(cs.x, cs.y);
	}

	// Local transform: Unity (x, y, z) to Godot 2D (x, -y) in pixels; the rotation about z changes sign.
	const Transform3D t3 = p_node->get_transform();
	const Vector3 cx = t3.basis.get_column(0);
	const Vector3 cy = t3.basis.get_column(1);
	Transform2D t2(Vector2(cx.x, -cx.y), Vector2(-cy.x, cy.y), Vector2(t3.origin.x, -t3.origin.y) * Unity2DConverter::PIXELS_PER_UNIT);
	t2 = p_parent_bake * t2;

	const int first_pending = p_ctx.pending_shapes.size();
	Node2D *go = nullptr;
	Transform2D child_bake;
	bool is_body = false;
	if (!phys.is_empty()) {
		const int layer = (int)UnityYAML::to_int(p_node->get_meta("_unity_layer", 0));
		UnityPhysicsConverter::Result2D r = p_ctx.physics->convert_2d(phys, String(p_node->get_name()), layer, Vector2(cx.length(), cy.length()), UnityPhysicsConverter::Space2D(), p_body_ancestor != nullptr);
		if (r.body) {
			go = r.body;
			is_body = true;
			if (r.scale_baked) {
				child_bake.scale_basis(t2.get_scale());
				t2 = Transform2D(t2.get_rotation(), t2.get_origin());
			}
		}
		for (Node2D *shape : r.loose_shapes) {
			Ctx::PendingShape ps;
			ps.shape = shape;
			ps.body = p_body_ancestor;
			ps.layer = r.loose_layer;
			ps.mask = r.loose_mask;
			p_ctx.pending_shapes.push_back(ps);
		}
	}
	if (!go) {
		if (Object::cast_to<Camera3D>(p_node)) {
			Dictionary info;
			if (p_node->has_meta("unity_camera")) {
				info = p_node->get_meta("unity_camera");
			}
			if ((bool)info.get("render_texture", false)) {
				// Not the view of the scene: a plain node keeps the object (and its data) without taking over the screen.
				Node2D *other = memnew(Node2D);
				other->set_meta("unity_camera", info);
				go = other;
			}
		}
		if (go) {
			// Handled above.
		} else if (const Camera3D *cam3 = Object::cast_to<Camera3D>(p_node)) {
			Dictionary cam_meta;
			if (p_node->has_meta("unity_camera")) {
				cam_meta = p_node->get_meta("unity_camera");
			}
			// A URP overlay camera is not the view of the scene: it stays off (never current) and a CameraStack draws it.
			const bool is_overlay = (bool)cam_meta.get("overlay", false);
			if (!is_overlay) {
				p_ctx.has_camera = true;
			}
			Camera2D *cam = memnew(Camera2D);
			if (is_overlay) {
				cam->set_enabled(false);
			}
			if (p_node->has_meta("unity_follow")) {
				cam->set_meta("unity_follow", p_node->get_meta("unity_follow"));
			}
			if (p_node->has_meta("unity_camera")) {
				const Dictionary info = p_node->get_meta("unity_camera");
				cam->set_meta("unity_camera", info);
				const int flags = info.get("clear_flags", 1);
				if (!is_overlay && (flags == 1 || flags == 2) && info.has("background")) {
					// The screen is cleared with the camera's colour whenever this camera is the view (there is no sky in 2D).
					cam->set_background_mode(Camera2D::BACKGROUND_COLOR);
					cam->set_background_color(info["background"]);
					UnityImportReport::count("converted:camera background colour (clear flags Skybox or Solid Color) -> Camera2D background colour");
				}
			}
			if (cam3->get_projection() == Camera3D::PROJECTION_ORTHOGONAL) {
				const real_t view_h = GLOBAL_GET("display/window/size/viewport_height");
				const real_t z = view_h / MAX(0.001, cam3->get_size() * Unity2DConverter::PIXELS_PER_UNIT);
				cam->set_zoom(Vector2(z, z));
			} else {
				p_ctx.host->warn("Perspective camera in a 2D scene: Camera2D keeps zoom 1.");
			}
			go = cam;
		} else if (const AudioStreamPlayer3D *a3 = Object::cast_to<AudioStreamPlayer3D>(p_node)) {
			AudioStreamPlayer2D *a = memnew(AudioStreamPlayer2D);
			a->set_stream(a3->get_stream());
			a->set_volume_db(a3->get_volume_db());
			a->set_autoplay(a3->is_autoplay_enabled());
			go = a;
		} else {
			go = memnew(Node2D);
		}
	}
	for (int i = first_pending; i < p_ctx.pending_shapes.size(); i++) {
		p_ctx.pending_shapes.write[i].owner_node = go;
	}
	go->set_name(p_node->get_name());
	go->set_transform(t2);
	go->set_visible(p_node->is_visible());
	if (sorting_group) {
		// The group is one unit against the outside: its node takes the group's layer and order.
		const int group_order = (int)UnityYAML::to_int(sorting_group->data.get("m_SortingOrder", 0));
		const String *group_name = p_ctx.layers.getptr(UnityYAML::to_int(sorting_group->data.get("m_SortingLayerID", 0)) & 0xFFFFFFFFLL);
		if (group_scope.saved_active) {
			// A group inside a group sorts among the members of the outer one.
			if (const int *rank = group_scope.saved_ranks.getptr(_sort_key(p_ctx, UnityYAML::to_int(sorting_group->data.get("m_SortingLayerID", 0)), group_order))) {
				go->set_z_index(*rank);
			}
		} else if (group_name) {
			go->set_sorting_layer(StringName(*group_name));
			go->set_order_in_layer(CLAMP(group_order, -511, 511));
		} else if (group_order != 0) {
			go->set_z_index(CLAMP(group_order, -4096, 4096));
		}
	}
	go->set_process_mode(p_node->get_process_mode());
	if (p_node->has_meta("unity_components")) {
		go->set_meta("unity_components", p_node->get_meta("unity_components"));
	}
	// The C# layer (UnityEngine.GameObject) wraps nodes marked as GameObjects; tag and layer come along.
	go->set_meta("unity_go", true);
	for (const char *key : { "unity_tag", "unity_layer", "unity_builtin_components" }) {
		if (p_node->has_meta(key)) {
			go->set_meta(key, p_node->get_meta(key));
		}
	}
	if (p_node->has_meta("unity_tag")) {
		go->add_to_group(String(p_node->get_meta("unity_tag")), true);
	}
	Node2D *body_for_children = is_body && Object::cast_to<CollisionObject2D>(go) ? go : p_body_ancestor;
	if (is_body && body_file_id != 0) {
		p_ctx.bodies[body_file_id] = go;
	}
	for (const UnityYAML::Document *jd : joint_docs) {
		if (!Object::cast_to<PhysicsBody2D>(go)) {
			p_ctx.host->warn(jd->type_name + " on '" + String(p_node->get_name()) + "' needs a Rigidbody2D on the same object; skipped.");
			continue;
		}
		Ctx::PendingJoint pj;
		const Vector2 anchor_scale = child_bake != Transform2D() ? Vector2(cx.length(), cy.length()) : Vector2(1, 1);
		if (!p_ctx.physics->convert_joint_2d(*jd, anchor_scale, UnityPhysicsConverter::Space2D(), pj.info)) {
			continue;
		}
		pj.owner = go;
		for (Node2D *n : pj.info.nodes) {
			go->add_child(n, true);
		}
		p_ctx.joints.push_back(pj);
	}

	if (animator) {
		Ctx::PendingAnimator pa;
		pa.node = go;
		pa.data = animator->data;
		p_ctx.animators.push_back(pa);
	}
	for (const UnityYAML::Document *d : sprites) {
		go->add_child(_make_sprite(p_ctx, *d), true);
	}
	for (const UnityYAML::Document *d : sprite_masks) {
		go->add_child(_make_sprite_mask(p_ctx, *d), true);
	}
	for (const UnityYAML::Document *d : light_docs) {
		Node2D *light = _make_light_2d(p_ctx, *d, String(p_node->get_name()));
		if (light) {
			go->add_child(light, true);
		}
	}
	for (const UnityYAML::Document *d : caster_docs) {
		Node2D *occ = _make_shadow_caster_2d(p_ctx, *d, String(p_node->get_name()));
		if (occ) {
			go->add_child(occ, true);
		}
	}
	if (tilemap) {
		Node2D *tm = _make_tilemap(p_ctx, *tilemap, tm_renderer, tm_collider, composite, p_grid_cell, (int)UnityYAML::to_int(p_node->get_meta("_unity_layer", 0)));
		if (tm) {
			go->add_child(tm, true);
		}
	}

	// User interface (CanvasLayer / Control, see UnityUGUIConverter) is screen space: it moves over unchanged.
	for (int i = p_node->get_child_count() - 1; i >= 0; i--) {
		Node *ui = p_node->get_child(i);
		if (Object::cast_to<CanvasLayer>(ui) || Object::cast_to<Control>(ui)) {
			const_cast<Node3D *>(p_node)->remove_child(ui);
			go->add_child(ui, true);
			go->move_child(ui, 0);
			_convert_world_below_ui(p_ctx, ui, p_grid_cell, p_depth);
			_collect_ui_animators(p_ctx, ui);
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		const Node3D *c3 = Object::cast_to<Node3D>(p_node->get_child(i));
		if (!c3) {
			continue;
		}
		Node2D *c2 = _convert_node(p_ctx, c3, p_grid_cell, child_bake, p_depth + 1, body_for_children);
		if (c2) {
			go->add_child(c2, true);
		}
	}
	return go;
}

} // namespace

// A camera that followed a target in Unity (Cinemachine) gets a RemoteTransform2D on the target that moves it along (position only).
// Nodes with a scale of (nearly) zero on one axis: the engine reports "det == 0" when something inverts their transform. The importer keeps zero as
// 0.0001 (a zero-size Unity collider touches next to nothing, and an animation can scale it up again), and the report names the nodes (first 20).
static void _report_flat_2d(Node2D *p_root, Node *p_node, int &r_count) {
	if (Node2D *n2 = Object::cast_to<Node2D>(p_node)) {
		if (MIN(Math::abs(n2->get_scale().x), Math::abs(n2->get_scale().y)) < 0.0005 && r_count < 20) {
			r_count++;
			UnityImportReport::count("warning:2D node with a scale of zero on one axis (kept as 0.0001): " + UnityImportReport::mark(String(p_root->get_path_to(p_node))) + " " + n2->get_class() + " scale " + String(Variant(n2->get_scale())));
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_report_flat_2d(p_root, p_node->get_child(i), r_count);
	}
}

static void _attach_camera_follow(Node2D *p_root, Node *p_node) {
	if (Camera2D *cam = Object::cast_to<Camera2D>(p_node)) {
		if (cam->has_meta("unity_follow")) {
			Node2D *target = Object::cast_to<Node2D>(p_root->get_node_or_null(NodePath(String(cam->get_meta("unity_follow")))));
			cam->remove_meta("unity_follow");
			if (target && target != cam) {
				RemoteTransform2D *rt = memnew(RemoteTransform2D);
				rt->set_name("CameraFollow");
				target->add_child(rt, true);
				rt->set_remote_node(rt->get_path_to(cam));
				rt->set_update_rotation(false);
				rt->set_update_scale(false);
				UnityImportReport::count("converted:Camera follows its Cinemachine target (RemoteTransform2D, position only)");
			}
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_attach_camera_follow(p_root, p_node->get_child(i));
	}
}

Node2D *Unity2DConverter::flatten(const Node3D *p_root, UnityPhysicsConverter::Host *p_host, bool p_is_scene) {
	UnityPhysicsConverter physics(p_host);
	Ctx ctx;
	ctx.host = p_host;
	ctx.physics = &physics;
	if (!test_sorting_layers.is_empty()) {
		Vector<int64_t> ids;
		for (const KeyValue<int64_t, String> &kv : test_sorting_layers) {
			ctx.layers[kv.key & 0xFFFFFFFFLL] = kv.value;
			ids.push_back(kv.key & 0xFFFFFFFFLL);
		}
		ids.sort();
		for (int i = 0; i < ids.size(); i++) {
			ctx.layer_index[ids[i]] = i;
		}
	} else {
		Vector<UnityYAML::Document> docs;
		if (UnityYAML::parse_file("res://ProjectSettings/TagManager.asset", docs) == OK) {
			for (const UnityYAML::Document &d : docs) {
				Array list = d.data.get("m_SortingLayers", Array());
				for (int i = 0; i < list.size(); i++) {
					if (list[i].get_type() == Variant::DICTIONARY) {
						Dictionary l = list[i];
						const int64_t unique_id = UnityYAML::to_int(l.get("uniqueID", 0)) & 0xFFFFFFFFLL;
						const int place = ctx.layer_index.size();
						ctx.layer_index[unique_id] = place;
						ctx.layers[unique_id] = l.get("name", "");
					}
				}
			}
		}
	}
	{
		Vector<UnityYAML::Document> settings;
		if (UnityYAML::parse_file("res://ProjectSettings/ProjectSettings.asset", settings) == OK) {
			for (const UnityYAML::Document &d : settings) {
				if (d.data.has("m_ActiveColorSpace")) {
					ctx.linear_color_space = UnityYAML::to_int(d.data["m_ActiveColorSpace"], 0) == 1;
				}
			}
		}
		if (test_linear_color_space) {
			ctx.linear_color_space = true;
		}
	}
	Node2D *root = _convert_node(ctx, p_root, Vector2(1, 1), Transform2D(), 0, nullptr);
	if (!root) {
		root = memnew(Node2D);
		root->set_name(p_root->get_name());
	}
	// A prefab or a scene loaded additively next to another one must not bring a base brightness of its own: two CanvasModulate
	// nodes would clash, and a black base would hide everything the other scene lights. Only scene files add one, and the
	// black base (point lights without any Global light) only for scenes that have a camera, i.e. entry points.
	const bool black_base = !ctx.has_global_light && ctx.point_lights > 0 && p_is_scene && ctx.has_camera;
	if ((ctx.has_global_light && p_is_scene) || black_base) {
		// The project's lights add up in linear color space when the project is linear; Godot's 2D runs on sRGB values, so
		// the factor is converted to match mid-grey (an approximation, exact only for 0 and 1).
		Color base = ctx.has_global_light ? ctx.global_light : Color(0, 0, 0, 1);
		if (ctx.linear_color_space) {
			for (int c = 0; c < 3; c++) {
				base[c] = base[c] > 0 && base[c] < 1 ? Math::pow(base[c], 1.0 / 2.2) : base[c];
			}
		}
		base.a = 1.0;
		CanvasModulate *cm = memnew(CanvasModulate);
		cm->set_name("GlobalLight2D");
		cm->set_color(base);
		root->add_child(cm, true);
		root->move_child(cm, 0);
		UnityImportReport::count(ctx.has_global_light ? "converted:2D lighting base from Global lights" : "converted:2D lighting base is black (scene with camera and point lights but no Global light, as in URP)");
	} else if (ctx.has_global_light || ctx.point_lights > 0) {
		root->set_meta("unity_global_light", ctx.global_light);
		UnityImportReport::count(ctx.has_global_light ? "warning:Global light in a prefab: no base brightness added (kept as meta unity_global_light)" : "warning:2D lights without a Global light in a prefab or a scene without camera: no black base added");
	}
	// Animators last: their clips address nodes that must exist by now.
	for (const Pair<Node *, Dictionary> &ua : ctx.ui_animators) {
		UnityAnimationConverter::build_animator(ua.first, ua.second, p_host);
	}
	for (const Ctx::PendingAnimator &pa : ctx.animators) {
		UnityAnimationConverter::build_animator(pa.node, pa.data, p_host);
	}
	// Shapes of child objects belong to the Rigidbody2D above them (Unity compound colliders).
	HashMap<String, AnimatableBody2D *> own_bodies;
	for (const Ctx::PendingShape &ps : ctx.pending_shapes) {
		if (!ps.shape) {
			continue;
		}
		if (ps.body && ps.owner_node) {
			const Transform2D body_global = _global_of(ps.body);
			if (Math::is_zero_approx(body_global.determinant())) {
				// A body scaled to zero cannot be inverted; the shape keeps its own transform (a zero-size body draws and collides with nothing anyway).
				UnityImportReport::count("physics:a Rigidbody2D with a scale of zero keeps its child collider's own transform");
			} else {
				ps.shape->set_transform(body_global.affine_inverse() * _global_of(ps.owner_node) * ps.shape->get_transform());
			}
			Node *parent = ps.body;
			CollisionObject2D *co = Object::cast_to<CollisionObject2D>(ps.body);
			if (co && co->get_collision_layer() == 0 && co->get_collision_mask() == 0) {
				// A Rigidbody2D without shapes of its own takes the layer of its first child collider.
				co->set_collision_layer(ps.layer);
				co->set_collision_mask(ps.mask);
			}
			if (co && (ps.layer != co->get_collision_layer() || ps.mask != co->get_collision_mask())) {
				// A child collider on another Unity layer than its Rigidbody keeps its own layer and mask: its shapes go to a kinematic body
				// that moves with the Rigidbody (the shapes of one body have one layer and mask).
				const String key = vformat("%d/%d/%d", (int64_t)ps.body->get_instance_id(), (int64_t)ps.layer, (int64_t)ps.mask);
				AnimatableBody2D **found = own_bodies.getptr(key);
				AnimatableBody2D *own = found ? *found : nullptr;
				if (!own) {
					own = memnew(AnimatableBody2D);
					own->set_name(String(ps.owner_node->get_name()) + " Collider");
					own->set_collision_layer(ps.layer);
					own->set_collision_mask(ps.mask);
					ps.body->add_child(own, true);
					if (Node *ignore = Object::cast_to<Node>(ClassDB::instantiate("UnityCollisionIgnore"))) {
						// Unity ignores contacts between the colliders of one Rigidbody.
						own->add_child(ignore, true);
					}
					own_bodies[key] = own;
					UnityImportReport::count("physics:child collider on another layer than its Rigidbody keeps its own layer and mask (kinematic child body)");
				}
				parent = own;
			}
			parent->add_child(ps.shape, true);
		} else {
			memdelete(ps.shape);
		}
	}
	// Joints last: they need the bodies they connect to.
	for (const Ctx::PendingJoint &pj : ctx.joints) {
		Node2D *connected = nullptr;
		if (Node2D **n = ctx.bodies.getptr(pj.info.connected_body)) {
			connected = *n;
		}
		ctx.physics->finish_joint_2d(pj.info, pj.owner, connected, _global_of(pj.owner), connected ? _global_of(connected) : Transform2D());
	}
	_attach_camera_follow(root, root);
	int singular = 0;
	_report_flat_2d(root, root, singular);
	return root;
}
