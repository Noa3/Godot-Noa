# ruff: noqa: UP031
import os
import sys

d = sys.argv[1]
for f in sorted(os.listdir(d)):
    if not f.endswith(".png"):
        continue
    normal = 1 if f.endswith("_normal.png") else 0
    txt = f"""[remap]

importer="texture"
type="CompressedTexture2D"

[deps]

source_file="res://textures/{f}"

[params]

compress/mode=0
compress/high_quality=false
compress/lossy_quality=0.7
compress/hdr_compression=1
compress/normal_map={normal}
compress/channel_pack=0
mipmaps/generate=true
mipmaps/limit=-1
roughness/mode=0
roughness/src_normal=""
process/fix_alpha_border=true
process/premult_alpha=false
process/normal_map_invert_y=false
process/hdr_as_srgb=false
process/hdr_clamp_exposure=false
process/size_limit=0
detect_3d/compress_to=0
"""
    open(os.path.join(d, f + ".import"), "w", newline="\n").write(txt)
