extends Node

const Helper = preload("res://scripts/helper.gd")
const PluginLoader = preload("res://scripts/loader/plugin_loader.gd")

func _ready():
	var e := Enemy.new()
	var level := load("res://scripts/levels/level_%d.gd" % 1)
	print(Helper, PluginLoader, e, level)
