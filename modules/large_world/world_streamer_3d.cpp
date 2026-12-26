/**************************************************************************/
/*  world_streamer_3d.cpp                                                 */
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

#include "world_streamer_3d.h"

#include "floating_origin.h"
#include "world_space_3d.h"

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/resources/packed_scene.h"

// ---------------------------------------------------------------- CellSource

String CellSource::resolve(int p_space_id, const Vector3i &p_cell, int p_level) const {
	String custom;
	if (GDVIRTUAL_CALL(_resolve, p_space_id, p_cell, p_level, custom) && !custom.is_empty()) {
		return custom;
	}
	return template_string.replace("{x}", itos(p_cell.x))
			.replace("{y}", itos(p_cell.y))
			.replace("{z}", itos(p_cell.z))
			.replace("{level}", itos(p_level))
			.replace("{space}", itos(p_space_id));
}

void CellSource::_bind_methods() {
	BIND_ENUM_CONSTANT(SCHEME_PATH);
	BIND_ENUM_CONSTANT(SCHEME_ADDRESS);

	ClassDB::bind_method(D_METHOD("set_scheme", "scheme"), &CellSource::set_scheme);
	ClassDB::bind_method(D_METHOD("get_scheme"), &CellSource::get_scheme);
	ClassDB::bind_method(D_METHOD("set_template", "template"), &CellSource::set_template);
	ClassDB::bind_method(D_METHOD("get_template"), &CellSource::get_template);
	ClassDB::bind_method(D_METHOD("resolve", "space_id", "cell", "level"), &CellSource::resolve);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "scheme", PROPERTY_HINT_ENUM, "Path,Address"), "set_scheme", "get_scheme");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "template"), "set_template", "get_template");

	GDVIRTUAL_BIND(_resolve, "space_id", "cell", "level");
}

// ------------------------------------------------------------ WorldStreamer3D

WorldStreamer3D::WorldStreamer3D() {
}

void WorldStreamer3D::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	dirty = true;
}

void WorldStreamer3D::set_cell_size(double p_size) {
	ERR_FAIL_COND_MSG(p_size <= 0.0, "Cell size must be larger than zero.");
	cell_size = p_size;
	dirty = true;
}

void WorldStreamer3D::set_load_distance(double p_distance) {
	load_distance = MAX(0.0, p_distance);
	unload_distance = MAX(unload_distance, load_distance);
	dirty = true;
}

void WorldStreamer3D::set_unload_distance(double p_distance) {
	unload_distance = MAX(p_distance, load_distance);
	dirty = true;
}

void WorldStreamer3D::set_proxy_distance(double p_distance) {
	proxy_distance = MAX(0.0, p_distance);
	dirty = true;
}

Node *WorldStreamer3D::_get_container() const {
	if (!container_path.is_empty()) {
		Node *n = get_node_or_null(container_path);
		if (n) {
			return n;
		}
	}
	return get_parent();
}

