# Rust in Godot-Noa

Rust ist **nicht in die Engine eingebaut**. Es läuft als normale GDExtension mit [godot-rust (gdext)](https://github.com/godot-rust/gdext).
Dadurch bleiben Godot-Updates einfach, und Spiele ohne Rust enthalten nichts davon.

## Was der Fork dazu mitbringt

Das Modul `modules/rust_support` ist **nur im Editor** enthalten (`env.editor_build`). In Export-Templates und Spielen ist davon nichts.

- **Project > Tools > Set Up Rust Project...** legt `res://rust/` an: `Cargo.toml`, `src/lib.rs` (Beispielklasse `RustHello`), `.gitignore` und eine `.gdextension`-Datei für Linux, Windows und macOS.
  Vorhandene Rust-Projekte werden nie überschrieben.
- **Rust Build** (Knopf in der Editor-Leiste, nur sichtbar, wenn `res://rust/Cargo.toml` existiert) startet `cargo build` im Hintergrund. Der Editor bleibt bedienbar.
- **Project > Tools > Build Rust Project (Release)** baut mit `--release`.
- Compilerfehler und Warnungen erscheinen im Ausgabe-Panel des Editors, eine Meldung zeigt das Ergebnis.
- Nach einem erfolgreichen Build wird die Bibliothek neu geladen (Hot Reload). Beim allerersten Build wird sie geladen, falls der Editor das ohne Neustart kann, sonst erscheint ein Hinweis zum Neustart.
- `res://rust/target/` bekommt eine `.gdignore`, damit der Editor den Build-Ordner nicht durchsucht.

## Voraussetzungen

- Rust und Cargo ([rustup.rs](https://rustup.rs)). Der Editor sucht `cargo` im `PATH` und in `~/.cargo/bin`.
- Die Vorlage nutzt `godot = "0.4"` und `compatibility_minimum = 4.2`.

## Wann sich Rust lohnt

- **Ja:** CPU-lastiger Code wie Pfadsuche, Weltgenerierung, Simulationen, eigene Physik oder Datenverarbeitung.
- **Nein:** normaler Spielcode (Eingaben, UI, Abläufe). Dort bringt Rust kaum etwas, und das Kompilieren macht Änderungen langsamer als in GDScript.

## Export

Der Export bündelt die `.gdextension`-Datei und die Bibliothek, die dort für die Zielplattform eingetragen ist. Vor dem Export muss die passende Bibliothek gebaut sein (Release-Build). Android, iOS und Web sind bei gdext noch experimentell und nicht in der Vorlage eingetragen.

## Lizenz

godot-rust steht unter der **MPL-2.0**. Der Spielcode darf damit auch kommerziell und geschlossen bleiben. Änderungen an godot-rust selbst müssen unter der MPL-2.0 veröffentlicht werden. Die Vorlage bindet godot-rust nur als Cargo-Abhängigkeit ein und kopiert keinen Code in dieses Repository.

## Bekannte Grenzen (erste Version)

- Nicht auf Noas PC getestet. Geprüft wurde nur, dass das Modul kompiliert und die Vorlage mit `cargo build` (godot 0.4.5) baut.
- Keine Rust-Syntaxhervorhebung und keine Sprungmarken von Fehlern zur Datei im Editor.
- Die Vorlage nutzt feste Pfade unter `res://rust/`.
