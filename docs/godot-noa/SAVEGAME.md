# Spielstände (Modul `savegame`)

Ein fertiges Speichersystem für alle Plattformen. Es besteht aus vier Teilen, die man einzeln benutzen kann:

| Klasse | Wofür |
|---|---|
| `SaveSystem` (Singleton) | Slots mit Name, Zeit, Spielzeit und Vorschaubild; Versionen mit Upgrade-Schritten; Speichern im Hintergrund; Wiederherstellung bei beschädigten Dateien |
| `SaveMarker` (Knoten) | Markiert im Editor, was von einem Knoten gespeichert wird |
| `PlayerPrefs` (Singleton) | Einfacher Schlüssel-Wert-Speicher für Einstellungen und Merker, in der Art von Unitys PlayerPrefs (für importierte Unity-Projekte) |
| `SaveCloudProvider` | Schnittstelle, die Pakete (Steam usw.) später füllen. Die Engine spricht selbst mit keinem Dienst |

## Kurz benutzen

```gdscript
# Speichern (blockiert kurz) oder im Hintergrund (kein Ruckeln):
SaveSystem.save_slot("slot1", {"gold": 120, "level": "wald"}, {
    "display_name": "Kapitel 2",
    "play_time": 3600.0,
    "thumbnail": get_viewport().get_texture().get_image(),
})
SaveSystem.save_slot_async("auto", state)           # Ergebnis: Signal save_finished

# Laden:
var result := SaveSystem.load_slot("slot1")
if result.is_ok():
    var data: Dictionary = result.data
else:
    print(result.message)                           # lesbarer Grund

# Liste für ein Menü:
for info in SaveSystem.list_slots():
    print(info.slot, info.display_name, info.saved_at, info.play_time)
    var image: Image = info.get_thumbnail()
```

Slot-IDs sind Dateinamen: 1 bis 64 Zeichen aus `a-z`, `0-9`, `_`, `-`. Der Name für Spieler kommt in `display_name`. Die Einschränkung vermeidet Pfadtricks, Groß-/Kleinschreibungs-Kollisionen (Windows, macOS) und reservierte Windows-Namen.

### Markieren, was gespeichert wird

`SaveMarker` als Kind unter einen Knoten legen und im Inspektor die Eigenschaften des Elternknotens eintragen (`position`, `health`, auch `scale:x`). Dann:

```gdscript
var state := SaveSystem.collect_state()     # alle Marker der laufenden Szene
SaveSystem.save_slot("slot1", state)
...
var report := SaveSystem.apply_state(result.data)   # welche Marker angewendet, übersprungen oder nicht gefunden
```

Zusätzliche Werte liefert ein Elternknoten mit den Methoden `_get_save_data() -> Dictionary` und `_apply_save_data(data)`. `save_id` am Marker macht die ID stabil; leer = Pfad des Elternknotens. **Welche Eigenschaften gesetzt werden, bestimmt die Szene, nie die Datei:** eine veränderte Spielstanddatei kann keine anderen Eigenschaften ändern, und Werte mit falschem Typ werden übersprungen. Objekte (Szenen, Knoten) werden nicht gespeichert; das Spiel erzeugt sie anhand der Daten selbst.

## Sicherheit beim Laden

Das Laden führt nie Code aus der Datei aus. Objekte, Skripte, Callables und RIDs werden beim Speichern abgelehnt (mit Pfad zur Stelle, z. B. `[inventar][0]`) und beim Laden noch einmal geprüft; auch eine absichtlich gebaute Datei mit gültiger Prüfsumme wird abgelehnt, wenn sie ein Objekt enthält. Vor dem Entschlüsseln der Daten wird die SHA-256-Prüfsumme geprüft, und die Größe aus dem Dateikopf ist durch die Plattformgrenze begrenzt (kein Speicher-Bombe durch eine kleine Datei).

## Beschädigte Dateien und Abstürze

Beim Schreiben entsteht nie ein halber Spielstand an der Stelle des alten:

1. Die neue Datei wird als `<slot>.sav.tmp` geschrieben und zurückgelesen (Prüfsumme).
2. Die bisherige Datei wird, falls sie selbst gültig ist, zu `<slot>.sav.bak` (ältere zu `.bak2` usw.; Anzahl über `savegame/backup_count`, Standard 2). Eine beschädigte Datei wird zu `.corrupt` und überschreibt nie ein gutes Backup.
3. `.tmp` wird zu `<slot>.sav`.

Zu jedem Zeitpunkt existiert mindestens eine vollständige Datei. Beim Laden wird die neueste Datei genommen, die die Prüfsumme besteht (Hauptdatei, sonst `.tmp`, sonst die Backups). `SaveLoadResult.source` sagt, woher der Stand kam (`main`, `temporary`, `backup`), `damaged_files` wie viele Dateien unbrauchbar waren; im Slot-Menü steht `SaveSlotInfo.recovered`. Laden schreibt nie etwas. Das Schreiben baut auf `FileAccess` auf; die Projekteinstellung `application/config/safe_file_writes` (PR 141) schützt zusätzlich alle anderen Dateien, die das Spiel selbst schreibt. Das Spielstandsystem hängt nicht von ihr ab.