FloatingOrigin *WorldStreamer3D::_get_origin() const {
	if (!origin_path.is_empty()) {
		FloatingOrigin *o = Object::cast_to<FloatingOrigin>(get_node_or_null(origin_path));
		if (o) {
			return o;
		}
	}
	if (!is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<FloatingOrigin>(get_tree()->get_first_node_in_group("floating_origin"));
}

Object *WorldStreamer3D::_content_packs() {
	if (!Engine::get_singleton()->has_singleton("ContentPacks")) {
		if (!warned_no_singleton) {
			warned_no_singleton = true;
			ERR_PRINT("WorldStreamer3D: the address scheme needs the ContentPacks singleton (content_packs module), which this build does not have. Use the path scheme or add the module.");
		}
		return nullptr;
	}
	return Engine::get_singleton()->get_singleton_object("ContentPacks");
}

void WorldStreamer3D::set_observer(const Variant &p_key, const Ref<WorldPosition> &p_position) {
	ERR_FAIL_COND(p_position.is_null());
	Observer &o = observers[String(p_key)];
	o.position = p_position;
	o.node = ObjectID();
	dirty = true;
}

void WorldStreamer3D::track_node(const Variant &p_key, Node *p_node) {
	ERR_FAIL_NULL(p_node);
	Observer &o = observers[String(p_key)];
	o.node = p_node->get_instance_id();
	o.position = Ref<WorldPosition>();
	dirty = true;
}

void WorldStreamer3D::remove_observer(const Variant &p_key) {
	observers.erase(String(p_key));
	dirty = true;
}

void WorldStreamer3D::clear_observers() {
	observers.clear();
	dirty = true;
}

void WorldStreamer3D::_gather_observers(Vector<Point> &r_points) const {
	FloatingOrigin *origin = _get_origin();
	auto from_node = [&](Node *p_node) {
		Node3D *n3 = Object::cast_to<Node3D>(p_node);
		if (!n3 || !n3->is_inside_tree()) {
			return;
		}
		const Vector3 p = n3->get_global_position();
		Ref<WorldPosition> wp;
		if (origin) {
			wp = origin->to_world_position(p);
		} else {
			wp = WorldPosition::from_doubles(p.x, p.y, p.z, space_id);
		}
		if (wp.is_null()) {
			return;
		}
		if (wp->get_space_id() != space_id) {
			// A FloatingOrigin of another space: the node is measured in that space.
			if (!WorldSpace3D::has_space(space_id) && space_id != 0) {
				return;
			}
			wp = WorldSpace3D::convert_position(wp, space_id);
			if (wp.is_null()) {
				return;
			}
		}
		Point pt;
		wp->get_doubles(pt.v);
		r_points.push_back(pt);
	};
	for (const KeyValue<String, Observer> &E : observers) {
		if (E.value.node.is_valid()) {
			from_node(ObjectDB::get_instance<Node>(E.value.node));
		} else if (E.value.position.is_valid()) {
			Ref<WorldPosition> wp = E.value.position;
			if (wp->get_space_id() != space_id) {
				if (!WorldSpace3D::has_space(space_id) || (wp->get_space_id() != 0 && !WorldSpace3D::has_space(wp->get_space_id()))) {
					continue;
				}
				wp = WorldSpace3D::convert_position(wp, space_id);
				if (wp.is_null()) {
					continue;
				}
			}
			Point pt;
			wp->get_doubles(pt.v);
			r_points.push_back(pt);
		}
	}
	if (camera_observer && is_inside_tree()) {
		Viewport *vp = get_viewport();
		Camera3D *cam = vp ? vp->get_camera_3d() : nullptr;
		if (cam) {
			from_node(cam);
		}
	}
}

double WorldStreamer3D::_distance_to_cell(const Vector<Point> &p_points, const Vector3i &p_cell) const {
	double best = Math::INF;
	const double lo[3] = { p_cell.x * cell_size, p_cell.y * cell_size, p_cell.z * cell_size };
	for (const Point &pt : p_points) {
		double sum = 0.0;
		for (int a = 0; a < 3; a++) {
			if (a == 1 && !vertical) {
				continue;
			}
			const double d = MAX(MAX(lo[a] - pt.v[a], 0.0), pt.v[a] - (lo[a] + cell_size));
			sum += d * d;
		}
		best = MIN(best, Math::sqrt(sum));
	}
	return best;
}

Vector3i WorldStreamer3D::world_to_cell(const Ref<WorldPosition> &p_position) const {
	ERR_FAIL_COND_V(p_position.is_null(), Vector3i());
	Ref<WorldPosition> wp = p_position;
	if (wp->get_space_id() != space_id) {
		wp = WorldSpace3D::convert_position(wp, space_id);
		ERR_FAIL_COND_V(wp.is_null(), Vector3i());
	}
	double d[3];
	wp->get_doubles(d);
	return Vector3i(Math::floor(d[0] / cell_size), vertical ? Math::floor(d[1] / cell_size) : 0, Math::floor(d[2] / cell_size));
}

Ref<WorldPosition> WorldStreamer3D::get_cell_corner(const Vector3i &p_cell) const {
	return WorldPosition::from_doubles(p_cell.x * cell_size, p_cell.y * cell_size, p_cell.z * cell_size, space_id);
}

Vector3 WorldStreamer3D::_cell_local_position(const Vector3i &p_cell) const {
	Ref<WorldPosition> corner = get_cell_corner(p_cell);
	FloatingOrigin *origin = _get_origin();
	if (origin) {
		return origin->to_local(corner);
	}
	double d[3];
	corner->get_doubles(d);
	return Vector3(d[0], d[1], d[2]);
}

TypedArray<Vector3i> WorldStreamer3D::get_loaded_cells() const {
	TypedArray<Vector3i> out;
	for (const KeyValue<Vector3i, Cell> &E : loaded) {
		out.push_back(E.key);
	}
	return out;
}

Node *WorldStreamer3D::get_cell_node(const Vector3i &p_cell) const {
	const Cell *c = loaded.getptr(p_cell);
	return c ? ObjectDB::get_instance<Node>(c->node) : nullptr;
}

void WorldStreamer3D::refresh() {
	dirty = true;
	timer = 0.0;
	if (is_inside_tree()) {
		_update_cells();
		_poll_requests();
	}
}

void WorldStreamer3D::_unload(const Vector3i &p_cell) {
	Cell *c = loaded.getptr(p_cell);
	if (!c) {
		return;
	}
	Node *n = ObjectDB::get_instance<Node>(c->node);
	if (n) {
		n->queue_free();
	}
	if (c->content_op.get_type() == Variant::OBJECT) {
		Object *cp = _content_packs();
		if (cp) {
			cp->call("release", c->content_op);
		}
	}
	loaded.erase(p_cell);
	emit_signal(SNAME("cell_unloaded"), p_cell);
}

void WorldStreamer3D::_cancel_request(const Vector3i &p_cell) {
	Request *r = pending.getptr(p_cell);
	if (!r) {
		return;
	}
	if (r->address) {
		Object *op = r->op.get_type() == Variant::OBJECT ? r->op.operator Object *() : nullptr;
		if (op) {
			if (op->has_signal("completed")) {
				List<Object::Connection> conns;
				op->get_signal_connection_list("completed", &conns);
				for (const Object::Connection &c : conns) {
					if (c.callable.get_object() == this) {
						op->disconnect("completed", c.callable);
					}
				}
			}
			op->call("cancel");
			Object *cp = _content_packs();
			if (cp) {
				cp->call("release", r->op);
			}
		}
	} else if (!r->ref.is_empty()) {
		// A threaded load cannot be stopped; take the result and drop it so that nothing stays reserved.
		if (r->resource.is_null()) {
			ResourceLoader::ThreadLoadStatus st = ResourceLoader::load_threaded_get_status(r->ref);
			if (st == ResourceLoader::THREAD_LOAD_LOADED) {
				ResourceLoader::load_threaded_get(r->ref);
			}
		}
	}
	pending.erase(p_cell);
}

void WorldStreamer3D::_on_content_done(const Vector3i &p_cell, int p_level) {
	Request *r = pending.getptr(p_cell);
	if (!r || r->level != p_level || r->op.get_type() != Variant::OBJECT) {
		return;
	}
	Object *op = r->op;
	r->op_done = true;
	r->op_ok = op && bool(op->call("succeeded"));
	if (r->op_ok) {
		r->resource = op->get("result");
	}
}

void WorldStreamer3D::_start_request(const Vector3i &p_cell, int p_level) {
	if (source.is_null()) {
		return;
	}
	const String ref = source->resolve(space_id, p_cell, p_level);
	Request req;
	req.level = p_level;
	req.ref = ref;
	if (ref.is_empty()) {
		// No content for this cell: nothing to load, remember it as an empty cell.
		Cell &c = loaded[p_cell];
		c.level = p_level;
		emit_signal(SNAME("cell_loaded"), p_cell, Variant());
		return;
	}
	if (source->get_scheme() == CellSource::SCHEME_ADDRESS) {
		Object *cp = _content_packs();
		if (!cp) {
			return;
		}
		if (!bool(cp->call("has_address", ref))) {
			Cell &c = loaded[p_cell];
			c.level = p_level;
			emit_signal(SNAME("cell_loaded"), p_cell, Variant());
			return;
		}
		req.address = true;
		Variant op = cp->call("load_asset", ref);
		Object *op_obj = op.get_type() == Variant::OBJECT ? op.operator Object *() : nullptr;
		if (!op_obj) {
			emit_signal(SNAME("cell_load_failed"), p_cell, vformat("ContentPacks did not return an operation for '%s'.", ref));
			return;
		}
		req.op = op;
		pending[p_cell] = req;
		op_obj->connect("completed", callable_mp(this, &WorldStreamer3D::_on_content_done).bind(p_cell, p_level), CONNECT_ONE_SHOT);
		return;
	}
	if (!ResourceLoader::exists(ref)) {
		Cell &c = loaded[p_cell];
		c.level = p_level;
		emit_signal(SNAME("cell_loaded"), p_cell, Variant());
		return;
	}
	Error err = ResourceLoader::load_threaded_request(ref, "PackedScene");
	if (err != OK) {
		emit_signal(SNAME("cell_load_failed"), p_cell, vformat("Could not start loading '%s'.", ref));
		return;
	}
	pending[p_cell] = req;
}

bool WorldStreamer3D::_instantiate(const Vector3i &p_cell, Request &p_request) {
	Ref<PackedScene> ps = p_request.resource;
	Node *container = _get_container();
	if (ps.is_null() || !container) {
		emit_signal(SNAME("cell_load_failed"), p_cell, vformat("'%s' is not a scene.", p_request.ref));
		return false;
	}
	Node *inst = ps->instantiate();
	if (!inst) {
		emit_signal(SNAME("cell_load_failed"), p_cell, vformat("Could not instantiate '%s'.", p_request.ref));
		return false;
	}
	inst->set_name(vformat("Cell_%d_%d_%d", p_cell.x, p_cell.y, p_cell.z));
	if (Node3D *n3 = Object::cast_to<Node3D>(inst)) {
		n3->set_position(_cell_local_position(p_cell));
	}
	// The old content of the cell (another level) goes away when the new one is there.
	Cell old;
	bool had_old = false;
	if (Cell *oc = loaded.getptr(p_cell)) {
		old = *oc;
		had_old = true;
	}
	container->add_child(inst);
	Cell &c = loaded[p_cell];
	c.node = inst->get_instance_id();
	c.level = p_request.level;
	c.content_op = p_request.op;
	if (had_old) {
		if (Node *on = ObjectDB::get_instance<Node>(old.node)) {
			on->queue_free();
		}
		if (old.content_op.get_type() == Variant::OBJECT) {
			if (Object *cp = _content_packs()) {
				cp->call("release", old.content_op);
			}
		}
	}
	emit_signal(SNAME("cell_loaded"), p_cell, inst);
	return true;
}

void WorldStreamer3D::_poll_requests() {
	int budget = max_instances_per_frame;
	Vector<Vector3i> done;
	for (KeyValue<Vector3i, Request> &E : pending) {
		Request &r = E.value;
		if (r.resource.is_null()) {
			if (r.address) {
				if (r.op_done && !r.op_ok) {
					emit_signal(SNAME("cell_load_failed"), E.key, vformat("Loading '%s' through ContentPacks failed.", r.ref));
					done.push_back(E.key);
				}
			} else {
				ResourceLoader::ThreadLoadStatus st = ResourceLoader::load_threaded_get_status(r.ref);
				if (st == ResourceLoader::THREAD_LOAD_LOADED) {
					r.resource = ResourceLoader::load_threaded_get(r.ref);
				} else if (st == ResourceLoader::THREAD_LOAD_FAILED || st == ResourceLoader::THREAD_LOAD_INVALID_RESOURCE) {
					emit_signal(SNAME("cell_load_failed"), E.key, vformat("Loading '%s' failed.", r.ref));
					done.push_back(E.key);
				}
			}
		}
		if (r.resource.is_valid() && budget > 0) {
			budget--;
			_instantiate(E.key, r);
			done.push_back(E.key);
		}
	}
	for (const Vector3i &k : done) {
		pending.erase(k);
	}
}

void WorldStreamer3D::_update_cells() {
	dirty = false;
	Vector<Point> points;
	if (enabled) {
		_gather_observers(points);
	}
	const double reach = MAX(load_distance, proxy_distance);
	const double keep_margin = unload_distance - load_distance;

	// Wanted cells and their level.
	HashMap<Vector3i, int> wanted;
	for (const Point &pt : points) {
		const int ylo = vertical ? int(Math::floor((pt.v[1] - reach) / cell_size)) : 0;
		const int yhi = vertical ? int(Math::floor((pt.v[1] + reach) / cell_size)) : 0;
		const int xlo = int(Math::floor((pt.v[0] - reach) / cell_size));
		const int xhi = int(Math::floor((pt.v[0] + reach) / cell_size));
		const int zlo = int(Math::floor((pt.v[2] - reach) / cell_size));
		const int zhi = int(Math::floor((pt.v[2] + reach) / cell_size));
		const int64_t count = int64_t(xhi - xlo + 1) * (yhi - ylo + 1) * (zhi - zlo + 1);
		ERR_FAIL_COND_MSG(count > 100000, "WorldStreamer3D: the load distance covers too many cells. Use a larger cell size or a smaller distance.");
		for (int x = xlo; x <= xhi; x++) {
			for (int y = ylo; y <= yhi; y++) {
				for (int z = zlo; z <= zhi; z++) {
					const Vector3i c(x, y, z);
					Vector<Point> one;
					one.push_back(pt);
					const double d = _distance_to_cell(one, c);
					int level = -1;
					if (d <= load_distance) {
						level = 0;
					} else if (proxy_distance > load_distance && d <= proxy_distance) {
						level = 1;
					}
					if (level >= 0) {
						int *existing = wanted.getptr(c);
						if (!existing || *existing > level) {
							wanted[c] = level;
						}
					}
				}
			}
		}
	}

	// Unload what is out of reach (with a margin so that standing on a border does not flip cells).
	Vector<Vector3i> to_unload;
	for (const KeyValue<Vector3i, Cell> &E : loaded) {
		if (wanted.has(E.key)) {
			continue;
		}
		const double d = _distance_to_cell(points, E.key);
		const double keep = (E.value.level == 0 ? load_distance : MAX(proxy_distance, load_distance)) + keep_margin;
		if (d > keep) {
			to_unload.push_back(E.key);
		}
	}
	for (const Vector3i &k : to_unload) {
		_unload(k);
	}

	// Cancel requests nobody wants any more.
	Vector<Vector3i> to_cancel;
	for (const KeyValue<Vector3i, Request> &E : pending) {
		const int *lv = wanted.getptr(E.key);
		if (!lv || *lv != E.value.level) {
			to_cancel.push_back(E.key);
		}
	}
	for (const Vector3i &k : to_cancel) {
		_cancel_request(k);
	}

	// New requests, nearest first.
	struct Todo {
		Vector3i cell;
		int level;
		double dist;
		bool operator<(const Todo &p_o) const { return dist < p_o.dist; }
	};
	Vector<Todo> todo;
	for (const KeyValue<Vector3i, int> &E : wanted) {
		if (pending.has(E.key)) {
			continue;
		}
		const Cell *c = loaded.getptr(E.key);
		if (c) {
			// Already there: better or equal level is enough.
			if (c->level <= E.value) {
				continue;
			}
		}
		Todo t;
		t.cell = E.key;
		t.level = E.value;
		t.dist = _distance_to_cell(points, E.key);
		todo.push_back(t);
	}
	todo.sort();
	for (const Todo &t : todo) {
		if (int(pending.size()) >= max_concurrent_loads) {
			dirty = true; // Come back when a slot is free.
			break;
		}
		_start_request(t.cell, t.level);
	}
	if (!pending.is_empty()) {
		dirty = true;
	}
}

void WorldStreamer3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			if (source.is_null()) {
				// No source set: use the default path scheme ("res://world/cell_{x}_{y}_{z}.tscn").
				// Created here and not in the constructor so that the class default stays empty.
				source.instantiate();
			}
			set_process_internal(true);
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			timer -= get_process_delta_time();
			if (dirty || timer <= 0.0) {
				timer = update_interval;
				_update_cells();
			}
			_poll_requests();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			Vector<Vector3i> keys;
			for (const KeyValue<Vector3i, Request> &E : pending) {
				keys.push_back(E.key);
			}
			for (const Vector3i &k : keys) {
				_cancel_request(k);
			}
			keys.clear();
			for (const KeyValue<Vector3i, Cell> &E : loaded) {
				keys.push_back(E.key);
			}
			for (const Vector3i &k : keys) {
				_unload(k);
			}
		} break;
	}
}

