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

## Werkzeuge im Katalog (`"kind": "tool"`)

Ein Eintrag mit `"kind": "tool"` ist ein Programm, das der **Editor** benutzt (zum Beispiel der Compiler `zig`, mit dem der
Export `@native`-Funktionen in Maschinencode übersetzt, siehe `NATIVE_FUNCTIONS.md`), kein Teil des Projekts. Einträge ohne
`kind` (alle bisherigen, zum Beispiel `steam.json`) funktionieren unverändert.

```json
{
  "id": "zig",
  "kind": "tool",
  "name": "zig (C compiler for @native)",
  "version": "0.17.1",
  "downloads": {
    "linuxbsd.x86_64": { "url": "https://...", "sha256": "<64 Hex>", "strip": "ziglang/", "executables": ["zig"] },
    "windows.x86_64":  { "url": "https://...", "sha256": "<64 Hex>", "strip": "ziglang/", "executables": ["zig.exe"] }
  },
  "requires_user_consent": { "title": "...", "text": "..." }
}
```

- Statt `install_to`, `download_url` und `sha256` gibt es `downloads`: je Rechnertyp (`<System>.<Prozessor>`, zum Beispiel
  `linuxbsd.x86_64`, `windows.x86_64`, `macos.arm64`) eine Datei. Der Editor nimmt die Datei, die zu seinem eigenen Rechner passt.
  Fehlt sie, sagt der Dialog das und lädt nichts.
- Je Datei: `url` (nur https), `sha256` (Pflicht, ohne gültigen Hash wird nichts installiert), `strip` (Ordner im Zip, dessen Inhalt
  entpackt wird, alles andere im Zip wird ignoriert) und `executables` (Dateien darin, die das Ausführen-Recht bekommen).
- Es werden nur Zip-Dateien unterstützt, mit denselben Prüfungen wie bei Erweiterungen (keine `..`-Pfade, keine Symlinks, Größengrenze).
- Installiert wird **einmal für den Editor** nach `<Editor-Datenordner>/tools/<id>/<version>/` (unter Linux
  `~/.local/share/godot/tools/...`), gilt für alle Projekte, steht nie im Projekt und wird nie mit dem Spiel exportiert. Eine
  Datei `.installed.json` im Ordner zeigt, dass die Installation fertig ist; unfertige Ordner zählen nicht.
- Geladen wird erst nach dem Klick auf "Install" (mit dem Text aus `requires_user_consent`, falls der Eintrag einen hat). Nichts
  lädt von selbst, auch nicht beim Export.
- Entfernen im selben Dialog löscht den Ordner des Werkzeugs.

Der Eintrag `zig.json` nennt die offiziellen `ziglang`-Dateien (Wheels, das sind Zip-Dateien) des zig-Projekts auf PyPI,
Version 0.17.1, mit den Hashes, die PyPI dafür angibt. Die Hashes der Dateien für Linux und Windows x86_64 wurden nach dem
Herunterladen nachgerechnet. Größe: etwa 100 MB Download, etwa 360 MB entpackt.

## Projekt im Team oder als ZIP weitergeben

`res://packages.json` ist die Sperrdatei des Projekts (sortiert, eine Zeile pro Eintrag, merged gut in Git). Sie nennt je Paket die
genaue Quelle: bei Git-Paketen Adresse, Ref und Commit; bei Erweiterungen `download_url`, `sha256`, `size_bytes` und `license`.
Sie gehört in Git und in jede ZIP. Die Pakete selbst (`res://packages/`, `res://addons/<ordner>/`) sind normale Projektdateien und
werden **nicht** automatisch ignoriert, damit Änderungen und Offline-Arbeit sicher sind.

- **Öffnen:** fehlt etwas, fragt der Editor einmal ("This project needs N package(s) ... Load all"), mit Anzahl, Größe, Quelle und
  Lizenz. Bis zur Antwort wird nichts geladen oder ausgeführt, das Projekt öffnet normal. "Not now" lässt alles wie es ist;
  später geht es über Paketmanager > Restore Missing.
