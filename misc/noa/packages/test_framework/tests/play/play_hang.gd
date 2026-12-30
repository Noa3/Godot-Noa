extends RefCounted
## Blocks the main thread, like a window that is not drawn any more (watchdog test, run with --stall=2).


func run(p) -> void:
	await p.step(2)
	OS.delay_msec(8000)
	p.check(true)
