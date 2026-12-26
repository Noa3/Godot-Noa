# Pakete und Erweiterungen

Der Paketmanager (Projekt > Werkzeuge > Paketmanager...) verwaltet `res://packages.json`.

## Pakete (Stufe 1)

- Quellen: Git-Adresse (https, ssh, lokaler Ordner) oder ein Ordner. Installiert wird nach `res://packages/<name>`.
- Sicherheit: Namen nur `A-Z a-z 0-9 . _ -`, keine Hooks oder Submodule, `.git` wird entfernt, keine Symlinks.

## Erweiterungen aus einem Katalog (Stufe 2)

Schaltfläche **Extensions...** im Paketmanager. Ein Katalog ist ein Ordner im Netz (nur `https://`) mit

- `index.json`: `{"entries": ["steam.json", ...]}`
- je Erweiterung eine JSON-Datei:

```json
{
  "id": "steam_ext",
  "name": "Steam",
  "version": "1.0",
  "description": "Steam-Anbindung",
  "install_to": "res://addons/steam_ext",
  "download_url": "https://example.org/steam_ext.zip",
  "sha256": "<64 Hex-Zeichen der Zip-Datei>",
  "requires_user_consent": { "title": "Steam", "text": "Text, dem der Entwickler zustimmen muss." }
}
```

Regeln:

- **Ohne gültigen `sha256` wird nichts installiert.** Stimmt der Hash des Downloads nicht, wird nichts entpackt.
- `requires_user_consent`: der Text wird vor dem Download angezeigt; installiert wird erst nach Klick auf "I agree".
- `install_to` ist genau ein Ordner unter `res://addons/` oder `res://packages/`. Pfade mit `..`, absolute Pfade, `\`, `:` und Symlinks im Zip werden abgelehnt.
- Ein einzelner oberster Ordner im Zip (wie bei GitHub-Releases) wird entfernt.
- Ist das Zip wie ein Projekt aufgebaut (`addons/<ordner>/...`, so sind die meisten Addon-Zips), landet der Inhalt von `addons/<ordner>/` direkt in `install_to` (der Ordnername muss dem letzten Teil von `install_to` entsprechen; weitere Ordner im Zip werden abgelehnt).
- Plugins werden **nie automatisch aktiviert**; das macht der Entwickler in den Projekteinstellungen.
- Der Zustand steht im Abschnitt `extensions` von `packages.json`.
- Standardkatalog: `https://raw.githubusercontent.com/Noa3/Godot-Noa/master/misc/noa/extensions/catalog/` (im Dialog änderbar).

Test ohne Netz: `godot --headless --editor --path tools/godot-noa/tests/extension_catalog` gibt `RESULT: PASS` aus.
