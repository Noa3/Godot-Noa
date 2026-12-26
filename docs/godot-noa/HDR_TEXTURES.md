# HDR textures in an export

An HDR picture (sky panorama, light probe, `.hdr` or `.exr`) imported with Compress > Mode "Lossless" is stored as raw
floating point data: a 3000 x 1500 panorama takes about 24 MiB with mipmaps. In the PC test of `material_testers`, five such
panoramas were 86 % of the 158.8 MiB pack.

## The hint

If the export finds HDR textures of 2 MiB or more that are stored uncompressed, the export log ends with one message
"HDR Textures": how many there are, what they take together, and the five biggest. Nothing is changed, the project and its
import settings stay untouched.

The fix is made by the developer, per picture: Import dock > Compress > Mode > "VRAM Compressed". On desktop this stores
BC6H (1 byte per pixel instead of 4 or more). For the "HDR Compression" setting below it, "Opaque Only" is the default and
fine for panoramas.

## What it saves and what it costs

Measured in the cloud with the engine's own BC6H encoder, on a 768 x 384 piece of the `schelde.hdr` sky panorama
(`material_testers`), compared in tone-mapped colour (x / (1 + x)):

| Stored as | Size | Peak signal to noise |
| --- | --- | --- |
| Lossless (raw, today) | 4 bytes per pixel | exact |
| VRAM Compressed (BC6H) | 1 byte per pixel (4 times smaller) | 53 dB |
| Half the resolution, scaled back up | 1 byte per pixel (4 times smaller) | 40 dB |

So VRAM compression is as small as "Lower Texture Resolution: Half" for these pictures, but about 13 dB closer to the
original. The piece was a smooth sky, which BC6H is good at; a crop with sharp, bright details (sun, window) can show more
error. Look at the result in the game before you ship it. `test_hdr_hint.py` makes a 1200 x 800 `.exr` and checks that the
pack goes from 11.5 MB to 1.0 MB with VRAM Compressed, and that the hint goes away.

Not covered: mobile GPUs. Android and iOS do not decode BC6H; the editor stores ASTC there if "Import ETC2 ASTC" is on in
the project settings.
