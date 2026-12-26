extends Node3D
# Test game for tests/server_export/run_test.sh. Prints lines that start with TEST; the script compares them between
# the normal export and the dedicated server export.

@onready var mat: Material = $Visual.material_override


func _ready() -> void:
	var hm: Image = load("res://heightmap.png").get_image()
	print("TEST heightmap=", hm.get_width(), "x", hm.get_height(), " h=", snappedf(hm.get_pixel(10, 10).r, 0.001))
	print("TEST mesh_aabb=", $Visual.mesh.get_aabb().size)
	print("TEST material_is_set=", mat != null)
	print("TEST sound_length=", snappedf($Music.stream.get_length(), 0.01))

	var nav_mesh := NavigationMesh.new()
	nav_mesh.vertices = PackedVector3Array([Vector3(-10, 0, -10), Vector3(10, 0, -10), Vector3(10, 0, 10), Vector3(-10, 0, 10)])
	nav_mesh.add_polygon(PackedInt32Array([0, 1, 2, 3]))
	var region := NavigationRegion3D.new()
	region.navigation_mesh = nav_mesh
	add_child(region)

	for i in 120:
		await get_tree().physics_frame
	var path := NavigationServer3D.map_get_path(get_world_3d().navigation_map, Vector3(-5, 0, -5), Vector3(5, 0, 5), true)
	print("TEST path_points=", path.size(), " end=", path[path.size() - 1] if path.size() > 0 else "none")
	$Ray.force_raycast_update()
	print("TEST ball_y=", snappedf($Ball.position.y, 0.001), " ray_hit=", $Ray.get_collider() != null)
	get_tree().quit()
