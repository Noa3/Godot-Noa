# Volumetrische Wolken und Wolkenschatten (CloudLayer, CloudShadows3D)

Wolken für den Atmosphäre-Himmel (`AtmosphereSkyMaterial`): eine Wolkenschicht, die der Himmels-Shader durchläuft und mit der Sonne und dem Himmel beleuchtet. Dazu Schatten der Wolken auf dem Boden. Es ist kein Unreal- oder Unity-Code enthalten; die Verfahren (Rauschen aus Perlin und Worley, Schrittweise Dichte-Integration, mehrere Oktaven Streulicht, Halb-Auflösung) sind öffentlich beschrieben.

## Benutzen

1. Himmel wie in `ATMOSPHERE.md` einrichten (`Sky` mit `AtmosphereSkyMaterial`).
2. Im Material `clouds` auf eine neue `CloudLayer` setzen. Ohne Ebene gibt es keine Wolken und keinen Wolken-Code im Shader.
3. Schatten (optional): einen `CloudShadows3D`-Knoten als Kind der Sonne (`DirectionalLight3D`) anlegen und `clouds` auf dieselbe Ebene setzen.
4. Wetter (optional): `SurfaceWeather.clouds` auf dieselbe Ebene setzen. `wetness` und `snow` heben dann `weather_boost` der Ebene an (mehr Bedeckung, dichter, dunkler).

Wichtige Einstellungen der `CloudLayer`:

| Einstellung | Wirkung |
| --- | --- |
| `coverage` | Anteil des Himmels, der bedeckt ist (0 klar, 1 bedeckt) |
| `density`, `detail` | wie dicht und wie zerfasert die Wolken sind |
| `base_altitude`, `thickness` | Höhe der Unterseite und Dicke der Schicht (km) |
| `scale`, `coverage_scale` | Größe einer Wolke und des Musters aus Wolken und Lücken (km) |
| `ambient`, `silver` | Himmelslicht in den Wolken, heller Rand vor der Sonne |
| `wind_direction`, `wind_speed`, `update_interval` | Windbewegung (m/s); `update_interval` = 0 hält die Wolken an |
| `follow_camera` | Wolken stehen in der Welt (Parallaxe), nicht an der Kamera |
| `quality` | Low, Medium, High, Ultra (siehe unten) |
| `weather_boost` | 0 bis 1, vom Wetter gesetzt |

## Qualitätsstufen

| Stufe | Auflösung | Schritte (Sicht / Licht) | Detail |
| --- | --- | --- | --- |
| Low | Viertel der Himmelspixel | 16 / 3 | nein |
| Medium (Standard) | halb | 24 / 4 | ja |
| High | halb | 40 / 5 | ja |
| Ultra | voll | 64 / 6 | ja |

Die Reflexions-Karte des Himmels bekommt immer eine billige Fassung (höchstens 12 Schritte, 2 Lichtschritte, kein Detail). Der Compatibility-Renderer hat keine Halb-Auflösung für Himmel und rechnet immer in voller Auflösung.

## Verhalten und Kosten

- Aus, solange `clouds` leer ist: der Himmels-Shader ist dann derselbe Text wie vorher (kein Wolken-Code, keine zusätzlichen Texturen).
- Einmaliger Aufbau beim ersten Benutzen: 64³-Formtextur und 256²-Abdeckungstextur werden auf der CPU erzeugt (rund 1 bis 2 Sekunden in einem Debug-Build, die Texturen sind immer gleich) und gemeinsam benutzt.
- Wind: Ein Leerlauf-Rückruf schiebt die Wolken alle `update_interval` Sekunden (0,1 s). Jede Bewegung setzt die Himmels-Reflexionskarte neu auf; Godot verteilt das auf mehrere Bilder. Es wird nicht `TIME` benutzt (das würde jedes Bild neu rechnen). Im Editor bewegt sich nichts.
- Aufbau des Bildes: Wolken liegen in einer Kugelschale um den Planeten (wie die Atmosphäre). Strahlen, die den Boden treffen, sehen keine Wolken. Entfernte Wolken werden von der Luft (Transmittanz-Tabelle der Atmosphäre) gedämpft und verschwinden im Dunst; `max_distance` begrenzt die Länge.
- Bei `quality` ≠ Ultra zeichnet der Himmels-Shader die Wolken in einen Puffer halber (Low: Viertel-)Größe und legt sie im Vollbild über den Himmel.
- **Änderung im Renderer:** Die Halb- und Viertel-Auflösungs-Puffer der Himmels-Shader hatten den Helligkeitsfaktor des Environments (`background_energy_multiplier`) doppelt angewendet. Das war ein Fehler in `sky.glsl` (auch für eigene Shader mit `HALF_RES_COLOR`), er ist behoben; außerdem wird die Alpha nicht mehr durch den Belichtungsfaktor geteilt. Gemessen: halb gegen voll bei Energie 0,5 vorher 3,9 Pegel Abweichung, jetzt 1,0.
- Wolkenschatten: ein `Decal` um die Kamera (Standard 600 m, 64×64 Texel), das alle 0,25 s bei Bedarf (Wind, Sonne, Kamera) auf der CPU neu gerechnet wird: je Texel ein Lichtstrahl zur Sonne durch die Wolkenschicht. Kosten im Bild: ein Decal; auf der CPU 4096 Strahlen mit je 8 Schritten je Aktualisierung. Das Decal färbt die Oberflächenfarbe dunkler, das Himmelslicht wird also leicht mit abgedunkelt; `strength` 0,7 ist deshalb moderat. Unter etwa 10° Sonnenhöhe blendet der Schatten aus.
- Pfad-Tracer: nicht angepasst; die Wolken stehen im Himmel und werden wie jeder Himmel gelesen, die Wolkenschatten als Decal werden vom Pfad-Tracer nicht gezeichnet.

