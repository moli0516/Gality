#!/usr/bin/env python3
"""Procedural placeholder face-part generator (analysis/authoring aid only).

This is a PROCEDURAL Pillow/numpy drawing script. It is NOT a generative or
diffusion model and adds no ML dependencies. It reads landmarks and masks
written by detect_face_parts.py and draws simple placeholder blink and
mouth-open PNG layers for testing layered character parts in the engine.

Usage:
  python devtools/scripts/gen_procedural_face_parts.py BASE.png \
      --parts-json PARTS.json --out-dir DIR [--force] \
      [--mouth-open-ratio 0.5] [--preview-dir DIR]

Outputs (full base canvas size, RGBA, transparent outside the drawn region):
  <base stem>_blink.png
  <base stem>_mouth_open.png

Refuses to overwrite existing outputs unless --force is supplied, and refuses
to run when parts.json has usable_for_parts != true.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path
from typing import Any, Dict, Iterable, List, Sequence, Tuple

TOOL_NAME = "gen_procedural_face_parts"
SUPERSAMPLE = 4
FILL_DILATE_PX = 2
FILL_FEATHER_RADIUS = 1.2
DARK_LUMA_THRESHOLD = 80.0
LASH_LINE_WIDTH = 2.6
LASH_FLICK_WIDTH = 1.8
LIP_LINE_WIDTH = 1.6
DEFAULT_MOUTH_OPEN_RATIO = 0.5
PREVIEW_ZOOM = 3

Point = Tuple[float, float]


class ToolError(RuntimeError):
    """User-facing CLI error."""


def load_rgba(path: Path):
    from PIL import Image

    with Image.open(path) as image:
        return image.convert("RGBA")


def composite_on_white(image):
    from PIL import Image

    rgba = image.convert("RGBA")
    white = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
    return Image.alpha_composite(white, rgba).convert("RGB")


def convex_hull(points: Iterable[Sequence[float]]) -> List[Point]:
    """Monotone-chain convex hull of 2D points (CCW, duplicates removed)."""
    pts = sorted({(float(p[0]), float(p[1])) for p in points})
    if len(pts) <= 2:
        return pts

    def cross(o: Point, a: Point, b: Point) -> float:
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower: List[Point] = []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    upper: List[Point] = []
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    hull = lower[:-1] + upper[:-1]
    return hull if len(hull) >= 3 else pts


def quadratic_bezier(p0: Point, p1: Point, p2: Point, steps: int = 24) -> List[Point]:
    points: List[Point] = []
    for step in range(steps + 1):
        t = step / float(steps)
        one_minus_t = 1.0 - t
        x = (
            one_minus_t * one_minus_t * p0[0]
            + 2.0 * one_minus_t * t * p1[0]
            + t * t * p2[0]
        )
        y = (
            one_minus_t * one_minus_t * p0[1]
            + 2.0 * one_minus_t * t * p1[1]
            + t * t * p2[1]
        )
        points.append((x, y))
    return points


def horizontal_corners(points: Sequence[Point], cluster_fraction: float = 0.12) -> Tuple[Point, Point]:
    """Approximate left/right eye or mouth corners from landmark groups."""
    if not points:
        raise ValueError("Cannot compute corners from no points")
    xs = [float(p[0]) for p in points]
    min_x, max_x = min(xs), max(xs)
    span = max(1.0, max_x - min_x)
    left_group = [p for p in points if float(p[0]) <= min_x + span * cluster_fraction]
    right_group = [p for p in points if float(p[0]) >= max_x - span * cluster_fraction]
    if not left_group:
        left_group = [min(points, key=lambda p: float(p[0]))]
    if not right_group:
        right_group = [max(points, key=lambda p: float(p[0]))]
    left = (
        sum(float(p[0]) for p in left_group) / len(left_group),
        sum(float(p[1]) for p in left_group) / len(left_group),
    )
    right = (
        sum(float(p[0]) for p in right_group) / len(right_group),
        sum(float(p[1]) for p in right_group) / len(right_group),
    )
    return left, right


def blink_geometry(points: Sequence[Point], is_image_left: bool) -> Tuple[List[Point], List[Point]]:
    """Return the closed-eye quadratic arc and lash flick points."""
    left, right = horizontal_corners(points)
    xs = [float(p[0]) for p in points]
    ys = [float(p[1]) for p in points]
    width = max(1.0, max(xs) - min(xs))
    height = max(1.0, max(ys) - min(ys))
    mid_x = (left[0] + right[0]) / 2.0
    mid_y = (left[1] + right[1]) / 2.0
    control_y = min(max(ys), mid_y + 0.18 * height)
    curve = quadratic_bezier(left, (mid_x, control_y), right, steps=24)
    outer = left if is_image_left else right
    direction = -1.0 if is_image_left else 1.0
    flick_end = (
        outer[0] + direction * 0.12 * width,
        outer[1] - 0.10 * height,
    )
    return curve, [outer, flick_end]


def mouth_geometry(
    mouth_points: Sequence[Point],
    mouth_width_px: float,
    mouth_open_ratio: float,
) -> Dict[str, Any]:
    """Build an open-mouth shape following the original mouth-corner curve."""
    if mouth_width_px <= 0:
        raise ValueError("Mouth width must be positive")
    if mouth_open_ratio <= 0:
        raise ValueError("--mouth-open-ratio must be > 0")
    left, right = horizontal_corners(mouth_points)
    mean_x = sum(float(p[0]) for p in mouth_points) / len(mouth_points)
    mean_y = sum(float(p[1]) for p in mouth_points) / len(mouth_points)
    open_height = max(2.0, float(mouth_width_px) * float(mouth_open_ratio))
    corner_y_sum = left[1] + right[1]
    upper_control_y = 2.0 * mean_y - 0.5 * corner_y_sum
    upper_curve = quadratic_bezier(left, (mean_x, upper_control_y), right, steps=28)
    lower_control_y = 2.0 * (mean_y + open_height) - 0.5 * corner_y_sum
    lower_curve = quadratic_bezier(right, (mean_x, lower_control_y), left, steps=28)
    shape = upper_curve + lower_curve[1:-1]
    upper_center_x = upper_curve[len(upper_curve) // 2][0]
    bottom_center_y = mean_y + open_height
    span = max(1.0, right[0] - left[0])
    tongue_width = 0.55 * max(float(mouth_width_px), span)
    tongue_height = max(2.0, 0.32 * open_height)
    tongue_cx = upper_center_x
    tongue_cy = bottom_center_y - 0.30 * open_height
    tongue_bbox = (
        tongue_cx - tongue_width / 2.0,
        tongue_cy - tongue_height / 2.0,
        tongue_cx + tongue_width / 2.0,
        tongue_cy + tongue_height / 2.0,
    )
    return {
        "left_corner": left,
        "right_corner": right,
        "upper_curve": upper_curve,
        "lower_curve": lower_curve,
        "shape": shape,
        "open_height": open_height,
        "tongue_bbox": tongue_bbox,
    }


def _patch_pixels(array, x0: int, y0: int, x1: int, y1: int):
    height, width = array.shape[:2]
    left = max(0, min(width, int(x0)))
    right = max(0, min(width, int(x1)))
    top = max(0, min(height, int(y0)))
    bottom = max(0, min(height, int(y1)))
    if right <= left or bottom <= top:
        return array[0:0, 0:0].reshape(-1, 4)
    return array[top:bottom, left:right].reshape(-1, 4)


def sample_skin_color(
    base_image,
    eye_points: Sequence[Point],
    dark_luma_threshold: float = DARK_LUMA_THRESHOLD,
) -> Tuple[int, int, int]:
    """Sample skin from a patch just below the eye, excluding dark hair pixels."""
    import numpy as np

    array = np.asarray(base_image.convert("RGBA"))
    xs = [float(p[0]) for p in eye_points]
    ys = [float(p[1]) for p in eye_points]
    if not xs or not ys:
        raise ValueError("Cannot sample skin without eye landmarks")
    eye_height = max(4.0, max(ys) - min(ys))
    x0 = int(math.floor(min(xs)))
    x1 = int(math.ceil(max(xs))) + 1
    y_top = int(round(max(ys) + max(2.0, 0.15 * eye_height)))
    y_bottom = int(round(max(ys) + max(14.0, 0.90 * eye_height)))
    patch = _patch_pixels(array, x0, y_top, x1, y_bottom)
    if patch.size == 0:
        patch = _patch_pixels(
            array,
            x0,
            int(math.floor(min(ys))),
            x1,
            int(math.ceil(max(ys))) + 1,
        )
    if patch.size == 0:
        raise ValueError("Could not find pixels to sample skin color")

    opaque = patch[:, 3] >= 128
    rgb = patch[:, :3].astype(np.float32)
    bright = opaque & (rgb.mean(axis=1) >= float(dark_luma_threshold))
    if np.any(bright):
        chosen = rgb[bright]
    elif np.any(opaque):
        chosen = rgb[opaque]
    else:
        chosen = rgb
    median = np.median(chosen, axis=0)
    return tuple(int(round(float(value))) for value in median)


def sample_lash_color(base_image, eye_points: Sequence[Point]) -> Tuple[int, int, int]:
    """Sample the upper-lid/lash color from the top eye landmarks."""
    import numpy as np

    array = np.asarray(base_image.convert("RGBA"))
    upper_points = list(eye_points[:3]) or list(eye_points)
    xs = [float(p[0]) for p in upper_points]
    ys = [float(p[1]) for p in upper_points]
    height = max(1.0, max(ys) - min(ys))
    patch = _patch_pixels(
        array,
        int(math.floor(min(xs))) - 2,
        int(math.floor(min(ys))) - 3,
        int(math.ceil(max(xs))) + 3,
        int(math.ceil(max(ys))) + max(4, int(0.6 * height)) + 2,
    )
    if patch.size == 0:
        raise ValueError("Could not find pixels to sample lash color")
    opaque = patch[:, 3] >= 128
    rgb = patch[opaque, :3].astype(np.float32)
    if rgb.size == 0:
        raise ValueError("Could not find opaque pixels to sample lash color")
    luma = rgb.mean(axis=1)
    dark = rgb[luma <= 140.0]
    if len(dark) > 0:
        chosen = dark
    else:
        order = np.argsort(luma)
        chosen = rgb[order[:max(1, len(order) // 5)]]
    median = np.median(chosen, axis=0)
    return tuple(int(round(float(value))) for value in median)


def _pixels_near_points(array, points: Sequence[Point], radius: float):
    import numpy as np

    height, width = array.shape[:2]
    chunks = []
    for px, py in points:
        x0 = int(math.floor(px - radius))
        x1 = int(math.ceil(px + radius)) + 1
        y0 = int(math.floor(py - radius))
        y1 = int(math.ceil(py + radius)) + 1
        x0 = max(0, x0)
        x1 = min(width, x1)
        y0 = max(0, y0)
        y1 = min(height, y1)
        if x1 <= x0 or y1 <= y0:
            continue
        sub = array[y0:y1, x0:x1]
        if sub.size > 0:
            chunks.append(sub.reshape(-1, 4))
    if not chunks:
        return np.asarray([], dtype=np.uint8).reshape(0, 4)
    return np.concatenate(chunks, axis=0)


def sample_lip_color(base_image, mouth_points: Sequence[Point]) -> Tuple[int, int, int]:
    """Sample lip-line color from pixels near the mouth outline landmarks."""
    import numpy as np

    array = np.asarray(base_image.convert("RGBA"))
    patch = _pixels_near_points(array, mouth_points, radius=3.0)
    if patch.size == 0:
        patch = _pixels_near_points(array, mouth_points, radius=6.0)
    if patch.size == 0:
        raise ValueError("Could not find pixels to sample lip color")
    opaque = patch[:, 3] >= 128
    rgb = patch[opaque, :3].astype(np.float32)
    if rgb.size == 0:
        raise ValueError("Could not find opaque pixels to sample lip color")
    luma = rgb.mean(axis=1)
    order = np.argsort(luma)
    darker_half = rgb[order[:max(1, len(order) // 2)]]
    median = np.median(darker_half, axis=0)
    return tuple(int(round(float(value))) for value in median)


def mouth_interior_color(lip_color: Sequence[int]) -> Tuple[int, int, int]:
    r, g, b = (int(v) for v in lip_color[:3])
    return (
        max(30, min(140, int(round(r * 0.45)))),
        max(10, min(75, int(round(g * 0.30)))),
        max(10, min(75, int(round(b * 0.30)))),
    )


def tongue_color(lip_color: Sequence[int]) -> Tuple[int, int, int]:
    r, g, b = (int(v) for v in lip_color[:3])
    return (
        min(255, int(round(r * 0.65 + 75))),
        min(255, int(round(g * 0.50 + 55))),
        min(255, int(round(b * 0.50 + 55))),
    )


def _scaled_points(points: Sequence[Point], scale: int) -> List[Tuple[float, float]]:
    return [(float(x) * scale, float(y) * scale) for x, y in points]


def _mask_alpha(mask_image) -> Any:
    return mask_image.convert("RGBA").getchannel("A")


def render_single_eye_part(
    base_image,
    eye_points: Sequence[Point],
    is_image_left: bool,
    mask_alpha,
    supersample: int = SUPERSAMPLE,
):
    from PIL import Image, ImageChops, ImageDraw, ImageFilter

    width, height = base_image.size
    scale = int(supersample)
    hi_size = (width * scale, height * scale)
    hull = convex_hull(eye_points)
    if len(hull) < 3:
        raise ValueError("Eye landmark group is degenerate")

    fill_mask_hi = Image.new("L", hi_size, 0)
    ImageDraw.Draw(fill_mask_hi).polygon(_scaled_points(hull, scale), fill=255)
    fill_alpha = fill_mask_hi.resize((width, height), Image.Resampling.LANCZOS)
    if FILL_DILATE_PX > 0:
        fill_alpha = fill_alpha.filter(ImageFilter.MaxFilter(2 * FILL_DILATE_PX + 1))
    fill_alpha = fill_alpha.filter(ImageFilter.GaussianBlur(radius=FILL_FEATHER_RADIUS))
    fill_alpha = ImageChops.multiply(fill_alpha, mask_alpha)
    skin_color = sample_skin_color(base_image, eye_points)
    fill_layer = Image.new("RGBA", (width, height), skin_color + (0,))
    fill_layer.putalpha(fill_alpha)

    curve, flick = blink_geometry(eye_points, is_image_left)
    lash_color = sample_lash_color(base_image, eye_points)
    line_hi = Image.new("RGBA", hi_size, (0, 0, 0, 0))
    line_draw = ImageDraw.Draw(line_hi)
    line_width = max(2, int(round(LASH_LINE_WIDTH * scale)))
    line_draw.line(
        _scaled_points(curve, scale),
        fill=lash_color + (255,),
        width=line_width,
        joint="curve",
    )
    flick_width = max(2, int(round(LASH_FLICK_WIDTH * scale)))
    line_draw.line(
        _scaled_points(flick, scale),
        fill=lash_color + (255,),
        width=flick_width,
        joint="curve",
    )
    line_layer = line_hi.resize((width, height), Image.Resampling.LANCZOS)
    line_layer.putalpha(ImageChops.multiply(line_layer.getchannel("A"), mask_alpha))

    part = Image.alpha_composite(fill_layer, line_layer)
    part.putalpha(ImageChops.multiply(part.getchannel("A"), mask_alpha))
    return part


def render_blink_part(
    base_image,
    left_eye_points: Sequence[Point],
    right_eye_points: Sequence[Point],
    left_mask_alpha,
    right_mask_alpha,
    supersample: int = SUPERSAMPLE,
):
    from PIL import Image

    layer = Image.new("RGBA", base_image.size, (0, 0, 0, 0))
    left_part = render_single_eye_part(
        base_image, left_eye_points, True, left_mask_alpha, supersample
    )
    right_part = render_single_eye_part(
        base_image, right_eye_points, False, right_mask_alpha, supersample
    )
    layer = Image.alpha_composite(layer, left_part)
    layer = Image.alpha_composite(layer, right_part)
    return layer


def render_mouth_open_part(
    base_image,
    mouth_points: Sequence[Point],
    mouth_width_px: float,
    mask_alpha,
    mouth_open_ratio: float = DEFAULT_MOUTH_OPEN_RATIO,
    supersample: int = SUPERSAMPLE,
):
    from PIL import Image, ImageChops, ImageDraw

    width, height = base_image.size
    scale = int(supersample)
    hi_size = (width * scale, height * scale)
    geometry = mouth_geometry(mouth_points, mouth_width_px, mouth_open_ratio)
    lip_color = sample_lip_color(base_image, mouth_points)
    interior = mouth_interior_color(lip_color)
    tongue = tongue_color(lip_color)

    shape_mask_hi = Image.new("L", hi_size, 0)
    ImageDraw.Draw(shape_mask_hi).polygon(_scaled_points(geometry["shape"], scale), fill=255)
    interior_hi = Image.new("RGBA", hi_size, interior + (0,))
    interior_hi.putalpha(shape_mask_hi)

    tongue_mask_hi = Image.new("L", hi_size, 0)
    x0, y0, x1, y1 = geometry["tongue_bbox"]
    ImageDraw.Draw(tongue_mask_hi).ellipse(
        (x0 * scale, y0 * scale, x1 * scale, y1 * scale), fill=255
    )
    tongue_mask_hi = ImageChops.multiply(tongue_mask_hi, shape_mask_hi)
    tongue_hi = Image.new("RGBA", hi_size, tongue + (0,))
    tongue_hi.putalpha(tongue_mask_hi)
    layer_hi = Image.alpha_composite(interior_hi, tongue_hi)

    lip_line_hi = Image.new("RGBA", hi_size, (0, 0, 0, 0))
    lip_width = max(2, int(round(LIP_LINE_WIDTH * scale)))
    ImageDraw.Draw(lip_line_hi).line(
        _scaled_points(geometry["upper_curve"], scale),
        fill=lip_color + (255,),
        width=lip_width,
        joint="curve",
    )
    layer_hi = Image.alpha_composite(layer_hi, lip_line_hi)

    part = layer_hi.resize((width, height), Image.Resampling.LANCZOS)
    part.putalpha(ImageChops.multiply(part.getchannel("A"), mask_alpha))
    return part


def review_regions_from_parts(parts: Dict[str, Any]) -> List[str]:
    regions: List[str] = []
    checks = (
        ("eye_left", parts.get("eyes", {}).get("eye_left")),
        ("eye_right", parts.get("eyes", {}).get("eye_right")),
        ("mouth", parts.get("mouth")),
        ("mouth_open", parts.get("mouth_open")),
    )
    for name, region in checks:
        if isinstance(region, dict) and region.get("quality") == "review":
            regions.append(name)
    return regions


def load_parts_context(parts_json_path: Path) -> Dict[str, Any]:
    if not parts_json_path.is_file():
        raise ToolError(f"parts.json not found: {parts_json_path}")
    try:
        parts = json.loads(parts_json_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise ToolError(f"Invalid parts.json: {exc}") from exc
    if parts.get("usable_for_parts") is not True:
        review = review_regions_from_parts(parts)
        detail = f" Regions marked review: {', '.join(review)}." if review else ""
        raise ToolError(
            "Refusing to generate parts: parts.json usable_for_parts is not true."
            + detail
            + " Run detect_face_parts.py with --strict and inspect preview/overlay."
        )

    raw_landmarks = parts.get("landmarks")
    if not isinstance(raw_landmarks, list) or len(raw_landmarks) != 28:
        raise ToolError("parts.json must contain 28 landmarks")
    ordered = sorted(raw_landmarks, key=lambda item: int(item.get("index", -1)))
    if [int(item.get("index", -1)) for item in ordered] != list(range(28)):
        raise ToolError("parts.json landmark indices must be 0..27")
    landmarks = [(float(item["x"]), float(item["y"])) for item in ordered]

    parts_dir = parts_json_path.parent
    eye_left_file = (
        parts.get("eyes", {}).get("eye_left", {}).get("mask_file", "eye_left_mask.png")
    )
    eye_right_file = (
        parts.get("eyes", {}).get("eye_right", {}).get("mask_file", "eye_right_mask.png")
    )
    mouth_open_file = parts.get("mouth_open", {}).get("mask_file", "mouth_open_mask.png")

    mouth_points = landmarks[24:28]
    mouth_width_px = None
    extension = parts.get("mouth", {}).get("extension")
    if isinstance(extension, dict) and extension.get("mouth_width_px") is not None:
        mouth_width_px = float(extension["mouth_width_px"])
    if mouth_width_px is None or mouth_width_px <= 0:
        xs = [p[0] for p in mouth_points]
        mouth_width_px = max(1.0, max(xs) - min(xs) + 1.0)

    return {
        "parts": parts,
        "landmarks": landmarks,
        "mouth_width_px": mouth_width_px,
        "mask_paths": {
            "eye_left": parts_dir / str(eye_left_file),
            "eye_right": parts_dir / str(eye_right_file),
            "mouth_open": parts_dir / str(mouth_open_file),
        },
    }


def load_mask_alpha(path: Path, expected_size: Tuple[int, int]):
    if not path.is_file():
        raise ToolError(f"Mask file not found: {path}")
    mask_image = load_rgba(path)
    if mask_image.size != expected_size:
        raise ToolError(
            f"Mask {path} size {mask_image.size} does not match base canvas {expected_size}"
        )
    return _mask_alpha(mask_image)


def target_output_paths(out_dir: Path, base_path: Path) -> Tuple[Path, Path]:
    stem = base_path.stem
    return out_dir / f"{stem}_blink.png", out_dir / f"{stem}_mouth_open.png"


def check_overwrite_allowed(paths: Sequence[Path], force: bool) -> None:
    existing = [str(path) for path in paths if path.exists()]
    if existing and not force:
        raise ToolError(
            "Refusing to overwrite existing output(s): "
            + ", ".join(existing)
            + ". Use --force to overwrite."
        )


def face_crop_box(
    landmarks: Sequence[Point],
    image_size: Tuple[int, int],
    margin_ratio: float = 0.18,
) -> Tuple[int, int, int, int]:
    width, height = image_size
    xs = [float(p[0]) for p in landmarks]
    ys = [float(p[1]) for p in landmarks]
    min_x, max_x = min(xs), max(xs)
    min_y, max_y = min(ys), max(ys)
    box_w = max(1.0, max_x - min_x)
    box_h = max(1.0, max_y - min_y)
    margin = max(12.0, max(box_w, box_h) * margin_ratio)
    left = max(0, int(math.floor(min_x - margin)))
    top = max(0, int(math.floor(min_y - margin)))
    right = min(width, int(math.ceil(max_x + margin)) + 1)
    bottom = min(height, int(math.ceil(max_y + margin)) + 1)
    if right <= left or bottom <= top:
        raise ToolError("Invalid face crop box for preview")
    return left, top, right, bottom


def write_preview_outputs(
    base_image,
    landmarks: Sequence[Point],
    blink_part,
    mouth_part,
    preview_dir: Path,
) -> None:
    from PIL import Image, ImageDraw, ImageFont

    preview_dir.mkdir(parents=True, exist_ok=True)
    width, height = base_image.size
    base_rgb = composite_on_white(base_image)
    base_rgba = base_rgb.convert("RGBA")
    blink_full = Image.alpha_composite(base_rgba, blink_part).convert("RGB")
    mouth_full = Image.alpha_composite(base_rgba, mouth_part).convert("RGB")

    box = face_crop_box(landmarks, (width, height))
    zoom = PREVIEW_ZOOM

    def crop_zoom(image):
        crop = image.crop(box)
        return crop.resize((crop.width * zoom, crop.height * zoom), Image.Resampling.LANCZOS)

    base_crop = crop_zoom(base_rgb)
    blink_crop = crop_zoom(blink_full)
    mouth_crop = crop_zoom(mouth_full)

    base_crop.save(preview_dir / "base_crop.png")
    blink_full.save(preview_dir / "blink_composite.png")
    mouth_full.save(preview_dir / "mouth_composite.png")

    try:
        font = ImageFont.load_default(size=24)
    except TypeError:
        font = ImageFont.load_default()
    label_height = 42
    gap = 10
    tile_w, tile_h = base_crop.size
    compare = Image.new(
        "RGB",
        (tile_w * 3 + gap * 2, tile_h + label_height),
        (24, 24, 24),
    )
    draw = ImageDraw.Draw(compare)
    tiles = (("base", base_crop), ("blink", blink_crop), ("mouth open", mouth_crop))
    for index, (label, tile) in enumerate(tiles):
        x = index * (tile_w + gap)
        draw.text((x + 10, 8), label, fill=(255, 255, 255), font=font)
        compare.paste(tile, (x, label_height))
    compare.save(preview_dir / "compare.png")


def run(args: argparse.Namespace) -> int:
    base_path = Path(args.input)
    parts_json_path = Path(args.parts_json)
    out_dir = Path(args.out_dir)
    if not base_path.is_file():
        raise ToolError(f"Base image not found: {base_path}")
    if args.mouth_open_ratio <= 0:
        raise ToolError("--mouth-open-ratio must be > 0")

    context = load_parts_context(parts_json_path)
    blink_path, mouth_path = target_output_paths(out_dir, base_path)
    check_overwrite_allowed((blink_path, mouth_path), bool(args.force))

    base_image = load_rgba(base_path)
    landmarks = context["landmarks"]
    left_mask_alpha = load_mask_alpha(
        context["mask_paths"]["eye_left"], base_image.size
    )
    right_mask_alpha = load_mask_alpha(
        context["mask_paths"]["eye_right"], base_image.size
    )
    mouth_mask_alpha = load_mask_alpha(
        context["mask_paths"]["mouth_open"], base_image.size
    )

    blink_part = render_blink_part(
        base_image,
        landmarks[11:17],
        landmarks[17:23],
        left_mask_alpha,
        right_mask_alpha,
    )
    mouth_part = render_mouth_open_part(
        base_image,
        landmarks[24:28],
        context["mouth_width_px"],
        mouth_mask_alpha,
        mouth_open_ratio=float(args.mouth_open_ratio),
    )

    out_dir.mkdir(parents=True, exist_ok=True)
    blink_part.save(blink_path)
    mouth_part.save(mouth_path)

    if args.preview_dir:
        write_preview_outputs(
            base_image,
            landmarks,
            blink_part,
            mouth_part,
            Path(args.preview_dir),
        )

    print(
        f"[{TOOL_NAME}] wrote {blink_path} and {mouth_path} "
        f"({base_image.size[0]}x{base_image.size[1]})"
    )
    return 0


def parse_args(argv: Sequence[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Procedural placeholder face-part generator (Pillow/numpy only; "
            "not a generative model). Reads detect_face_parts.py output and "
            "writes simple blink and mouth-open PNG part layers."
        )
    )
    parser.add_argument("input", help="Base character image (PNG)")
    parser.add_argument("--parts-json", required=True, help="parts.json from detect_face_parts.py")
    parser.add_argument("--out-dir", required=True, help="Directory for generated part PNGs")
    parser.add_argument(
        "--force",
        action="store_true",
        help="Allow overwriting existing output part PNGs",
    )
    parser.add_argument(
        "--mouth-open-ratio",
        type=float,
        default=DEFAULT_MOUTH_OPEN_RATIO,
        help=f"Mouth open height as a fraction of mouth width (default: {DEFAULT_MOUTH_OPEN_RATIO})",
    )
    parser.add_argument(
        "--preview-dir",
        default=None,
        help="Optional directory for base_crop/blink_composite/mouth_composite/compare previews",
    )
    return parser.parse_args(argv)


def main(argv: Sequence[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        return run(args)
    except (ToolError, ValueError) as exc:
        print(f"[{TOOL_NAME}] {exc}", file=sys.stderr)
        return 2
    except ImportError as exc:
        print(
            f"[{TOOL_NAME}] Missing dependency: {exc}\n"
            "This procedural tool uses Pillow and numpy only; install them "
            "in the chosen Python environment.",
            file=sys.stderr,
        )
        return 2


if __name__ == "__main__":
    sys.exit(main())
