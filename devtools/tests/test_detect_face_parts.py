# Face-part detector tool unit tests.
#
# Run from repo root with system Python (no ML deps needed for unit tests):
#   python3 devtools/tests/test_detect_face_parts.py
#
# The optional smoke test runs only when ML dependencies and the sample image
# are available (for example with ~/gality_venvs/face_parts/bin/python).

from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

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
    left_brow = [(75, 135), (100, 130), (125, 135)]
    right_brow = [(195, 135), (220, 130), (245, 135)]
    left_eye = [
        (80, 160), (100, 150), (120, 160),
        (120, 175), (100, 180), (80, 175),
    ]
    right_eye = [
        (200, 160), (220, 150), (240, 160),
        (240, 175), (220, 180), (200, 175),
    ]
    mouth = [(135, 250), (185, 255), (185, 265), (135, 270)]

    for offset, point in enumerate(left_brow):
        points[5 + offset] = (point[0], point[1], 0.96)
    for offset, point in enumerate(right_brow):
        points[8 + offset] = (point[0], point[1], 0.95)
    for offset, point in enumerate(left_eye):
        points[11 + offset] = (point[0], point[1], 0.98)
    for offset, point in enumerate(right_eye):
        points[17 + offset] = (point[0], point[1], 0.97)
    for offset, point in enumerate(mouth):
        points[24 + offset] = (point[0], point[1], 0.96)
    points[23] = (160.0, 220.0, 0.95)
    return points


