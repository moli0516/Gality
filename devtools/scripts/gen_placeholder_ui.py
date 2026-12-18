#!/usr/bin/env python3
"""Generate clean placeholder nine-slice UI sprites in assets/ui/.

Writes the standard sprite placeholders:
  ui_dialogue_box.png, ui_name_box.png, ui_choice_normal.png, ui_choice_hover.png,
  ui_menu_button_normal.png, ui_menu_button_hover.png,
  ui_hud_button_normal.png, ui_hud_button_hover.png

Uses only the Python standard library. Existing files are never overwritten
unless --force is passed.
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path
from typing import Dict, List, Tuple

FILL = (18, 28, 48, 255)          # dark navy
OUTLINE_NORMAL = (165, 195, 240, 255)  # light blue-grey
OUTLINE_HOVER = (255, 215, 0, 255)     # gold

# (filename, width, height, left, right, top, bottom, radius, outline)
SPRITES: List[Tuple[str, int, int, int, int, int, int, int, Tuple[int, int, int, int]]] = [
    ("ui_dialogue_box.png", 512, 256, 70, 70, 70, 70, 24, OUTLINE_NORMAL),
    ("ui_name_box.png",     256, 96,  20, 20, 20, 20, 12, OUTLINE_NORMAL),
    ("ui_choice_normal.png", 256, 96, 40, 40, 15, 15, 12, OUTLINE_NORMAL),
    ("ui_choice_hover.png",  256, 96, 40, 40, 15, 15, 12, OUTLINE_HOVER),
    ("ui_menu_button_normal.png", 240, 72, 32, 32, 24, 24, 12, OUTLINE_NORMAL),
    ("ui_menu_button_hover.png",  240, 72, 32, 32, 24, 24, 12, OUTLINE_HOVER),
    ("ui_hud_button_normal.png",  96,  36, 16, 16, 12, 12,  8, OUTLINE_NORMAL),
    ("ui_hud_button_hover.png",   96,  36, 16, 16, 12, 12,  8, OUTLINE_HOVER),
]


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


def inside_round_rect(x: float, y: float, w: float, h: float, r: float) -> bool:
    if x < 0.0 or y < 0.0 or x > w or y > h:
        return False
    if r <= 0.0:
        return True
    cx = min(max(x, r), w - r)
    cy = min(max(y, r), h - r)
    dx = x - cx
    dy = y - cy
    return dx * dx + dy * dy <= r * r


def render_rounded_rect(width: int, height: int, radius: int,
                        fill: Tuple[int, int, int, int],
                        outline: Tuple[int, int, int, int],
                        outline_width: int = 2,
                        supersample: int = 4) -> List[bytes]:
    rows: List[bytes] = []
    inv = 1.0 / supersample
    total_samples = supersample * supersample
    for py in range(height):
        row = bytearray(width * 4)
        for px in range(width):
            outer_count = 0
            inner_count = 0
            for sy in range(supersample):
                yy = py + (sy + 0.5) * inv
                for sx in range(supersample):
                    xx = px + (sx + 0.5) * inv
                    if inside_round_rect(xx, yy, float(width), float(height), float(radius)):
                        outer_count += 1
                        if inside_round_rect(xx - outline_width, yy - outline_width,
                                             float(width - 2 * outline_width),
                                             float(height - 2 * outline_width),
                                             float(max(0, radius - outline_width))):
                            inner_count += 1
            alpha = int(round(255.0 * outer_count / total_samples))
            if outer_count == 0:
                r, g, b, _ = fill
                a = 0
            else:
                inner_weight = inner_count / outer_count
                outline_weight = 1.0 - inner_weight
                r = int(round(fill[0] * inner_weight + outline[0] * outline_weight))
                g = int(round(fill[1] * inner_weight + outline[1] * outline_weight))
                b = int(round(fill[2] * inner_weight + outline[2] * outline_weight))
                a = alpha
            # Color-bleed dilation: transparent pixels keep the fill RGB so
            # bilinear filtering does not create dark halos.
            if a == 0:
                r, g, b = fill[0], fill[1], fill[2]
            o = px * 4
            row[o] = max(0, min(255, r))
            row[o + 1] = max(0, min(255, g))
            row[o + 2] = max(0, min(255, b))
            row[o + 3] = max(0, min(255, a))
        rows.append(bytes(row))
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate placeholder nine-slice UI sprites.")
    parser.add_argument("--force", action="store_true", help="Overwrite existing files")
    args = parser.parse_args()

    out_dir = repo_root() / "assets" / "ui"
    out_dir.mkdir(parents=True, exist_ok=True)

    for filename, w, h, left, right, top, bottom, radius, outline in SPRITES:
        path = out_dir / filename
        if path.exists() and not args.force:
            print(f"skip {path.relative_to(repo_root())} (exists; use --force to overwrite)")
            continue
        rows = render_rounded_rect(w, h, radius, FILL, outline)
        write_png(path, w, h, rows)
        print(f"wrote {path.relative_to(repo_root())} ({w}x{h}, borders {left}/{right}/{top}/{bottom})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
