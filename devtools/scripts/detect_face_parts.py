#!/usr/bin/env python3
"""Optional dev spike: detect anime face parts and write blink/mouth helper masks.

This tool is NOT part of the game build or CMake targets. It uses
hysts/anime-face-detector (yolov3 face detector + hrnetv2 28-landmark model)
to locate eyes and mouth, then writes same-canvas masks, a preview, and
parts.json for authoring layered character parts.

Landmark index layout comes from the official hysts/anime-face-detector
demo.ipynb "Contour Definition" cell (28 landmarks):
  face_bottom_outline: 0-4
  left_eyebrow / right_eyebrow: 5-7 / 8-10
  left_eye_top / left_eye_bottom: 11-13 / 14-16
  right_eye_top / right_eye_bottom: 17-19 / 20-22
  nose: 23
  mouth_outline: 24-27

Usage:
  python devtools/scripts/detect_face_parts.py INPUT.png --out-dir DIR \
      [--padding N] [--eye-padding N] [--mouth-padding N] [--include-brows] \
      [--mouth-extend-down N] [--mouth-extend-side N] \
      [--min-landmark-score S] [--strict] [--device auto|cpu|mps]

Outputs:
  eyes_mask.png, eye_left_mask.png, eye_right_mask.png, mouth_mask.png,
  mouth_open_mask.png, preview.png, overlay.png, parts.json

This tool is analysis-only: it does not generate or alter artwork.

Exit behavior:
  * No face detected or detector confidence below MIN_FACE_CONFIDENCE -> non-zero
    exit with a clear stderr message and no output files written.
  * --strict -> outputs are still written, but exit code 2 if any eye_left,
    eye_right, mouth, or mouth_open region has quality "review".
  * Missing ML dependencies -> non-zero exit with install hint; use a venv
    outside the repo and devtools/requirements-ml.txt.
"""

from __future__ import annotations

import argparse
import importlib.metadata
import json
import math
import sys
from pathlib import Path
from typing import Any, Dict, Iterable, List, Sequence, Tuple

TOOL_NAME = "detect_face_parts"
TOOL_VERSION = "0.2.0"
FACE_DETECTOR_NAME = "yolov3"
LANDMARK_MODEL_NAME = "hrnetv2"
LANDMARK_COUNT = 28
MIN_FACE_CONFIDENCE = 0.5
DEFAULT_PADDING = 4
FEATHER_RADIUS = 2.0
DEFAULT_MIN_LANDMARK_SCORE = 0.3
DEFAULT_MOUTH_EXTEND_DOWN_RATIO = 0.6
MIN_MOUTH_EXTEND_DOWN_PX = 12.0
DEFAULT_MOUTH_EXTEND_SIDE_RATIO = 0.15
OVERLAY_OPACITY = 0.45

EYE_NAMING_NOTE = (
    "eye_left and eye_right refer to image-left and image-right in the image "
    "(viewer's perspective, not character anatomy); 'left' means image-left "
    "(smaller x coordinates), 'right' means image-right (larger x coordinates)."
)
MASK_REFERENCE_NOTE = (
    "Masks are drawing references only; this tool does not generate or alter "
    "artwork. quality 'ok' only means detector landmark scores passed "
    "min-landmark-score, not that the mask is meaningful for drawing; inspect "
    "preview.png and overlay.png before use."
)
STRICT_REGION_KEYS: Tuple[str, ...] = ("eye_left", "eye_right", "mouth", "mouth_open")

# Official contour grouping from hysts/anime-face-detector demo.ipynb.
FACE_BOTTOM_OUTLINE = tuple(range(0, 5))
LEFT_EYEBROW = tuple(range(5, 8))
RIGHT_EYEBROW = tuple(range(8, 11))
LEFT_EYE_TOP = tuple(range(11, 14))
LEFT_EYE_BOTTOM = tuple(range(14, 17))
RIGHT_EYE_TOP = tuple(range(17, 20))
RIGHT_EYE_BOTTOM = tuple(range(20, 23))
NOSE = (23,)
MOUTH_OUTLINE = tuple(range(24, 28))

LANDMARK_LAYOUT: Dict[str, Tuple[int, ...]] = {
    "face_bottom_outline": FACE_BOTTOM_OUTLINE,
    "left_eyebrow": LEFT_EYEBROW,
    "right_eyebrow": RIGHT_EYEBROW,
    "left_eye_top": LEFT_EYE_TOP,
    "left_eye_bottom": LEFT_EYE_BOTTOM,
    "right_eye_top": RIGHT_EYE_TOP,
    "right_eye_bottom": RIGHT_EYE_BOTTOM,
    "nose": NOSE,
    "mouth_outline": MOUTH_OUTLINE,
}

LEFT_EYE_LANDMARKS = LEFT_EYE_TOP + LEFT_EYE_BOTTOM
RIGHT_EYE_LANDMARKS = RIGHT_EYE_TOP + RIGHT_EYE_BOTTOM
EYE_LANDMARK_GROUPS: Dict[str, Tuple[int, ...]] = {
    "left_eye": LEFT_EYE_LANDMARKS,
    "right_eye": RIGHT_EYE_LANDMARKS,
}
MOUTH_LANDMARK_GROUP = MOUTH_OUTLINE

LOW_CONFIDENCE_GROUPS: Tuple[Tuple[str, str, Tuple[int, ...]], ...] = (
    ("left eye", "left_eye", LEFT_EYE_LANDMARKS),
    ("right eye", "right_eye", RIGHT_EYE_LANDMARKS),
    ("mouth", "mouth", MOUTH_OUTLINE),
)

Point = Tuple[float, float]
Polygon = List[Point]
RegionMaskSpec = Tuple[str, Sequence[Polygon], Any, Tuple[int, int, int]]


class ToolError(RuntimeError):
    """User-facing CLI error."""


