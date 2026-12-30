extends RefCounted
## Fails on purpose (expected exit code 1).


func run(p) -> void:
	await p.step(2)
	p.check(false, "this check is meant to fail")
