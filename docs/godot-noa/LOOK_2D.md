# Module `look_2d`: light and look in 2D

Goal: 2D games should look good with little manual work. Everything is a separate module that can be switched off (`module_look_2d_enabled=no`). It is pure editor code and therefore missing from every export.

## State of the gaps (code state 4.9-dev, 2026-12-26)

Already present and not rebuilt: auto-slicing of sprite sheets in the SpriteFrames editor, Light2D with PCF shadows and `shadow_smooth`, normal/specular maps through `CanvasTexture`, HDR 2D with glow, TileSet terrains, integer scaling.

Still missing (order of implementation): normal-map setup by click (done), spot cone (done), export atlas, 2D GI (back light), sorting layers, sprite editor metadata (pivot, 9-slice), sprite shape, rule tiles, camera switch, Unity 2D import.

## Light maps in the inspector

A `Sprite2D` shows the block **Light Maps** below the texture, with rows for normal map and specular map:

- **Find** searches next to the image for `name_n`, `name_normal`, `name_normals`, `name_nrm`, `name_normalmap` (normal) or `name_s`, `name_specular`, `name_spec`, `name_mask`, `name_m` (specular), each with `-` instead of `_` and in either case, with the extensions png, webp, jpg, jpeg, tga, exr, bmp.
- **Choose...** picks a file by hand.
- The remove icon deletes the map. If it was the last one, the sprite gets the plain image back.

On first setting, the texture is wrapped in a `CanvasTexture` (diffuse = the previous image). This is exactly what had to be created by hand before; a normal `CanvasTexture` is saved, which also works without the module. Every change is one undo step.

Not part of this: AnimatedSprite2D, TileMap tiles (TileSet knows no normal maps), automatically switching the import setting `compress/normal_map`.

## SpotLight2D

`SpotLight2D` is a `PointLight2D` with a cone: `cone_angle` (opening angle), `inner_cone_angle` (bright core, soft transition in between), `inner_radius` (fraction of the radius at full brightness) and `falloff` (exponent of the decrease toward the edge). The cone points along the local +X axis; rotate it with the node. Set the size as with any `PointLight2D` with `texture_scale`.

The texture is generated from the values (256×256, not saved, rebuilt when entering the tree). So no shader and no renderer code is changed: it runs in Forward+, Mobile and Compatibility, and shadows, energy, colour, blend mode and light masks apply as usual. A project without `SpotLight2D` notices nothing. Test project: `tools/godot-noa/tests/spot_light_2d` (writes `spot.png` into the user folder).