class DetectionError(ToolError):
    """Face not found or confidence too low."""


def landmark_name(index: int) -> str:
    for group, indices in LANDMARK_LAYOUT.items():
        if index in indices:
            offset = indices.index(index)
            return group if len(indices) == 1 else f"{group}_{offset}"
    raise ValueError(f"Invalid landmark index: {index}")


def _xy(point: Sequence[float]) -> Point:
    return (float(point[0]), float(point[1]))


def convex_hull(points: Iterable[Sequence[float]]) -> Polygon:
    """Monotone-chain convex hull of 2D points (CCW, duplicates removed)."""
    pts = sorted({_xy(p) for p in points})
    if len(pts) <= 2:
        return pts

    def cross(o: Point, a: Point, b: Point) -> float:
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower: Polygon = []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    upper: Polygon = []
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    hull = lower[:-1] + upper[:-1]
    return hull if len(hull) >= 3 else pts


def build_eye_side_polygons(
    landmarks: Sequence[Sequence[float]],
    eye_indices: Sequence[int],
    brow_indices: Sequence[int],
    include_brows: bool = False,
) -> List[Polygon]:
    polygons: List[Polygon] = []
    eye_poly = convex_hull([landmarks[i] for i in eye_indices])
    if len(eye_poly) >= 3:
        polygons.append(eye_poly)
    if include_brows:
        brow_poly = convex_hull([landmarks[i] for i in brow_indices])
        if len(brow_poly) >= 3:
            polygons.append(brow_poly)
    return polygons


def build_eye_polygons(
    landmarks: Sequence[Sequence[float]],
    include_brows: bool = False,
) -> List[Polygon]:
    return (
        build_eye_side_polygons(landmarks, LEFT_EYE_LANDMARKS, LEFT_EYEBROW, include_brows)
        + build_eye_side_polygons(landmarks, RIGHT_EYE_LANDMARKS, RIGHT_EYEBROW, include_brows)
    )


def build_mouth_polygons(landmarks: Sequence[Sequence[float]]) -> List[Polygon]:
    poly = convex_hull([landmarks[i] for i in MOUTH_LANDMARK_GROUP])
    return [poly] if len(poly) >= 3 else []


def clamp_bbox(points: Sequence[Sequence[float]], width: int, height: int) -> List[int]:
    """Inclusive pixel bounding box [x0, y0, x1, y1] clipped to the canvas."""
    if not points:
        raise ValueError("Cannot compute a bounding box from no points")
    if width <= 0 or height <= 0:
        raise ValueError("Canvas dimensions must be positive")
    xs = [float(p[0]) for p in points]
    ys = [float(p[1]) for p in points]
    x0 = max(0, min(width - 1, int(math.floor(min(xs)))))
    y0 = max(0, min(height - 1, int(math.floor(min(ys)))))
    x1 = max(0, min(width - 1, int(math.ceil(max(xs)))))
    y1 = max(0, min(height - 1, int(math.ceil(max(ys)))))
    return [x0, y0, max(x0, x1), max(y0, y1)]


def expand_bbox(bbox: Sequence[int], padding: int, width: int, height: int) -> List[int]:
    return [
        max(0, int(bbox[0]) - padding),
        max(0, int(bbox[1]) - padding),
        min(width - 1, int(bbox[2]) + padding),
        min(height - 1, int(bbox[3]) + padding),
    ]


def union_bboxes(bboxes: Sequence[Sequence[int]]) -> List[int]:
    if not bboxes:
        raise ValueError("No bounding boxes to union")
    return [
        min(int(b[0]) for b in bboxes),
        min(int(b[1]) for b in bboxes),
        max(int(b[2]) for b in bboxes),
        max(int(b[3]) for b in bboxes),
    ]


def alpha_bbox(alpha_image: Any) -> List[int] | None:
    """Inclusive bbox of non-zero alpha pixels, or None if empty."""
    bbox = alpha_image.getbbox()
    if bbox is None:
        return None
    left, top, right, bottom = bbox
    return [int(left), int(top), int(right - 1), int(bottom - 1)]


def bbox_to_xywh(bbox: Sequence[int]) -> List[int]:
    """Convert an inclusive [x0, y0, x1, y1] bbox to [x, y, width, height]."""
    x0, y0, x1, y1 = (int(v) for v in bbox)
    return [x0, y0, x1 - x0 + 1, y1 - y0 + 1]


def polygons_bbox(polygons: Sequence[Polygon]) -> List[int] | None:
    points = [p for poly in polygons for p in poly]
    if not points:
        return None
    xs = [float(p[0]) for p in points]
    ys = [float(p[1]) for p in points]
    return [int(math.floor(min(xs))), int(math.floor(min(ys))),
            int(math.ceil(max(xs))), int(math.ceil(max(ys)))]


def make_region_binary(size: Tuple[int, int], polygons: Sequence[Polygon], padding: int):
    """Rasterize polygons and dilate by padding pixels; returns PIL 'L' image."""
    from PIL import Image, ImageDraw, ImageFilter

    if padding < 0:
        raise ValueError("padding must be >= 0")
    width, height = size
    image = Image.new("L", (width, height), 0)
    draw = ImageDraw.Draw(image)
    for polygon in polygons:
        if len(polygon) >= 3:
            draw.polygon([(float(x), float(y)) for x, y in polygon], fill=255)
    if padding > 0:
        image = image.filter(ImageFilter.MaxFilter(2 * padding + 1))
    return image


def feather_alpha(binary_image: Any, feather_radius: float = FEATHER_RADIUS):
    """Feather the dilated region mask; returns PIL 'L' alpha image."""
    if feather_radius <= 0:
        return binary_image
    from PIL import ImageFilter
    return binary_image.filter(ImageFilter.GaussianBlur(radius=float(feather_radius)))