- **Prüfungen:** jede Zeile der Datei wird wie ein Katalogeintrag geprüft (nur https, gültiger SHA-256, Zielordner direkt unter
  `res://addons/` oder `res://packages/`); ungültige Zeilen erscheinen nie in der Liste. Ein Download mit falschem Hash wird nicht entpackt.
- **Build-Server:** `godot --headless --editor --path <projekt> -- --restore-packages` lädt alles ohne Rückfrage (wer den Befehl startet,
  stimmt zu), gibt das Ergebnis aus und beendet sich mit 0 (ok) oder 1 (Fehler). Ist nichts zu laden, beendet er sich sofort mit 0.
- Plugins werden nie automatisch aktiviert.

Test: `godot --headless --editor --path tools/godot-noa/tests/package_lock` gibt `RESULT: PASS` aus.

## Git, Paketspeicher und eigene Änderungen

- **Git sieht nur die Liste.** Jeder Ordner, den der Paketmanager anlegt (`res://packages/<name>`, `res://addons/<ordner>`), bekommt
  eine `.gitignore` mit `*`. So landen unveränderte Pakete nicht im Repository (auch nicht in einem öffentlichen), mit oder ohne
  das Git-Paket des Editors; `packages.json` bringt sie wieder zurück. Bereits vorhandene Ordner bleiben unverändert, auch bei Updates.
- **Projekteinstellung `godot_noa/packages/keep_in_git`** (Standard aus): an, dann bekommen *neue* Pakete keine `.gitignore`
  (manche Teams wollen alles im Repository). Pakete mit `"no_redistribute": true` im Katalogeintrag (Lizenz erlaubt keine
  Weitergabe, zum Beispiel NVIDIAs DLSS) bleiben immer ignoriert und lassen sich nicht übernehmen.
- **Änderungen an Paketen:** der Paketmanager merkt sich einen Hash der installierten Dateien. Wurde ein Paket danach verändert,
  steht in der Liste "Modified" mit Warnung, denn Git sieht die Änderung nicht. **Take Over** löscht die `.gitignore`, das Paket wird
  wie eigener Code committet (und künftig nicht mehr als verändert gemeldet).
- **Paketspeicher pro Rechner:** jedes geprüfte Archiv liegt zusätzlich in `<Editor-Datenordner>/package_store/<sha256>.zip`.
  Beim Wiederherstellen wird zuerst dort gesucht (Hash wird erneut geprüft, beschädigte Dateien werden gelöscht), so geht es
  offline und ohne zweiten Download. Ein Ordner, der im Projekt existiert, wird beim Wiederherstellen nie überschrieben.

## Projekt teilen (Werkzeuge > Share Project...)

Packt eine saubere ZIP für Teammitglieder oder als Sicherung (der Ordner im ZIP trägt den Projektnamen). Ausgelassen werden `.godot`
(Caches, importierte Dateien, Export-Zugangsdaten), `.git`, `.hg`, `.svn`, Signierschlüssel und Zertifikate (`*.keystore`, `*.jks`,
`*.p12`, `*.pfx`, `*.pem`, `*.key`, `*.p8`, `*.mobileprovision`), `.env`-Dateien und `export_credentials.cfg`. In `export_presets.cfg`
werden die Werte von Schlüsseln mit Passwort, Verschlüsselungsschlüssel, Token oder Keystore geleert (die Originaldatei bleibt
unverändert). `packages.json` ist immer dabei. Mit "Include packages" werden die vom Paketmanager installierten Pakete mitgepackt
(läuft dann offline), außer solchen mit `no_redistribute` (zum Beispiel DLSS). Die ZIP darf nicht im Projektordner liegen.

## Warnung bei älterer Editor-Version

