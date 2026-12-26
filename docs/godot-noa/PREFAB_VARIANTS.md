# Prefab-Varianten: Overrides gegen die Basis

Eine Variante ist eine geerbte Szene (Projekt > Werkzeuge > Prefab: Create Variant...). Ist eine Variante geöffnet und kein Prefab-Instanz-Node gewählt, zeigt **Prefab: Overrides...** (derselbe Dialog wie für Instanzen) die Overrides der Variante gegen ihre Basis:

- geänderte Eigenschaften (auch am Wurzel-Node), mit Revert-Knopf: setzt den Wert der Basis zurück (Strg+Z geht);
- in der Variante hinzugefügte Nodes ("Added node"), Revert entfernt sie.
- Geerbte Nodes lassen sich in Godot nicht löschen, daher gibt es kein "Removed".

**Apply** (einzeln oder "Apply All") schreibt den Override in die **Basis-Szene** (wie "Apply to Base" in Unity). Das ändert alle anderen Varianten und Instanzen der Basis und lässt sich nicht mit Strg+Z zurücknehmen; der Tooltip am Knopf sagt das. Danach ist der Wert kein Override der Variante mehr.

Instanzen einer Variante in einer anderen Szene funktionieren wie bisher (Overrides gegen die Variante).

Test: `godot --headless --editor --path tools/godot-noa/tests/variant_overrides` gibt `RESULT: PASS` aus.
