#!/usr/bin/env python3
"""
make_test_ctex.py - generate tools/3ds/test_game/marker.ctex (pure stdlib).

Godot 4.3 "GST2" streamable-texture container exactly as written by
ResourceImporterTexture::_save_ctex / save_to_ctex_format
(scene/resources/compressed_texture.h, FORMAT_VERSION=1), payload mode
DATA_FORMAT_IMAGE with Image::FORMAT_RGBA8:

  "GST2" | u32 ver | u32 true_w | u32 true_h | u32 flags | u32 mipmap_limit
         | u32 reserved
  u32 data_format=0 | u16 w | u16 h | u32 mipmaps=0 | u32 format=5 (RGBA8)
  raw RGBA8 pixels, data order = top row first (same order the C3D upload
  path consumes; no vertical flip anywhere in this pipeline)

DATA_FORMAT_IMAGE is deliberate: this 3DS template builds WITHOUT the png
or webp modules (modules/png/ is absent, libmodule_webp was never built),
so the PNG/WEBP unpacker pointers are null. RGBA8 raw data needs no codec
and is what a 3DS game pack would actually ship after VRAM-uncompressed
import.

64x64 (pow2, so the container's true size and padded size agree and the
texture_set_size_override path cannot skew the quad). Regions:
  - 8x8 transparent corner squares    -> strips show through (alpha 0)
  - 2px cyan border frame             -> channel check (G+B only)
  - TL red / TR lime / BL blue / BR white quadrants (inside frame)
  - center 20x10 black band at alpha 128 -> blends over the green strip

Loaded at runtime by the IN-TREE ResourceFormatLoaderCompressedTexture2D
(zero platform code), drawn by two Sprite2Ds: one via .tscn ext_resource,
one churned every 2s to exercise texture_free/replace -> C3D_TexDelete.
"""
import os
import struct

W = H = 64
FORMAT_RGBA8 = 5
DATA_FORMAT_IMAGE = 0
FORMAT_VERSION = 1


def pixel(x, y):
    # transparent 8x8 corners
    if (x < 8 or x >= W - 8) and (y < 8 or y >= H - 8):
        return (0, 0, 0, 0)
    # cyan frame, 2px
    if x < 2 or y < 2 or x >= W - 2 or y >= H - 2:
        return (0, 255, 255, 255)
    cx, cy = W // 2, H // 2
    # center blend band 20x10, black @ 50%
    if cx - 10 <= x < cx + 10 and cy - 5 <= y < cy + 5:
        return (0, 0, 0, 128)
    # quadrants
    top, left = y < cy, x < cx
    if top and left:
        return (255, 0, 0, 255)
    if top:
        return (0, 255, 0, 255)
    if left:
        return (0, 0, 255, 255)
    return (255, 255, 255, 255)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "test_game", "marker.ctex")

    body = bytearray()
    for y in range(H):           # data order: top row first
        for x in range(W):
            body += bytes(pixel(x, y))
    assert len(body) == W * H * 4

    blob = b"GST2"
    # _load_data reads ver/w/h/df/mipmap_limit then SKIPS 3 reserved u32s, so
    # the writer must store flags + limit + 3x reserved after w/h.
    blob += struct.pack("<IIIIIIII", FORMAT_VERSION, W, H, 0, 0, 0, 0, 0)
    blob += struct.pack("<IHHI", DATA_FORMAT_IMAGE, W, H, 0)      # mipmaps=0
    blob += struct.pack("<I", FORMAT_RGBA8)
    blob += bytes(body)

    with open(out, "wb") as f:
        f.write(blob)
    print(f"wrote {out} ({len(blob)} bytes, {W}x{H} RGBA8 DATA_FORMAT_IMAGE)")


if __name__ == "__main__":
    main()
