# UI Builder screenshot run

Opens the UI Builder window in the editor, drives it through the same methods a script can use (open, select, click, add,
undo, duplicate, edit USS live, break UXML and USS on purpose, save, reopen, new file) and saves PNGs of the window to
`user://shots/` (`~/.local/share/godot/app_userdata/ui_builder_shots/shots/`). Messages with the results go to the console.

```
godot --editor --path tools/godot-noa/ui_builder_shots --resolution 1600x1000 2>&1 | grep -v ALSA
```

The run edits and saves `ui/main.uxml` and `ui/main.uss` of this folder (it adds a button and a USS test line). Restore with
`git checkout tools/godot-noa/ui_builder_shots/ui`. In a cloud container without a GPU use Xvfb and Mesa lavapipe:
`VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run ... --rendering-driver vulkan`.
