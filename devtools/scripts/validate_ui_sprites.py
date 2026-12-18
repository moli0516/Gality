#!/usr/bin/env python3
"""Validate nine-slice UI sprites referenced by assets/config/ui_theme.json.

Checks every nine-slice entry: file exists, PNG format, RGBA, size, border fit,
minimum center area, edge-strip uniformity, non-empty corner alpha and matching
sizes across states. This includes dialogue HUD button images
(`dialogueButtons.normalImage` / `hoverImage`) and main menu button images.
Legacy files (names not starting with "ui_") are reported as warnings; use
--strict to turn warnings into errors.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
import zlib
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Tuple

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
MIN_CENTER = 8
UNIFORM_TOLERANCE = 2


@dataclass
class Entry:
    json_path: Tuple[str, ...]
    texture_path: str
    data: dict
    is_legacy: bool
    width: int = 0
    height: int = 0
    rows: Optional[List[bytearray]] = None
    issues: List[str] = field(default_factory=list)
    squash_text: str = ""
    edge_var: Dict[str, int] = field(default_factory=dict)
    corner_ok: bool = True
    state_mismatch: str = ""


def repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def parse_png_info(path: Path) -> Tuple[int, int, int, int, int, Optional[List[bytearray]]]:
    data = path.read_bytes()
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError("not a PNG file")
    pos = 8
    width = height = bit_depth = color_type = interlace = -1
    idat = bytearray()
    while pos + 12 <= len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        ctype = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            if len(chunk) < 13:
                raise ValueError("truncated IHDR")
            width, height, bit_depth, color_type, _comp, _filt, interlace = struct.unpack(">IIBBBBB", chunk[:13])
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break
    if width < 0 or height < 0:
        raise ValueError("missing IHDR")
    if width == 0 or height == 0:
        raise ValueError("zero image dimensions")

    if bit_depth != 8 or color_type != 6 or interlace != 0:
        return width, height, bit_depth, color_type, interlace, None

    try:
        raw = zlib.decompress(bytes(idat))
    except Exception as exc:  # pragma: no cover - fallback path
        raise ValueError(f"failed to decompress IDAT: {exc}") from exc

    stride = width * 4
    if len(raw) < height * (stride + 1):
        raise ValueError("truncated PNG pixel data")
    rows: List[bytearray] = []
    prev = bytearray(stride)
    idx = 0
    for _y in range(height):
        ft = raw[idx]
        idx += 1
        row = bytearray(raw[idx:idx + stride])
        idx += stride
        if ft == 0:
            pass
        elif ft == 1:
            for x in range(4, stride):
                row[x] = (row[x] + row[x - 4]) & 255
        elif ft == 2:
            for x in range(stride):
                row[x] = (row[x] + prev[x]) & 255
        elif ft == 3:
            for x in range(stride):
                a = row[x - 4] if x >= 4 else 0
                row[x] = (row[x] + ((a + prev[x]) >> 1)) & 255
        elif ft == 4:
            for x in range(stride):
                a = row[x - 4] if x >= 4 else 0
                b = prev[x]
                c = prev[x - 4] if x >= 4 else 0
                p = a + b - c
                pa = abs(p - a)
                pb = abs(p - b)
                pc = abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[x] = (row[x] + pr) & 255
        else:
            raise ValueError(f"unsupported PNG filter {ft}")
        rows.append(row)
        prev = row
    return width, height, bit_depth, color_type, interlace, rows


def load_via_pillow(path: Path):
    try:
        from PIL import Image  # type: ignore
    except ImportError as exc:
        raise RuntimeError(
            "Pillow is required to decode this PNG layout. Install it with: "
            "python -m pip install Pillow"
        ) from exc
    with Image.open(path) as im:
        rgba = im.convert("RGBA")
        w, h = rgba.size
        raw = rgba.tobytes()
        rows = [bytearray(raw[y * w * 4:(y + 1) * w * 4]) for y in range(h)]
        return w, h, rows


def strip_variance(rows: List[bytearray], x0: int, x1: int, y0: int, y1: int,
                   along_x: bool) -> int:
    """Max per-row (top/bottom) or per-column (left/right) channel variance
    along the stretch axis. Variation across the border thickness is allowed."""
    if x1 <= x0 or y1 <= y0:
        return 0
    worst = 0
    if along_x:
        # Horizontal edges stretch along X: each row must be uniform across X.
        for y in range(y0, y1):
            row = rows[y]
            mins = [255, 255, 255, 255]
            maxs = [0, 0, 0, 0]
            for x in range(x0, x1):
                o = x * 4
                r, g, b, a = row[o], row[o + 1], row[o + 2], row[o + 3]
                if r < mins[0]: mins[0] = r
                if r > maxs[0]: maxs[0] = r
                if g < mins[1]: mins[1] = g
                if g > maxs[1]: maxs[1] = g
                if b < mins[2]: mins[2] = b
                if b > maxs[2]: maxs[2] = b
                if a < mins[3]: mins[3] = a
                if a > maxs[3]: maxs[3] = a
            worst = max(worst, max(maxs[i] - mins[i] for i in range(4)))
    else:
        # Vertical edges stretch along Y: each column must be uniform across Y.
        for x in range(x0, x1):
            mins = [255, 255, 255, 255]
            maxs = [0, 0, 0, 0]
            for y in range(y0, y1):
                row = rows[y]
                o = x * 4
                r, g, b, a = row[o], row[o + 1], row[o + 2], row[o + 3]
                if r < mins[0]: mins[0] = r
                if r > maxs[0]: maxs[0] = r
                if g < mins[1]: mins[1] = g
                if g > maxs[1]: maxs[1] = g
                if b < mins[2]: mins[2] = b
                if b > maxs[2]: maxs[2] = b
                if a < mins[3]: mins[3] = a
                if a > maxs[3]: maxs[3] = a
            worst = max(worst, max(maxs[i] - mins[i] for i in range(4)))
    return worst


def region_has_alpha(rows: List[bytearray], x0: int, x1: int, y0: int, y1: int) -> bool:
    for y in range(y0, y1):
        row = rows[y]
        for x in range(x0, x1):
            if row[x * 4 + 3] > 0:
                return True
    return False


def collect_entries(obj, path: Tuple[str, ...] = ()) -> List[Entry]:
    entries: List[Entry] = []
    if isinstance(obj, dict):
        if "texturePath" in obj and all(k in obj for k in ("left", "right", "top", "bottom")):
            texture_path = str(obj.get("texturePath", ""))
            name = Path(texture_path).name
            entries.append(Entry(path, texture_path, obj, not name.startswith("ui_")))
        for k, v in obj.items():
            entries.extend(collect_entries(v, path + (k,)))
    elif isinstance(obj, list):
        for i, v in enumerate(obj):
            entries.extend(collect_entries(v, path + (f"[{i}]",)))
    return entries


def state_base(name: str) -> str:
    lower = name.lower()
    for token in ("normal", "hover", "active", "pressed", "disabled", "focused", "selected"):
        if lower.startswith(token):
            return name[len(token):]
    return name


def display_size_for(root: dict, path: Tuple[str, ...]) -> Optional[Tuple[float, float]]:
    if not path:
        return None
    top = path[0]
    if top == "dialogueBox":
        db = root.get("dialogueBox", {})
        if len(path) > 1 and path[1] == "nameBoxImage":
            return db.get("nameBoxWidth"), db.get("nameBoxHeight")
        return db.get("width"), db.get("height")
    if top == "choiceUI":
        c = root.get("choiceUI", {})
        return c.get("width"), c.get("height")
    if top == "dialogueButtons":
        b = root.get("dialogueButtons", {})
        return b.get("buttonWidth"), b.get("buttonHeight")
    if top == "mainMenu" and len(path) > 2:
        groups = root.get("mainMenu", {})
        if isinstance(groups, dict):
            group = groups.get(path[1], {})
            if isinstance(group, dict):
                return group.get("width"), group.get("height")
    return None


def resolve_path(root: Path, raw_path: str) -> Path:
    p = Path(raw_path)
    if p.is_absolute():
        return p
    cwd_candidate = Path.cwd() / p
    if cwd_candidate.exists():
        return cwd_candidate
    return root / p


def validate(args) -> int:
    root_dir = repo_root()
    config_path = Path(args.config) if args.config else root_dir / "assets/config/ui_theme.json"
    if not config_path.is_absolute():
        if (Path.cwd() / config_path).exists():
            config_path = Path.cwd() / config_path
        else:
            config_path = root_dir / config_path
    try:
        root = json.loads(config_path.read_text(encoding="utf-8"))
    except Exception as exc:
        print(f"ERROR cannot read config {config_path}: {exc}")
        return 1

    entries = collect_entries(root)
    if not entries:
        print("No nine-slice entries found.")
        return 0

    errors = 0
    warnings = 0

    for entry in entries:
        data = entry.data
        name = Path(entry.texture_path).name or entry.texture_path
        file_path = resolve_path(root_dir, entry.texture_path)
        legacy = entry.is_legacy
        entry_issues: List[str] = []

        def issue(msg: str, force_error: bool = False) -> None:
            entry_issues.append(msg)

        if not file_path.exists():
            issue("file is missing")
        else:
            try:
                info = parse_png_info(file_path)
                w, h, bit_depth, color_type, interlace, rows = info
                entry.width, entry.height = w, h
                if bit_depth != 8 or color_type != 6 or interlace != 0:
                    issue(f"expected 8-bit RGBA non-interlaced PNG (got depth={bit_depth}, color_type={color_type}, interlace={interlace})")
                if rows is not None:
                    entry.rows = rows
            except ValueError as exc:
                if "PNG" in str(exc) or "format" in str(exc):
                    issue(str(exc))
                else:
                    try:
                        w, h, rows = load_via_pillow(file_path)
                        entry.width, entry.height, entry.rows = w, h, rows
                    except Exception as exc2:
                        issue(str(exc2))

        borders: List[float] = []
        border_ok = True
        for key in ("left", "right", "top", "bottom"):
            v = data.get(key)
            if not isinstance(v, (int, float)) or isinstance(v, bool):
                issue(f"{key} border must be a number")
                border_ok = False
                borders.append(0.0)
            elif v < 0:
                issue(f"{key} border must be >= 0")
                border_ok = False
                borders.append(float(v))
            else:
                borders.append(float(v))
        left, right, top, bottom = borders

        if entry.width > 0 and entry.height > 0 and border_ok:
            if left + right > entry.width:
                issue(f"left + right borders ({left:g} + {right:g}) exceed texture width {entry.width}")
            if top + bottom > entry.height:
                issue(f"top + bottom borders ({top:g} + {bottom:g}) exceed texture height {entry.height}")
            center_w = entry.width - left - right
            center_h = entry.height - top - bottom
            if center_w < MIN_CENTER:
                issue(f"center width {center_w:g}px is below {MIN_CENTER}px minimum")
            if center_h < MIN_CENTER:
                issue(f"center height {center_h:g}px is below {MIN_CENTER}px minimum")

            if entry.rows is not None and center_w >= 0 and center_h >= 0:
                edge_mode = str(data.get("edgeMode", "stretch"))
                l = int(round(left)); r = int(round(right))
                t = int(round(top)); b = int(round(bottom))
                x0, x1 = l, entry.width - r
                y0, y1 = t, entry.height - b
                if x1 >= x0 and y1 >= y0:
                    v_top = strip_variance(entry.rows, x0, x1, 0, t, True) if t > 0 else 0
                    v_bottom = strip_variance(entry.rows, x0, x1, entry.height - b, entry.height, True) if b > 0 else 0
                    v_left = strip_variance(entry.rows, 0, l, y0, y1, False) if l > 0 else 0
                    v_right = strip_variance(entry.rows, entry.width - r, entry.width, y0, y1, False) if r > 0 else 0
                    entry.edge_var = {"top": v_top, "bottom": v_bottom, "left": v_left, "right": v_right}
                    max_var = max(v_top, v_bottom, v_left, v_right)
                    if edge_mode == "stretch":
                        if max_var > UNIFORM_TOLERANCE:
                            issue(f"edge strips are not uniform along the stretch axis (max variance {max_var})")
                    elif max_var > UNIFORM_TOLERANCE:
                        # Tile mode: must at least be seamless; report variance as a warning/issue.
                        issue(f"edgeMode=tile but edge strips are not uniform/seamless (max variance {max_var})")

                    # Corner alpha non-empty
                    corner_checks = [
                        ("top-left", 0, l, 0, t),
                        ("top-right", entry.width - r, entry.width, 0, t),
                        ("bottom-left", 0, l, entry.height - b, entry.height),
                        ("bottom-right", entry.width - r, entry.width, entry.height - b, entry.height),
                    ]
                    for cname, cx0, cx1, cy0, cy1 in corner_checks:
                        if cx1 > cx0 and cy1 > cy0 and not region_has_alpha(entry.rows, cx0, cx1, cy0, cy1):
                            entry.corner_ok = False
                            issue(f"{cname} corner region is completely transparent")

        # State size matching (e.g. normalImage vs hoverImage under same parent)
        parent = entry.json_path[:-1] if entry.json_path else ()
        key_name = entry.json_path[-1] if entry.json_path else ""
        base = state_base(key_name)
        for other in entries:
            if other is entry:
                continue
            o_parent = other.json_path[:-1] if other.json_path else ()
            o_key = other.json_path[-1] if other.json_path else ""
            if o_parent == parent and state_base(o_key) == base:
                if other.width > 0 and entry.width > 0 and (other.width != entry.width or other.height != entry.height):
                    entry.state_mismatch = f"{Path(other.texture_path).name} ({other.width}x{other.height})"
                    issue(f"size {entry.width}x{entry.height} does not match {o_key} {entry.state_mismatch}")
                break

        # Build legacy squash summary.
        if legacy and entry.width > 0 and entry.height > 0 and border_ok:
            disp = display_size_for(root, entry.json_path)
            if disp and disp[0] and disp[1]:
                dw, dh = float(disp[0]), float(disp[1])
                src_cw = entry.width - left - right
                src_ch = entry.height - top - bottom
                dst_cw = dw - left - right
                dst_ch = dh - top - bottom
                factors = []
                if dst_cw > 0 and src_cw > 0:
                    factors.append((src_cw / dst_cw, "horizontally"))
                if dst_ch > 0 and src_ch > 0:
                    factors.append((src_ch / dst_ch, "vertically"))
                if factors:
                    factor, axis = max(factors, key=lambda x: x[0])
                    if factor >= 1.1:
                        entry.squash_text = f"center is squashed ~{round(factor)}x {axis} at the {dw:g}x{dh:g} display size"
                    elif factor <= 0.9:
                        entry.squash_text = f"center is stretched ~{round(1.0 / factor)}x {axis} at the {dw:g}x{dh:g} display size"
                    else:
                        entry.squash_text = f"center maps ~1:1 {axis} at the {dw:g}x{dh:g} display size"

        if not entry_issues:
            if not legacy:
                borders_txt = f"{left:g}/{right:g}/{top:g}/{bottom:g}"
                print(f"OK {name} {entry.width}x{entry.height} borders {borders_txt} center {entry.width - left - right:g}x{entry.height - top - bottom:g}")
            else:
                # Legacy file with no detected violations: still print one summary line.
                parts = [f"{name} {entry.width}x{entry.height} with borders {left:g}/{right:g}/{top:g}/{bottom:g}"]
                if entry.squash_text:
                    parts.append(entry.squash_text)
                print("WARN legacy " + " -> ".join(parts))
                warnings += 1
            continue

        if legacy:
            warnings += 1
            parts = [f"{name} {entry.width}x{entry.height} with borders {left:g}/{right:g}/{top:g}/{bottom:g}"]
            if entry.squash_text:
                parts.append(entry.squash_text)
            if entry.edge_var:
                parts.append("edge max variance " + "/".join(
                    f"{k}={entry.edge_var[k]}" for k in ("top", "bottom", "left", "right")))
            if not entry.corner_ok:
                parts.append("corner alpha empty")
            if entry.state_mismatch:
                parts.append(f"size mismatch with {entry.state_mismatch}")
            # Include any remaining issues not captured above.
            known_prefixes = ("edge strips", "top-left corner", "top-right corner",
                              "bottom-left corner", "bottom-right corner", "size ")
            extra = [m for m in entry_issues if not m.startswith(known_prefixes)]
            if extra:
                parts.append("; ".join(extra))
            print("WARN legacy " + " -> ".join(parts))
        else:
            for msg in entry_issues:
                print(f"ERROR {name}: {msg}")
            errors += len(entry_issues)

    print(f"Summary: {errors} error(s), {warnings} warning(s)")
    if errors > 0:
        return 1
    if args.strict and warnings > 0:
        print("--strict: treating warnings as errors")
        return 1
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate Gality nine-slice UI sprites.")
    parser.add_argument("--config", default=None, help="Path to ui_theme.json (default: assets/config/ui_theme.json)")
    parser.add_argument("--strict", action="store_true", help="Treat legacy-file warnings as errors")
    args = parser.parse_args()
    return validate(args)


if __name__ == "__main__":
    sys.exit(main())
