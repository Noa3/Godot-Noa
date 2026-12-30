# Thermal Kit

Überhitzung im Spiel abfangen, so wie der Entwickler es will. Optionales Paket für Godot-Noa, nur GDScript, läuft in jedem Build des Forks.

Ein heißes Handy (oder ein Laptop im Sommer) drosselt sich selbst: die Bildrate bricht ein, oft mitten im Kampf. Besser ist, rechtzeitig und gezielt etwas wegzunehmen, das der Spieler kaum sieht. **Das Paket entscheidet nichts für dich.** Du legst fest, ab welcher Wärme (und nach wie vielen Sekunden) was reagiert. Ohne Profil beobachtet der Knoten nur und ändert nie etwas.

Das Vorbild ist die Idee von Unitys *Adaptive Performance* (Wärmestufen, Reaktionen darauf), gebaut nach der öffentlichen Beschreibung, ohne Unity-Code.

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Thermal Kit**. Das Paket landet in `res://addons/thermal_kit`.
2. Optional **Projekt > Projekteinstellungen > Plugins > Thermal Kit** einschalten (trägt die Projekteinstellung `thermal_kit/simulate_level` ein).
3. Einen Knoten **ThermalGovernor** in die Szene stellen (oder als Autoload eintragen) und ein **ThermalProfile** zuweisen.

Demo: `res://addons/thermal_kit/demo/thermal_demo.tscn`. Ein Würfel dreht sich, unten stehen die 3D-Auflösung und die Bildraten-Grenze. Mit den Knöpfen des Overlays (F10 blendet es ein und aus) heizt du ein simuliertes Gerät auf und siehst, wie die Regeln reagieren.

## Der Ablauf, einmal pro Sekunde

1. Jede **Quelle** liefert eine Messung (Stufe 0 bis 4, wenn bekannt Temperatur und Reserve).
2. Der Knoten fasst sie zusammen: eine Simulation gewinnt, danach echte Sensoren, danach die Schätzung aus den Bildzeiten.
3. Daraus wird eine **ruhige Stufe**: sie steigt sofort (einstellbar), sinkt aber erst nach `level_fall_delay` (15 s), damit sie nicht flackert.
4. Die **Regeln** des Profils starten nach `enter_delay` und enden nach `exit_delay`.
5. Solange eine Regel aktiv ist, gelten ihre **Reaktionen**. Endet sie, bekommt alles seinen vorherigen Wert zurück.

Die Stufen (`ThermalLevel`): 0 Normal, 1 Light, 2 Moderate, 3 Severe, 4 Critical. Das entspricht den Stufen des Android-Wärmestatus.

## Profil und Regeln

Ein `ThermalProfile` (als `.tres` speichern) enthält die Quellen (leer = Standard), die Regeln und die Zeiten. Eine `ThermalRule` hat:

| Einstellung | Bedeutung |
| --- | --- |
| `min_level` | aktiv ab dieser Stufe (0 = aus) |
| `temperature_above_c` | aktiv ab dieser Temperatur (0 = aus; nur Quellen, die eine Temperatur kennen) |
| `headroom_above` | aktiv ab dieser Android-Reserve (0 = aus; 0,8 heißt: in zehn Sekunden fast gedrosselt) |
| `enter_delay`, `exit_delay` | so lange muss die Bedingung gelten, bzw. weg sein. Eine Minute `enter_delay` hält kurze Spitzen heraus |
| `reactions` | was passiert, solange die Regel aktiv ist |

Die Grenzen gelten **oder**: eine reicht. Eine Regel ganz ohne Grenze startet nie (der Bericht sagt das).

`ThermalProfile.make_example()` baut ein Beispiel mit drei Regeln zum Abschauen und Anpassen. Es läuft nicht von selbst.

## Reaktionen

