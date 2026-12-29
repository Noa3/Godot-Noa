# Where does the size of an export come from?

Every export of a pack (also `--export-pack`) ends with a message "Export Size" in the export log. It names the ten
biggest files with their size in the pack and their share, and the six file types that take the most room, for example:

```
Export Size: 412 files, 38.2 MiB in the pack. The biggest files:
  9.1 MiB (23.8%)  .godot/imported/city.png-4f2c....ctex  [compressed from 21.8 MiB]
  ...
Size by file type:
  .ctex: 24.6 MiB (64.4%, 118 files)
```

- The size is what the file takes in the pack. With Compress Files this is the compressed size, and the list says so.
- Imported assets are listed by their imported file (`.godot/imported/...`), because that is what the pack holds.
- Nothing is changed or switched on by this; it only reports. Use it to see where Lower Texture Resolution, Compress
  Files or Strip Unused Files pay off.
- Content packs (extra packs) and ZIP exports are not covered by this log message. The Build Size Inspector
  (`BUILD_INSPECTOR.md`) reads every kind of finished build and lists all files, with sources, users and advice.

This is Godot-Noa's counterpart of Unity's build report (see `STRIP_VS_UNITY.md`).
