# lazy_dialogs

Checks that the big editor dialogs (project export, orphan resource explorer, scene import settings) stay out of the
scene tree until they are used, and that the real menu entries still open them (twice in a row).

```
xvfb-run godot --editor --single-window --path tools/godot-noa/tests/lazy_dialogs --resolution 1500x900
```

The last line printed is `RESULT: PASS` or `RESULT: FAIL`; the editor quits itself.
