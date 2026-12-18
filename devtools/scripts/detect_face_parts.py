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
      [--padding N] [--device auto|cpu|mps]

Exit behavior:
  * No face detected or detector confidence below MIN_FACE_CONFIDENCE -> non-zero
    exit with a clear stderr message and no output files written.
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
TOOL_VERSION = "0.1.0"
FACE_DETECTOR_NAME = "yolov3"
LANDMARK_MODEL_NAME = "hrnetv2"
LANDMARK_COUNT = 28
MIN_FACE_CONFIDENCE = 0.5
DEFAULT_PADDING = 4
FEATHER_RADIUS = 2.0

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

EYE_LANDMARK_GROUPS: Dict[str, Tuple[int, ...]] = {
    "left_eye": LEFT_EYE_TOP + LEFT_EYE_BOTTOM,
    "right_eye": RIGHT_EYE_TOP + RIGHT_EYE_BOTTOM,
}
MOUTH_LANDMARK_GROUP = MOUTH_OUTLINE

Point = Tuple[float, float]
Polygon = List[Point]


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


def build_eye_polygons(landmarks: Sequence[Sequence[float]]) -> List[Polygon]:
    polygons: List[Polygon] = []
    for indices in EYE_LANDMARK_GROUPS.values():
        poly = convex_hull([landmarks[i] for i in indices])
        if len(poly) >= 3:
            polygons.append(poly)
    return polygons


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


def make_mask_rgba(
    size: Tuple[int, int],
    polygons: Sequence[Polygon],
    padding: int,
    feather_radius: float = FEATHER_RADIUS,
):
    """White RGB with feathered alpha for the region; transparent elsewhere."""
    from PIL import Image

    alpha = make_mask_alpha(size, polygons, padding, feather_radius)
    mask = Image.new("RGBA", size, (255, 255, 255, 0))
    mask.putalpha(alpha)
    return mask


