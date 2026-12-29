/**************************************************************************/
/*  unity_2d_converter.h                                                  */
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
#include "unity_physics_converter.h"
#include "unity_yaml.h"

#include "core/templates/hash_map.h"
#include "scene/2d/node_2d.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/texture.h"

// Builds 2D scenes from Unity scenes and prefabs.
//
// Unity keeps 2D content in the same 3D transform hierarchy as everything else. UnitySceneConverter builds the
// normal Node3D tree first and stashes the 2D components (SpriteRenderer, Tilemap, Grid, 2D physics, ...) in the
// metadata of each node. When a file has such components and no 3D meshes, flatten() rebuilds the tree as Node2D:
// Unity units become 100 pixels, y points down, z rotation is negated. Files that mix both stay 3D and the 2D
// components are reported as not converted.
class Unity2DConverter {
public:
	static constexpr real_t PIXELS_PER_UNIT = 100.0; // Godot pixels per Unity unit (the sprite scale is 100 / sprite PPU).

	struct SpriteInfo {
		bool found = false;
		String name;
		String texture_path;
		Ref<Texture2D> texture;
		Rect2i rect; // Pixels in the texture, origin top-left.
		Vector2 pivot = Vector2(0.5, 0.5); // Fraction of the rect, origin bottom-left (Unity).
		Vector4i border; // Left, bottom, right, top (Unity).
		real_t pixels_per_unit = 100.0;
		bool point_filter = false; // Filter Mode "Point (no filter)" in the texture's import settings.
	};

	// Components that this class turns into 2D nodes (the physics ones are handled by UnityPhysicsConverter).
	static bool is_2d_component(const UnityYAML::Document &p_component);
	// Puts the component into the node's metadata ("_unity_2d"), together with the GameObject's layer.
	static void stash(Node3D *p_node, const UnityYAML::Document &p_component, int p_layer);
	static bool has_2d(const Node *p_root);
	static bool has_3d_content(const Node *p_root);
	// Removes the stashed data (3D result).
	static void clear_stash(Node *p_root);

	// Texture and rect of the sprite a SpriteRenderer or tile points to.
	static SpriteInfo resolve_sprite(const Variant &p_sprite_ref, UnityPhysicsConverter::Host *p_host);

	// Texture of a resolved sprite: the texture itself or an AtlasTexture of the sheet entry.
	static Ref<Texture2D> sprite_texture(const SpriteInfo &p_info);
	static String path_for_guid(const String &p_guid);

	// Rebuilds the tree. The result is a Node2D with the same name as p_root.
	// p_is_scene: a scene file (not a prefab); only scenes get a CanvasModulate for the Global light.
	static Node2D *flatten(const Node3D *p_root, UnityPhysicsConverter::Host *p_host, bool p_is_scene = false);

	// Test hooks: texture and guid lookup without a project in res://.
	static HashMap<String, String> test_guid_paths;
	static HashMap<String, Ref<Texture2D>> test_textures;
	static HashMap<int64_t, String> test_sorting_layers;
	static bool test_linear_color_space; // Tests: treat the project as linear color space.
};
