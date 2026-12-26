# Atmosphäre mit Mehrfachstreuung (AtmosphereSkyMaterial)

Ein physikalisch gerechneter Himmel: Luft (Rayleigh), Dunst (Mie) und Ozon, mit Mehrfachstreuung. Blau am Mittag, orange am Abend, dunkelblaues Band in der Dämmerung. Das Modell folgt Hillaire (2020, öffentliche Veröffentlichung). Es ist kein Unreal- oder Unity-Code enthalten.

## Benutzen

1. `Environment` → Hintergrund `Sky`.
2. `Sky.sky_material` auf `AtmosphereSkyMaterial` setzen.
3. Die Sonne ist das erste `DirectionalLight3D` der Szene. Wird es gedreht, ändert sich der Himmel.

Optional:

- `apply_to_light(licht, basis_energie)` färbt das Sonnenlicht so, wie die Atmosphäre es bei der aktuellen Sonnenhöhe übrig lässt (warm am Abend, schwarz unter dem Horizont). Dann `use_light_color = false` setzen, damit der Himmel das gefärbte Licht nicht doppelt nutzt.
- Entfernte Objekte: im `Environment` Nebel mit „Aerial Perspective“ einschalten. Der Nebel liest die Himmelsfarbe, es gibt keinen zweiten Nebelmodus.
- Wolken: `clouds` auf eine `CloudLayer` setzen (siehe `CLOUDS.md`); ohne Ebene ist der Shader unverändert.
- `get_sky_color` und `get_sun_transmittance` liefern dieselben Werte auf der CPU, zum Beispiel für Werkzeuge oder eine Tageszeit-Steuerung.

## Verhalten

- Bestehende Projekte ändern sich nicht: nichts ist aktiv, bis das Material einem `Sky` zugewiesen wird.
- Läuft in Forward+, Mobile und Compatibility. Der Compatibility-Renderer behandelt die Farbe eines Himmels-Shaders als sRGB, das Material codiert sie dort entsprechend. Alle drei Renderer zeigen dasselbe Bild (Bildvergleich Mittag und Abend unten im Test).
- Kosten: eine Schleife mit `view_samples` Schritten (Standard 24) je Himmelspixel, dazu zwei kleine Tabellen (128×32 und 32×32), die auf der CPU berechnet werden. Die Tabellen werden nur neu gerechnet, wenn sich Planet- oder Mediumwerte ändern, nicht beim Drehen der Sonne. Gemessen auf Noas PC (RTX 3080) im Vergleich zum ProceduralSky: +0,35 ms bei stillstehender Sonne, +0,7 ms bei bewegter Sonne.
- Pfad-Tracer: liest die Himmels-Radianz und nutzt damit automatisch denselben Himmel. Sonnenscheibe und Richtungslicht dürfen nicht doppelt zählen; für die Sonnenscheibe gilt die Einstellung `DirectionalLight3D.sky_mode` wie bei anderen Himmeln.

## Modul entfernen

Der Code liegt in `modules/atmosphere`. Mit `module_atmosphere_enabled=no` ist er nicht im Build. Ohne Modul gibt es die Klasse nicht, andere Himmel funktionieren weiter.

## Test

Testprojekt `tests/atmosphere`. Argumente: `--sun=<Grad>`, `--pitch=`, `--yaw=`, `--scene` (Türme, Nebel, Schatten, `apply_to_light`), `--old` (PhysicalSkyMaterial), `--proc` (ProceduralSkyMaterial), `--linear`, `--out=`.

Geprüft mit Software-Vulkan (lavapipe) und Software-OpenGL: Mittag, Sonne bei 4° und −4°, Szene mit Aerial Perspective, Forward+, Mobile und Compatibility. Nicht geprüft: echte GPU, Bildzeit, Nachthimmel-Textur, großer `observer_altitude`.

## Bekannte Grenzen

- Kein Planet von außen. Wolken gibt es als `CloudLayer` (siehe `CLOUDS.md`).
- Im Compatibility-Renderer wird der Himmel nur in der Radianz-Karte gefiltert wie bei jedem Himmels-Shader; sehr feine Farbverläufe können dort leicht stufig sein.
