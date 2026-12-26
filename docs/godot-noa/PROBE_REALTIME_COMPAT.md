# Compatibility: Echtzeit-Reflexions-Probes blieben schwarz

## Befund

Im Compatibility-Renderer zeigte eine Reflexions-Probe mit `UPDATE_ALWAYS` auf einer Metallfläche gar nichts (schwarz), mit `UPDATE_ONCE` ging sie. Das fiel auf, weil der Boden in `tests/probe_roughness` im PC-Lauf mit Compatibility schwarz blieb.

Gemessen mit `tests/probe_realtime` (geschlossener Raum aus ungeschatteten Wänden, Probe in der Mitte, raue Metallkugel, Kamera im Raum; die Kugelmitte spiegelt die Wand hinter der Kamera, erst cyan, dann rot):

| Compatibility (Software-GL) | erstes Bild (Soll cyan) | nach Wand rot (Soll rot) |
|---|---|---|
| vorher `UPDATE_ALWAYS` | 0,00 / 0,00 / 0,00 FAIL | 0,00 / 0,00 / 0,00 FAIL |
| vorher `UPDATE_ONCE` | 0,00 / 0,93 / 0,93 ok | 0,93 / 0,00 / 0,00 ok |
| nachher `UPDATE_ALWAYS` | 0,00 / 0,93 / 0,93 ok | 0,93 / 0,00 / 0,00 ok |

Forward+ und Mobile (Software-Vulkan) bestehen den Test schon vorher.

## Ursache

`RendererSceneCull::render_probes` rendert bei `UPDATE_ALWAYS` die sechs Seiten und filtert die Rauheitsstufen in demselben Aufruf. Der Szenen-Renderer beendet jedes Render mit `reset_gl_state()` und lässt damit `GL_CULL_FACE` (Rückseiten) eingeschaltet. `CubemapFilter::filter_radiance` zeichnet nur ein Dreieck und setzt selbst keinen Zustand, es lag also direkt nach dem Szenen-Render im Culling und wurde verworfen: die Radiance-Karte blieb leer. Bei `UPDATE_ONCE` laufen die Filter-Schritte in späteren Frames, nachdem anderes Zeichnen den Zustand geändert hat (vermutlich das Canvas, nicht einzeln geprüft); deshalb ging es dort. Beleg: wird der Filter-Schritt von `UPDATE_ALWAYS` auf mehrere Frames verteilt, wird es ebenfalls richtig.

## Korrektur

`filter_radiance` schaltet `GL_CULL_FACE` für den Filter-Durchlauf aus und stellt den vorherigen Zustand wieder her (`drivers/gles3/effects/cubemap_filter.cpp`). Keine Einstellung nötig: vorher zeigte `UPDATE_ALWAYS` in Compatibility nichts.

Mit der Korrektur misst `tests/probe_roughness` in Compatibility (Software-GL) einen Gesamtfehler von 0,0814 (Rauheit 0,3 / 0,6 / 1,0: 0,066 / 0,102 / 0,076); vorher war der Boden schwarz.

## Prüfen

```
godot --path tests/probe_realtime --rendering-method gl_compatibility
godot --path tests/probe_realtime --rendering-method gl_compatibility -- --once
godot --path tests/probe_realtime --rendering-method forward_plus
godot --path tests/probe_realtime --rendering-method mobile
```
Jeweils `PROBEMODE done ok` (vorher in Compatibility ohne `--once`: `FAIL`).
