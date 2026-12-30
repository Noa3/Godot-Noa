# itch.io export test

Headless check: `BUTLER_TEST_PATH=<path to butler> godot --headless --editor --path tools/godot-noa/tests/itch_export` prints `RESULT: PASS`.
Name rules, export checks, butler command line, remembered exports, redaction, and the upload dialog against the real butler with `--dry-run` (no account, nothing is sent). Without `BUTLER_TEST_PATH` the dry-run part is skipped.
