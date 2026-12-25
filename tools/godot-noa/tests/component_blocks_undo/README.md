# Component blocks: remove and undo

Headless check for the Inspector component blocks. Removing a component that has
children and undoing it must give every descendant its scene owner back, otherwise
they would be missing when the scene is saved.

Run with an editor build that contains the `unity_api` module:

    godot --headless --editor --path tools/godot-noa/tests/component_blocks_undo

It prints `RESULT: PASS` and exits with 0 on success.
