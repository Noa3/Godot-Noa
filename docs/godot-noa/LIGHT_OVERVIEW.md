# Licht-Übersicht

Projekt > Werkzeuge > Light Overview... öffnet ein Dock mit allen Lichtern (3D und 2D), Reflection Probes und Materialien mit eingeschaltetem Emission der geöffneten Szene.

- Suche und Filter (Alle, Lights, Reflection Probes, Emissive Materials).
- Sortieren: Klick auf einen Spaltenkopf (nochmal klicken kehrt um).
- Spalten: On, Energy, Color, Shadows, Range. Was ein Objekt nicht hat (zum Beispiel Range bei Richtungslicht und 2D-Licht), bleibt leer.
- Zelle ändern: Häkchen oder Zahl direkt in der Tabelle. Sind mehrere Zeilen gewählt und die geänderte gehört dazu, gilt die Änderung für alle.
- Mehrfachbearbeitung: Zeilen wählen (Strg/Umschalt), unten Eigenschaft und Wert wählen, "Apply". Bei Energy und Range kann "Multiply" den Wert skalieren statt zu setzen.
- Doppelklick wählt das Objekt im Inspector.
- Jede Änderung ist ein Undo-Schritt für alle betroffenen Objekte.

Das Dock ist nur im Editor und kostet im Spiel nichts. Test: `godot --headless --editor --path tools/godot-noa/tests/light_overview` gibt `RESULT: PASS` aus.
