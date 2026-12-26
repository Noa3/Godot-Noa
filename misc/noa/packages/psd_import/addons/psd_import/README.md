# PSD Importer

Imports Photoshop `.psd` files as textures (`ImageTexture`).

- The **merged picture** is imported: RGB and grayscale, 8 and 16 bit (16 bit is reduced to 8), with or without transparency
  (the first extra channel is the alpha). Raw and RLE compression work. The file needs the merged picture, which Photoshop saves
  with **Maximize Compatibility** (the default); without it the import reports an error.
- **Layers** are not drawn separately. Their names and rectangles are stored in the metadata `psd_layers` and, if the editor has the
  `SpriteSheet` class, as slices of a `SpriteSheet` in the metadata `sprite_sheet`, so `create_sprite()` can cut every layer out of the
  merged picture. Hidden layers are left out (option `include_hidden_layers`).
- Not supported: indexed color, CMYK and other color modes, 32 bit, the large format (PSB), layer effects and blend modes of single layers.

Enable the plugin in Project Settings > Plugins. Written from the public description of the file format; it contains no Adobe code.