def make_mask_alpha(
    size: Tuple[int, int],
    polygons: Sequence[Polygon],
    padding: int,
    feather_radius: float = FEATHER_RADIUS,
):
    binary = make_region_binary(size, polygons, padding)
    return feather_alpha(binary, feather_radius)


def make_rgba_from_alpha(alpha_image: Any):
    """White RGB with the given alpha; transparent outside the region."""
    from PIL import Image

    mask = Image.new("RGBA", alpha_image.size, (255, 255, 255, 0))
    mask.putalpha(alpha_image)
    return mask


def make_mask_rgba(
    size: Tuple[int, int],
    polygons: Sequence[Polygon],
    padding: int,
    feather_radius: float = FEATHER_RADIUS,
):
    """White RGB with feathered alpha for the region; transparent elsewhere."""
    return make_rgba_from_alpha(make_mask_alpha(size, polygons, padding, feather_radius))


def render_mask_region(
    size: Tuple[int, int],
    polygons: Sequence[Polygon],
    padding: int,
    feather_radius: float = FEATHER_RADIUS,
):
    """Return (RGBA mask image, feathered alpha image) for a polygon region."""
    alpha = make_mask_alpha(size, polygons, padding, feather_radius)
    return make_rgba_from_alpha(alpha), alpha


def resolve_mask_paddings(
    padding: int,
    eye_padding: int | None,
    mouth_padding: int | None,
) -> Tuple[int, int, int]:
    base = int(padding)
    eyes = base if eye_padding is None else int(eye_padding)
    mouth = base if mouth_padding is None else int(mouth_padding)
    if base < 0:
        raise ValueError("--padding must be >= 0")
    if eyes < 0:
        raise ValueError("--eye-padding must be >= 0")
    if mouth < 0:
        raise ValueError("--mouth-padding must be >= 0")
    return base, eyes, mouth


def resolve_mouth_extension(
    mouth_landmark_bbox: Sequence[int],
    extend_down: float | None,
    extend_side: float | None,
) -> Dict[str, Any]:
    mouth_width_px = max(1, int(mouth_landmark_bbox[2]) - int(mouth_landmark_bbox[0]) + 1)
    default_down = max(MIN_MOUTH_EXTEND_DOWN_PX, DEFAULT_MOUTH_EXTEND_DOWN_RATIO * mouth_width_px)
    default_side = DEFAULT_MOUTH_EXTEND_SIDE_RATIO * mouth_width_px
    down = default_down if extend_down is None else float(extend_down)
    side = default_side if extend_side is None else float(extend_side)
    if down < 0:
        raise ValueError("--mouth-extend-down must be >= 0")
    if side < 0:
        raise ValueError("--mouth-extend-side must be >= 0")
    return {
        "mouth_width_px": mouth_width_px,
        "down_px": down,
        "side_px": side,
        "used_default_down": extend_down is None,
        "used_default_side": extend_side is None,
        "default_down_px": default_down,
        "default_side_px": default_side,
        "default_down_ratio": DEFAULT_MOUTH_EXTEND_DOWN_RATIO,
        "default_down_min_px": MIN_MOUTH_EXTEND_DOWN_PX,
        "default_side_ratio": DEFAULT_MOUTH_EXTEND_SIDE_RATIO,
    }


def extend_mouth_polygons(
    polygons: Sequence[Polygon],
    extend_down: float,
    extend_side: float,
    canvas_width: int,
    canvas_height: int,
) -> List[Polygon]:
    """Extend the mouth hull downward and widen it sideways, clamped to canvas."""
    if not polygons:
        return []
    if extend_down < 0 or extend_side < 0:
        raise ValueError("Mouth extensions must be >= 0")
    base_points = [p for poly in polygons for p in poly]
    if not base_points:
        return []

    max_x = max(x for x, _ in base_points)
    min_x = min(x for x, _ in base_points)
    old_width = max_x - min_x

    extended = list(base_points) + [(x, y + extend_down) for x, y in base_points]
    if old_width > 0:
        new_width = old_width + 2.0 * extend_side
        scale_x = new_width / old_width
    else:
        scale_x = 1.0

    transformed: Polygon = []
    max_allowed_x = max(0.0, float(canvas_width - 1))
    max_allowed_y = max(0.0, float(canvas_height - 1))
    for x, y in extended:
        if old_width > 0:
            new_x = (min_x - extend_side) + (x - min_x) * scale_x
        else:
            new_x = x
        new_x = min(max(0.0, new_x), max_allowed_x)
        new_y = min(max(0.0, y), max_allowed_y)
        transformed.append((new_x, new_y))

    hull = convex_hull(transformed)
    return [hull] if len(hull) >= 3 else []


