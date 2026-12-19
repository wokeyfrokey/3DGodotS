#!/usr/bin/env python3
"""
pack_test_pck.py - build platform/3ds/romfs/Game.pck (PCK v2) from
tools/3ds/test_game/ without needing a desktop Godot binary.

Format mirrors core/io/pck_packer.cpp / file_access_pack.cpp (Godot 4.3):

  header  : u32 magic 'GDPC' | u32 version=2 | u32 major/minor/patch
            u32 flags=0 | u64 file_base | 16*u32 reserved | u32 file_count
  index   : per file: u32 path_len_rounded_to_4 + NUL-padded utf8 path
            u64 offset (RELATIVE to file_base) | u64 size
            16 bytes MD5 of payload | u32 file flags
  payload : file data, each padded so the NEXT file starts 32-byte aligned
            (relative to file_base)

All integers little-endian (engine only runs on ARM3DS/LE).
"""
import argparse
import hashlib
import os
import struct

PACK_HEADER_MAGIC = 0x43504447  # 'GDPC'
PACK_FORMAT_VERSION = 2
ALIGNMENT = 32


def _pad(n, align):
    rest = n % align
    return (align - rest) if rest else 0


def build_pck(src_dir, out_path, verbose=True):
    files = []
    for root, _dirs, names in os.walk(src_dir):
        for name in sorted(names):
            if name.endswith((".pck", ".tmp")):
                continue
            full = os.path.join(root, name)
            rel = os.path.relpath(full, src_dir).replace("\\", "/")
            data = open(full, "rb").read()
            files.append(("res://" + rel, data))
    files.sort()  # deterministic pack

    # ---- index (paths are padded to 4 bytes, NUL filled) ----
    index = struct.pack("<I", len(files))
    rel_ofs = 0
    entries = []
    for path, data in files:
        raw = path.encode("utf-8")
        plen = len(raw) + _pad(len(raw), 4)
        entries.append((raw, plen, rel_ofs, len(data), hashlib.md5(data).digest()))
        rel_ofs += len(data) + _pad(len(data), ALIGNMENT)
    for raw, plen, ofs, size, md5 in entries:
        index += struct.pack("<I", plen) + raw + b"\x00" * (plen - len(raw))
        index += struct.pack("<QQ", ofs, size) + md5 + struct.pack("<I", 0)

    # ---- header, then index, then payloads at file_base ----
    header_size = 4 * 6 + 8 + 64  # magic..flags, file_base, reserved
    file_base = header_size + len(index)
    file_base += _pad(file_base, ALIGNMENT)

    out = bytearray()
    out += struct.pack("<IIIIII", PACK_HEADER_MAGIC, PACK_FORMAT_VERSION,
                       4, 3, 0, 0)                       # version 4.3.0, flags
    out += struct.pack("<Q", file_base)
    out += b"\x00" * 64                                   # reserved
    out += index
    out += b"\x00" * (file_base - len(out))
    for (_path, data) in files:
        out += data
        out += b"\x00" * _pad(len(out) - file_base, ALIGNMENT)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(out)
    if verbose:
        print(f"wrote {out_path} ({len(out)} bytes, {len(files)} files):")
        for path, data in files:
            print(f"  {path}  ({len(data)} bytes)")


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--src", default=os.path.join(here, "test_game"))
    ap.add_argument("--out", default=os.path.normpath(
        os.path.join(here, "..", "..", "platform", "3ds", "romfs", "Game.pck")))
    args = ap.parse_args()
    build_pck(args.src, args.out)
