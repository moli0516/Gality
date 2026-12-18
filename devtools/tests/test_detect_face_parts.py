# Face-part detector tool unit tests.
#
# Run from repo root with system Python (no ML deps needed for unit tests):
#   python3 devtools/tests/test_detect_face_parts.py
#
# The optional smoke test runs only when ML dependencies and the sample image
# are available (for example with ~/gality_venvs/face_parts/bin/python).

from __future__ import annotations

import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS_DIR = ROOT / "devtools" / "scripts"
TOOL = SCRIPTS_DIR / "detect_face_parts.py"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import detect_face_parts as dfp  # noqa: E402

SAMPLE_IMAGE = ROOT / "assets" / "characters" / "senior_normal.png"


def synthetic_landmarks():
    """28 synthetic landmarks with clear left/right eye and mouth groups."""
    points = [(0.0, 0.0, 0.99)] * 28
    left_eye = [
        (80, 160), (100, 150), (120, 160),
        (120, 175), (100, 180), (80, 175),
    ]
    right_eye = [
        (200, 160), (220, 150), (240, 160),
        (240, 175), (220, 180), (200, 175),
    ]
    mouth = [(135, 250), (185, 255), (185, 265), (135, 270)]

    for offset, point in enumerate(left_eye):
        points[11 + offset] = (point[0], point[1], 0.98)
    for offset, point in enumerate(right_eye):
        points[17 + offset] = (point[0], point[1], 0.97)
    for offset, point in enumerate(mouth):
        points[24 + offset] = (point[0], point[1], 0.96)
    points[23] = (160.0, 220.0, 0.95)
    return points