def compute_geometry(
    landmarks: Sequence[Sequence[float]],
    width: int,
    height: int,
    include_brows: bool = False,
) -> Dict[str, Any]:
    if len(landmarks) < LANDMARK_COUNT:
        raise ValueError(f"Expected {LANDMARK_COUNT} landmarks, got {len(landmarks)}")

    left_used = sorted(LEFT_EYE_LANDMARKS + (LEFT_EYEBROW if include_brows else ()))
    right_used = sorted(RIGHT_EYE_LANDMARKS + (RIGHT_EYEBROW if include_brows else ()))
    left_polygons = build_eye_side_polygons(
        landmarks, LEFT_EYE_LANDMARKS, LEFT_EYEBROW, include_brows
    )
    right_polygons = build_eye_side_polygons(
        landmarks, RIGHT_EYE_LANDMARKS, RIGHT_EYEBROW, include_brows
    )
    if not left_polygons:
        raise ValueError("Image-left eye landmark group is degenerate")
    if not right_polygons:
        raise ValueError("Image-right eye landmark group is degenerate")
    mouth_polygons = build_mouth_polygons(landmarks)
    if not mouth_polygons:
        raise ValueError("Mouth landmark group is degenerate")

    left_bbox = clamp_bbox([landmarks[i] for i in left_used], width, height)
    right_bbox = clamp_bbox([landmarks[i] for i in right_used], width, height)
    mouth_bbox = clamp_bbox(
        [landmarks[i] for i in MOUTH_LANDMARK_GROUP], width, height
    )
    eye_polygons = left_polygons + right_polygons

    return {
        "eyes": {
            "landmark_bbox": union_bboxes([left_bbox, right_bbox]),
            "polygons": [[[x, y] for x, y in poly] for poly in eye_polygons],
            "eye_left": {
                "image_side": "image-left",
                "landmarks_used": left_used,
                "eye_landmarks": list(LEFT_EYE_LANDMARKS),
                "eyebrow_landmarks_used": list(LEFT_EYEBROW) if include_brows else [],
                "landmark_bbox": left_bbox,
                "polygons": [[[x, y] for x, y in poly] for poly in left_polygons],
            },
            "eye_right": {
                "image_side": "image-right",
                "landmarks_used": right_used,
                "eye_landmarks": list(RIGHT_EYE_LANDMARKS),
                "eyebrow_landmarks_used": list(RIGHT_EYEBROW) if include_brows else [],
                "landmark_bbox": right_bbox,
                "polygons": [[[x, y] for x, y in poly] for poly in right_polygons],
            },
        },
        "mouth": {
            "landmark_bbox": mouth_bbox,
            "polygons": [[[x, y] for x, y in poly] for poly in mouth_polygons],
        },
    }


def collect_low_confidence(
    landmarks: Sequence[Sequence[float]],
    min_score: float = DEFAULT_MIN_LANDMARK_SCORE,
) -> List[Dict[str, Any]]:
    entries: List[Dict[str, Any]] = []
    threshold = float(min_score)
    for group_label, region_key, indices in LOW_CONFIDENCE_GROUPS:
        for index in indices:
            point = landmarks[index]
            score = float(point[2]) if len(point) > 2 else 0.0
            if score < threshold:
                entries.append({
                    "index": int(index),
                    "name": landmark_name(index),
                    "group": group_label,
                    "region": region_key,
                    "x": round(float(point[0]), 3),
                    "y": round(float(point[1]), 3),
                    "confidence": round(score, 6),
                    "min_score": threshold,
                })
    return entries


def low_confidence_warnings(
    entries: Sequence[Dict[str, Any]],
    min_score: float = DEFAULT_MIN_LANDMARK_SCORE,
) -> List[str]:
    lines = []
    for entry in entries:
        lines.append(
            f"[{TOOL_NAME}] WARNING: low-confidence {entry['group']} landmark "
            f"{entry['name']} (index {entry['index']}) "
            f"confidence={float(entry['confidence']):.4f} "
            f"< min-landmark-score {float(min_score):g}"
        )
    return lines


def log_low_confidence_warnings(
    entries: Sequence[Dict[str, Any]],
    min_score: float = DEFAULT_MIN_LANDMARK_SCORE,
) -> None:
    for line in low_confidence_warnings(entries, min_score):
        print(line, file=sys.stderr)


def region_quality_fields(
    label: str,
    entries: Sequence[Dict[str, Any]],
    min_score: float,
) -> Dict[str, str]:
    threshold = float(min_score)
    if not entries:
        return {
            "quality": "ok",
            "quality_reason": f"all {label} landmarks >= min-landmark-score {threshold:g}",
        }
    details = ", ".join(
        f"{entry['name']} ({float(entry['confidence']):.4f})" for entry in entries
    )
    return {
        "quality": "review",
        "quality_reason": (
            f"{len(entries)} {label} landmark(s) below min-landmark-score "
            f"{threshold:g}: {details}"
        ),
    }


def region_quality_map(document: Dict[str, Any]) -> Dict[str, str]:
    return {
        "eye_left": document["eyes"]["eye_left"]["quality"],
        "eye_right": document["eyes"]["eye_right"]["quality"],
        "mouth": document["mouth"]["quality"],
        "mouth_open": document["mouth_open"]["quality"],
    }


def collect_review_regions(region_qualities: Dict[str, str]) -> List[str]:
    return [
        name for name in STRICT_REGION_KEYS
        if region_qualities.get(name) == "review"
    ]


def _as_bbox(value: Sequence[int] | None) -> List[int] | None:
    if value is None:
        return None
    return [int(v) for v in value]


def _bbox_fields(bbox: Sequence[int] | None) -> Dict[str, Any]:
    normalized = _as_bbox(bbox)
    return {
        "mask_bbox": normalized,
        "mask_bbox_xywh": bbox_to_xywh(normalized) if normalized is not None else None,
    }