PackedStringArray WorldStreamer3D::get_configuration_warnings() const {
	PackedStringArray warnings = Node::get_configuration_warnings();
	if (!_get_container()) {
		warnings.push_back(RTR("The streamer needs a parent (or a Container) to put the loaded cells under."));
	}
	return warnings;
}

void WorldStreamer3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &WorldStreamer3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &WorldStreamer3D::is_enabled);
	ClassDB::bind_method(D_METHOD("set_space_id", "space_id"), &WorldStreamer3D::set_space_id);
	ClassDB::bind_method(D_METHOD("get_space_id"), &WorldStreamer3D::get_space_id);
	ClassDB::bind_method(D_METHOD("set_cell_size", "size"), &WorldStreamer3D::set_cell_size);
	ClassDB::bind_method(D_METHOD("get_cell_size"), &WorldStreamer3D::get_cell_size);
	ClassDB::bind_method(D_METHOD("set_load_distance", "distance"), &WorldStreamer3D::set_load_distance);
	ClassDB::bind_method(D_METHOD("get_load_distance"), &WorldStreamer3D::get_load_distance);
	ClassDB::bind_method(D_METHOD("set_unload_distance", "distance"), &WorldStreamer3D::set_unload_distance);
	ClassDB::bind_method(D_METHOD("get_unload_distance"), &WorldStreamer3D::get_unload_distance);
	ClassDB::bind_method(D_METHOD("set_proxy_distance", "distance"), &WorldStreamer3D::set_proxy_distance);
	ClassDB::bind_method(D_METHOD("get_proxy_distance"), &WorldStreamer3D::get_proxy_distance);
	ClassDB::bind_method(D_METHOD("set_vertical", "vertical"), &WorldStreamer3D::set_vertical);
	ClassDB::bind_method(D_METHOD("is_vertical"), &WorldStreamer3D::is_vertical);
	ClassDB::bind_method(D_METHOD("set_camera_observer", "enabled"), &WorldStreamer3D::set_camera_observer);
	ClassDB::bind_method(D_METHOD("is_camera_observer"), &WorldStreamer3D::is_camera_observer);
	ClassDB::bind_method(D_METHOD("set_max_concurrent_loads", "count"), &WorldStreamer3D::set_max_concurrent_loads);
	ClassDB::bind_method(D_METHOD("get_max_concurrent_loads"), &WorldStreamer3D::get_max_concurrent_loads);
	ClassDB::bind_method(D_METHOD("set_max_instances_per_frame", "count"), &WorldStreamer3D::set_max_instances_per_frame);
	ClassDB::bind_method(D_METHOD("get_max_instances_per_frame"), &WorldStreamer3D::get_max_instances_per_frame);
	ClassDB::bind_method(D_METHOD("set_update_interval", "seconds"), &WorldStreamer3D::set_update_interval);
	ClassDB::bind_method(D_METHOD("get_update_interval"), &WorldStreamer3D::get_update_interval);
	ClassDB::bind_method(D_METHOD("set_source", "source"), &WorldStreamer3D::set_source);
	ClassDB::bind_method(D_METHOD("get_source"), &WorldStreamer3D::get_source);
	ClassDB::bind_method(D_METHOD("set_container", "path"), &WorldStreamer3D::set_container);
	ClassDB::bind_method(D_METHOD("get_container"), &WorldStreamer3D::get_container);
	ClassDB::bind_method(D_METHOD("set_origin", "path"), &WorldStreamer3D::set_origin);
	ClassDB::bind_method(D_METHOD("get_origin"), &WorldStreamer3D::get_origin);

	ClassDB::bind_method(D_METHOD("set_observer", "key", "position"), &WorldStreamer3D::set_observer);
	ClassDB::bind_method(D_METHOD("track_node", "key", "node"), &WorldStreamer3D::track_node);
	ClassDB::bind_method(D_METHOD("remove_observer", "key"), &WorldStreamer3D::remove_observer);
	ClassDB::bind_method(D_METHOD("clear_observers"), &WorldStreamer3D::clear_observers);
	ClassDB::bind_method(D_METHOD("get_observer_count"), &WorldStreamer3D::get_observer_count);
	ClassDB::bind_method(D_METHOD("world_to_cell", "position"), &WorldStreamer3D::world_to_cell);
	ClassDB::bind_method(D_METHOD("get_cell_corner", "cell"), &WorldStreamer3D::get_cell_corner);
	ClassDB::bind_method(D_METHOD("get_loaded_cells"), &WorldStreamer3D::get_loaded_cells);
	ClassDB::bind_method(D_METHOD("is_cell_loaded", "cell"), &WorldStreamer3D::is_cell_loaded);
	ClassDB::bind_method(D_METHOD("get_cell_node", "cell"), &WorldStreamer3D::get_cell_node);
	ClassDB::bind_method(D_METHOD("get_pending_count"), &WorldStreamer3D::get_pending_count);
	ClassDB::bind_method(D_METHOD("is_idle"), &WorldStreamer3D::is_idle);
	ClassDB::bind_method(D_METHOD("refresh"), &WorldStreamer3D::refresh);

	ADD_SIGNAL(MethodInfo("cell_loaded", PropertyInfo(Variant::VECTOR3I, "cell"), PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, "Node")));
	ADD_SIGNAL(MethodInfo("cell_unloaded", PropertyInfo(Variant::VECTOR3I, "cell")));
	ADD_SIGNAL(MethodInfo("cell_load_failed", PropertyInfo(Variant::VECTOR3I, "cell"), PropertyInfo(Variant::STRING, "message")));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "source", PROPERTY_HINT_RESOURCE_TYPE, "CellSource"), "set_source", "get_source");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "space_id", PROPERTY_HINT_RANGE, "0,1000000,1,or_greater"), "set_space_id", "get_space_id");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cell_size", PROPERTY_HINT_RANGE, "0.001,100000000,0.001,or_greater,exp,suffix:m"), "set_cell_size", "get_cell_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "load_distance", PROPERTY_HINT_RANGE, "0,100000000,0.1,or_greater,exp,suffix:m"), "set_load_distance", "get_load_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "unload_distance", PROPERTY_HINT_RANGE, "0,100000000,0.1,or_greater,exp,suffix:m"), "set_unload_distance", "get_unload_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "proxy_distance", PROPERTY_HINT_RANGE, "0,100000000,0.1,or_greater,exp,suffix:m"), "set_proxy_distance", "get_proxy_distance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "vertical"), "set_vertical", "is_vertical");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "camera_observer"), "set_camera_observer", "is_camera_observer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_concurrent_loads", PROPERTY_HINT_RANGE, "1,64,1"), "set_max_concurrent_loads", "get_max_concurrent_loads");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_instances_per_frame", PROPERTY_HINT_RANGE, "1,64,1"), "set_max_instances_per_frame", "get_max_instances_per_frame");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0,10,0.01,suffix:s"), "set_update_interval", "get_update_interval");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "container", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_container", "get_container");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "origin", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "FloatingOrigin"), "set_origin", "get_origin");
}