## Versionen und Upgrades

```gdscript
# Projekteinstellung savegame/version = 3  (oder SaveSystem.current_version = 3)
SaveSystem.add_migration(1, func(d): d["gold"] = d.get("coins", 0); d.erase("coins"); return d)
SaveSystem.add_migration(2, func(d): d["inventar"] = []; return d)
```

Ein Schritt `n` wandelt Daten von Version `n` nach `n+1` und gibt das Dictionary zurück. Beim Laden werden alle fehlenden Schritte nacheinander ausgeführt (`SaveLoadResult.migrated_from` sagt, ab welcher Version). Fehlt ein Schritt, scheitert das Laden mit `ERR_UNAVAILABLE` und einer Nachricht, welcher Schritt fehlt. Ein Stand aus einer **neueren** Spielversion wird nicht geladen (`ERR_FILE_UNRECOGNIZED`), die Datei bleibt unberührt. Laden schreibt nie: erst das nächste Speichern legt die neue Version ab, bis dahin liegt der alte Stand unverändert da (und nach dem Speichern im Backup). Mit der Option `{"migrate": false}` bekommt man die Rohdaten.

Für Unity-Projekte: Spielstände, die dort als JSON liegen, lassen sich mit `JSON.parse_string` einlesen und mit `save_slot` und `version` in dieses Format bringen; eigene Binärformate müssen vom Spiel selbst gelesen werden.

## Speichern im Hintergrund

`save_slot_async` kodiert die Daten sofort auf dem aufrufenden Thread (das ist der Schnappschuss, danach darf das Spiel die Daten ändern); Komprimieren, Prüfsumme, Schreiben, Prüfen und Verschieben laufen auf einem eigenen Thread mit niedriger Priorität. Aufträge laufen in der Reihenfolge; ein neuer Auftrag für denselben Slot ersetzt einen noch nicht gestarteten (dessen Signal meldet `ERR_SKIP`), damit sich häufige Autosaves nicht stauen. `load_slot`, `list_slots` usw. warten auf offene Aufträge, sehen also immer den letzten Stand. Beim Beenden des Spiels wird die Warteschlange abgearbeitet. `flush(timeout_msec)` wartet selbst. Plattformen ohne Threads (Web ohne Thread-Unterstützung) schreiben sofort und melden das Ergebnis im nächsten Frame.

Der Schnappschuss kostet Zeit auf dem aufrufenden Thread, die mit der Datenmenge wächst. Gemessen in einem Debug-Build (unoptimiert, Cloud-VM): 30 MB Binärdaten plus 20 000 Einträge in einem Dictionary: 76 ms für den Aufruf von `save_slot_async`, danach noch etwa 70 ms im Hintergrund, Laden 135 ms. Ein Release-Build ist deutlich schneller; für riesige Welten empfiehlt sich, nur Geändertes in eigene Slots oder Teile zu speichern. Das Vorschaubild wird auf dem Hintergrundthread verkleinert (längste Seite `savegame/thumbnail_max_size`, Standard 256 Pixel) und als PNG gespeichert. Das Holen des Bildes aus dem Viewport (`get_image()`) wartet auf die Grafikkarte und kann selbst einen Ruckler kosten: am besten kurz nach dem Laden einer Szene oder aus einem kleinen eigenen Viewport aufnehmen.

## Plattformen und ihre Grenzen

`SaveSystem.get_platform_info()` liefert die Werte für die laufende Plattform.

| Plattform | Ort (`user://`) | Beachten |
|---|---|---|
| Windows, Linux, macOS | Benutzerordner der App | Umbenennen ersetzt unter Windows nicht atomar (Ziel wird zuerst gelöscht); das System verschiebt deshalb die alte Datei zuerst weg, sodass nie nur eine halbe Datei übrig bleibt. Grenze pro Spielstand Standard 256 MB. |
| Android | internen App-Speicher | Die App kann jederzeit beendet werden. Signal `autosave_requested("pause")` beim Pausieren, danach wartet das System bis zu 2 s auf offene Schreibaufträge. Deinstallieren löscht die Daten (für Sicherung: Cloud-Anbieter). Standardgrenze 64 MB. |
| iOS | App-Ordner | Wie Android; das Betriebssystem gibt im Hintergrund nur wenige Sekunden. Standardgrenze 64 MB. |
| Web | IndexedDB | Der Browser hält die Dateien im Speicher und kopiert sie etwas später in die Datenbank; ein sofortiges Schließen des Tabs kann den letzten Stand verlieren. Das System stößt nach jedem Schreiben die Kopie an und meldet `autosave_requested("focus_out")`, wenn der Tab den Fokus verliert (Projekteinstellung `savegame/autosave_on_focus_out`, im Web standardmäßig an). Der Speicher ist klein und vom Browser löschbar (`request_persistent_storage()` fragt nach Schutz davor); in privaten Fenstern ist `persistent` false und nichts überlebt das Neuladen. Standardgrenze 16 MB. |
| Konsolen | nicht unterstützt | Siehe Roadmap: braucht eigene Verträge. |

