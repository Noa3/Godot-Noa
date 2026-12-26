# Aseprite Importer

Imports `.aseprite` and `.ase` files as `SpriteFrames` (use them in `AnimatedSprite2D`).

- All visible layers (option `include_hidden_layers`: all) are flattened per frame (normal blend mode, layer and cel opacity; other blend modes are drawn as normal).
  Hidden layers and layers in hidden groups are left out. RGBA, grayscale and indexed files work; tilemap layers are skipped.
- Every **tag** becomes an animation (forward, reverse, ping-pong, ping-pong reverse); a tag that repeats a fixed number of
  times does not loop. Files without tags get one animation, `default`. Frame times from Aseprite are kept.
- **Slices** (first key) are stored in the metadata `aseprite_slices` as `{name, rect, pivot (0..1), border (left, top, right, bottom)}`.
  If the editor has the `SpriteSheet` class, the same slices are also in the metadata `sprite_sheet` (a `SpriteSheet` that uses the
  atlas texture), so `create_sprite()` and `create_nine_patch()` work on them.
- The frames are laid out in one atlas texture; the SpriteFrames hold `AtlasTexture`s into it.

Enable the plugin in Project Settings > Plugins. Written from the public description of the file format; it contains no Aseprite code.
