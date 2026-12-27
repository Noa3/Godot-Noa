# Licence

Puppeteer is an addition of Godot-Noa ("Noa Additions") and is under the terms in `LICENSE-NOA.md` (a copy is in the package, the original is in the root of the fork). Copyright (c) 2026-present Noa (GitHub: Noa3) and the contributors of Godot-Noa.

The package contains no files from third parties. The speech and idle parts are written after MIT-licensed code of other projects: their copyright notices and the licence text are in `THIRD_PARTY_NOTICES.md` (it is part of the package). The Iki format description was used for the importer, see the end. The demo figure is painted and rigged by `demo/make_pomi.gd`.

## Live2D

The Cubism backend (`backends/`) and `editor/cubism_tools.gd` contain no code, library or file of Live2D. They read the model's
plain JSON files (model3.json, cdi3.json, motion3.json, whose structure Live2D documents publicly) and talk to the community
extension gd_cubism (https://github.com/MizunagiKB/gd_cubism, separate project with its own licence) by class name when it is
installed. Cubism Core, the SDK and its sample models are Live2D's and are under Live2D's licences, which the developer accepts
on Live2D's site when downloading them; this package never downloads, bundles or converts them.

## Iki

The `.iki` importer (`editor/iki_import.gd`) reads the open character format of the Iki project, https://github.com/zeikar/iki,
Copyright (c) zeikar, MIT License. Only the format description was used to write it; no Iki code, no example characters and no
art are part of this package. The presets (`editor/presets.gd`) take the proportions of its auto-rig description (head units, how far features slide, the depth of the nose) as a model, with own numbers and own code. The MIT notice of that project:

> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
> files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
> modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
> Software is furnished to do so, subject to the following conditions: The above copyright notice and this permission notice
> shall be included in all copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY
> OF ANY KIND, EXPRESS OR IMPLIED.
