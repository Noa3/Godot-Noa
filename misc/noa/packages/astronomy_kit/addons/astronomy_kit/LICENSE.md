# Licence

Astronomy Kit is an addition to Godot-Noa ("Noa Additions") and is under the terms in `LICENSE-NOA.md` (a copy is in the package, the original is in the root of the fork). Copyright (c) 2026-present Noa (GitHub: Noa3) and the contributors of Godot-Noa.

The package contains no code from third parties. The formulas are published ones, written again in GDScript:

- J. Meeus, *Astronomical Algorithms*, 2nd ed. (time, precession, nutation, sun, moon),
- E. M. Standish, *Keplerian Elements for Approximate Positions of the Major Planets* (NASA JPL, the planets),
- F. Espenak and J. Meeus, polynomial expressions for delta T (NASA).

`data/stars.json` is the Yale Bright Star Catalogue, 5th revised edition (Hoffleit and Warren 1991, CDS V/50), reduced to the fields in use, from the NASA HEASARC distribution (https://heasarc.gsfc.nasa.gov/FTP/heasarc/dbase/tdat_files/heasarc_bsc5p.tdat.gz). It is in the public domain; there is no usage restriction. Colours were computed from the B-V index through a black body.
