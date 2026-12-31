extends RefCounted
## The engine prints an error while the script runs (expected exit code 1).


func run(p) -> void:
	await p.step(2)
	push_error("deliberate error from the play script")
	await p.step(2)