| Reaktion | Wirkung |
| --- | --- |
| `ThermalReactionResolution` | 3D-Auflösung mal `factor`, nie unter `minimum_scale`. Der größte Hebel gegen eine heiße GPU; mit FSR kaum sichtbar. **Mit `DynamicResolution` (Modul des Forks):** ist sie an, schreibt die Reaktion nicht in `scaling_3d_scale`, sondern setzt `DynamicResolution.scale_cap` auf die Spieler-Auflösung mal `factor`; die dynamische Auflösung regelt dann unterhalb dieser Obergrenze weiter. Am Ende der Regel geht die Grenze auf 0 zurück. Ohne das Modul, oder wenn es aus ist, wird `scaling_3d_scale` des Hauptfensters direkt skaliert. Ein- oder Ausschalten der dynamischen Auflösung bei laufender Regel wird erkannt |
| `ThermalReactionMaxFps` | Bildraten-Grenze (`Engine.max_fps`). Hilft in 2D und 3D. Eine niedrigere Grenze des Spiels bleibt |
| `ThermalReactionQualityCap` | Qualitätsstufe (`RenderQuality`) höchstens auf `max_level`. Hebt nie an. Bei *Custom* wartet sie, außer `apply_when_custom` |
| `ThermalReactionProperty` | eine beliebige Eigenschaft eines Knotens: setzen, mit Faktor malnehmen, nach oben oder unten begrenzen. Pfade mit Doppelpunkt wie im Inspector (`environment:glow_enabled`) |
| `ThermalReactionGroup` | dieselbe Eigenschaft bei allen Knoten einer Gruppe (zum Beispiel `amount_ratio` aller Partikel in `heavy_effects`). Später hinzukommende Knoten werden beim nächsten Messen erfasst |
| eigene | `ThermalReaction` erweitern und `apply`, `tick`, `restore` überschreiben, oder nur die Signale benutzen |

Regeln, die sich einen Wert teilen: gilt die Regel mit der höheren Stufe. Ändert **das Spiel** den Wert zwischendurch (der Spieler stellt im Menü eine andere Auflösung ein), gilt der neue Wert als Normalzustand, die Reaktion rechnet darauf, und am Ende bekommt der Spieler seinen Wert zurück. Verlässt der Knoten die Szene, werden alle Werte zurückgegeben.

Signale des Knotens, zum Beispiel für einen Hinweis im Spiel oder für die Spielmusik: `level_changed(level, previous)`, `rule_activated(rule)`, `rule_deactivated(rule)`, `reading_updated(reading)`.

Ein Spiel kann dem Spieler die Wahl lassen: `governor.active = false` schaltet alles ab und gibt die Werte zurück.

## Woher die Wärme kommt, und was ehrlich nicht geht

Welche Quelle auf welcher Plattform antwortet, steht im Bericht (`governor.format_report()`, im Overlay sichtbar). Das Paket tut nie so, als wüsste es etwas, was es nicht weiß.

| Plattform | Quelle | Stand |
| --- | --- | --- |
| Android 10 und neuer | `ThermalSourceAndroid`: Wärmestatus des Systems und ab Android 11 die Reserve-Vorhersage (`PowerManager`), über das mitgelieferte AndroidRuntime-Plugin der Engine | **auf einem echten Handy noch nicht ausprobiert**; die Umrechnung ist mit einem Ersatz-PowerManager getestet |
| Linux, Steam Deck | `ThermalSourceLinux`: `/sys/class/thermal`, `/sys/class/hwmon` (CPU, Grafikkarte), Drossel-Zähler der CPU; die Dateien liest ein Worker-Thread, `poll()` gibt die Werte des letzten fertigen Lesens zurück (ein Intervall alt) | geprüft mit einem nachgebauten `/sys`; die Schwellen (80, 88, 95, 100 °C) sind einstellbar |
| Android unter 10, Windows, macOS, iOS, Web | keine Wärmequelle in dieser Version | Ersatz: `ThermalSourceLoad` misst, wie viele Bilder die Bildrate verfehlen. Das ist **eine Schätzung, kein Sensor**; sie wird als solche gemeldet und nur benutzt, wenn kein echter Sensor antwortet (oder mit `frame_time_always`) |

