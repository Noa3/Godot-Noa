# UI-Effekte

Modul `ui_effects` (abschaltbar mit `module_ui_effects_enabled=no`), Node `UIBackdropEffect` (ein Control).

Zeigt den Bildinhalt hinter sich mit Unschärfe (`blur` 0 bis 1), Tönung (`tint`, Alpha = Stärke), Sättigung (`saturation`, 0 = Graustufen) und Helligkeit (`brightness`). Kein Shader nötig.

Hintergrund-Unschärfe hinter einem Panel: `UIBackdropEffect` als erstes Kind des Panels (oder dahinter) auf dieselbe Größe ziehen, `blur` auf etwa 0.5 setzen. Es liest, was vorher im selben Viewport gezeichnet wurde.

Kosten: mit allen Werten auf Standard wird nichts gezeichnet und kein Material benutzt. Mit Effekt braucht Godot für den Bildschirminhalt eine Kopie des Hintergrunds (wie bei jedem Shader mit `hint_screen_texture`); der Shader selbst liest neun Stellen einer Mip-Stufe.

Der Shader ist im Test gegen den echten Shader-Compiler geprüft; wie es aussieht (Weichheit der Unschärfe, Panelränder) muss am PC angesehen werden.
