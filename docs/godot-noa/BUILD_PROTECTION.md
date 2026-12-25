# Godot-Noa: Schutz des eigenen exportierten Spiels

Dieser Schutz richtet sich an Entwickler, die **ihr eigenes** exportiertes Spiel
vor beiläufigem Ansehen des Quellcodes und der Assets schützen wollen.
Er macht das Spiel **nicht unknackbar** — wer entschlossen genug ist, kann den
Schlüssel aus der exportierten Binärdatei extrahieren. Das gilt für jede
clientseitige Verschlüsselung, auch außerhalb von Godot.

## Ausgangslage (Stand 4.9-dev, unverändert)

- Godot kann die PCK (Ressourcen) und GDScript-Dateien mit AES-256 verschlüsseln.
- Der Schlüssel liegt als 32 Byte fest einkompiliert in der ausführbaren Datei
  des Export-Templates (`script_encryption_key`).
- Damit Export (Editor) und Template (Binärdatei) denselben Schlüssel
  verwenden, musste man bisher **selbst** ein Export-Template mit
  `SCRIPT_AES256_ENCRYPTION_KEY` kompilieren.
- GDScript wird standardmäßig als komprimierte Binär-Tokens exportiert;
  Bezeichner/Strings bleiben lesbar (siehe eigenes Thema für Bezeichner-Umbenennung).

## Schritt 1: Ein-Klick-Schlüssel ohne eigenes Template

Datei `core/io/script_encryption_key_markers.h` definiert zwei feste,
16 Byte lange Marker. `core/core_builders.py` legt den (standardmäßig
nullgefüllten) Schlüssel beim Bauen **zusammenhängend** zwischen diesen
Markern ab (`core/object/script_language.h` zeigt jetzt per Zeiger darauf).

Beim Export sucht `EditorExportPlatformPC::_patch_script_encryption_key()`
(Windows, Linux/BSD — gemeinsame Basis in `editor_export_platform_pc.cpp`)
genau diese Byte-Folge in der bereits kopierten, offiziellen Template-Datei
und schreibt dort den projektspezifischen Schlüssel hinein — **ohne** dass
ein eigenes Template gebaut werden muss.

Bedienung: Button "Generate & Protect" neben dem Schlüsselfeld im
Export-Dialog (Reiter "Encryption"). Erzeugt einen zufälligen 256-Bit-Schlüssel
(`CryptoCore::generate_random`), aktiviert "Encrypt Exported PCK" und auf
Windows/Linux zusätzlich die neue Export-Option
`binary_format/auto_protect_script_key` (Standard: **aus**).

Grenzen:
- Nur Windows und Linux/BSD (gemeinsame `EditorExportPlatformPC`-Basis).
  macOS/iOS/Android/Web nutzen andere Export-Pfade und sind noch nicht angebunden.
- Wird der Marker-Block im Template nicht gefunden (älteres Template oder
  bereits mit eigenem Schlüssel kompiliert), wird **nichts** automatisch
  gepatcht; es gibt eine Warnung im Export-Log statt eines stillen Fehlers.
- Mods/DLC, die nach dem Export hinzukommen, werden nicht automatisch mit
  demselben Schlüssel verschlüsselt — das war vorher auch schon so.
- **Noch nicht auf echten Export-Templates getestet.** Dieser Teil braucht
  einen echten Build (Noa3/Godot-Noa erlaubt kein Testen per GitHub CI;
  Test läuft über den PC-Build-Thread).

## Schritt 2: Schlüssel nicht mehr im Klartext ablegen

`res://.godot/export_credentials.cfg` liegt zwar schon außerhalb der
Versionskontrolle, enthielt den Schlüssel bisher aber als 64 Klartext-Hex-
Zeichen. `editor/export/editor_export.cpp` verschlüsselt den gespeicherten
Wert jetzt mit AES-256-CFB und einem zufälligen IV, Schlüssel dafür ist fest
im Editor einkompiliert (`OBFUSCATION_PEPPER`).

**Das ist Verschleierung, keine echte Geheimhaltung**: Der Verschleierungs-
schlüssel steckt im offenen Quellcode dieses Forks und kann von jedem, der
den Code hat, in Sekunden rückgängig gemacht werden. Es verhindert nur das
beiläufige Ablesen des Schlüssels aus der Datei (z. B. bei Screen-Sharing
oder versehentlichem Teilen der Datei), keinen gezielten Angriff.

Alte Presets mit Klartext-Schlüssel werden beim nächsten Speichern
automatisch migriert.

## Offene Folgeschritte (laut Empfehlung, noch nicht begonnen)

3. Optionale Umbenennung von GDScript-Bezeichnern mit Ausschlussliste
   (Signale, Gruppen, Szenen, RPC) und Mapping-Datei für Absturzberichte.
4. Manipulationserkennung der PCK.
5. Symbole entfernen / Linker-Optimierung für Rust/C++-Extensions beim Export.

## Testen

Dieser Thread kann keinen Godot-Build selbst kompilieren. Vor dem Mergen
sollte jemand mit Build-Zugriff (PC-Test-Thread) mindestens:

1. Editor bauen, Export-Dialog öffnen, "Generate & Protect" klicken, exportieren.
2. Exportiertes Spiel mit verschlüsselter PCK tatsächlich starten lassen.
3. Export ohne "Generate & Protect" (alter Weg mit eigenem Template +
   `SCRIPT_AES256_ENCRYPTION_KEY`) weiterhin prüfen — darf nicht kaputtgehen.