## Modul entfernen

Die Wolken sind Teil von `modules/atmosphere` (`module_atmosphere_enabled=no` entfernt sie mit dem Himmel). Ein Projekt, das keine `CloudLayer` und keinen `CloudShadows3D` benutzt, bekommt von den Wolken nichts: die Klassen stehen nur in der Klassenliste des Moduls (PR 67 lässt das Modul weg, wenn nichts davon benutzt wird).

## Test

- Einheitentests: `./bin/godot... --test --test-case="*Cloud*,*AtmosphereSky*"` (7 Fälle: Rauschen wiederholt sich und ist gleichmäßig verteilt; mehr `coverage` = mehr Himmel bedeckt; Lichtdurchlass liegt in 0..1; Wind trägt die Dichte exakt mit; Wetter-Schub; Qualitätsstufen; Himmels-Shader wechselt mit `clouds` und Qualität).
- Testprojekt `tests/clouds`. Argumente: `--sun=`, `--pitch=`, `--yaw=`, `--coverage=`, `--density=`, `--detail=`, `--quality=0..3`, `--boost=`, `--time=<s>` und `--windspeed=`, `--live`, `--noclouds`, `--ground`, `--shadows`, `--sphere`, `--energy=`, `--cscale=`, `--scale=`, `--check`, `--dumpcover=<datei>`, `--out=`.
- Gemessen in der Cloud (Software-Vulkan lavapipe und Software-OpenGL, 960×540):
  - Forward+, Mobile und Compatibility zeigen dasselbe Bild (Mittelwert 132,88 / 132,50 / 132,87).
  - Himmel gegen CPU (`get_cover_in_direction`, Qualität Ultra, 660 Messpunkte um die Wolken): 94 % Übereinstimmung, wo kein Wolkenanteil ist, ist das Bild exakt gleich dem Himmel ohne Wolken.
  - Schatten gegen CPU (`--check`: Blick von oben, Boden, Pearson-Korrelation zwischen Bildhelligkeit und `get_shadow_at`): 0,99.
  - Halb gegen voll aufgelöst: mittlere Abweichung 0,5 bis 1,0 Pegel (Energie 1, 0,5 und 2).
  - Wind: nach `--time=600` bei 10 m/s (6 km) ändert sich das Bild deutlich (Abweichung 18,8), ohne Wind gar nicht (0,0); im laufenden Spiel (`--live`) wandern die Wolken von selbst.
  - Reflexion: eine Spiegelkugel zeigt die Wolken.
- Nicht geprüft: echte GPU und Bildzeit (Software-Vulkan), VR (Multiview), sehr große `observer_altitude` (Beobachter über der Wolkenschicht sieht keine Wolken), Bildvergleich mit Weltraum-Ansicht.

## Bekannte Grenzen

- Der Beobachter muss unter der Wolkenschicht oder in ihr sein; darüber werden keine Wolken gezeichnet.
- Die Wolken sind Teil des Himmels und liegen hinter allem im Bild; ein Flugzeug in den Wolken sieht sie nicht vor sich.
- Das Himmelslicht in den Wolken ist eine Näherung aus der Mehrfachstreuungs-Tabelle der Atmosphäre.
- Wolkenschatten zeigen keine Lichtstrahlen (God Rays) und gelten nur für den Bereich um die Kamera.
- Das Rauschen der Schrittstellen ist ein festes Muster (kein Flimmern, aber bei Low sichtbar körnig). Ein zeitliches Glätten (TAA) gibt es nicht.