def synthetic_landmarks_with_low_scores():
    points = synthetic_landmarks()
    points[12] = (points[12][0], points[12][1], 0.10)
    points[18] = (points[18][0], points[18][1], 0.20)
    points[25] = (points[25][0], points[25][1], 0.25)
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
        self.assertEqual(
            geometry["eyes"]["eye_left"]["landmark_bbox"], [80, 150, 120, 180]
        )
        self.assertEqual(
            geometry["eyes"]["eye_right"]["landmark_bbox"], [200, 150, 240, 180]
        )
        self.assertEqual(
            geometry["eyes"]["eye_left"]["image_side"], "image-left"
        )
        self.assertEqual(
            geometry["eyes"]["eye_right"]["image_side"], "image-right"
        )

    def test_separate_eye_polygon_masks_and_include_brows(self):
        landmarks = synthetic_landmarks()
        default_geometry = dfp.compute_geometry(landmarks, 400, 400)
        brow_geometry = dfp.compute_geometry(landmarks, 400, 400, include_brows=True)

        left_default = default_geometry["eyes"]["eye_left"]
        right_default = default_geometry["eyes"]["eye_right"]
        self.assertEqual(left_default["eyebrow_landmarks_used"], [])
        self.assertEqual(right_default["eyebrow_landmarks_used"], [])
        # Each mask is built from its own hull, not the union bounding rectangle.
        self.assertEqual(len(left_default["polygons"]), 1)
        self.assertEqual(len(right_default["polygons"]), 1)
        self.assertNotEqual(left_default["polygons"], right_default["polygons"])

        left_brow = brow_geometry["eyes"]["eye_left"]
        right_brow = brow_geometry["eyes"]["eye_right"]
        self.assertEqual(left_brow["eyebrow_landmarks_used"], [5, 6, 7])
        self.assertEqual(right_brow["eyebrow_landmarks_used"], [8, 9, 10])
        self.assertEqual(left_brow["landmarks_used"], [5, 6, 7, 11, 12, 13, 14, 15, 16])
        self.assertEqual(right_brow["landmarks_used"], [8, 9, 10, 17, 18, 19, 20, 21, 22])
        # Eyebrow hulls are unioned as a separate polygon, expanding the bbox up.
        self.assertEqual(len(left_brow["polygons"]), 2)
        self.assertEqual(len(right_brow["polygons"]), 2)
        self.assertEqual(left_brow["landmark_bbox"], [75, 130, 125, 180])
        self.assertEqual(right_brow["landmark_bbox"], [195, 130, 245, 180])

        size = (400, 400)
        left_bbox = dfp.alpha_bbox(dfp.make_region_binary(
            size, left_brow["polygons"], 0
        ))
        right_bbox = dfp.alpha_bbox(dfp.make_region_binary(
            size, right_brow["polygons"], 0
        ))
        self.assertIsNotNone(left_bbox)
        self.assertIsNotNone(right_bbox)
        self.assertLess(left_bbox[2], right_bbox[0])

    def test_padding_option_resolution(self):
        self.assertEqual(dfp.resolve_mask_paddings(4, None, None), (4, 4, 4))
        self.assertEqual(dfp.resolve_mask_paddings(4, 2, 7), (4, 2, 7))
        self.assertEqual(dfp.resolve_mask_paddings(0, None, 3), (0, 0, 3))
        with self.assertRaises(ValueError):
            dfp.resolve_mask_paddings(4, -1, None)
        with self.assertRaises(ValueError):
            dfp.resolve_mask_paddings(4, None, -1)

    def test_mouth_extension_defaults_and_clamping(self):
        geometry = dfp.compute_geometry(synthetic_landmarks(), 400, 400)
        mouth_bbox = geometry["mouth"]["landmark_bbox"]
        mouth_width = mouth_bbox[2] - mouth_bbox[0] + 1
        self.assertEqual(mouth_width, 51)

        defaults = dfp.resolve_mouth_extension(mouth_bbox, None, None)
        self.assertTrue(defaults["used_default_down"])
        self.assertTrue(defaults["used_default_side"])
        self.assertAlmostEqual(defaults["down_px"], 0.6 * mouth_width)
        self.assertAlmostEqual(defaults["side_px"], 0.15 * mouth_width)

        narrow = dfp.resolve_mouth_extension([135, 250, 140, 270], None, None)
        self.assertEqual(narrow["mouth_width_px"], 6)
        self.assertEqual(narrow["down_px"], 12.0)

        explicit = dfp.resolve_mouth_extension(mouth_bbox, 20, 5)
        self.assertEqual(explicit["down_px"], 20.0)
        self.assertEqual(explicit["side_px"], 5.0)
        self.assertFalse(explicit["used_default_down"])
        self.assertFalse(explicit["used_default_side"])
        with self.assertRaises(ValueError):
            dfp.resolve_mouth_extension(mouth_bbox, -1, 0)
        with self.assertRaises(ValueError):
            dfp.resolve_mouth_extension(mouth_bbox, 0, -1)

        mouth_polygons = geometry["mouth"]["polygons"]
        extended = dfp.extend_mouth_polygons(mouth_polygons, 20.0, 5.0, 400, 400)
        extended_bbox = dfp.polygons_bbox(extended)
        self.assertEqual(extended_bbox, [130, 250, 190, 290])

        clamped = dfp.extend_mouth_polygons(mouth_polygons, 400.0, 400.0, 400, 400)
        clamped_bbox = dfp.polygons_bbox(clamped)
        self.assertEqual(clamped_bbox, [0, 250, 399, 399])

    def test_bbox_xywh_output(self):
        self.assertEqual(dfp.bbox_to_xywh([10, 20, 19, 29]), [10, 20, 10, 10])
        self.assertEqual(dfp.bbox_to_xywh([5, 5, 5, 5]), [5, 5, 1, 1])
        self.assertEqual(dfp.bbox_to_xywh([0, 0, 863, 1151]), [0, 0, 864, 1152])

    def test_low_confidence_entries_warnings_and_quality(self):
        landmarks = synthetic_landmarks_with_low_scores()
        entries = dfp.collect_low_confidence(landmarks, 0.3)
        self.assertEqual([entry["index"] for entry in entries], [12, 18, 25])
        self.assertEqual(
            [entry["group"] for entry in entries], ["left eye", "right eye", "mouth"]
        )
        self.assertEqual(
            [entry["region"] for entry in entries], ["left_eye", "right_eye", "mouth"]
        )
        self.assertTrue(all(entry["min_score"] == 0.3 for entry in entries))

        warnings = dfp.low_confidence_warnings(entries, 0.3)
        self.assertEqual(len(warnings), 3)
        self.assertIn("left eye", warnings[0])
        self.assertIn("right eye", warnings[1])
        self.assertIn("mouth", warnings[2])
        self.assertIn("left_eye_top_1", warnings[0])
        self.assertIn("min-landmark-score 0.3", warnings[0])

        left_quality = dfp.region_quality_fields(
            "left eye", [entry for entry in entries if entry["region"] == "left_eye"], 0.3
        )
        right_quality = dfp.region_quality_fields(
            "right eye", [entry for entry in entries if entry["region"] == "right_eye"], 0.3
        )
        mouth_quality = dfp.region_quality_fields(
            "mouth", [entry for entry in entries if entry["region"] == "mouth"], 0.3
        )
        self.assertEqual(left_quality["quality"], "review")
        self.assertEqual(right_quality["quality"], "review")
        self.assertEqual(mouth_quality["quality"], "review")
        self.assertIn("left_eye_top_1", left_quality["quality_reason"])
        self.assertEqual(
            dfp.region_quality_fields("mouth", [], 0.3)["quality"], "ok"
        )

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
        size = (400, 400)
        geometry = dfp.compute_geometry(landmarks, size[0], size[1])
        eye_polygons = geometry["eyes"]["polygons"]
        mouth_polygons = geometry["mouth"]["polygons"]
        mouth_ext = dfp.resolve_mouth_extension(
            geometry["mouth"]["landmark_bbox"], None, None
        )
        mouth_open_polygons = dfp.extend_mouth_polygons(
            mouth_polygons, mouth_ext["down_px"], mouth_ext["side_px"],
            size[0], size[1],
        )

        def final_bbox(polygons, padding):
            _, alpha = dfp.render_mask_region(size, polygons, padding)
            return dfp.alpha_bbox(alpha)

        mask_bboxes = {
            "eyes": final_bbox(eye_polygons, 4),
            "eye_left": final_bbox(geometry["eyes"]["eye_left"]["polygons"], 4),
            "eye_right": final_bbox(geometry["eyes"]["eye_right"]["polygons"], 4),
            "mouth": final_bbox(mouth_polygons, 4),
            "mouth_open": final_bbox(mouth_open_polygons, 4),
        }
        document = dfp.build_parts_document(
            input_path="synthetic.png",
            width=size[0],
            height=size[1],
            landmarks=landmarks,
            confidence=0.987654,
            face_bbox=[70.0, 140.0, 250.0, 300.0],
            padding=4,
            eye_padding=2,
            mouth_padding=5,
            device="cpu",
            versions={
                "anime_face_detector": "0.1.0",
                "torch": "test",
                "pillow": "test",
                "python": "test",
            },
            geometry=geometry,
            mask_bboxes=mask_bboxes,
            include_brows=False,
            min_landmark_score=0.3,
            mouth_extension=mouth_ext,
            mouth_open_polygons=mouth_open_polygons,
        )
        self.assertEqual(document["tool"]["name"], "detect_face_parts")
        self.assertEqual(document["models"]["package_version"], "0.1.0")
        self.assertEqual(document["models"]["landmark_count"], 28)
        self.assertEqual(len(document["landmarks"]), 28)
        self.assertEqual(document["landmarks"][11]["name"], "left_eye_top_0")
        self.assertEqual(document["eyes"]["landmark_bbox"], [80, 150, 240, 180])
        self.assertEqual(document["mouth"]["landmark_bbox"], [135, 250, 185, 270])
        self.assertEqual(document["padding"], 4)
        self.assertEqual(document["eye_padding"], 2)
        self.assertEqual(document["mouth_padding"], 5)
        self.assertEqual(document["include_brows"], False)
        self.assertIn("means image-left", document["eyes"]["naming"])
        self.assertEqual(document["low_confidence"], [])
        self.assertIs(document["usable_for_parts"], True)
        self.assertIsInstance(document["notes"], list)
        self.assertTrue(any("drawing references only" in note for note in document["notes"]))
        self.assertTrue(any("passed the landmark confidence threshold" in note for note in document["notes"]))
        self.assertEqual(document["eyes"]["quality"], "ok")
        self.assertEqual(document["eyes"]["eye_left"]["quality"], "ok")
        self.assertEqual(document["eyes"]["eye_right"]["quality"], "ok")
        self.assertEqual(document["mouth"]["quality"], "ok")
        self.assertEqual(document["mouth_open"]["quality"], "ok")
        self.assertEqual(document["eyes"]["eye_left"]["image_side"], "image-left")
        self.assertEqual(document["eyes"]["eye_right"]["image_side"], "image-right")

        for region, key in (
            (document["eyes"], "eyes"),
            (document["eyes"]["eye_left"], "eye_left"),
            (document["eyes"]["eye_right"], "eye_right"),
            (document["mouth"], "mouth"),
            (document["mouth_open"], "mouth_open"),
        ):
            self.assertEqual(region["mask_bbox"], mask_bboxes[key])
            self.assertEqual(region["mask_bbox_xywh"], dfp.bbox_to_xywh(mask_bboxes[key]))
            self.assertEqual(
                region["mask_bbox_xywh"][2],
                region["mask_bbox"][2] - region["mask_bbox"][0] + 1,
            )
            self.assertEqual(
                region["mask_bbox_xywh"][3],
                region["mask_bbox"][3] - region["mask_bbox"][1] + 1,
            )
        self.assertEqual(document["mouth"]["mask_file"], "mouth_mask.png")
        self.assertEqual(document["mouth_open"]["mask_file"], "mouth_open_mask.png")
        self.assertEqual(document["eyes"]["mask_file"], "eyes_mask.png")
        self.assertEqual(document["eyes"]["eye_left"]["mask_file"], "eye_left_mask.png")
        self.assertEqual(document["eyes"]["eye_right"]["mask_file"], "eye_right_mask.png")
        self.assertTrue(document["mouth"]["extension"]["used_default_down"])
        self.assertAlmostEqual(
            document["mouth"]["extension"]["down_px"], 0.6 * 51
        )
        self.assertAlmostEqual(
            document["mouth"]["extension"]["side_px"], 0.15 * 51
        )
        self.assertEqual(document["detector_confidence"], 0.987654)

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "parts.json"
            dfp.write_parts_json(path, document)
            loaded = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(loaded["input"]["width"], 400)
        self.assertEqual(loaded["landmarks"][23]["name"], "nose")
        self.assertEqual(loaded["mouth"]["mask_bbox"], mask_bboxes["mouth"])
        self.assertEqual(loaded["mouth_open"]["mask_bbox_xywh"],
                         dfp.bbox_to_xywh(mask_bboxes["mouth_open"]))
        self.assertEqual(loaded["bbox_convention"], "inclusive_pixel_xyxy")

    def test_parts_document_low_confidence_quality(self):
        landmarks = synthetic_landmarks_with_low_scores()
        geometry = dfp.compute_geometry(landmarks, 400, 400)
        document = dfp.build_parts_document(
            input_path="synthetic.png",
            width=400,
            height=400,
            landmarks=landmarks,
            confidence=0.9,
            face_bbox=[0.0, 0.0, 10.0, 10.0],
            padding=4,
            device="cpu",
            versions={},
            geometry=geometry,
            min_landmark_score=0.3,
        )
        self.assertEqual(len(document["low_confidence"]), 3)
        self.assertEqual(document["eyes"]["eye_left"]["quality"], "review")
        self.assertEqual(document["eyes"]["eye_right"]["quality"], "review")
        self.assertEqual(document["mouth"]["quality"], "review")
        self.assertEqual(document["mouth_open"]["quality"], "review")
        self.assertIn("left_eye_top_1", document["eyes"]["eye_left"]["quality_reason"])
        self.assertIn("right_eye_top_1", document["eyes"]["eye_right"]["quality_reason"])
        self.assertIn("mouth_outline_1", document["mouth"]["quality_reason"])
        self.assertEqual(document["eyes"]["quality"], "review")
        self.assertIs(document["usable_for_parts"], False)
        self.assertIsInstance(document["notes"], list)
        self.assertTrue(any("Regions marked review:" in note for note in document["notes"]))
        self.assertTrue(any("usable_for_parts is false" in note for note in document["notes"]))
        self.assertEqual(
            dfp.region_quality_map(document),
            {
                "eye_left": "review",
                "eye_right": "review",
                "mouth": "review",
                "mouth_open": "review",
            },
        )
        self.assertEqual(
            dfp.collect_review_regions(dfp.region_quality_map(document)),
            ["eye_left", "eye_right", "mouth", "mouth_open"],
        )
        self.assertEqual(
            dfp.collect_review_regions({
                "eye_left": "ok",
                "eye_right": "review",
                "mouth": "ok",
                "mouth_open": "ok",
            }),
            ["eye_right"],
        )
        self.assertEqual(dfp.collect_review_regions({}), [])

    def _run_tool_with_fake_detection(self, landmarks, extra_args):
        from PIL import Image

        with tempfile.TemporaryDirectory() as tmp:
            input_path = Path(tmp) / "input.png"
            Image.new("RGBA", (400, 400), (255, 255, 255, 255)).save(input_path)
            out_dir = Path(tmp) / "out"
            argv = [
                str(input_path),
                "--out-dir",
                str(out_dir),
                "--padding",
                "4",
                "--device",
                "cpu",
                *extra_args,
            ]
            fake_versions = {
                "anime_face_detector": "0.1.0",
                "torch": "test",
                "pillow": "test",
                "python": "test",
            }
            stdout = io.StringIO()
            stderr = io.StringIO()
            with mock.patch.object(
                dfp,
                "detect_face",
                return_value=(0.9, landmarks, [70.0, 140.0, 250.0, 300.0]),
            ), mock.patch.object(
                dfp, "collect_versions", return_value=fake_versions
            ), contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
                exit_code = dfp.main(argv)
            document = None
            files = []
            if (out_dir / "parts.json").is_file():
                document = json.loads((out_dir / "parts.json").read_text(encoding="utf-8"))
                files = sorted(path.name for path in out_dir.iterdir())
            return exit_code, stdout.getvalue(), stderr.getvalue(), document, files

    def test_strict_mode_exit_codes_without_ml_dependencies(self):
        low_landmarks = synthetic_landmarks_with_low_scores()
        exit_code, _, stderr, document, files = self._run_tool_with_fake_detection(
            low_landmarks, ["--strict"]
        )
        self.assertEqual(exit_code, 2)
        self.assertIn("STRICT: quality review for region(s):", stderr)
        for region in ("eye_left", "eye_right", "mouth", "mouth_open"):
            self.assertIn(region, stderr)
        self.assertIn("usable_for_parts is false", stderr)
        self.assertIsNotNone(document)
        self.assertIs(document["usable_for_parts"], False)
        self.assertIn("parts.json", files)
        self.assertIn("eyes_mask.png", files)
        self.assertIn("overlay.png", files)

        exit_code, _, stderr, document, files = self._run_tool_with_fake_detection(
            low_landmarks, []
        )
        self.assertEqual(exit_code, 0)
        self.assertNotIn("STRICT:", stderr)
        self.assertIn("WARNING: low-confidence", stderr)
        self.assertIsNotNone(document)
        self.assertIs(document["usable_for_parts"], False)
        self.assertIn("parts.json", files)

        exit_code, _, stderr, document, _ = self._run_tool_with_fake_detection(
            synthetic_landmarks(), ["--strict"]
        )
        self.assertEqual(exit_code, 0)
        self.assertNotIn("STRICT:", stderr)
        self.assertIsNotNone(document)
        self.assertIs(document["usable_for_parts"], True)

    def test_strict_mode_lists_only_reviewed_regions(self):
        landmarks = synthetic_landmarks()
        landmarks[25] = (landmarks[25][0], landmarks[25][1], 0.1)
        exit_code, _, stderr, document, _ = self._run_tool_with_fake_detection(
            landmarks, ["--strict"]
        )
        self.assertEqual(exit_code, 2)
        self.assertIn("quality review for region(s): mouth, mouth_open", stderr)
        self.assertNotIn("eye_left", stderr)
        self.assertIsNotNone(document)
        self.assertIs(document["usable_for_parts"], False)

    def test_cli_parse_args_new_options(self):
        args = dfp.parse_args([
            "input.png", "--out-dir", "out",
            "--padding", "4",
            "--eye-padding", "2",
            "--mouth-padding", "7",
            "--include-brows",
            "--mouth-extend-down", "18",
            "--mouth-extend-side", "6.5",
            "--min-landmark-score", "0.4",
            "--device", "cpu",
        ])
        self.assertEqual(args.padding, 4)
        self.assertEqual(args.eye_padding, 2)
        self.assertEqual(args.mouth_padding, 7)
        self.assertTrue(args.include_brows)
        self.assertEqual(args.mouth_extend_down, 18.0)
        self.assertEqual(args.mouth_extend_side, 6.5)
        self.assertEqual(args.min_landmark_score, 0.4)
        self.assertEqual(args.device, "cpu")

        defaults = dfp.parse_args(["input.png", "--out-dir", "out"])
        self.assertEqual(defaults.padding, 4)
        self.assertIsNone(defaults.eye_padding)
        self.assertIsNone(defaults.mouth_padding)
        self.assertFalse(defaults.include_brows)
        self.assertIsNone(defaults.mouth_extend_down)
        self.assertIsNone(defaults.mouth_extend_side)
        self.assertEqual(defaults.min_landmark_score, 0.3)
        self.assertEqual(defaults.device, "auto")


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
                    "--eye-padding",
                    "2",
                    "--mouth-padding",
                    "5",
                    "--include-brows",
                    "--mouth-extend-down",
                    "20",
                    "--mouth-extend-side",
                    "6",
                    "--min-landmark-score",
                    "0.3",
                    "--strict",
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
            for name in (
                "eyes_mask.png",
                "eye_left_mask.png",
                "eye_right_mask.png",
                "mouth_mask.png",
                "mouth_open_mask.png",
                "preview.png",
                "overlay.png",
                "parts.json",
            ):
                self.assertTrue((out_dir / name).is_file(), f"missing {name}")
            document = json.loads((out_dir / "parts.json").read_text(encoding="utf-8"))
            self.assertEqual(document["input"]["width"], 864)
            self.assertEqual(document["input"]["height"], 1152)
            self.assertEqual(len(document["landmarks"]), 28)
            self.assertGreaterEqual(document["detector_confidence"], 0.5)
            self.assertEqual(document["eye_padding"], 2)
            self.assertEqual(document["mouth_padding"], 5)
            self.assertEqual(document["include_brows"], True)
            self.assertEqual(document["mouth"]["extension"]["down_px"], 20.0)
            self.assertEqual(document["mouth"]["extension"]["side_px"], 6.0)
            self.assertEqual(document["eyes"]["eye_left"]["quality"], "ok")
            self.assertEqual(document["eyes"]["eye_right"]["quality"], "ok")
            self.assertEqual(document["mouth"]["quality"], "ok")
            self.assertIs(document["usable_for_parts"], True)
            self.assertIsInstance(document["notes"], list)
            self.assertTrue(any("quality 'ok' only means" in note for note in document["notes"]))
            self.assertEqual(document["mouth_open"]["mask_bbox_xywh"][2] > 0, True)
            for region in (
                document["eyes"]["eye_left"],
                document["eyes"]["eye_right"],
                document["mouth"],
                document["mouth_open"],
            ):
                self.assertEqual(len(region["mask_bbox"]), 4)
                self.assertEqual(len(region["mask_bbox_xywh"]), 4)


if __name__ == "__main__":
    unittest.main(verbosity=2)
