# RPG-Maker-Import: Stand, Lizenzen, Grenzen

Erweiterung: `extensions/rpgmaker_import/` (Editor-Plugin, nicht Teil der Engine, nicht im exportierten Spiel).
Gedacht für **eigene, editierbare Projektordner** (MV/MZ). Fertige Spiele anderer werden nicht entpackt oder entschlüsselt,
RPG-Makers Engine-Code wird nicht verwendet.

## Warum eine Erweiterung und kein Modul

Ein Importer im Engine-Modul würde jeden Editor-Build vergrößern. Das Plugin ist reines GDScript (rund 40 KB),
wird bei Bedarf geladen (`tools/godot-noa/package_extension.sh rpgmaker_import` erzeugt `rpgmaker_import.zip`,
gedacht als GitHub-Release-Anhang, den der Editor später nachladen kann) und wird nach dem Import wieder entfernt.
Die erzeugten Szenen hängen nicht vom Plugin ab (Hilfsskripte werden nach `runtime/` kopiert).

## Lizenzlage (Stand 2026-12-25, keine Rechtsberatung)

Quellen: [RPG-Maker-EULA-Seite](https://rpgmakerweb.com/eula),
[Material- und Add-on-Bedingungen von RPG Maker Official](https://rpgmakerofficial.com/en/?p=1248),
[Forum: Add-on-Nutzung](https://guild.rpgmakerofficial.com/t/topic/2049?tl=en).

| Thema | Aussage der Bedingungen |
|---|---|
| Mitgelieferte Assets MZ | "Company Assets" dürfen nur in Spielen genutzt werden, die mit der Software erstellt wurden; sie in selbstgebauten Programmen zu nutzen, braucht schriftliche Zustimmung (EULA Art. 5(1), Anhang Art. 2). |
| Mitgelieferte Assets MV | Nicht in Spielen mit Werkzeugen anderer Anbieter nutzbar ohne schriftliche Zustimmung; nicht mit anderen Programmen kombinierbar (EULA Art. 5(1), Ergänzung Art. 2(3)). |
| Neuere Material-Bedingungen | Erlauben Käufern der Produkte die Nutzung der Materialien auch in "Programmen außer den GGG-Produkten" und mit Werkzeugen anderer Firmen (Material Terms Art. 1). Welche Fassung für eine konkrete Kopie gilt, hängt von Version und Kaufstand ab. |
| VX Ace RTP | Nur zum Spielen; Weitergabe der RTP-Daten untersagt (RTP-EULA 2012). |
| Offizielle Plugins/Add-ons | Nur zusammen mit Spielen, die mit RPG Maker entstanden sind; nicht mit anderen Programmen kombinierbar, Änderungen nur für die Software (Add-on Terms Art. 1, 3). Plugins von Dritten: deren eigene Bedingungen. |
| Eigene Inhalte | Eigene Karten, Datenbank-Einträge und selbst gezeichnete oder selbst gekaufte Fremd-Assets gehören dir bzw. deren Lizenz. |

Folgerung für den Importer:

- Standard: Wenn der Nutzer einen Ordner mit den Standard-Assets angibt (RTP / Standard-Ressourcen), werden gleiche Dateien (Name + MD5) **nicht kopiert** und im Bericht gezählt. Ohne Ordner kann nicht unterschieden werden; der Bericht warnt dann.
- Plugins (JavaScript) werden nie übernommen, nur im Bericht aufgelistet.
- Verschlüsselte Dateien (`.rpgmvp`, `.png_` usw.) werden nie entschlüsselt, nur gezählt.
- Karten, Tileset-**Zusammensetzung** und Datenbank sind Projektdaten des Nutzers und werden importiert.

Ein Tileset-Atlas kann Pixel aus Standard-Tilesets enthalten (wenn der Nutzer sie im Projekt verwendet). Der Atlas wird
deshalb in `tilesets/*.res` abgelegt und ist nicht unabhängig weiterzugeben; der Bericht verweist darauf.

## Warum MV/MZ zuerst

MV und MZ speichern Karten, Datenbank und Events als JSON (`data/*.json`), die Tilesets als PNG. VX Ace (`.rvdata2`), VX und XP
nutzen Ruby-Marshal, 2000/2003 eigene Binärformate. Dafür braucht es später eigene Leser (bei VX Ace am einfachsten).

## Stand (Stufe 1)

| Teil | Stand |
|---|---|
| Erkennung MV/MZ, Titel, Kachelgröße | fertig |
| Karten → Szenen mit TileMapLayer | fertig, im Headless-Test mit erfundenem Projekt geprüft |
| Autotiles A1 bis A4 (Boden, Wand, Wasserfall) | fertig; Formen nach Datenformat umgesetzt, Echt-Bild-Vergleich auf Noas PC offen |
| Wasser-Animation | fehlt (erstes Bild) |
| Schatten, Regionen, Stern-Kacheln | fertig |
| Passierbarkeit | Stufe 2: Durchgang je Kachel und Richtung wird beim Import aus den Flags berechnet (Ebenen von oben nach unten, Sterne zählen nicht), Laufzeit prüft beide Seiten, Kartenrand und versperrende Events |
| Spieler, Kamera, Kartenwechsel | Stufe 2: Pfeiltasten, Aktionstaste (`ui_accept`), Kamera mit Kartenrändern |
| Events | Stufe 2: Seitenwahl nach Bedingungen; Ausloeser Aktion, Berührung, Autostart, Parallel; Eventbefehle siehe README (Kernmenge) |
| Datenbank | `database.res` mit allen Tabellen |
| Assets kopieren | ja, ohne Standard-Assets (wenn Ordner angegeben) und ohne verschlüsselte Dateien |
| Kampf, Menüs, Speichern, Bewegungsrouten, Bilder/Effekte, Plugins | später |

## Mögliche nächste Stufen

1. Bewegungsrouten und Zufallsbewegung für Events (Befehl 205, Bewegungstyp), Bilder und Bildschirmeffekte.
2. Menü, Speichern, Kampfsystem als Vorlage.
3. VX-Ace-Leser.
