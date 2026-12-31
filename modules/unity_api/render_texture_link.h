/**************************************************************************/
/*  render_texture_link.h                                                    */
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

#include "scene/main/node.h"

// Shows a Unity Render Texture in a TextureRect (a RawImage): the importer turns a camera that renders into a Render Texture into a SubViewport
// with that camera, tagged with the asset's guid (meta unity_render_texture), and puts this node under every RawImage that shows the asset. When
// both are in the tree the link hands the viewport's texture to the parent; it waits for the viewport if it is created later.
class UnityRenderTextureLink : public Node {
	GDCLASS(UnityRenderTextureLink, Node);

	String guid;
	bool linked = false;

	bool _link_viewport(Node *p_node);
	void _try_link();
	void _on_node_added(Node *p_node);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_guid(const String &p_guid) { guid = p_guid; }
	String get_guid() const { return guid; }
	bool is_linked() const { return linked; }
};