Das Projekt merkt sich in `godot_noa/project/editor_version` (Hauptversion.Nebenversion.Patch), mit welchem Editor es zuletzt
gespeichert wurde (kommt mit dem nächsten normalen Speichern, beim Öffnen wird nichts geschrieben). Öffnet ein *älterer* Editor ein
Projekt, das ein neuerer gespeichert hat, fragt er: "Open anyway" oder "Close editor". Die Prüfung vor dem Öffnen im Projektmanager
(Kompatibilität mit anderen Godot-Versionen) bleibt unverändert.

Test: `godot --headless --editor --path tools/godot-noa/tests/project_share` gibt `RESULT: PASS` aus.

## Gruppen, Suche und Sammelpakete im Katalog

Neue, alle optionalen Felder eines Katalogeintrags (alte Einträge ohne sie funktionieren unverändert und stehen unter "Other"):

```json
{
  "id": "cloth",
  "category": "Physics",
  "tags": ["fabric", "soft body"],
  "depends": ["common"],
  "renderers": ["forward_plus", "mobile", "gl_compatibility"],
  "size_bytes": 1048576,
  "license": "MIT"
}
```

- `category`: `Graphics`, `Physics`, `World`, `Services` oder `Tools` (Groß-/Kleinschreibung egal); alles andere und fehlend = `Other`.
- `tags`: bis zu 10 Suchwörter (je höchstens 30 Zeichen). `renderers`: nur zur Anzeige (leer = alle). `size_bytes`: für die Größenangabe
  vor dem Download. `depends`: Ids, die mitinstalliert werden (zuerst, ohne Doppelte, Zyklen schaden nicht).
- **Sammelpakete** (`"kind": "bundle"`) haben keine Dateien, nur `"includes": ["cloth", "destruction"]` (Ids). "Install" installiert
  alle Mitglieder samt Abhängigkeiten, die das Projekt noch nicht hat, mit **einer** Frage (Quellen, Größe, alle Zustimmungstexte).
  Werkzeuge (`"kind": "tool"`) in einem Sammelpaket werden übersprungen und einzeln installiert; unbekannte Ids werden genannt.
- Im Dialog (Paketmanager > Extensions...): Einträge nach Gruppen, Suche (alle Wörter müssen in Name, Id, Beschreibung, Gruppe oder
  Tags vorkommen), Filter Alle / Installiert / Nicht installiert / Updates. Jedes Paket bleibt einzeln wählbar.
- **Updates:** Hat der Katalog eine andere Version als die installierte, zeigt der Dialog „Update available“ und die Frage mit „Update“ führt das Update
  aus. Die neuen Dateien werden erst neben dem Ordner angelegt und geprüft, dann werden die Ordner getauscht; schlägt das Kopieren fehl, bleibt
  der alte Ordner unverändert. Hat der alte Ordner lokale Änderungen (oder hat ihn der Paketmanager nicht angelegt), wird er nach
  `.godot/package_backups/<id>-<version>/` verschoben statt gelöscht.

Test: `godot --headless --editor --path tools/godot-noa/tests/catalog_groups` gibt `RESULT: PASS` aus.

## Wunschliste eines Projekts (`packages.wanted.json`)

Der Unity-Import schreibt `res://packages.wanted.json` mit `{"wanted": ["spline_kit", "level_kit"]}`: Katalog-Ids von Paketen, die zum
Unity-Projekt passen (`catalog_id` in `misc/noa/unity_package_map.json`). Beim Öffnen (wenn nichts anderes fehlt) lädt der Paketmanager den
Katalog, löst die Ids samt Abhängigkeiten auf und stellt **eine** Frage (Quellen, Größe, Zustimmungstexte). Nichts wird vorher geladen; "Abbrechen"
lässt alles unverändert (die Datei bleibt, die Frage kommt beim nächsten Öffnen wieder). Nach der Installation, oder wenn alles schon
im Projekt ist, wird die Datei gelöscht. Ungültige Ids, Doppelte und mehr als 50 Einträge werden verworfen; Ids, die der Katalog nicht kennt,
werden in der Frage genannt und übersprungen.
