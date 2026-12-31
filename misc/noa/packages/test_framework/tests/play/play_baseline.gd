extends RefCounted
## Takes a picture and compares it with a baseline given by --out (baseline file: user://baseline_test.png).
## Called twice by test_playtest.sh: first the cube stands still, then it has moved.


func run(p) -> void:
	await p.step(5)
	if OS.get_environment("PLAYTEST_MOVE") == "1":
		await p.key(KEY_D, 40)
	await p.screenshot("shot")
	p.check_screenshot("shot", p.out_dir.path_join("baseline_test.png"))