class DetectFacePartsGeometryTests(unittest.TestCase):
    def test_landmark_layout_matches_upstream_contours(self):
        self.assertEqual(dfp.LEFT_EYE_TOP, (11, 12, 13))
        self.assertEqual(dfp.LEFT_EYE_BOTTOM, (14, 15, 16))
        self.assertEqual(dfp.RIGHT_EYE_TOP, (17, 18, 19))
        self.assertEqual(dfp.RIGHT_EYE_BOTTOM, (20, 21, 22))
        self.assertEqual(dfp.NOSE, (23,))
        self.assertEqual(dfp.MOUTH_OUTLINE, (24, 25, 26, 27))
        self.assertEqual(dfp.LANDMARK_COUNT, 28)
        self.assertEqual(dfp.landmark_name(0), "face_bottom_outline_0")
        self.assertEqual(dfp.landmark_name(11), "left_eye_top_0")
        self.assertEqual(dfp.landmark_name(23), "nose")
        self.assertEqual(dfp.landmark_name(27), "mouth_outline_3")

    def test_synthetic_landmark_geometry_and_bboxes(self):
        landmarks = synthetic_landmarks()
        geometry = dfp.compute_geometry(landmarks, 400, 400)
        self.assertEqual(len(geometry["eyes"]["polygons"]), 2)
        self.assertEqual(len(geometry["mouth"]["polygons"]), 1)
        self.assertEqual(geometry["eyes"]["landmark_bbox"], [80, 150, 240, 180])
        self.assertEqual(geometry["mouth"]["landmark_bbox"], [135, 250, 185, 270])

    def test_bbox_clamping_and_expansion(self):
        landmarks = synthetic_landmarks()
        geometry = dfp.compute_geometry(landmarks, 200, 200)
        self.assertEqual(geometry["eyes"]["landmark_bbox"], [80, 150, 199, 180])
        self.assertEqual(geometry["mouth"]["landmark_bbox"], [135, 199, 185, 199])
        self.assertEqual(dfp.expand_bbox([2, 3, 10, 12], 5, 20, 20), [0, 0, 15, 17])
        self.assertEqual(dfp.expand_bbox([10, 10, 15, 15], 100, 20, 20), [0, 0, 19, 19])

    def test_padding_dilates_mask_by_exact_pixels(self):
        size = (300, 300)
        polygon = [(100, 100), (140, 100), (140, 130), (100, 130)]
        bbox0 = dfp.alpha_bbox(dfp.make_region_binary(size, [polygon], 0))
        bbox3 = dfp.alpha_bbox(dfp.make_region_binary(size, [polygon], 3))
        self.assertIsNotNone(bbox0)
        self.assertIsNotNone(bbox3)
        self.assertEqual(bbox3[0], bbox0[0] - 3)
        self.assertEqual(bbox3[1], bbox0[1] - 3)
        self.assertEqual(bbox3[2], bbox0[2] + 3)
        self.assertEqual(bbox3[3], bbox0[3] + 3)

        edge_polygon = [(0, 0), (10, 0), (10, 10), (0, 10)]
        edge_bbox = dfp.alpha_bbox(dfp.make_region_binary(size, [edge_polygon], 8))
        self.assertEqual(edge_bbox[0], 0)
        self.assertEqual(edge_bbox[1], 0)
        self.assertEqual(edge_bbox[2], 18)
        self.assertEqual(edge_bbox[3], 18)

    def test_feathering_and_rgba_mask_canvas(self):
        size = (200, 200)
        polygon = [(50, 50), (150, 50), (150, 150), (50, 150)]
        binary = dfp.make_region_binary(size, [polygon], 2)
        alpha = dfp.feather_alpha(binary, 2.0)
        self.assertEqual(alpha.size, size)
        self.assertEqual(alpha.getpixel((100, 100)), 255)
        self.assertEqual(alpha.getpixel((5, 5)), 0)
        values = set(alpha.tobytes())
        self.assertTrue(any(0 < value < 255 for value in values),
                        "feathered mask should contain intermediate alpha values")

        mask = dfp.make_mask_rgba(size, [polygon], 2, 2.0)
        self.assertEqual(mask.mode, "RGBA")
        self.assertEqual(mask.size, size)
        center = mask.getpixel((100, 100))
        outside = mask.getpixel((5, 5))
        self.assertEqual(center[:3], (255, 255, 255))
        self.assertEqual(center[3], 255)
        self.assertEqual(outside[:3], (255, 255, 255))
        self.assertEqual(outside[3], 0)

    def test_parts_json_writing_with_synthetic_landmarks(self):
        landmarks = synthetic_landmarks()
        geometry = dfp.compute_geometry(landmarks, 400, 400)
        eye_polygons = [[(x, y) for x, y in poly] for poly in geometry["eyes"]["polygons"]]
        mouth_polygons = [[(x, y) for x, y in poly] for poly in geometry["mouth"]["polygons"]]
        eye_bbox = dfp.alpha_bbox(dfp.make_region_binary((400, 400), eye_polygons, 4))
        mouth_bbox = dfp.alpha_bbox(dfp.make_region_binary((400, 400), mouth_polygons, 4))

        document = dfp.build_parts_document(
            input_path="synthetic.png",
            width=400,
            height=400,
            landmarks=landmarks,
            confidence=0.987654,
            face_bbox=[70.0, 140.0, 250.0, 300.0],
            padding=4,
            device="cpu",
            versions={
                "anime_face_detector": "0.1.0",
                "torch": "test",
                "pillow": "test",
                "python": "test",
            },
            geometry=geometry,
            eye_mask_bbox=eye_bbox,
            mouth_mask_bbox=mouth_bbox,
        )
        self.assertEqual(document["tool"]["name"], "detect_face_parts")
        self.assertEqual(document["models"]["package_version"], "0.1.0")
        self.assertEqual(document["models"]["landmark_count"], 28)
        self.assertEqual(len(document["landmarks"]), 28)
        self.assertEqual(document["landmarks"][11]["name"], "left_eye_top_0")
        self.assertEqual(document["eyes"]["landmark_bbox"], [80, 150, 240, 180])
        self.assertEqual(document["mouth"]["landmark_bbox"], [135, 250, 185, 270])
        self.assertEqual(document["eyes"]["mask_bbox"], [
            eye_bbox[0], eye_bbox[1], eye_bbox[2], eye_bbox[3]
        ])
        self.assertEqual(document["detector_confidence"], 0.987654)

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "parts.json"
            dfp.write_parts_json(path, document)
            loaded = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(loaded["input"]["width"], 400)
        self.assertEqual(loaded["landmarks"][23]["name"], "nose")
        self.assertEqual(loaded["mouth"]["mask_bbox"], mouth_bbox)
        self.assertEqual(loaded["bbox_convention"], "inclusive_pixel_xyxy")


def _ml_deps_available() -> bool:
    return all(
        importlib.util.find_spec(name) is not None
        for name in ("torch", "cv2", "anime_face_detector", "PIL")
    )


class DetectFacePartsSmokeTests(unittest.TestCase):
    @unittest.skipUnless(_ml_deps_available(), "ML dependencies not installed")
    @unittest.skipUnless(SAMPLE_IMAGE.is_file(), "senior_normal.png sample not available")
    def test_cli_smoke_on_senior_normal(self):
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp) / "out"
            env = os.environ.copy()
            env.setdefault("GALITY_FACE_DEVICE", "cpu")
            result = subprocess.run(
                [
                    sys.executable,
                    str(TOOL),
                    str(SAMPLE_IMAGE),
                    "--out-dir",
                    str(out_dir),
                    "--padding",
                    "4",
                    "--device",
                    env["GALITY_FACE_DEVICE"],
                ],
                cwd=str(ROOT),
                env=env,
                capture_output=True,
                text=True,
                timeout=600,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            for name in ("eyes_mask.png", "mouth_mask.png", "preview.png", "parts.json"):
                self.assertTrue((out_dir / name).is_file(), f"missing {name}")
            document = json.loads((out_dir / "parts.json").read_text(encoding="utf-8"))
            self.assertEqual(document["input"]["width"], 864)
            self.assertEqual(document["input"]["height"], 1152)
            self.assertEqual(len(document["landmarks"]), 28)
            self.assertGreaterEqual(document["detector_confidence"], 0.5)


if __name__ == "__main__":
    unittest.main(verbosity=2)
