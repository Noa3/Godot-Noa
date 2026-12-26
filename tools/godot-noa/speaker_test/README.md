# Lautsprechertest

Kleines Projekt zum Hören der Lautsprecher einer Anlage (Stereo, 3.1, 5.1, 7.1) und des Kopfhörer-Modus.

```
$GODOT --path tools/godot-noa/speaker_test
```

- „Jeden Lautsprecher der Reihe nach“ spielt jeden Lautsprecher der gewählten Anlage mit einer eigenen Anzahl Pieptöne (vorne links 1, Mitte 2, vorne rechts 3, Seite rechts 4, hinten rechts 5, hinten links 6, Seite links 7) und schreibt den Namen auf den Bildschirm.
- „Das Spiel mischt für“ stellt den Lautsprechermodus ein (`AudioServer.set_speaker_mode_override`). Bei Stereo-Ausgabe hört man bei 5.1 die Abmischung auf zwei Lautsprecher, bei 5.1-Ausgabe mit „Stereo“ spielen nur die vorderen.
- „Kopfhörer-Modus“ schaltet die Laufzeit- und Dämpfungsunterschiede zwischen den Ohren ein (nur bei Stereo).
- Die Töne kommen aus 3D-Quellen in Richtung des Lautsprechers; ein wenig kommt auch aus den Nachbarn (so arbeitet die Raumabbildung), der Subwoofer bekommt in Godot jeden 3D-Ton mit.
