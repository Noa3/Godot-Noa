# Godot-Noa: own editor translations

Texts that the fork adds live in `editor/translations/godot_noa/` and never touch upstream's `.po` files, so upstream merges stay conflict free.

- `noa.pot`: template with all added texts (for translators, not compiled in).
- `de.po`: German. Other languages: add `<locale>.po` next to it.
- The files are compiled into the editor like upstream's (`editor/SCsub`, target `noa_translations.gen.cpp`) and loaded **before** upstream's translations (`editor_translation.cpp`). The first exact match wins, so a text here also replaces upstream's wording. An empty `msgstr` falls through to upstream or English.
- Names that Unity users know stay English on purpose (Hierarchy, Project, Console, Inspector, Scene, Game, GameObject, Component, Prefab, Overrides, Timeline, Tags, Labels, Apply, Revert, Play, Pause, ...): the translation is the same as the original text.

## Adding texts
Write texts with `TTR("...")`, `TTRC("...")` or `RTR("...")` as usual (use `TTRC` for strings in tables or return values, so that they are found). Then run

    python3 tools/godot-noa/update_noa_translations.py

It finds every text on lines the fork added or changed (compared to upstream, commit in `tools/godot-noa/translation_base.txt`) and appends the missing ones to `noa.pot` and all `.po` files with an empty translation. Fill in the `msgstr` of the new entries in `de.po` and build. Existing translations are never overwritten. Commit first: the script looks at `git diff <base> HEAD`. After an upstream sync the base can stay; only texts the fork wrote appear, plus a few upstream ones that the fork touched (harmless).
