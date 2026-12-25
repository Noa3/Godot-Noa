extends Node

const Helper = preload("res://scripts/helper.gd")
const PluginLoader = preload("res://scripts/loader/plugin_loader.gd")

func _ready():
	var e := Enemy.new()
	var level_script := load("res://scripts/levels/level_%d.gd" % 1)
	var level_scene := load("res://levels/level_%d.tscn" % 1)
	var levels := FileAccess.open("res://data/levels.json", FileAccess.READ)
	var fragment := "data/fragment_" + str(1) + ".json"
	var enemy_file := "enemy_a.json"
	print(Helper, PluginLoader, e, level_script, level_scene, levels, fragment, enemy_file)
