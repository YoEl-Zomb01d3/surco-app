#!/usr/bin/env python3
"""Packs the PNGs rendered by `surco --icon DIR` into packaging/windows/surco.ico
and copies the 256 px one to assets/icon.png.

    SURCO_HOME=/tmp/x ./build/surco --icon /tmp/icon && python3 tools/make_ico.py /tmp/icon
"""
import pathlib, shutil, struct, sys

src = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "icon")
root = pathlib.Path(__file__).resolve().parent.parent
sizes = [16, 24, 32, 48, 64, 128, 256]
pngs = [(s, (src / f"icon-{s}.png").read_bytes()) for s in sizes]
header = struct.pack("<HHH", 0, 1, len(pngs))
offset = 6 + 16 * len(pngs)
entries, data = b"", b""
for s, png in pngs:
    entries += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(png), offset + len(data))
    data += png
(root / "packaging/windows/surco.ico").write_bytes(header + entries + data)
shutil.copy(src / "icon-256.png", root / "assets/icon.png")
shutil.copy(src / "icon-512.png", root / "packaging/linux/surco-512.png")
print("ok: surco.ico, assets/icon.png, surco-512.png")