def build_parts_document(
    input_path: Path | str,
    width: int,
    height: int,
    landmarks: Sequence[Sequence[float]],
    confidence: float,
    face_bbox: Sequence[float],
    padding: int,
    device: str,
    versions: Dict[str, str],
    geometry: Dict[str, Any] | None = None,
    mask_bboxes: Dict[str, Sequence[int] | None] | None = None,
    include_brows: bool = False,
    eye_padding: int | None = None,
    mouth_padding: int | None = None,
    min_landmark_score: float = DEFAULT_MIN_LANDMARK_SCORE,
    mouth_extension: Dict[str, Any] | None = None,
    mouth_open_polygons: Sequence[Polygon] | None = None,
    low_confidence: Sequence[Dict[str, Any]] | None = None,
) -> Dict[str, Any]:
    if len(landmarks) != LANDMARK_COUNT:
        raise ValueError(f"Expected {LANDMARK_COUNT} landmarks, got {len(landmarks)}")
    if geometry is None:
        geometry = compute_geometry(landmarks, width, height, include_brows=include_brows)

    padding = int(padding)
    resolved_eye_padding = padding if eye_padding is None else int(eye_padding)
    resolved_mouth_padding = padding if mouth_padding is None else int(mouth_padding)
    if mouth_extension is None:
        mouth_extension = resolve_mouth_extension(
            geometry["mouth"]["landmark_bbox"], None, None
        )
    if mouth_open_polygons is None:
        mouth_open_polygons = geometry["mouth"]["polygons"]
    bboxes = mask_bboxes or {}
    low_entries = list(low_confidence) if low_confidence is not None else collect_low_confidence(
        landmarks, min_landmark_score
    )

    landmark_entries = []
    scores = []
    for index, point in enumerate(landmarks):
        x, y = float(point[0]), float(point[1])
        score = float(point[2]) if len(point) > 2 else 0.0
        scores.append(score)
        landmark_entries.append({
            "index": index,
            "name": landmark_name(index),
            "x": round(x, 3),
            "y": round(y, 3),
            "confidence": round(score, 6),
        })

    left_entries = [entry for entry in low_entries if entry["region"] == "left_eye"]
    right_entries = [entry for entry in low_entries if entry["region"] == "right_eye"]
    mouth_entries = [entry for entry in low_entries if entry["region"] == "mouth"]
    left_quality = region_quality_fields("left eye", left_entries, min_landmark_score)
    right_quality = region_quality_fields("right eye", right_entries, min_landmark_score)
    eyes_quality = region_quality_fields("eye", left_entries + right_entries, min_landmark_score)
    mouth_quality = region_quality_fields("mouth", mouth_entries, min_landmark_score)
    mouth_open_quality = {
        "quality": mouth_quality["quality"],
        "quality_reason": "derived from mouth region; " + mouth_quality["quality_reason"],
    }

    region_qualities = {
        "eye_left": left_quality["quality"],
        "eye_right": right_quality["quality"],
        "mouth": mouth_quality["quality"],
        "mouth_open": mouth_open_quality["quality"],
    }
    review_regions = collect_review_regions(region_qualities)
    usable_for_parts = len(review_regions) == 0
    notes = [EYE_NAMING_NOTE, MASK_REFERENCE_NOTE]
    if include_brows:
        notes.append("Eyebrow landmarks were included in the eye masks.")
    if review_regions:
        notes.append(
            "Regions marked review: " + ", ".join(review_regions) + ". "
            "Inspect preview.png and overlay.png before using the masks for parts; "
            "usable_for_parts is false."
        )
    else:
        notes.append(
            "All eye and mouth regions passed the landmark confidence threshold; "
            "usable_for_parts is true. This does not guarantee the masks are "
            "meaningful for every character."
        )
    if low_entries:
        notes.append(
            f"{len(low_entries)} eye/mouth landmark(s) below "
            f"min-landmark-score {float(min_landmark_score):g}; "
            "see low_confidence."
        )

    extension_doc = {
        "down_px": round(float(mouth_extension["down_px"]), 3),
        "side_px": round(float(mouth_extension["side_px"]), 3),
        "mouth_width_px": int(mouth_extension["mouth_width_px"]),
        "used_default_down": bool(mouth_extension["used_default_down"]),
        "used_default_side": bool(mouth_extension["used_default_side"]),
        "default_down_ratio": float(mouth_extension["default_down_ratio"]),
        "default_down_min_px": float(mouth_extension["default_down_min_px"]),
        "default_side_ratio": float(mouth_extension["default_side_ratio"]),
    }

    eye_left_geom = geometry["eyes"]["eye_left"]
    eye_right_geom = geometry["eyes"]["eye_right"]
    eye_left_bbox_fields = _bbox_fields(bboxes.get("eye_left"))
    eye_right_bbox_fields = _bbox_fields(bboxes.get("eye_right"))
    eyes_bbox_fields = _bbox_fields(bboxes.get("eyes"))
    mouth_bbox_fields = _bbox_fields(bboxes.get("mouth"))
    mouth_open_bbox_fields = _bbox_fields(bboxes.get("mouth_open"))

    return {
        "tool": {
            "name": TOOL_NAME,
            "version": TOOL_VERSION,
        },
        "models": {
            "package": "anime-face-detector",
            "package_version": versions.get("anime_face_detector", "unknown"),
            "face_detector": FACE_DETECTOR_NAME,
            "landmark_model": LANDMARK_MODEL_NAME,
            "landmark_count": LANDMARK_COUNT,
            "landmark_layout": {k: list(v) for k, v in LANDMARK_LAYOUT.items()},
        },
        "versions": {
            "tool": TOOL_VERSION,
            "anime_face_detector": versions.get("anime_face_detector", "unknown"),
            "torch": versions.get("torch", "unknown"),
            "pillow": versions.get("pillow", "unknown"),
            "python": versions.get("python", "unknown"),
        },
        "input": {
            "path": str(input_path),
            "width": int(width),
            "height": int(height),
        },
        "device": device,
        "padding": padding,
        "eye_padding": resolved_eye_padding,
        "mouth_padding": resolved_mouth_padding,
        "include_brows": bool(include_brows),
        "feather_radius": float(FEATHER_RADIUS),
        "bbox_convention": "inclusive_pixel_xyxy",
        "mask_bbox_xywh_convention": "canvas_pixel_xywh",
        "detector_confidence": round(float(confidence), 6),
        "face_bbox": [round(float(v), 3) for v in face_bbox],
        "min_landmark_score": round(float(min_landmark_score), 6),
        "landmark_confidence": {
            "min": round(min(scores), 6),
            "mean": round(sum(scores) / len(scores), 6),
            "max": round(max(scores), 6),
        },
        "low_confidence": low_entries,
        "usable_for_parts": usable_for_parts,
        "notes": notes,
        "landmarks": landmark_entries,
        "eyes": {
            "mask_file": "eyes_mask.png",
            "naming": EYE_NAMING_NOTE,
            "landmark_bbox": geometry["eyes"]["landmark_bbox"],
            **eyes_bbox_fields,
            "polygons": geometry["eyes"]["polygons"],
            **eyes_quality,
            "eye_left": {
                "mask_file": "eye_left_mask.png",
                "image_side": eye_left_geom["image_side"],
                "landmarks_used": eye_left_geom["landmarks_used"],
                "eye_landmarks": eye_left_geom["eye_landmarks"],
                "eyebrow_landmarks_used": eye_left_geom["eyebrow_landmarks_used"],
                "landmark_bbox": eye_left_geom["landmark_bbox"],
                **eye_left_bbox_fields,
                "polygons": eye_left_geom["polygons"],
                **left_quality,
            },
            "eye_right": {
                "mask_file": "eye_right_mask.png",
                "image_side": eye_right_geom["image_side"],
                "landmarks_used": eye_right_geom["landmarks_used"],
                "eye_landmarks": eye_right_geom["eye_landmarks"],
                "eyebrow_landmarks_used": eye_right_geom["eyebrow_landmarks_used"],
                "landmark_bbox": eye_right_geom["landmark_bbox"],
                **eye_right_bbox_fields,
                "polygons": eye_right_geom["polygons"],
                **right_quality,
            },
        },
        "mouth": {
            "mask_file": "mouth_mask.png",
            "landmark_bbox": geometry["mouth"]["landmark_bbox"],
            **mouth_bbox_fields,
            "polygons": geometry["mouth"]["polygons"],
            **mouth_quality,
            "extension": extension_doc,
        },
        "mouth_open": {
            "mask_file": "mouth_open_mask.png",
            "source": "derived from mouth region with extension",
            "source_landmark_bbox": geometry["mouth"]["landmark_bbox"],
            **mouth_open_bbox_fields,
            "polygons": [[[x, y] for x, y in poly] for poly in mouth_open_polygons],
            **mouth_open_quality,
            "extension": extension_doc,
        },
    }