def compute_geometry(
    landmarks: Sequence[Sequence[float]],
    width: int,
    height: int,
) -> Dict[str, Any]:
    if len(landmarks) < LANDMARK_COUNT:
        raise ValueError(f"Expected {LANDMARK_COUNT} landmarks, got {len(landmarks)}")

    eye_polygons = build_eye_polygons(landmarks)
    mouth_polygons = build_mouth_polygons(landmarks)
    if not eye_polygons:
        raise ValueError("Eye landmark group is degenerate")
    if not mouth_polygons:
        raise ValueError("Mouth landmark group is degenerate")

    eye_points = [p for poly in eye_polygons for p in poly]
    mouth_points = [p for poly in mouth_polygons for p in poly]
    return {
        "eyes": {
            "landmark_bbox": clamp_bbox(eye_points, width, height),
            "polygons": [[[x, y] for x, y in poly] for poly in eye_polygons],
        },
        "mouth": {
            "landmark_bbox": clamp_bbox(mouth_points, width, height),
            "polygons": [[[x, y] for x, y in poly] for poly in mouth_polygons],
        },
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
    eye_mask_bbox: Sequence[int] | None = None,
    mouth_mask_bbox: Sequence[int] | None = None,
) -> Dict[str, Any]:
    if len(landmarks) != LANDMARK_COUNT:
        raise ValueError(f"Expected {LANDMARK_COUNT} landmarks, got {len(landmarks)}")
    if geometry is None:
        geometry = compute_geometry(landmarks, width, height)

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
        "padding": int(padding),
        "feather_radius": float(FEATHER_RADIUS),
        "bbox_convention": "inclusive_pixel_xyxy",
        "detector_confidence": round(float(confidence), 6),
        "face_bbox": [round(float(v), 3) for v in face_bbox],
        "landmark_confidence": {
            "min": round(min(scores), 6),
            "mean": round(sum(scores) / len(scores), 6),
            "max": round(max(scores), 6),
        },
        "landmarks": landmark_entries,
        "eyes": {
            "landmark_bbox": geometry["eyes"]["landmark_bbox"],
            "mask_bbox": list(eye_mask_bbox) if eye_mask_bbox is not None else None,
            "polygons": geometry["eyes"]["polygons"],
        },
        "mouth": {
            "landmark_bbox": geometry["mouth"]["landmark_bbox"],
            "mask_bbox": list(mouth_mask_bbox) if mouth_mask_bbox is not None else None,
            "polygons": geometry["mouth"]["polygons"],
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


def build_preview(
    rgba_image,
    eye_polygons: Sequence[Polygon],
    mouth_polygons: Sequence[Polygon],
    landmarks: Sequence[Sequence[float]],
    eye_mask_alpha,
    mouth_mask_alpha,
):
    from PIL import Image, ImageDraw, ImageFilter

    preview = composite_on_white(rgba_image).convert("RGB")

    def add_mask_edges(alpha_image, color: Tuple[int, int, int]) -> None:
        edges = alpha_image.filter(ImageFilter.FIND_EDGES).point(
            lambda value: 255 if value > 0 else 0
        )
        color_layer = Image.new("RGB", preview.size, color)
        preview.paste(color_layer, mask=edges)

    add_mask_edges(eye_mask_alpha, (0, 200, 255))
    add_mask_edges(mouth_mask_alpha, (255, 60, 60))

    draw = ImageDraw.Draw(preview)
    for polygon in eye_polygons:
        if len(polygon) >= 2:
            draw.line(list(polygon) + [polygon[0]], fill=(0, 140, 255), width=2)
    for polygon in mouth_polygons:
        if len(polygon) >= 2:
            draw.line(list(polygon) + [polygon[0]], fill=(220, 30, 30), width=2)

    for index, point in enumerate(landmarks):
        x, y = float(point[0]), float(point[1])
        if index in EYE_LANDMARK_GROUPS["left_eye"] or index in EYE_LANDMARK_GROUPS["right_eye"]:
            color = (0, 230, 80)
        elif index in MOUTH_LANDMARK_GROUP:
            color = (255, 200, 0)
        elif index == NOSE[0]:
            color = (255, 0, 255)
        else:
            color = (255, 255, 255)
        draw.ellipse((x - 3, y - 3, x + 3, y + 3), fill=color, outline=(0, 0, 0))
        draw.text((x + 4, y - 4), str(index), fill=(0, 0, 0))
    return preview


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
    padding = int(args.padding)
    if padding < 0:
        raise ToolError("--padding must be >= 0.")
    if not input_path.is_file():
        raise ToolError(f"Input image not found: {input_path}")

    rgba_image = load_input_rgba(input_path)
    width, height = rgba_image.size
    size = (width, height)

    device = resolve_device(args.device)
    confidence, landmarks, face_bbox = detect_face(rgba_image, device)

    geometry = compute_geometry(landmarks, width, height)
    eye_polygons = [
        [(float(x), float(y)) for x, y in poly]
        for poly in geometry["eyes"]["polygons"]
    ]
    mouth_polygons = [
        [(float(x), float(y)) for x, y in poly]
        for poly in geometry["mouth"]["polygons"]
    ]

    eye_binary = make_region_binary(size, eye_polygons, padding)
    mouth_binary = make_region_binary(size, mouth_polygons, padding)
    eye_alpha = feather_alpha(eye_binary, FEATHER_RADIUS)
    mouth_alpha = feather_alpha(mouth_binary, FEATHER_RADIUS)
    eye_mask = make_mask_rgba(size, eye_polygons, padding, FEATHER_RADIUS)
    mouth_mask = make_mask_rgba(size, mouth_polygons, padding, FEATHER_RADIUS)

    eye_mask_bbox = alpha_bbox(eye_binary)
    mouth_mask_bbox = alpha_bbox(mouth_binary)
    if eye_mask_bbox is None or mouth_mask_bbox is None:
        raise DetectionError("Detected landmarks produced an empty eye or mouth mask.")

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
        eye_mask_bbox=eye_mask_bbox,
        mouth_mask_bbox=mouth_mask_bbox,
    )
    preview = build_preview(
        rgba_image,
        eye_polygons,
        mouth_polygons,
        landmarks,
        eye_alpha,
        mouth_alpha,
    )

    out_dir.mkdir(parents=True, exist_ok=True)
    eye_mask.save(out_dir / "eyes_mask.png")
    mouth_mask.save(out_dir / "mouth_mask.png")
    preview.save(out_dir / "preview.png")
    write_parts_json(out_dir / "parts.json", document)

    print(
        f"[{TOOL_NAME}] detected face confidence={confidence:.4f} "
        f"canvas={width}x{height} -> {out_dir}"
    )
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
