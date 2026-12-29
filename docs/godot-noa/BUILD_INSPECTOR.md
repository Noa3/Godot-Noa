# Build Size Inspector: where does the size of a build come from?

The export log already ends with a short report (`EXPORT_BIGGEST_FILES.md`: the ten biggest files and the size per type).
The Build Size Inspector goes further: it opens a finished build and lists **every file**, sortable, grouped by type or
folder, with what the file was made from, what uses it, how big it was before compression, and, for the big ones, which
existing option would make it smaller. The same data is available as JSON for scripts and AI agents.

**It only reads.** Nothing in the build, the project or the export presets is changed, and no hint is applied by itself.

## Open it

* **After an export:** the export result window has an **Inspect Size...** button; so does the Export window (it reads the
  export path of the selected preset, if that was exported).
* **Any build:** Project > Tools > Build Size Inspector... > Open Build... Reads
  `.pck`, `.zip`, `.apk`, a program with the pack inside (also appended behind the program), and the `.html` of a web
  export (the `.pck`, `.wasm` and `.js` next to it are found by name). Opening the menu entry without a build loads the
  one you inspected last, else the newest result of an export preset, else it shows a short hint what to open.
  For a program with a separate `.pck` the header names both (`game.pck 2.4 KiB + game.x86_64 104.3 MiB = ...`) and the
  JSON has `pack_bytes` and `separate_program_bytes`.
* **Command line** (needs the editor, because the project's files give the source and "used by"):

  ```
  godot --headless --path <project> --inspect-build=<build> [--inspect-build-report=<file.json>] [--inspect-build-top=N]
  ```

  `--inspect-build` starts the editor by itself (`--editor` is not needed). Without a project it stops with a message.

  Prints the report and writes the JSON. The exit code is 1 if the file can't be read. Without `--headless` the same
  option with `--inspect-build-window=<build>` opens the window on that build.
* **MCP tool `inspect_build`** (justamcp): `path` or `preset_name`, optional `top`. Same data as the JSON. Read-only.

## What the window shows

| Column | Meaning |
|---|---|
| File | Path in the build (`res://.godot/imported/...ctex` for imported assets, because that is what the pack holds). |
| In the build | What the file takes in the build. With *Compress Files* this is the compressed size. |
| Share | Part of the whole build file. |
| Unpacked | Size after unpacking, so before and after compression are side by side. |
| Type | Textures, meshes, scenes and resources, audio, video, fonts, scripts, shaders, other data, import information, engine and platform files. |
| Source file | The file in the project it was made from (found through the `.import` files). |

Click a column title to sort; **Group by** Files, Type or Folder; the filter matches names, sources and types. Select a
row for the details below: sizes, texture size and format, the source (click it to select it in the FileSystem dock),
the files that use it, copies of the same content, and the advice. **Show in FileSystem** selects the source in the dock;
**Copy Report** puts the text report on the clipboard; **Save as JSON...** writes the data.

*Engine* is shown separately: for a program with a pack inside, the program is one row ("program and platform files"); for an
`.apk` everything outside `assets/` (libraries, `classes.dex`, resources) is engine; for a web export the `.wasm` and `.js`.

## What the advice is based on

Each hint names the option that would help and says where it is. Hints are only given for files of 256 KiB and more
(and for the biggest files), and not for what is already on, if the build came from an export preset (the Export window
button and `preset_name` tell the inspector the preset).

| Hint | Based on |
|---|---|
| `compress_files` | The biggest plain files are compressed in memory with the fastest Compress Files level and the real result is shown. Only when it saves at least 10% and 32 KiB. |
| `texture_scale` | The texture is 1024 pixels or more on the long side. Half stores a quarter of the pixels. |
| `texture_vram` | The texture is stored uncompressed, or lossless with mipmaps, and VRAM compressed would be clearly smaller (about one byte per pixel). |
| `audio_wav` | A sound imported with Compress Mode Disabled. |
| `unused` | No scene or resource of the project refers to the source file (read from the editor's file system). A script may still load it by a computed path, so this is advice; Strip Unused Files decides with its own, stricter analysis. |
| `duplicate` | Several files have the same MD5 (the pack's own index holds it), so the same bytes are stored more than once. |
| `audio_big`, `video_big`, `font_big`, `mesh_big` | Large file of that type. No option exists to switch; the text says what to look at. |

The numbers in "saves" are rough: halving the texture is counted as three quarters, compressing is measured, and hints
overlap (a texture that is left out cannot also be made smaller), so they are not added up.

## Limits

* A pack with an **encrypted file list** can only be read with the key: set `GODOT_SCRIPT_ENCRYPTION_KEY` (64 hex digits) in
  the environment of the editor. Without it the inspector says so and shows nothing else. Encrypted files in a readable list
  show their size; whether they are compressed inside is not known.
* **Source and "used by"** need the project the build came from to be open (or `--path`). For a foreign build both stay
  empty and the hints that need them are not given.
* A pack **inside a zip** (for example a macOS application) is unpacked into memory to read its list (up to 1 GiB).
* **Sparse packs** are listed with unpacked sizes.
* Console and iOS builds are not supported yet; the format of those packages is not public.
