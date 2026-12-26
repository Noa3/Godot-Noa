extends Node2D
var counter := 0
signal ping(a)
func method0() -> void:
	counter += 1
func method1(a: int) -> int:
	return a + 1
func on_ping(_a) -> void:
	counter += 1
