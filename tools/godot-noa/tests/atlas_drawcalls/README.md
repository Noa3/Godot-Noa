# atlas_drawcalls

Measures how many 2D draw calls (and how much render time) N sprites with M different textures need: individual textures against an atlas (`AtlasTexture`), each in random and in texture-sorted drawing order.

```bash
bin/godot.linuxbsd.template_debug.x86_64 --path tools/godot-noa/tests/atlas_drawcalls --rendering-method mobile -- 600 24
```

Arguments after `--`: number of sprites, number of textures. In zsh the numbers must be separate words (`-- 600 24`, not quoted together). For the other renderers pass `--rendering-method forward_plus` or `gl_compatibility`. Draw calls are the same on every graphics card (also with software Vulkan). The milliseconds count only on a real card.

Result in the cloud (software Vulkan, 600 sprites, 24 textures, Mobile and Forward+ the same): 573 / 24 / 1 / 1 draw calls.

Result on a PC (draw calls / CPU ms / GPU ms, individual textures against atlas):

| Case | Renderer | Individual | Atlas |
|---|---|---|---|
| 600 sprites, 24 textures | Forward+ (RTX 3080) | 573 / 0.152 / 0.027 | 1 / 0.089 / 0.020 |
| 600 sprites, 24 textures | Mobile | 573 / 0.148 / 0.025 | 1 / 0.088 / 0.018 |
| 600 sprites, 24 textures | Compatibility (RTX 5090) | 573 / 0.776 / 0.050 | 1 / 0.100 / 0.032 |
| 3000 sprites, 64 textures | Forward+ | 2953 / 0.862 / 0.099 | 1 / 0.543 / 0.308 |
| 3000 sprites, 64 textures | Mobile | 2953 / 0.714 / 0.101 | 1 / 0.317 / 0.069 |
| 3000 sprites, 64 textures | Compatibility | 2953 / 3.731 / 1.649 | 1 / 0.340 / 0.061 |
