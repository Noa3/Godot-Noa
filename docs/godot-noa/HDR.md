# HDR-Ausgabe und Kalibrierung

Godot 4.9 kann schon HDR ausgeben (`Window.hdr_output_requested`, Projekteinstellung `display/window/hdr/request_hdr_output`,
`DisplayServer.window_set_hdr_output_*`). Was fehlte, ist eine Stelle, an der der Spieler seinen Bildschirm einstellt. Dafür gibt es
jetzt das Steuerelement **HDRCalibration** im Modul `hdr_calibration`.

## HDRCalibration

Ein Vollbild-Steuerelement mit zwei Tests:

1. **Spitzenhelligkeit.** Ein helles Feld (4000 Nits) mit einem Quadrat je Helligkeitsstufe (200 bis 4000 Nits). Das hellste Quadrat,
   das der Spieler noch vom Feld unterscheiden kann, ist die Spitzenhelligkeit seines Bildschirms.
2. **Papierweiß** (Referenzhelligkeit). Eine weiße Fläche mit Text und eine Graustufenleiste. Der Spieler wählt die Helligkeit von „Weiß“
   (80 bis 500 Nits, Standard 203 nach ITU-R BT.2408), also von Menüs und Text.

Bedienung: Tab wechselt den Test, Links/Rechts ändern den Wert (Strg für Feinschritte), R setzt auf die Werte des Betriebssystems, Enter bestätigt (Signal
`confirmed`), Esc bricht ab (`canceled`).

Die Werte gehen als Nits an `DisplayServer.window_set_hdr_output_max_luminance` und `window_set_hdr_output_reference_luminance` des Fensters, in dem das
Steuerelement liegt. `save_settings(pfad)` und `load_settings(pfad)` schreiben und lesen sie in einer `ConfigFile` (Abschnitt `hdr`, andere Abschnitte bleiben).
Negative Werte heißen: Werte des Betriebssystems benutzen. Der Entwickler kann das Steuerelement auch nur als Vorlage benutzen und seine eigene Oberfläche bauen:
`get_linear_value_for_nits()`, `is_hdr_output_active()` und die Eigenschaften reichen dafür.

Voraussetzungen und Grenzen:

- Das Steuerelement zeichnet Farben über 1,0. Dafür braucht es HDR-Ausgabe und die Projekteinstellung `rendering/viewport/hdr_2d`. Ohne HDR zeigt es einen Hinweis und
  die Stufen laufen in Weiß, es bleibt bedienbar.
- Die Maximalhelligkeit wirkt nur unter Windows und macOS, die Referenzhelligkeit nur unter Windows (so steht es in der Engine-Doku). Anderswo bleiben die Werte des Betriebssystems. Auf Plattformen ohne HDR-Ausgabe ändert
  das Steuerelement nichts am Fenster (ohne Warnung), die Werte werden trotzdem gemerkt.
- Das Steuerelement ist nur im Spiel nötig, die Engine zieht es nicht in andere Projekte: `scons module_hdr_calibration_enabled=no`, und das Modul wird bei schlanken
  Export-Vorlagen weggelassen, wenn das Projekt `HDRCalibration` nicht benutzt.
- Geprüft nur unter Lavapipe (ohne HDR): Werte, Tasten, Signale, Speichern und Laden, Bild. **Nicht geprüft:** echtes HDR-Bild auf einem HDR-Bildschirm.

## Eigene Effekte und HDR (Durchsicht des Codes)

Die Effekte laufen in linearer Farbe vor dem Tonemapping oder im Himmel-Shader und dürfen Werte über 1,0 nicht abschneiden. Durchgesehen:

- **post_process** (Modul `post_process`): kein Abschneiden der Farbe. Die Begrenzungen `clamp(..., 0.0, 1.0)` betreffen nur Mischgewichte (Vignette, Mittentonmaske für das Filmkorn). Das Filmkorn wird in sehr hellen Bereichen dadurch schwächer, das ist so gewollt.
- **Lokale Belichtung** (`post_process_exposure.glsl`): rechnet in Log-Helligkeit mit Grenzen von 2^-7 bis 1000 mal Referenzweiß. 4000 Nits bei 203 Nits Weiß sind etwa 20, also weit darunter.
- **Atmosphäre/Himmel** (`atmosphere`): die `clamp`-Aufrufe im Shader betreffen nur Koordinaten der Nachschlagetabellen, nicht die Farbe. Der Himmel liefert Strahldichte ohne Begrenzung.
- **Wolken** (PR 121, noch nicht in master): im Himmel-Shader und in `sky.glsl` kein Abschneiden der Farbe gefunden.

Nicht durch Lesen prüfbar und deshalb offen für den PC-Test mit HDR-Bildschirm: Zusammenspiel mit dem Tonemapper des Spiels, Schatten/Decal der Wolken, Ränder von Bloom bei sehr hellen Pixeln, Anzeige in der Editorvorschau.
