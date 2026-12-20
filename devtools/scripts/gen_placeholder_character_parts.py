#!/usr/bin/env python3
"""Generate tiny placeholder layered-character PNGs.

Writes:
  assets/ui/ui_character_part_base.png
  assets/ui/ui_character_part_blink.png
  assets/ui/ui_character_part_mouth_open.png
  assets/ui/ui_character_part_overlay.png
  assets/characters/senior_normal_blink.png
  assets/characters/senior_normal_mouth_open.png
  assets/characters/junior_normal_blink.png
  assets/characters/junior_normal_mouth_open.png

All files are the same 64x96 RGBA canvas so parts overlay each other exactly.
The four tracked character-part files are required by the compiler for the
main story; the base sprites themselves stay untracked. Uses only the Python
standard library. Existing files are never overwritten unless --force is
passed.
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path
from typing import Callable, List, Tuple

WIDTH = 64
HEIGHT = 96

RGBA = Tuple[int, int, int, int]
Painter = Callable[[int, int], RGBA]

TRANSPARENT: RGBA = (0, 0, 0, 0)
SKIN: RGBA = (245, 214, 190, 255)
HAIR: RGBA = (70, 82, 120, 255)
UNIFORM: RGBA = (50, 76, 132, 255)
EYE: RGBA = (35, 40, 65, 255)
MOUTH: RGBA = (180, 60, 70, 255)
BLUSH: RGBA = (255, 150, 170, 170)


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def png_chunk(tag: bytes, payload: bytes) -> bytes:
    return (struct.pack(">I", len(payload)) + tag + payload +
            struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))


def write_png(path: Path, width: int, height: int, rows: List[bytes]) -> None:
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    raw = b"".join(b"\x00" + bytes(row) for row in rows)
    data = (b"\x89PNG\r\n\x1a\n" +
            png_chunk(b"IHDR", header) +
            png_chunk(b"IDAT", zlib.compress(raw, 9)) +
            png_chunk(b"IEND", b""))
    path.write_bytes(data)


def render(painter: Painter) -> List[bytes]:
    rows: List[bytes] = []
    for y in range(HEIGHT):
        row = bytearray(WIDTH * 4)
        for x in range(WIDTH):
            r, g, b, a = painter(x, y)
            o = x * 4
            row[o] = r
            row[o + 1] = g
            row[o + 2] = b
            row[o + 3] = a
        rows.append(bytes(row))
    return rows


def inside_ellipse(x: int, y: int, cx: float, cy: float, rx: float, ry: float) -> bool:
    dx = (x + 0.5 - cx) / rx
    dy = (y + 0.5 - cy) / ry
    return dx * dx + dy * dy <= 1.0


def paint_base(x: int, y: int) -> RGBA:
    if inside_ellipse(x, y, 32, 26, 17, 20):
        return HAIR if y < 14 else SKIN
    if 14 <= x < 50 and 48 <= y < 96:
        return UNIFORM
    return TRANSPARENT


def paint_blink(x: int, y: int) -> RGBA:
    for eye_x in (24, 40):
        if inside_ellipse(x, y, eye_x, 30, 4.5, 1.2):
            return EYE
    return TRANSPARENT


def paint_mouth_open(x: int, y: int) -> RGBA:
    if inside_ellipse(x, y, 32, 38, 5.0, 4.0):
        return MOUTH
    return TRANSPARENT


def paint_overlay(x: int, y: int) -> RGBA:
    if inside_ellipse(x, y, 20, 34, 4.0, 2.5) or inside_ellipse(x, y, 44, 34, 4.0, 2.5):
        return BLUSH
    return TRANSPARENT


SPRITES = [
    ("assets/ui/ui_character_part_base.png", paint_base),
    ("assets/ui/ui_character_part_blink.png", paint_blink),
    ("assets/ui/ui_character_part_mouth_open.png", paint_mouth_open),
    ("assets/ui/ui_character_part_overlay.png", paint_overlay),
    ("assets/characters/senior_normal_blink.png", paint_blink),
    ("assets/characters/senior_normal_mouth_open.png", paint_mouth_open),
    ("assets/characters/junior_normal_blink.png", paint_blink),
    ("assets/characters/junior_normal_mouth_open.png", paint_mouth_open),
]


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate placeholder layered-character part sprites.")
    parser.add_argument("--force", action="store_true", help="Overwrite existing files")
    args = parser.parse_args()

    for relative_path, painter in SPRITES:
        path = repo_root() / relative_path
        path.parent.mkdir(parents=True, exist_ok=True)
        if path.exists() and not args.force:
            print(f"skip {path.relative_to(repo_root())} (exists; use --force to overwrite)")
            continue
        write_png(path, WIDTH, HEIGHT, render(painter))
        print(f"wrote {path.relative_to(repo_root())} ({WIDTH}x{HEIGHT})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
