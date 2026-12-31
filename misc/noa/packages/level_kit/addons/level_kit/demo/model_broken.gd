extends RefCounted
## A model with a hole: used by the tests to see that the check notices it.


func build() -> LevelModel:
	var m := LevelModel.box(Vector3(2, 2, 2))
	m.delete(m.top())
	return m
