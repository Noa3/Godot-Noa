extends Node3D
## The meadow as a scene: a Meadow node, a camera and a few named places to look from. In a window the camera
## walks the path; set `places_only` (or call go_to) for fixed viewpoints, which is what the play test does.
##   godot --path <project>                                           (this scene is the main scene)
##   godot --path <project> -s res://addons/test_framework/playtest_cli.gd -- --play=res://tests/play_look.gd

const PLACES := {
	"path": [Vector3(-6.0, 1.7, 2.0), Vector3(14.0, 1.5, 9.0)],
	"grass": [Vector3(2.0, 0.55, -2.0), Vector3(6.0, 0.9, -8.0)],
	"tree": [Vector3(-22.0, 2.6, 18.0), Vector3(-6.0, 4.5, 36.0)],
	"hill": [Vector3(20.0, 14.0, -20.0), Vector3(0.0, 4.0, 40.0)],
	"sun": [Vector3(0.0, 1.6, 0.0), Vector3(-14.0, 5.0, -18.0)],
}

@export var places_only := false
@export var quality: Meadow.Quality = Meadow.Quality.AUTO

var meadow: Meadow
var camera: Camera3D
var _walker: Node3D
var _t := 0.0


func _ready() -> void:
	meadow = Meadow.new()
	meadow.quality = quality
	add_child(meadow)
	camera = Camera3D.new()
	camera.name = "Camera"
	camera.fov = 62.0
	camera.far = 2500.0
	add_child(camera)
	camera.make_current()
	_walker = Node3D.new()
	_walker.name = "Walker"
	add_child(_walker)
	meadow.walker = _walker
	go_to("path")


func go_to(place: String) -> void:
	if place == "crown":
		# in front of the tree nearest to the middle, looking at its crown from the shady side of the sun
		var spots := meadow.tree_spots()
		if spots.is_empty():
			return go_to("tree")
		spots.sort_custom(func(a: Vector3, b: Vector3) -> bool: return Vector2(a.x, a.y).length() < Vector2(b.x, b.y).length())
		var t := spots[0]
		var from := Vector2(t.x, t.y) + Vector2(1.0, -0.6).normalized() * (t.z * 2.2 + 3.0)
		camera.position = Vector3(from.x, Meadow.height_at(from.x, from.y) + 1.8, from.y)
		camera.look_at(Vector3(t.x, Meadow.height_at(t.x, t.y) + 5.0, t.y))
		_walker.global_position = camera.global_position + Vector3(0, -50, 0)
		return
	var p: Array = PLACES[place]
	camera.position = p[0]
	camera.look_at(p[1])
	_walker.global_position = camera.global_position + camera.global_transform.basis.z * -3.0


func _process(delta: float) -> void:
	if places_only:
		return
	_t += delta * 0.04
	var x := -30.0 + 80.0 * fposmod(_t, 1.0)
	var z := 7.0 * sin(x * 0.022) + 6.0
	var h := Meadow.height_at(x, z)
	camera.position = Vector3(x, h + 1.7, z - 2.5)
	camera.look_at(Vector3(x + 8.0, h + 1.3, 7.0 * sin((x + 8.0) * 0.022) + 6.0))
	_walker.global_position = Vector3(x + 3.0, h, 7.0 * sin((x + 3.0) * 0.022) + 6.0)