def write_parts_json(path: Path, document: Dict[str, Any]) -> None:
    path.write_text(json.dumps(document, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def load_input_rgba(path: Path):
    from PIL import Image

    with Image.open(path) as image:
        return image.convert("RGBA")


def composite_on_white(rgba_image):
    from PIL import Image

    white = Image.new("RGBA", rgba_image.size, (255, 255, 255, 255))
    return Image.alpha_composite(white, rgba_image).convert("RGB")


def _draw_boxed_label(draw, text: str, x: float, y: float,
                      color: Tuple[int, int, int], canvas_size: Tuple[int, int]) -> None:
    bbox = draw.textbbox((0, 0), text)
    text_w = bbox[2] - bbox[0]
    text_h = bbox[3] - bbox[1]
    max_x = max(2, canvas_size[0] - text_w - 4)
    max_y = max(2, canvas_size[1] - text_h - 4)
    draw_x = min(max(2, int(x)), max_x)
    draw_y = min(max(2, int(y)), max_y)
    draw.rectangle(
        (draw_x - 2, draw_y - 2, draw_x + text_w + 2, draw_y + text_h + 2),
        fill=(0, 0, 0),
    )
    draw.text((draw_x, draw_y), text, fill=color)


def build_preview(
    rgba_image,
    landmarks: Sequence[Sequence[float]],
    regions: Sequence[RegionMaskSpec],
    low_confidence_indices: Sequence[int] = (),
):
    from PIL import Image, ImageDraw, ImageFilter

    preview = composite_on_white(rgba_image).convert("RGB")

    for _, _, alpha_image, color in regions:
        edges = alpha_image.filter(ImageFilter.FIND_EDGES).point(
            lambda value: 255 if value > 0 else 0
        )
        color_layer = Image.new("RGB", preview.size, color)
        preview.paste(color_layer, mask=edges)

    draw = ImageDraw.Draw(preview)
    for _, polygons, _, color in regions:
        for polygon in polygons:
            if len(polygon) >= 2:
                draw.line(list(polygon) + [polygon[0]], fill=color, width=2)

    low_set = {int(index) for index in low_confidence_indices}
    for index, point in enumerate(landmarks):
        x, y = float(point[0]), float(point[1])
        if index in low_set:
            color = (255, 40, 40)
            radius = 4
        elif index in EYE_LANDMARK_GROUPS["left_eye"] or index in EYE_LANDMARK_GROUPS["right_eye"]:
            color = (0, 230, 80)
            radius = 3
        elif index in MOUTH_LANDMARK_GROUP:
            color = (255, 200, 0)
            radius = 3
        elif index == NOSE[0]:
            color = (255, 0, 255)
            radius = 3
        else:
            color = (255, 255, 255)
            radius = 3
        draw.ellipse((x - radius, y - radius, x + radius, y + radius),
                     fill=color, outline=(0, 0, 0))
        draw.text((x + 4, y - 4), str(index), fill=(0, 0, 0))

    for label, polygons, _, color in regions:
        bbox = polygons_bbox(polygons)
        if bbox is None:
            continue
        if label == "mouth-open":
            _draw_boxed_label(draw, label, bbox[0], bbox[3] + 4, color, preview.size)
        else:
            _draw_boxed_label(draw, label, bbox[0], bbox[1] - 16, color, preview.size)

    legend_entries: List[Tuple[str, Tuple[int, int, int]]] = [
        (label, color) for label, _, _, color in regions
    ]
    legend_entries.extend([
        ("low-confidence landmark", (255, 40, 40)),
        ("eye landmark", (0, 230, 80)),
        ("mouth landmark", (255, 200, 0)),
        ("nose landmark", (255, 0, 255)),
        ("other landmark", (255, 255, 255)),
    ])
    row_height = 16
    legend_x, legend_y = 8, 8
    max_text_w = max(
        draw.textbbox((0, 0), text)[2] - draw.textbbox((0, 0), text)[0]
        for text, _ in legend_entries
    )
    legend_w = max_text_w + 32
    legend_h = row_height * len(legend_entries) + 8
    draw.rectangle(
        (legend_x, legend_y, legend_x + legend_w, legend_y + legend_h),
        fill=(0, 0, 0), outline=(255, 255, 255),
    )
    for row, (text, color) in enumerate(legend_entries):
        row_y = legend_y + 4 + row * row_height
        draw.rectangle(
            (legend_x + 4, row_y + 3, legend_x + 14, row_y + 11),
            fill=color, outline=(255, 255, 255),
        )
        draw.text((legend_x + 20, row_y), text, fill=(255, 255, 255))
    return preview


def build_overlay(
    rgba_image,
    regions: Sequence[RegionMaskSpec],
    opacity: float = OVERLAY_OPACITY,
):
    """Original image with each mask tinted semi-transparently."""
    from PIL import Image

    overlay = composite_on_white(rgba_image).convert("RGBA")
    for _, _, alpha_image, color in regions:
        if opacity < 1.0:
            tint_alpha = alpha_image.point(lambda value: int(round(value * opacity)))
        else:
            tint_alpha = alpha_image
        tint_layer = Image.new("RGBA", overlay.size, color + (0,))
        tint_layer.putalpha(tint_alpha)
        overlay = Image.alpha_composite(overlay, tint_layer)
    return overlay.convert("RGB")


def resolve_device(device: str) -> str:
    if device == "cpu":
        return "cpu"
    import torch
    mps_available = bool(
        getattr(torch.backends, "mps", None)
        and torch.backends.mps.is_available()
    )
    if device == "mps":
        if not mps_available:
            raise ToolError("MPS device requested but torch.backends.mps is not available.")
        return "mps"
    if device == "auto":
        return "mps" if mps_available else "cpu"
    raise ToolError(f"Unsupported device: {device}")


def collect_versions() -> Dict[str, str]:
    import platform
    import PIL
    import torch

    try:
        afd_version = importlib.metadata.version("anime-face-detector")
    except importlib.metadata.PackageNotFoundError:
        afd_version = "unknown"
    return {
        "anime_face_detector": afd_version,
        "torch": getattr(torch, "__version__", "unknown"),
        "pillow": getattr(PIL, "__version__", "unknown"),
        "python": platform.python_version(),
    }


def detect_face(rgba_image, device: str):
    import numpy as np
    from anime_face_detector import create_detector

    rgb = np.asarray(composite_on_white(rgba_image), dtype=np.uint8)
    bgr = np.ascontiguousarray(rgb[:, :, ::-1])

    detector = create_detector(FACE_DETECTOR_NAME, device=device)
    predictions = detector(bgr)
    if not predictions:
        raise DetectionError("No face detected (anime-face-detector returned no faces).")

    best = max(predictions, key=lambda item: float(item["bbox"][4]))
    confidence = float(best["bbox"][4])
    if confidence < MIN_FACE_CONFIDENCE:
        raise DetectionError(
            f"Face confidence too low: {confidence:.4f} < {MIN_FACE_CONFIDENCE:.2f}."
        )

    keypoints = np.asarray(best["keypoints"], dtype=np.float32)
    if keypoints.shape != (LANDMARK_COUNT, 3):
        raise DetectionError(
            f"Unexpected landmark shape {keypoints.shape}; expected ({LANDMARK_COUNT}, 3)."
        )
    landmarks = [
        (float(kp[0]), float(kp[1]), float(kp[2]))
        for kp in keypoints
    ]
    face_bbox = [float(v) for v in best["bbox"][:4]]
    return confidence, landmarks, face_bbox


def run(args: argparse.Namespace) -> int:
    input_path = Path(args.input)
    out_dir = Path(args.out_dir)
    padding, eye_padding, mouth_padding = resolve_mask_paddings(
        args.padding, args.eye_padding, args.mouth_padding
    )
    if not input_path.is_file():
        raise ToolError(f"Input image not found: {input_path}")

    rgba_image = load_input_rgba(input_path)
    width, height = rgba_image.size
    size = (width, height)

    device = resolve_device(args.device)
    confidence, landmarks, face_bbox = detect_face(rgba_image, device)

    geometry = compute_geometry(
        landmarks, width, height, include_brows=bool(args.include_brows)
    )
    mouth_extension = resolve_mouth_extension(
        geometry["mouth"]["landmark_bbox"],
        args.mouth_extend_down,
        args.mouth_extend_side,
    )
    mouth_polygons = geometry["mouth"]["polygons"]
    mouth_open_polygons = extend_mouth_polygons(
        mouth_polygons,
        mouth_extension["down_px"],
        mouth_extension["side_px"],
        width,
        height,
    )
    if not mouth_open_polygons:
        raise DetectionError("Mouth extension produced an empty mouth-open mask.")

    eye_polygons = geometry["eyes"]["polygons"]
    eye_left_polygons = geometry["eyes"]["eye_left"]["polygons"]
    eye_right_polygons = geometry["eyes"]["eye_right"]["polygons"]

    eyes_mask, eyes_alpha = render_mask_region(size, eye_polygons, eye_padding)
    eye_left_mask, eye_left_alpha = render_mask_region(
        size, eye_left_polygons, eye_padding
    )
    eye_right_mask, eye_right_alpha = render_mask_region(
        size, eye_right_polygons, eye_padding
    )
    mouth_mask, mouth_alpha = render_mask_region(size, mouth_polygons, mouth_padding)
    mouth_open_mask, mouth_open_alpha = render_mask_region(
        size, mouth_open_polygons, mouth_padding
    )

    mask_bboxes = {
        "eyes": alpha_bbox(eyes_alpha),
        "eye_left": alpha_bbox(eye_left_alpha),
        "eye_right": alpha_bbox(eye_right_alpha),
        "mouth": alpha_bbox(mouth_alpha),
        "mouth_open": alpha_bbox(mouth_open_alpha),
    }
    if any(bbox is None for bbox in mask_bboxes.values()):
        raise DetectionError("Detected landmarks produced an empty eye or mouth mask.")

    low_entries = collect_low_confidence(landmarks, args.min_landmark_score)
    log_low_confidence_warnings(low_entries, args.min_landmark_score)

    versions = collect_versions()
    document = build_parts_document(
        input_path=input_path,
        width=width,
        height=height,
        landmarks=landmarks,
        confidence=confidence,
        face_bbox=face_bbox,
        padding=padding,
        device=device,
        versions=versions,
        geometry=geometry,
        mask_bboxes=mask_bboxes,
        include_brows=bool(args.include_brows),
        eye_padding=eye_padding,
        mouth_padding=mouth_padding,
        min_landmark_score=float(args.min_landmark_score),
        mouth_extension=mouth_extension,
        mouth_open_polygons=mouth_open_polygons,
        low_confidence=low_entries,
    )

    region_specs: List[RegionMaskSpec] = [
        ("left eye", eye_left_polygons, eye_left_alpha, (0, 180, 255)),
        ("right eye", eye_right_polygons, eye_right_alpha, (0, 220, 90)),
        ("mouth", mouth_polygons, mouth_alpha, (255, 150, 0)),
        ("mouth-open", mouth_open_polygons, mouth_open_alpha, (255, 40, 180)),
    ]
    preview = build_preview(
        rgba_image,
        landmarks,
        region_specs,
        low_confidence_indices=[entry["index"] for entry in low_entries],
    )
    overlay = build_overlay(rgba_image, region_specs)

    out_dir.mkdir(parents=True, exist_ok=True)
    eye_left_mask.save(out_dir / "eye_left_mask.png")
    eye_right_mask.save(out_dir / "eye_right_mask.png")
    eyes_mask.save(out_dir / "eyes_mask.png")
    mouth_mask.save(out_dir / "mouth_mask.png")
    mouth_open_mask.save(out_dir / "mouth_open_mask.png")
    preview.save(out_dir / "preview.png")
    overlay.save(out_dir / "overlay.png")
    write_parts_json(out_dir / "parts.json", document)

    low_note = f" low_confidence={len(low_entries)}" if low_entries else ""
    print(
        f"[{TOOL_NAME}] detected face confidence={confidence:.4f} "
        f"canvas={width}x{height}{low_note} -> {out_dir}"
    )
    review_regions = collect_review_regions(region_quality_map(document))
    if args.strict and review_regions:
        print(
            f"[{TOOL_NAME}] STRICT: quality review for region(s): "
            f"{', '.join(review_regions)}. Outputs were written to {out_dir} "
            "but usable_for_parts is false.",
            file=sys.stderr,
        )
        return 2
    return 0


def parse_args(argv: Sequence[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Optional dev tool: detect anime face eyes/mouth with "
            "hysts/anime-face-detector and write same-canvas masks + preview."
        )
    )
    parser.add_argument("input", help="Input character image (PNG preferred)")
    parser.add_argument("--out-dir", required=True, help="Output directory")
    parser.add_argument(
        "--padding",
        type=int,
        default=DEFAULT_PADDING,
        help=f"Mask dilation in pixels (default: {DEFAULT_PADDING})",
    )
    parser.add_argument(
        "--eye-padding",
        type=int,
        default=None,
        help="Eye mask dilation in pixels (default: same as --padding)",
    )
    parser.add_argument(
        "--mouth-padding",
        type=int,
        default=None,
        help="Mouth and mouth-open mask dilation in pixels (default: same as --padding)",
    )
    parser.add_argument(
        "--include-brows",
        action="store_true",
        help="Include eyebrow landmarks in each eye mask (default: off)",
    )
    parser.add_argument(
        "--mouth-extend-down",
        type=float,
        default=None,
        help=(
            "Mouth-open downward extension in pixels (default: "
            f"max({MIN_MOUTH_EXTEND_DOWN_PX:g}, "
            f"{DEFAULT_MOUTH_EXTEND_DOWN_RATIO:g} x mouth width))"
        ),
    )
    parser.add_argument(
        "--mouth-extend-side",
        type=float,
        default=None,
        help=(
            "Mouth-open sideways extension in pixels per side (default: "
            f"{DEFAULT_MOUTH_EXTEND_SIDE_RATIO:g} x mouth width)"
        ),
    )
    parser.add_argument(
        "--min-landmark-score",
        type=float,
        default=DEFAULT_MIN_LANDMARK_SCORE,
        help=(
            "Warn for eye/mouth landmarks below this confidence "
            f"(default: {DEFAULT_MIN_LANDMARK_SCORE:g})"
        ),
    )
    parser.add_argument(
        "--strict",
        action="store_true",
        help=(
            "Still write all outputs, but exit with code 2 if any of "
            "eye_left, eye_right, mouth, or mouth_open has quality 'review'"
        ),
    )
    parser.add_argument(
        "--device",
        choices=("auto", "cpu", "mps"),
        default="auto",
        help="Torch device selection (default: auto)",
    )
    return parser.parse_args(argv)


def main(argv: Sequence[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        return run(args)
    except DetectionError as exc:
        print(f"[{TOOL_NAME}] {exc}", file=sys.stderr)
        return 1
    except ImportError as exc:
        print(
            f"[{TOOL_NAME}] Missing ML dependency: {exc}\n"
            "Install into a venv outside the repo:\n"
            "  python3 -m venv ~/gality_venvs/face_parts\n"
            "  ~/gality_venvs/face_parts/bin/python -m pip install -r devtools/requirements-ml.txt",
            file=sys.stderr,
        )
        return 2
    except (ToolError, ValueError) as exc:
        print(f"[{TOOL_NAME}] {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