Die Grenze lässt sich mit `savegame/max_size_mb` ändern (0 = Standard der Plattform). Zu große Daten werden beim Speichern mit `ERR_OUT_OF_MEMORY` und lesbarer Nachricht abgelehnt, nicht erst vom Dateisystem.

**Autosave beim Pausieren/Schließen:** Das System kennt den Spielstand nicht. Das Spiel verbindet `SaveSystem.autosave_requested` mit einer eigenen Funktion, die den Stand speichert (`save_slot_async`). Danach wartet das System auf die Warteschlange.

## PlayerPrefs

```gdscript
PlayerPrefs.set_int("lautstaerke", 7)
var v := PlayerPrefs.get_int("lautstaerke", 5)    # 5 = Standard, wenn nichts gespeichert ist
PlayerPrefs.set_float / get_float, set_string / get_string, set_bool / get_bool
PlayerPrefs.has_key("x"); delete_key("x"); delete_all(); save()
```

Der Typ zählt: ein als String gespeicherter Schlüssel liefert für `get_int` den Standardwert. Geschrieben wird `savegame/prefs_autosave_delay` Sekunden (Standard 2) nach der letzten Änderung, beim Pausieren, Schließen und Beenden, sowie mit `save()`. Die Datei (`savegame/prefs_path`, Standard `user://player_prefs.sav`) hat dasselbe Format und dieselbe Sicherheit wie Slots.

Anders als bei Unity (Registrierung/plist) liegen die Werte in einer Datei im Benutzerordner des Spiels; Werte eines in Unity gespielten Spiels lassen sich nicht automatisch übernehmen.

## Cloud-Spielstände

`SaveCloudProvider` erweitern (GDScript, GDExtension) und mit `SaveSystem.set_cloud_provider()` setzen. Das System ruft `_upload_slot(slot, datei, sequenz)` nach jedem erfolgreichen lokalen Speichern auf (Hauptthread, darf nicht blockieren), `_delete_slot` beim Löschen. `SaveSystem.cloud_list_slots()` fragt `_list_remote_slots()`, `cloud_pull_slot(slot)` lädt über `_download_slot()` und legt die Datei (nach vollständiger Prüfung) lokal ab. Den Konflikt „lokal und Cloud sind beide neuer“ löst das Spiel (die Sequenznummern stehen in `SaveSlotInfo.sequence` und in den Cloud-Daten). `export_slot_data()` / `import_slot_data()` geben und nehmen die Datei als Bytes.

## Dateiformat

`"GNSV"`, Container-Version (1), Flags (Bit 0 = zstd-komprimiert), 3 Längenfelder, Kopf (Variant ohne Objekte: Name, Zeit, Spielzeit, Version, Sequenz, Metadaten, Vorschaubild), Nutzdaten (Variant ohne Objekte), SHA-256. Der Kopf lässt sich ohne die Nutzdaten lesen (Slot-Liste ohne alle Spielstände zu laden). Die Sequenznummer wächst bei jedem Schreiben und entscheidet, welche von mehreren Dateien die neueste ist (unabhängig von der Uhr des Geräts).

## Projekteinstellungen

`savegame/directory` (`user://saves`), `version` (1), `backup_count` (2, 1 bis 9), `compress` (an), `verify_files` (an: Rücklesen nach dem Schreiben und Prüfen der Hauptdatei vor dem Verschieben), `max_size_mb` (0 = Plattform), `thumbnail_max_size` (256), `autosave_on_focus_out` (Web an), `prefs_autosave_delay` (2 s), `prefs_path`.

## Modul entfernen

`modules/savegame`. Mit `module_savegame_enabled=no` nicht im Build. Der Slim-Export lässt das Modul von selbst weg, wenn das Projekt keine seiner Klassen nennt (`SaveSystem`, `PlayerPrefs`, `SaveMarker`, ...).

## Tests

Unit-Tests: `bin/godot... --test --test-case="*SaveGame*"` (10 Fälle: Format, beschädigte Dateien, Abstürze beim Tauschen, Migration, Hintergrund, Marker, PlayerPrefs, unsichere Werte). Skripttest: `tests/savegame/` (siehe README dort).

## Nicht enthalten

Verschlüsselung der Spielstände (Schutz gegen Mogeln ist mit Dateien auf dem Gerät des Spielers nicht erreichbar; `FileAccess.open_encrypted` bleibt für Spiele, die es wollen), Konsolen, ein fertiger Cloud-Anbieter (kommt als Paket), Zusammenführen bei Konflikten.
