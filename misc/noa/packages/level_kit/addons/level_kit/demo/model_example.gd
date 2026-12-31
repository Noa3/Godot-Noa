extends RefCounted
## An example model for level_model_cli.gd: a small gatehouse. A wall with a round arch, two towers, a stair up to a
## platform and a recess in the platform's front, all as one script.
##
##   godotn --path <project> -s res://addons/level_kit/level_model_cli.gd -- --model=res://addons/level_kit/demo/model_example.gd


func build() -> LevelModel:
	var wall := LevelModel.arch(Vector3(8, 5, 1.0), 14)
	wall.bevel(0.06, wall.edges_of(wall.top()))
	var tower := LevelModel.prism(Vector3(2.2, 7, 2.2), 8)
	tower.inset(0.25, tower.top()).extrude_out(0.5)
	var platform := LevelModel.box(Vector3(8, 1.0, 3))
	platform.niche(0.4, 0.2, platform.front())
	var stairs := LevelModel.stairs(Vector3(2, 1.0, 3), 5)
	var gate := wall
	gate.append(tower, Vector3(-5, 0, 0))
	gate.append(tower, Vector3(5, 0, 0))
	gate.append(platform, Vector3(0, 0, 2.5))
	gate.append(stairs, Vector3(0, 0, 5.5))
	return gate.clean()
