# Modul `sprite_atlas`: automatischer Atlas beim Export

Viele verschiedene kleine Texturen, die durcheinander gezeichnet werden, kosten je Wechsel einen Draw Call. Gemessen (Software-Vulkan, 600 Sprites, 24 Texturen, Mobile und Forward+ gleich): **573 Draw Calls** einzeln, **24** wenn nach Textur sortiert, **1** mit Atlas. Godots Batching fasst nur direkt aufeinanderfolgende gleiche Texturen zusammen. Messprojekt: `tools/godot-noa/tests/atlas_drawcalls`.

## Wann es sich lohnt

Gemessen am PC (CPU-Zeit je Bild, einzelne Texturen gegen Atlas, gemischte Zeichenreihenfolge):

| Fall | Forward+ | Mobile | Compatibility |
|---|---|---|---|
| 600 Sprites, 24 Texturen | 0,152 → 0,089 ms | 0,148 → 0,088 ms | 0,776 → 0,100 ms |
| 3000 Sprites, 64 Texturen | 0,862 → 0,543 ms | 0,714 → 0,317 ms | 3,731 → 0,340 ms |

Draw Calls fallen jeweils auf 1 (573 bzw. 2953 vorher). Der größte Gewinn liegt bei **Compatibility** (bis etwa 11-mal weniger CPU-Zeit) und **Mobile**, weil dort jeder Draw Call teurer ist. **Empfehlung: für Compatibility und Mobile einschalten.** Bei Forward+ ist der Gewinn klein; im 3000er Fall stieg die GPU-Zeit sogar leicht (0,099 → 0,308 ms, möglicherweise Messrauschen), also dort erst messen. Rohdaten und Aufruf: `tools/godot-noa/tests/atlas_drawcalls/README.md`.

## Schalter

Alles in den Projekteinstellungen unter `rendering/2d/sprite_atlas/`. Standard ist **aus**, bestehende Projekte ändern sich also nicht.

| Einstellung | Standard | Bedeutung |
|---|---|---|
| `enabled` | aus | Atlas beim Export |
| `max_texture_size` | 512 | Größere Texturen bleiben einzeln (ein Atlas bringt dort nichts) |
| `max_atlas_size` | 2048 | Größe einer Atlas-Seite |
| `exclude` | leer | Ausnahmen: eine Datei (`res://a/b.png`), ein Ordner (`res://ui/`, mit `/` am Ende) oder ein Muster (`res://**/*_n.png`) |

Das Modul ist reiner Editor-Code (`module_sprite_atlas_enabled=no` entfernt es). Im Spiel gibt es nichts davon, außer dass ein Atlas eine normale Textur ist.

## Was passiert

Nur die **exportierte Kopie** ändert sich, die Projektdateien nie. Beim Export:

1. Alle Szenen und Ressourcen des Projekts werden gelesen (ohne sie zu starten) und es wird festgehalten, wo jede Textur benutzt wird.
2. Eine Textur wird nur gepackt, wenn **jede** Stelle, die sie benutzt, mit einem Atlas-Ausschnitt funktioniert: `Sprite2D.texture`, `AnimatedSprite2D` (über SpriteFrames) und `TextureRect.texture`.
3. Texturen, die in derselben Szene gezeichnet werden, kommen möglichst in denselben Atlas. Szenen mit nur einer packbaren Textur teilen sich einen gemeinsamen Atlas.
4. Jeder Atlas ist eine verlustfreie `.ctex` unter `res://.godot/exported/sprite_atlas/`, jede gepackte Textur wird im Spiel zu einer `AtlasTexture` (mit `filter_clip`) auf ihren Ausschnitt. `load("res://x.png")` liefert also weiter eine Textur, die in Sprites und Buttons genauso aussieht.
5. Jede Textur bekommt 2 px Rand aus den äußersten Pixeln, damit Filterung nie den Nachbarn zeigt. Pixel-Art bleibt scharf (kein Mipmap, kein Skalieren der Pixel).

## Was draußen bleibt (und im Bericht steht)

- Material/Shader am Node, `use_parent_material`, `texture_repeat`, gekachelte TextureRect, Standard-Wiederholung des Projekts.
- Alles, was in einem TileSet, Theme, Material, einer CanvasTexture (Normal-/Specular-Map), AtlasTexture, Animation, einem 3D-Material oder auf einem anderen Node-Typ steckt.
- Texturen, deren Pfad in einem Skript, Shader oder in `project.godot` vorkommt (z. B. `load("res://…")`). Pfade, die ein Skript erst zur Laufzeit aus Teilen zusammensetzt, kann niemand vorher sehen. Deshalb gilt: **Texturen, die in keiner Szene stehen, werden nie angefasst.**
- Nicht verlustfrei importierte Texturen (VRAM, Lossy, Basis), Texturen mit Mipmaps, ungewöhnliche Pixelformate.
- Texturen über `max_texture_size`, solche auf der `exclude`-Liste, und Texturen, die allein auf einer Atlas-Seite wären.

## Bericht

Nach jedem Export steht im Output eine Zeile `[Sprite Atlas] Packed N textures into M atlas pages, left out K` und neben der Exportdatei eine Textdatei `<Name>.sprite-atlas-report.txt`: erst jede Atlas-Seite mit ihren Texturen, dann alle ausgelassenen Texturen mit Grund.

## Reihenfolge der Export-Schritte

Das Modul ist ein normales `EditorExportPlugin` und fasst nur Dateien an, die es selbst als Textur gepackt hat: für diese ersetzt es mit `add_file(..., remap)` die exportierte Datei und überspringt die Originaldatei. Skripte, Szenen und andere Dateien bleiben anderen Export-Plugins (Skript-Stripping, Slim-Export, Web-gzip) überlassen. Hängt PCK-Kompression davor oder dahinter, ist beides egal, weil ein Atlas dort eine ganz normale Datei ist.

## Gemessen

Testprojekt `tools/godot-noa/tests/sprite_atlas_export` (48 Sprites mit 12 Texturen durcheinander, 4 Animationsbilder, 3 UI-Icons und sechs absichtlich ungeeignete Texturen), Mobile-Renderer mit Software-Vulkan: **53 Draw Calls ohne, 8 mit Atlas**, das Bild ist Pixel für Pixel gleich (0 abweichende Pixel). Der Bericht listete 18 gepackte Texturen auf 2 Seiten und für die 6 ungeeigneten den Grund (Shader, Repeat, Skript, CanvasTexture, zu groß).

## Grenzen

- Der Export liest die importierten Texturen. Ein neuer Import (`.godot/imported` fehlt) muss vorher gelaufen sein, was der Editor-Export ohnehin sicherstellt.
- Texturen, die Skripte aus Teilen zusammensetzen, werden wegen ihrer Unsichtbarkeit nicht gepackt (siehe oben). Wer sie packen will, legt sie in eine Szene.
- Ein Atlas spart Draw Calls, wenn Texturen **gemischt** gezeichnet werden. Sind sie schon nach Textur sortiert, bleibt der Gewinn klein, und ein Atlas kann etwas mehr Grafikspeicher brauchen als einzelne Texturen (Rand und leere Flächen).
