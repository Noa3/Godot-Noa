# Node header tag test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/node_header_tag` prints `RESULT: PASS`.
It selects a node, adds a group through an EditorUndoRedo action (like the Groups dock), and checks that the Tag text
in the Inspector header follows the do, the undo and the redo.
