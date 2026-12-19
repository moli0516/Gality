#!/usr/bin/env python3
"""Procedural placeholder face-part generator (analysis/authoring aid only).

This is a PROCEDURAL Pillow/numpy drawing script. It is NOT a generative or
diffusion model and adds no ML dependencies. It reads landmarks and masks
written by detect_face_parts.py and draws simple placeholder blink and
mouth-open PNG layers for testing layered character parts in the engine.

Usage:
  python devtools/scripts/gen_procedural_face_parts.py BASE.png \
      --parts-json PARTS.json --out-dir DIR [--force] \
      [--blink-method curve|curve2|squash] [--squash-ratio 0.18] \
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
FILL_FEATHER_RADIUS = 2.0
DARK_LUMA_THRESHOLD = 80.0
LASH_LINE_WIDTH = 2.6
LASH_FLICK_WIDTH = 1.8
LIP_LINE_WIDTH = 1.6
DEFAULT_MOUTH_OPEN_RATIO = 0.5
DEFAULT_BLINK_METHOD = "curve2"
DEFAULT_SQUASH_RATIO = 0.18
CURVE2_DROP_RATIO = 0.35
CURVE2_THICKNESS_SCALE = 0.6
DARK_RELATIVE_TO_SKIN = 0.68
FILL_REGION_SAFETY_DILATE_PX = 1
LASH_THICKNESS_FALLBACK_PX = 4.0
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


def upper_lid_curve(points: Sequence[Point]) -> List[Point]:
    """Quadratic curve through the three upper eye landmarks (left to right)."""
    top = sorted((float(p[0]), float(p[1])) for p in list(points)[:3])
    if len(top) < 3:
        return top
    p0, mid, p2 = top[0], top[1], top[-1]
    control = (
        2.0 * mid[0] - 0.5 * (p0[0] + p2[0]),
        2.0 * mid[1] - 0.5 * (p0[1] + p2[1]),
    )
    return quadratic_bezier(p0, control, p2, steps=64)


def curve_y_at_x(curve: Sequence[Point], x: float) -> float:
    ordered = sorted(curve, key=lambda p: p[0])
    if not ordered:
        raise ValueError("Cannot evaluate an empty curve")
    if x <= ordered[0][0]:
        return float(ordered[0][1])
    if x >= ordered[-1][0]:
        return float(ordered[-1][1])
    for index in range(len(ordered) - 1):
        x0, y0 = ordered[index]
        x1, y1 = ordered[index + 1]
        if x0 <= x <= x1:
            if abs(x1 - x0) < 1e-6:
                return (y0 + y1) / 2.0
            t = (x - x0) / (x1 - x0)
            return y0 + t * (y1 - y0)
    return float(ordered[-1][1])


def curve2_line_geometry(
    points: Sequence[Point],
    is_image_left: bool,
    drop_px: float,
    curvature_px: float,
    shared_eye_height: float | None = None,
) -> Tuple[List[Point], List[Point]]:
    """Lowered shared-curvature closed-eye curve and outer-corner lash flick."""
    if drop_px < 0:
        raise ValueError("drop_px must be >= 0")
    upper = upper_lid_curve(points)
    left, right = upper[0], upper[-1]
    left_lowered = (left[0], left[1] + float(drop_px))
    right_lowered = (right[0], right[1] + float(drop_px))
    chord_mid_y = (left_lowered[1] + right_lowered[1]) / 2.0
    control_y = chord_mid_y + 2.0 * float(curvature_px)
    mid_x = (left_lowered[0] + right_lowered[0]) / 2.0
    curve = quadratic_bezier(
        left_lowered, (mid_x, control_y), right_lowered, steps=64
    )
    xs = [float(p[0]) for p in points]
    ys = [float(p[1]) for p in points]
    eye_width = max(1.0, max(xs) - min(xs))
    height = (
        max(1.0, float(shared_eye_height))
        if shared_eye_height is not None
        else max(1.0, max(ys) - min(ys))
    )
    outer = curve[0] if is_image_left else curve[-1]
    direction = -1.0 if is_image_left else 1.0
    flick_end = (
        outer[0] + direction * 0.12 * eye_width,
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


def _alpha_to_pil(mask_alpha):
    import numpy as np
    from PIL import Image

    if hasattr(mask_alpha, "convert"):
        return mask_alpha.convert("L")
    array = np.asarray(mask_alpha)
    if array.ndim == 3:
        array = array[:, :, 3] if array.shape[2] == 4 else array[:, :, 0]
    if array.dtype != np.uint8:
        array = np.clip(array.astype(np.float32), 0, 255).astype(np.uint8)
    return Image.fromarray(array, mode="L")


def _mask_to_bool(mask_alpha):
    import numpy as np

    if hasattr(mask_alpha, "convert"):
        return np.asarray(mask_alpha.convert("L")) > 0
    array = np.asarray(mask_alpha)
    if array.ndim == 3:
        array = array[:, :, 3] if array.shape[2] == 4 else array[:, :, 0]
    return array > 0


def _binary_dilate(mask, radius: int = 1):
    import numpy as np

    radius = int(radius)
    if radius <= 0:
        return mask.copy()
    out = mask.copy()
    height, width = mask.shape
    for dy in range(-radius, radius + 1):
        for dx in range(-radius, radius + 1):
            if dx == 0 and dy == 0:
                continue
            y_dst0 = max(0, dy)
            y_dst1 = height + min(0, dy)
            x_dst0 = max(0, dx)
            x_dst1 = width + min(0, dx)
            if y_dst1 <= y_dst0 or x_dst1 <= x_dst0:
                continue
            out[y_dst0:y_dst1, x_dst0:x_dst1] |= mask[
                y_dst0 - dy:y_dst1 - dy, x_dst0 - dx:x_dst1 - dx
            ]
    return out


def _connected_components(mask):
    import numpy as np

    height, width = mask.shape
    labels = np.zeros((height, width), dtype=np.int32)
    count = 0
    ys, xs = np.where(mask)
    for y0, x0 in zip(ys, xs):
        y0 = int(y0)
        x0 = int(x0)
        if labels[y0, x0] or not mask[y0, x0]:
            continue
        count += 1
        labels[y0, x0] = count
        stack = [(y0, x0)]
        while stack:
            y, x = stack.pop()
            for ny in range(max(0, y - 1), min(height, y + 2)):
                for nx in range(max(0, x - 1), min(width, x + 2)):
                    if mask[ny, nx] and not labels[ny, nx]:
                        labels[ny, nx] = count
                        stack.append((ny, nx))
    return labels, count


def compute_eye_fill_region(
    base_image,
    eye_points: Sequence[Point],
    mask_alpha,
    dark_relative_ratio: float = DARK_RELATIVE_TO_SKIN,
):
    """Measure the whole eye fill: eye hull plus connected dark lash/outline pixels."""
    import numpy as np
    from PIL import Image, ImageDraw

    array = np.asarray(base_image.convert("RGBA"))
    height, width = array.shape[:2]
    mask_bool = _mask_to_bool(mask_alpha)
    if mask_bool.shape != (height, width):
        raise ValueError("Eye mask size does not match base image")
    skin_color = sample_skin_color(base_image, eye_points)
    skin_luma = sum(skin_color) / 3.0
    luma = array[:, :, :3].astype(np.float32).mean(axis=2)
    dark = (luma < skin_luma * float(dark_relative_ratio)) & mask_bool

    hull = convex_hull(eye_points)
    if len(hull) < 3:
        raise ValueError("Eye landmark group is degenerate")
    hull_image = Image.new("L", (width, height), 0)
    ImageDraw.Draw(hull_image).polygon(
        [(float(x), float(y)) for x, y in hull], fill=255
    )
    hull_bool = np.asarray(hull_image) > 0
    labels, count = _connected_components(dark)
    hull_near = _binary_dilate(hull_bool, 2)
    kept_dark = np.zeros_like(dark)
    for label in range(1, count + 1):
        component = labels == label
        if np.any(component & hull_near):
            kept_dark |= component

    fill = hull_bool | kept_dark
    if FILL_REGION_SAFETY_DILATE_PX > 0:
        fill = _binary_dilate(fill, FILL_REGION_SAFETY_DILATE_PX)
    return fill & mask_bool


def measure_lash_band_thickness(
    base_image,
    eye_points: Sequence[Point],
    mask_alpha,
    fill_region=None,
    dark_relative_ratio: float = DARK_RELATIVE_TO_SKIN,
) -> float:
    """Median upper-lash thickness across the eye width, above the lid curve."""
    import numpy as np

    if fill_region is None:
        fill_region = compute_eye_fill_region(
            base_image, eye_points, mask_alpha, dark_relative_ratio
        )
    array = np.asarray(base_image.convert("RGBA"))
    mask_bool = _mask_to_bool(mask_alpha)
    luma = array[:, :, :3].astype(np.float32).mean(axis=2)
    skin_color = sample_skin_color(base_image, eye_points)
    skin_luma = sum(skin_color) / 3.0
    dark = (luma < skin_luma * float(dark_relative_ratio)) & mask_bool & fill_region

    xs = np.where(fill_region.any(axis=0))[0]
    if len(xs) == 0:
        return LASH_THICKNESS_FALLBACK_PX
    min_x, max_x = int(xs.min()), int(xs.max())
    width = max_x - min_x
    inset = max(2, int(round(0.10 * width)))
    start = min_x + inset
    end = max_x - inset
    if end < start:
        start, end = min_x, max_x
    curve = upper_lid_curve(eye_points)
    samples: List[int] = []
    for x in range(start, end + 1):
        ys = np.where(fill_region[:, x])[0]
        if len(ys) == 0:
            continue
        top = int(ys.min())
        bottom = int(math.floor(curve_y_at_x(curve, float(x)))) + 1
        if bottom < top:
            continue
        thickness = int(dark[top:bottom + 1, x].sum())
        if thickness > 0:
            samples.append(thickness)
    if not samples:
        return LASH_THICKNESS_FALLBACK_PX
    return float(np.median(samples))


def eye_height_px(points: Sequence[Point]) -> float:
    ys = [float(p[1]) for p in points]
    return max(1.0, max(ys) - min(ys))


def upper_lid_curvature_px(points: Sequence[Point]) -> float:
    curve = upper_lid_curve(points)
    midpoint = curve[len(curve) // 2]
    chord_mid_y = (curve[0][1] + curve[-1][1]) / 2.0
    return float(midpoint[1] - chord_mid_y)


def curve2_parameters(
    base_image,
    left_eye_points: Sequence[Point],
    right_eye_points: Sequence[Point],
    left_mask_alpha,
    right_mask_alpha,
    drop_ratio: float = CURVE2_DROP_RATIO,
    thickness_scale: float = CURVE2_THICKNESS_SCALE,
) -> Dict[str, Any]:
    import numpy as np

    if drop_ratio < 0:
        raise ValueError("drop_ratio must be >= 0")
    if thickness_scale < 0:
        raise ValueError("--curve2-thickness-scale must be >= 0")
    left_fill = compute_eye_fill_region(base_image, left_eye_points, left_mask_alpha)
    right_fill = compute_eye_fill_region(base_image, right_eye_points, right_mask_alpha)
    left_thickness = measure_lash_band_thickness(
        base_image, left_eye_points, left_mask_alpha, left_fill
    )
    right_thickness = measure_lash_band_thickness(
        base_image, right_eye_points, right_mask_alpha, right_fill
    )
    measured_thickness = float(np.median([left_thickness, right_thickness]))
    thickness_px = max(1.5, measured_thickness * float(thickness_scale))

    left_height = eye_height_px(left_eye_points)
    right_height = eye_height_px(right_eye_points)
    shared_height = (left_height + right_height) / 2.0
    drop_px = shared_height * float(drop_ratio)

    left_curvature = upper_lid_curvature_px(left_eye_points)
    right_curvature = upper_lid_curvature_px(right_eye_points)
    shared_curvature = (left_curvature + right_curvature) / 2.0

    left_curve, left_flick = curve2_line_geometry(
        left_eye_points, True, drop_px, shared_curvature, shared_height
    )
    right_curve, right_flick = curve2_line_geometry(
        right_eye_points, False, drop_px, shared_curvature, shared_height
    )
    return {
        "drop_ratio": float(drop_ratio),
        "thickness_scale": float(thickness_scale),
        "measured_thickness_px": measured_thickness,
        "thickness_px": thickness_px,
        "eye_thickness_px": {
            "eye_left": left_thickness,
            "eye_right": right_thickness,
        },
        "baseline_eye_height_px": shared_height,
        "eye_height_px": {
            "eye_left": left_height,
            "eye_right": right_height,
        },
        "drop_px": drop_px,
        "arc_curvature_px": shared_curvature,
        "eye_curvature_px": {
            "eye_left": left_curvature,
            "eye_right": right_curvature,
        },
        "per_eye_thickness_px": {
            "eye_left": thickness_px,
            "eye_right": thickness_px,
        },
        "per_eye_drop_ratio": {
            "eye_left": float(drop_ratio),
            "eye_right": float(drop_ratio),
        },
        "per_eye_drop_px": {
            "eye_left": drop_px,
            "eye_right": drop_px,
        },
        "per_eye_arc_curvature_px": {
            "eye_left": shared_curvature,
            "eye_right": shared_curvature,
        },
        "lines": {
            "eye_left": {"curve": left_curve, "flick": left_flick},
            "eye_right": {"curve": right_curve, "flick": right_flick},
        },
        "fill_regions": {
            "eye_left": left_fill,
            "eye_right": right_fill,
        },
    }


def lash_like_mask(rgb, lash_color: Sequence[int]):
    """Keep dark low-saturation lash/outline pixels relative to lash color."""
    import numpy as np

    array = np.asarray(rgb).astype(np.float32)
    if array.ndim == 1:
        array = array.reshape(1, 1, 3)
    r = array[..., 0]
    g = array[..., 1]
    b = array[..., 2]
    luma = (r + g + b) / 3.0
    max_channel = np.maximum(np.maximum(r, g), b)
    min_channel = np.minimum(np.minimum(r, g), b)
    saturation = (max_channel - min_channel) / np.maximum(max_channel, 1.0)
    lash = [float(max(0, min(255, int(v)))) for v in lash_color[:3]]
    lash_luma = sum(lash) / 3.0
    lash_max = max(lash)
    lash_sat = (lash_max - min(lash)) / max(1.0, lash_max)
    dark_limit = max(75.0, lash_luma * 1.55 + 5.0)
    value_limit = min(255.0, lash_max * 1.65 + 8.0)
    sat_limit = min(1.0, lash_sat + 0.04)
    dark = (luma <= dark_limit) & (max_channel <= value_limit)
    low_saturation = saturation <= sat_limit
    very_dark = luma <= max(18.0, lash_luma * 0.65)
    return (dark & low_saturation) | very_dark


def _bilinear_rgb(rgb_array, xs, ys):
    import numpy as np

    height, width = rgb_array.shape[:2]
    x0 = np.floor(xs).astype(np.int32)
    y0 = np.floor(ys).astype(np.int32)
    x0c = np.clip(x0, 0, width - 1)
    y0c = np.clip(y0, 0, height - 1)
    x1c = np.clip(x0 + 1, 0, width - 1)
    y1c = np.clip(y0 + 1, 0, height - 1)
    wx = (xs - x0)[..., None]
    wy = (ys - y0)[..., None]
    c00 = rgb_array[y0c, x0c].astype(np.float32)
    c10 = rgb_array[y0c, x1c].astype(np.float32)
    c01 = rgb_array[y1c, x0c].astype(np.float32)
    c11 = rgb_array[y1c, x1c].astype(np.float32)
    out = (
        c00 * (1.0 - wx) * (1.0 - wy)
        + c10 * wx * (1.0 - wy)
        + c01 * (1.0 - wx) * wy
        + c11 * wx * wy
    )
    return np.clip(np.rint(out), 0, 255).astype(np.uint8)


def _build_skin_fill_layer(
    base_image,
    fill_region,
    mask_alpha,
    skin_color: Sequence[int],
):
    import numpy as np
    from PIL import Image, ImageChops, ImageFilter

    fill_alpha = Image.fromarray((fill_region.astype(np.uint8) * 255), mode="L")
    fill_alpha = fill_alpha.filter(ImageFilter.GaussianBlur(radius=FILL_FEATHER_RADIUS))
    fill_alpha = ImageChops.multiply(fill_alpha, _alpha_to_pil(mask_alpha))
    fill_layer = Image.new(
        "RGBA", base_image.size, tuple(int(v) for v in skin_color[:3]) + (0,)
    )
    fill_layer.putalpha(fill_alpha)
    return fill_layer


def _draw_eye_lines_layer(
    base_image,
    mask_alpha,
    lines: Sequence[Sequence[Point]],
    lash_color: Sequence[int],
    main_width_px: float,
    flick_width_px: float,
    supersample: int = SUPERSAMPLE,
):
    import numpy as np
    from PIL import Image, ImageChops, ImageDraw

    alpha_pil = _alpha_to_pil(mask_alpha)
    mask_bool = _mask_to_bool(alpha_pil)
    ys, xs = np.where(mask_bool)
    if len(xs) == 0:
        raise ValueError("Eye mask is empty")
    width, height = base_image.size
    x0 = max(0, int(xs.min()) - 1)
    x1 = min(width, int(xs.max()) + 2)
    y0 = max(0, int(ys.min()) - 1)
    y1 = min(height, int(ys.max()) + 2)
    box_w, box_h = x1 - x0, y1 - y0
    scale = int(supersample)
    hi = Image.new("RGBA", (box_w * scale, box_h * scale), (0, 0, 0, 0))
    draw = ImageDraw.Draw(hi)
    color = tuple(int(v) for v in lash_color[:3]) + (255,)

    def scaled(points):
        return [((float(x) - x0) * scale, (float(y) - y0) * scale) for x, y in points]

    if lines:
        draw.line(
            scaled(lines[0]),
            fill=color,
            width=max(2, int(round(main_width_px * scale))),
            joint="curve",
        )
    if len(lines) > 1:
        draw.line(
            scaled(lines[1]),
            fill=color,
            width=max(2, int(round(flick_width_px * scale))),
            joint="curve",
        )
    local = hi.resize((box_w, box_h), Image.Resampling.LANCZOS)
    full_array = np.zeros((height, width, 4), dtype=np.uint8)
    full_array[y0:y1, x0:x1] = np.asarray(local)
    layer = Image.fromarray(full_array, mode="RGBA")
    layer.putalpha(ImageChops.multiply(layer.getchannel("A"), alpha_pil))
    return layer


def render_single_eye_part_curve2(
    base_image,
    eye_points: Sequence[Point],
    mask_alpha,
    fill_region,
    line_thickness_px: float,
    line_geometry: Dict[str, Any],
    supersample: int = SUPERSAMPLE,
):
    from PIL import Image, ImageChops

    skin_color = sample_skin_color(base_image, eye_points)
    fill_layer = _build_skin_fill_layer(
        base_image, fill_region, mask_alpha, skin_color
    )
    lash_color = sample_lash_color(base_image, eye_points)
    flick_width = max(1.5, float(line_thickness_px) * 0.55)
    line_layer = _draw_eye_lines_layer(
        base_image,
        mask_alpha,
        [line_geometry["curve"], line_geometry["flick"]],
        lash_color,
        float(line_thickness_px),
        flick_width,
        supersample,
    )
    part = Image.alpha_composite(fill_layer, line_layer)
    part.putalpha(
        ImageChops.multiply(part.getchannel("A"), _alpha_to_pil(mask_alpha))
    )
    return part


def _render_squashed_lash_layer(
    base_image,
    fill_region,
    mask_alpha,
    squash_ratio: float,
    lash_color: Sequence[int],
    supersample: int = SUPERSAMPLE,
):
    import numpy as np
    from PIL import Image, ImageChops

    if not (0.0 < float(squash_ratio) <= 1.0):
        raise ValueError("--squash-ratio must be > 0 and <= 1")
    base_rgb = np.asarray(base_image.convert("RGB"))
    height, width = base_rgb.shape[:2]
    alpha_pil = _alpha_to_pil(mask_alpha)
    ys, xs = np.where(fill_region)
    if len(xs) == 0:
        raise ValueError("Eye fill region is empty")

    x0 = max(0, int(xs.min()) - 1)
    x1 = min(width, int(xs.max()) + 2)
    y0 = max(0, int(ys.min()) - 1)
    y1 = min(height, int(ys.max()) + 2)
    valid_x: List[float] = []
    top_values: List[float] = []
    bottom_values: List[float] = []
    for x in range(x0, x1):
        column = np.where(fill_region[:, x])[0]
        if len(column):
            valid_x.append(float(x))
            top_values.append(float(column.min()))
            bottom_values.append(float(column.max()))
    if not valid_x:
        raise ValueError("Eye fill region has no columns")
    valid_x_array = np.asarray(valid_x, dtype=np.float32)
    top_array = np.asarray(top_values, dtype=np.float32)
    bottom_array = np.asarray(bottom_values, dtype=np.float32)

    scale = int(supersample)
    box_w, box_h = x1 - x0, y1 - y0
    hi_w, hi_h = box_w * scale, box_h * scale
    hx = np.arange(hi_w, dtype=np.float32)
    hy = np.arange(hi_h, dtype=np.float32)
    fx = x0 + (hx + 0.5) / scale - 0.5
    fy = y0 + (hy + 0.5) / scale - 0.5
    top_fx = np.interp(fx, valid_x_array, top_array).astype(np.float32)
    bottom_fx = np.interp(fx, valid_x_array, bottom_array).astype(np.float32)
    dest_top = top_fx[None, :]
    dest_bottom = (
        top_fx + (bottom_fx - top_fx) * float(squash_ratio)
    )[None, :]
    fy_grid = fy[:, None]
    active = (fy_grid >= dest_top) & (fy_grid <= dest_bottom + 1e-4)
    sy = dest_top + (fy_grid - dest_top) / float(squash_ratio)
    sx = np.broadcast_to(fx[None, :], sy.shape)
    sxi = np.rint(sx).astype(np.int32)
    syi = np.rint(sy).astype(np.int32)
    valid = (
        active
        & (sy >= 0)
        & (sy <= height - 1)
        & (sxi >= 0)
        & (sxi < width)
        & (syi >= 0)
        & (syi < height)
    )
    sxi_clipped = np.clip(sxi, 0, width - 1)
    syi_clipped = np.clip(syi, 0, height - 1)
    valid &= fill_region[syi_clipped, sxi_clipped]
    rgb = _bilinear_rgb(
        base_rgb,
        np.where(valid, sx, 0.0),
        np.where(valid, sy, 0.0),
    )
    keep = valid & lash_like_mask(rgb, lash_color)

    hi_array = np.zeros((hi_h, hi_w, 4), dtype=np.uint8)
    hi_array[..., :3] = np.where(keep[..., None], rgb, 0)
    hi_array[..., 3] = np.where(keep, 255, 0)
    layer_hi = Image.fromarray(hi_array, mode="RGBA")
    local = layer_hi.resize((box_w, box_h), Image.Resampling.LANCZOS)
    full_array = np.zeros((height, width, 4), dtype=np.uint8)
    full_array[y0:y1, x0:x1] = np.asarray(local)
    layer = Image.fromarray(full_array, mode="RGBA")
    layer.putalpha(ImageChops.multiply(layer.getchannel("A"), alpha_pil))
    return layer


def render_single_eye_part_squash(
    base_image,
    eye_points: Sequence[Point],
    mask_alpha,
    fill_region,
    squash_ratio: float,
    lash_color: Sequence[int],
    supersample: int = SUPERSAMPLE,
):
    from PIL import Image, ImageChops

    skin_color = sample_skin_color(base_image, eye_points)
    fill_layer = _build_skin_fill_layer(
        base_image, fill_region, mask_alpha, skin_color
    )
    lash_layer = _render_squashed_lash_layer(
        base_image, fill_region, mask_alpha, squash_ratio, lash_color, supersample
    )
    part = Image.alpha_composite(fill_layer, lash_layer)
    part.putalpha(
        ImageChops.multiply(part.getchannel("A"), _alpha_to_pil(mask_alpha))
    )
    return part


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
    blink_method: str = DEFAULT_BLINK_METHOD,
    squash_ratio: float = DEFAULT_SQUASH_RATIO,
    thickness_scale: float = CURVE2_THICKNESS_SCALE,
    supersample: int = SUPERSAMPLE,
):
    from PIL import Image

    layer = Image.new("RGBA", base_image.size, (0, 0, 0, 0))
    if blink_method == "curve":
        left_part = render_single_eye_part(
            base_image, left_eye_points, True, left_mask_alpha, supersample
        )
        right_part = render_single_eye_part(
            base_image, right_eye_points, False, right_mask_alpha, supersample
        )
    elif blink_method == "curve2":
        params = curve2_parameters(
            base_image,
            left_eye_points,
            right_eye_points,
            left_mask_alpha,
            right_mask_alpha,
            thickness_scale=thickness_scale,
        )
        left_part = render_single_eye_part_curve2(
            base_image,
            left_eye_points,
            left_mask_alpha,
            params["fill_regions"]["eye_left"],
            params["thickness_px"],
            params["lines"]["eye_left"],
            supersample,
        )
        right_part = render_single_eye_part_curve2(
            base_image,
            right_eye_points,
            right_mask_alpha,
            params["fill_regions"]["eye_right"],
            params["thickness_px"],
            params["lines"]["eye_right"],
            supersample,
        )
    elif blink_method == "squash":
        if not (0.0 < float(squash_ratio) <= 1.0):
            raise ValueError("--squash-ratio must be > 0 and <= 1")
        left_fill = compute_eye_fill_region(
            base_image, left_eye_points, left_mask_alpha
        )
        right_fill = compute_eye_fill_region(
            base_image, right_eye_points, right_mask_alpha
        )
        left_lash = sample_lash_color(base_image, left_eye_points)
        right_lash = sample_lash_color(base_image, right_eye_points)
        shared_lash = tuple(
            int(round((left_lash[i] + right_lash[i]) / 2.0)) for i in range(3)
        )
        left_part = render_single_eye_part_squash(
            base_image,
            left_eye_points,
            left_mask_alpha,
            left_fill,
            squash_ratio,
            shared_lash,
            supersample,
        )
        right_part = render_single_eye_part_squash(
            base_image,
            right_eye_points,
            right_mask_alpha,
            right_fill,
            squash_ratio,
            shared_lash,
            supersample,
        )
    else:
        raise ValueError(f"Unsupported blink method: {blink_method}")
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
    if not (0.0 < float(args.squash_ratio) <= 1.0):
        raise ToolError("--squash-ratio must be > 0 and <= 1")
    if float(args.curve2_thickness_scale) < 0:
        raise ToolError("--curve2-thickness-scale must be >= 0")

    blink_only = bool(getattr(args, "blink_only", False))
    context = load_parts_context(parts_json_path)
    blink_path, mouth_path = target_output_paths(out_dir, base_path)
    paths_to_check = (blink_path,) if blink_only else (blink_path, mouth_path)
    check_overwrite_allowed(paths_to_check, bool(args.force))

    base_image = load_rgba(base_path)
    landmarks = context["landmarks"]
    left_mask_alpha = load_mask_alpha(
        context["mask_paths"]["eye_left"], base_image.size
    )
    right_mask_alpha = load_mask_alpha(
        context["mask_paths"]["eye_right"], base_image.size
    )
    need_mouth = (not blink_only) or bool(args.preview_dir)
    mouth_mask_alpha = None
    if need_mouth:
        mouth_mask_alpha = load_mask_alpha(
            context["mask_paths"]["mouth_open"], base_image.size
        )

    blink_part = render_blink_part(
        base_image,
        landmarks[11:17],
        landmarks[17:23],
        left_mask_alpha,
        right_mask_alpha,
        blink_method=args.blink_method,
        squash_ratio=float(args.squash_ratio),
        thickness_scale=float(args.curve2_thickness_scale),
    )
    mouth_part = None
    if need_mouth:
        mouth_part = render_mouth_open_part(
            base_image,
            landmarks[24:28],
            context["mouth_width_px"],
            mouth_mask_alpha,
            mouth_open_ratio=float(args.mouth_open_ratio),
        )

    out_dir.mkdir(parents=True, exist_ok=True)
    blink_part.save(blink_path)
    if not blink_only:
        mouth_part.save(mouth_path)

    if args.preview_dir:
        write_preview_outputs(
            base_image,
            landmarks,
            blink_part,
            mouth_part,
            Path(args.preview_dir),
        )

    written = f"{blink_path}"
    if not blink_only:
        written += f" and {mouth_path}"
    print(
        f"[{TOOL_NAME}] wrote {written} "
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
        "--blink-method",
        choices=("curve", "curve2", "squash"),
        default=DEFAULT_BLINK_METHOD,
        help=(
            "Blink rendering method: curve2 is the default; curve is the "
            "previous method; squash is experimental (default: curve2)"
        ),
    )
    parser.add_argument(
        "--curve2-thickness-scale",
        type=float,
        default=CURVE2_THICKNESS_SCALE,
        help=(
            "Scale applied to the measured curve2 lash-band thickness "
            f"(default: {CURVE2_THICKNESS_SCALE})"
        ),
    )
    parser.add_argument(
        "--squash-ratio",
        type=float,
        default=DEFAULT_SQUASH_RATIO,
        help=(
            "Vertical squash ratio toward the upper-lash line for squash "
            f"blink method (default: {DEFAULT_SQUASH_RATIO})"
        ),
    )
    parser.add_argument(
        "--blink-only",
        action="store_true",
        help="Write only the blink output and leave mouth-open files untouched",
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
