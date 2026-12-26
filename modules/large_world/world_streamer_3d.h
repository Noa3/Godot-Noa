/**************************************************************************/
/*  world_streamer_3d.h                                                   */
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

#include "world_position.h"

#include "core/io/resource.h"
#include "core/templates/hash_map.h"
#include "scene/main/node.h"

class FloatingOrigin;

// Tells the WorldStreamer3D where the content of a cell lives. Two ways, both without any package:
// a path scheme ("res://world/cell_{x}_{y}_{z}.tscn", loaded with ResourceLoader in the background) and an address
// scheme ("world/cell_{x}_{y}_{z}", loaded through the ContentPacks singleton if the project has that package).
// {x}, {y}, {z} are the cell numbers, {level} is 0 for the full cell and 1 for the cheap stand-in of a distant cell,
// {space} is the space id. A script can override _resolve() for any other rule.
class CellSource : public Resource {
	GDCLASS(CellSource, Resource);

public:
	enum Scheme {
		SCHEME_PATH,
		SCHEME_ADDRESS,
	};

private:
	Scheme scheme = SCHEME_PATH;
	String template_string = "res://world/cell_{x}_{y}_{z}.tscn";

	GDVIRTUAL3RC(String, _resolve, int, Vector3i, int)

protected:
	static void _bind_methods();

public:
	void set_scheme(Scheme p_scheme) { scheme = p_scheme; }
	Scheme get_scheme() const { return scheme; }
	void set_template(const String &p_template) { template_string = p_template; }
	String get_template() const { return template_string; }

	// Path or address of the cell, empty if this cell has no content at that level.
	String resolve(int p_space_id, const Vector3i &p_cell, int p_level) const;
};

VARIANT_ENUM_CAST(CellSource::Scheme);

// Loads and unloads the cells of a big world around one or more observers, and leaves the placement to the
// FloatingOrigin: the cells are added under "container" (by default the parent) and move with the world when
// the origin shifts. Cells are loaded in the background nearest first, unloaded with a margin (hysteresis), and
// several observers (the players on a server) keep the union of their surroundings loaded.
// A cell scene has its origin at the minimum corner of the cell.
class WorldStreamer3D : public Node {
	GDCLASS(WorldStreamer3D, Node);

	struct Cell {
		ObjectID node;
		int level = 0;
		Variant content_op; // ContentPacks operation, kept until the cell is unloaded.
	};
	struct Request {
		int level = 0;
		String ref;
		bool address = false;
		Variant op; // ContentOperation object (address scheme).
		bool op_done = false;
		bool op_ok = false;
		Ref<Resource> resource; // Ready result, waiting for instantiation.
	};
	struct Observer {
		Ref<WorldPosition> position;
		ObjectID node;
	};

	bool enabled = true;
	int space_id = 0;
	double cell_size = 256.0;
	double load_distance = 512.0;
	double unload_distance = 768.0;
	double proxy_distance = 0.0;
	bool vertical = false;
	bool camera_observer = true;
	int max_concurrent_loads = 4;
	int max_instances_per_frame = 1;
	double update_interval = 0.1;
	Ref<CellSource> source;
	NodePath container_path;
	NodePath origin_path;

	HashMap<Vector3i, Cell> loaded;
	HashMap<Vector3i, Request> pending;
	HashMap<String, Observer> observers;
	double timer = 0.0;
	bool warned_no_singleton = false;
	bool dirty = true;

	Node *_get_container() const;
	FloatingOrigin *_get_origin() const;
	struct Point {
		double v[3];
	};
	// Observer positions in absolute units of the streamed space.
	void _gather_observers(Vector<Point> &r_points) const;
	double _distance_to_cell(const Vector<Point> &p_points, const Vector3i &p_cell) const;
	void _update_cells();
	void _poll_requests();
	void _start_request(const Vector3i &p_cell, int p_level);
	void _cancel_request(const Vector3i &p_cell);
	bool _instantiate(const Vector3i &p_cell, Request &p_request);
	void _unload(const Vector3i &p_cell);
	void _on_content_done(const Vector3i &p_cell, int p_level);
	Vector3 _cell_local_position(const Vector3i &p_cell) const;
	Object *_content_packs();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_space_id(int p_id) {
		space_id = p_id;
		dirty = true;
	}
	int get_space_id() const { return space_id; }
	void set_cell_size(double p_size);
	double get_cell_size() const { return cell_size; }
	void set_load_distance(double p_distance);
	double get_load_distance() const { return load_distance; }
	void set_unload_distance(double p_distance);
	double get_unload_distance() const { return unload_distance; }
	void set_proxy_distance(double p_distance);
	double get_proxy_distance() const { return proxy_distance; }
	void set_vertical(bool p_vertical) {
		vertical = p_vertical;
		dirty = true;
	}
	bool is_vertical() const { return vertical; }
	void set_camera_observer(bool p_enabled) {
		camera_observer = p_enabled;
		dirty = true;
	}
	bool is_camera_observer() const { return camera_observer; }
	void set_max_concurrent_loads(int p_count) { max_concurrent_loads = MAX(1, p_count); }
	int get_max_concurrent_loads() const { return max_concurrent_loads; }
	void set_max_instances_per_frame(int p_count) { max_instances_per_frame = MAX(1, p_count); }
	int get_max_instances_per_frame() const { return max_instances_per_frame; }
	void set_update_interval(double p_seconds) { update_interval = MAX(0.0, p_seconds); }
	double get_update_interval() const { return update_interval; }
	void set_source(const Ref<CellSource> &p_source) {
		source = p_source;
		dirty = true;
	}
	Ref<CellSource> get_source() const { return source; }
	void set_container(const NodePath &p_path) { container_path = p_path; }
	NodePath get_container() const { return container_path; }
	void set_origin(const NodePath &p_path) { origin_path = p_path; }
	NodePath get_origin() const { return origin_path; }

	// Observers: anything that must see loaded cells. A player on a server is a key plus a WorldPosition.
	void set_observer(const Variant &p_key, const Ref<WorldPosition> &p_position);
	void track_node(const Variant &p_key, Node *p_node);
	void remove_observer(const Variant &p_key);
	void clear_observers();
	int get_observer_count() const { return observers.size(); }

	Vector3i world_to_cell(const Ref<WorldPosition> &p_position) const;
	Ref<WorldPosition> get_cell_corner(const Vector3i &p_cell) const;
	TypedArray<Vector3i> get_loaded_cells() const;
	bool is_cell_loaded(const Vector3i &p_cell) const { return loaded.has(p_cell); }
	Node *get_cell_node(const Vector3i &p_cell) const;
	int get_pending_count() const { return pending.size(); }
	// True when nothing is waiting: every wanted cell is loaded.
	bool is_idle() const { return pending.is_empty() && !dirty; }
	void refresh();

	PackedStringArray get_configuration_warnings() const override;
	WorldStreamer3D();
};
