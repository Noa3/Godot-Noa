# Animator parameters test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/animator_parameters` prints `RESULT: PASS`.
It builds an AnimationTree with a state machine condition, checks that the Animator Parameters panel lists it, toggles it, and checks that `Animators.set_trigger` resets itself. The test writes t.tscn (git-ignored).