Warum nicht mehr: Windows hat keine allgemeine Wärme-Schnittstelle für Spiele, und für iOS und macOS (`ProcessInfo.thermalState`) braucht es ein kleines Stück Engine-Code in Objective-C, das hier nicht auf einem Gerät geprüft werden konnte. Das ist eine mögliche zweite Stufe.

Auf einem Gerät ohne Wärmequelle ist die Schätzung aus den Bildzeiten brauchbar, um *Überlastung* abzufangen, aber sie kann nicht unterscheiden, ob das Gerät heiß ist oder die Szene gerade schwer. Gib solchen Regeln eine lange `enter_delay`.

## Testen ohne Handy

- **Overlay** (`show_debug_overlay` am Knoten, F10): Knöpfe für Stufe 0 bis 4, "Heat up 60 s" und "Cool down 60 s", dazu Graph, Quellen, aktive Regeln und was gerade geändert ist.
- **Aus dem Code:** `governor.simulate(3)`, `governor.simulate_ramp(4, 60.0)`, `governor.stop_simulation()`.
- **Von außen** (nur in Debug-Builds, damit Spieler nichts einschalten können): `godot -- --thermal-sim=3`, die Umgebungsvariable `GODOT_THERMAL_SIM=3` oder die Projekteinstellung `thermal_kit/simulate_level`. Für einen Test-Build lässt `allow_simulation_in_release` im Profil das auch im Export zu.
- **Bericht:** `print(governor.format_report())`.

## Prüfen

Im Quellverzeichnis des Pakets (`misc/noa/packages/thermal_kit` im Fork):

```bash
godot --headless --path misc/noa/packages/thermal_kit -s tests/run.gd
```

Das gibt `RESULT: PASS` aus. Geprüft werden unter anderem: die Android-Umrechnung mit einem Ersatz-PowerManager, die Linux-Sensoren mit einem nachgebauten `/sys` (ignorierte und unmögliche Werte, Drossel-Zähler), die Bildzeit-Schätzung mit künstlichen Bildzeiten, Verzögerungen und Entprellen der Regeln, Auflösung, Bildraten-Grenze, Qualitätsstufe, Eigenschaft und Gruppe (auch Knoten, die später dazukommen), zwei Regeln auf demselben Wert, ein Spiel, das den Wert zwischendurch ändert, Zurückgeben beim Beenden, und Speichern und Laden des Profils als `.tres`.

## Grenzen

- Die Wärme-Quelle ist je Gerät eine **Zahl für das ganze Gerät**. Welcher Teil (CPU oder GPU) heiß ist, sagt Android nicht; die Reaktionen sollten deshalb beide entlasten (Auflösung für die GPU, Bildrate für beides).
- Eine Reaktion wirkt nur, wenn sie etwas findet: ein falscher Knotenpfad oder ein Build ohne `RenderQuality` steht als "problem" im Bericht, nicht im Spiel.
- `ThermalReactionResolution` wirkt auf 3D im Hauptfenster. Für `SubViewport`s nimm `ThermalReactionProperty` mit dem Pfad des Viewports.
- Nicht enthalten: Konsolen (der Fork hat keinen Konsolen-Export), Vorhersage der Temperatur über den Wärmeverlauf, Reaktionen auf Akkustand.

## Herkunft und Lizenz

Eigene Arbeit, nach der öffentlichen Beschreibung von Androids Wärme-Schnittstelle (`PowerManager`, Thermal Status und Headroom) und der Idee von Unitys Adaptive Performance. Kein fremder Code, keine fremden Bilder oder Töne. Es gelten die Bedingungen der Noa-Ergänzungen, siehe `LICENSE-NOA.md` (liegt im Paket); das schließt unter anderem das Training von KI-Modellen mit diesem Material aus.
