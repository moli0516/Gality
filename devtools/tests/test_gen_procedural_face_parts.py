# Procedural face-part generator unit tests.
#
# Run from repo root with system Python (Pillow/numpy only):
#   python3 devtools/tests/test_gen_procedural_face_parts.py
# Also runs under ~/gality_venvs/face_parts/bin/python.

from __future__ import annotations

import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS_DIR = ROOT / "devtools" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import gen_procedural_face_parts as gpf  # noqa: E402

CANVAS_SIZE = (240, 300)
SKIN_COLOR = (235, 190, 170)
LASH_COLOR = (55, 35, 30)
LOWER_LID_COLOR = (75, 50, 45)
IRIS_COLOR = (40, 100, 220)
LIP_COLOR = (190, 95, 105)


def synthetic_landmarks():
    points = [(120.0, 100.0)] * 28
    # Eyebrows / background landmarks are not used by the generator.
    points[5:8] = [(82.0, 88.0), (96.0, 84.0), (110.0, 88.0)]
    points[8:11] = [(132.0, 88.0), (146.0, 84.0), (158.0, 88.0)]
    points[11:17] = [
        (82.0, 108.0), (96.0, 100.0), (110.0, 107.0),
        (108.0, 118.0), (96.0, 120.0), (82.0, 116.0),
    ]
    points[17:23] = [
        (132.0, 107.0), (146.0, 100.0), (158.0, 108.0),
        (158.0, 116.0), (146.0, 120.0), (132.0, 118.0),
    ]
    points[23] = (120.0, 135.0)
    points[24:28] = [
        (102.0, 158.0), (118.0, 156.0), (138.0, 152.0), (118.0, 160.0),
    ]
    points[0:5] = [
        (70.0, 120.0), (80.0, 190.0), (120.0, 215.0),
        (160.0, 190.0), (170.0, 120.0),
    ]
    return points


def _make_mask(size, boxes):
    mask = Image.new("L", size, 0)
    draw = ImageDraw.Draw(mask)
    for box in boxes:
        draw.rectangle(box, fill=255)
    rgba = Image.new("RGBA", size, (255, 255, 255, 0))
    rgba.putalpha(mask)
    return rgba


def make_workspace(tmp: Path, usable: bool = True, stem: str = "synthetic_face"):
    base_path = tmp / f"{stem}.png"
    base = Image.new("RGBA", CANVAS_SIZE, (255, 255, 255, 255))
    draw = ImageDraw.Draw(base)
    draw.rectangle((55, 55, 185, 230), fill=SKIN_COLOR + (255,))
    # Hair at the top; a few dark strands inside the skin-sampling patch.
    draw.rectangle((55, 55, 185, 80), fill=(20, 20, 20, 255))
    draw.rectangle((84, 123, 108, 132), fill=(15, 15, 15, 255))
    # Eyelid/lash clues and lip line clues for color sampling.
    draw.ellipse((88, 102, 106, 118), fill=IRIS_COLOR + (255,))
    draw.ellipse((136, 102, 154, 118), fill=IRIS_COLOR + (255,))
    draw.line([(82, 108), (96, 100), (110, 107)], fill=LASH_COLOR + (255,), width=5)
    draw.line([(132, 107), (146, 100), (158, 108)], fill=LASH_COLOR + (255,), width=5)
    draw.line([(82, 116), (96, 120), (108, 118)], fill=LOWER_LID_COLOR + (255,), width=2)
    draw.line([(132, 118), (146, 120), (158, 116)], fill=LOWER_LID_COLOR + (255,), width=2)
    draw.line([(102, 158), (118, 156), (138, 152)], fill=LIP_COLOR + (255,), width=3)
    draw.line([(102, 158), (118, 160), (138, 152)], fill=LIP_COLOR + (255,), width=2)
    base.save(base_path)

    parts_dir = tmp / "parts"
    parts_dir.mkdir(parents=True, exist_ok=True)
    _make_mask(CANVAS_SIZE, [(75, 95, 115, 125)]).save(parts_dir / "eye_left_mask.png")
    _make_mask(CANVAS_SIZE, [(127, 95, 165, 125)]).save(parts_dir / "eye_right_mask.png")
    _make_mask(CANVAS_SIZE, [(90, 145, 150, 190)]).save(parts_dir / "mouth_open_mask.png")

    land = synthetic_landmarks()
    points = {"eye_left": land[11:17], "eye_right": land[17:23], "mouth": land[24:28]}
    mouth_width = int(max(p[0] for p in points["mouth"]) - min(p[0] for p in points["mouth"]) + 1)
    quality = "ok" if usable else "review"
    parts = {
        "usable_for_parts": usable,
        "landmarks": [
            {"index": i, "x": x, "y": y, "confidence": 0.95}
            for i, (x, y) in enumerate(land)
        ],
        "eyes": {
            "eye_left": {"mask_file": "eye_left_mask.png", "quality": quality},
            "eye_right": {"mask_file": "eye_right_mask.png", "quality": "ok"},
        },
        "mouth": {
            "mask_file": "mouth_mask.png",
            "quality": "ok",
            "extension": {"mouth_width_px": mouth_width},
        },
        "mouth_open": {"mask_file": "mouth_open_mask.png", "quality": "ok"},
    }
    parts_json = parts_dir / "parts.json"
    parts_json.write_text(json.dumps(parts, indent=2), encoding="utf-8")
    return base_path, parts_json


class ProceduralFacePartTests(unittest.TestCase):
    def _run(self, argv):
        stdout = io.StringIO()
        stderr = io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = gpf.main(argv)
        return code, stdout.getvalue(), stderr.getvalue()

    def test_cli_output_names_canvas_size_and_mask_clipping(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            base_path, parts_json = make_workspace(tmp_path)
            out_dir = tmp_path / "out"
            code, _, stderr = self._run([
                str(base_path),
                "--parts-json", str(parts_json),
                "--out-dir", str(out_dir),
                "--mouth-open-ratio", "0.5",
            ])
            self.assertEqual(code, 0, stderr)
            blink_path = out_dir / "synthetic_face_blink.png"
            mouth_path = out_dir / "synthetic_face_mouth_open.png"
            self.assertTrue(blink_path.is_file())
            self.assertTrue(mouth_path.is_file())
            self.assertEqual(sorted(p.name for p in out_dir.iterdir()), [
                "synthetic_face_blink.png",
                "synthetic_face_mouth_open.png",
            ])

            blink = Image.open(blink_path)
            mouth = Image.open(mouth_path)
            self.assertEqual(blink.size, CANVAS_SIZE)
            self.assertEqual(mouth.size, CANVAS_SIZE)
            self.assertEqual(blink.mode, "RGBA")
            self.assertEqual(mouth.mode, "RGBA")

            blink_alpha = np.asarray(blink.getchannel("A"))
            left_alpha = np.asarray(Image.open(
                parts_json.parent / "eye_left_mask.png"
            ).convert("RGBA").getchannel("A"))
            right_alpha = np.asarray(Image.open(
                parts_json.parent / "eye_right_mask.png"
            ).convert("RGBA").getchannel("A"))
            mouth_alpha = np.asarray(mouth.getchannel("A"))
            mouth_mask_alpha = np.asarray(Image.open(
                parts_json.parent / "mouth_open_mask.png"
            ).convert("RGBA").getchannel("A"))

            allowed_blink = (left_alpha > 0) | (right_alpha > 0)
            self.assertTrue(np.all(blink_alpha[~allowed_blink] == 0))
            self.assertTrue(np.any(blink_alpha[allowed_blink] > 0))
            self.assertTrue(np.all(mouth_alpha[mouth_mask_alpha == 0] == 0))
            self.assertTrue(np.any(mouth_alpha[mouth_mask_alpha > 0] > 0))
            self.assertEqual(blink.getpixel((0, 0))[3], 0)
            self.assertEqual(mouth.getpixel((0, 0))[3], 0)

    def test_skin_sampling_ignores_dark_pixels(self):
        base_path, _ = make_workspace(Path(tempfile.mkdtemp()))
        base = Image.open(base_path).convert("RGBA")
        color = gpf.sample_skin_color(base, synthetic_landmarks()[11:17])
        self.assertGreater(color[0], 180, color)
        self.assertGreater(color[1], 140, color)
        self.assertGreater(color[2], 120, color)
        self.assertNotEqual(color, LASH_COLOR)

    def test_refuses_overwrite_without_force(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            base_path, parts_json = make_workspace(tmp_path)
            out_dir = tmp_path / "out"
            args = [
                str(base_path),
                "--parts-json", str(parts_json),
                "--out-dir", str(out_dir),
            ]
            code, _, stderr = self._run(args)
            self.assertEqual(code, 0, stderr)
            blink_path = out_dir / "synthetic_face_blink.png"
            before = blink_path.read_bytes()

            code, _, stderr = self._run(args)
            self.assertNotEqual(code, 0)
            self.assertIn("Refusing to overwrite", stderr)
            self.assertEqual(blink_path.read_bytes(), before)

            code, _, stderr = self._run(args + ["--force"])
            self.assertEqual(code, 0, stderr)
            self.assertTrue(blink_path.is_file())

    def test_refuses_when_usable_for_parts_false(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            base_path, parts_json = make_workspace(tmp_path, usable=False)
            out_dir = tmp_path / "out"
            code, _, stderr = self._run([
                str(base_path),
                "--parts-json", str(parts_json),
                "--out-dir", str(out_dir),
            ])
            self.assertNotEqual(code, 0)
            self.assertIn("usable_for_parts", stderr)
            self.assertIn("eye_left", stderr)
            self.assertFalse(out_dir.exists())
            self.assertEqual(list(tmp_path.glob("synthetic_face_*.png")), [])

    def test_mouth_geometry_ratio_and_curve(self):
        points = synthetic_landmarks()[24:28]
        geometry = gpf.mouth_geometry(points, 37.0, 0.5)
        upper_mid = geometry["upper_curve"][len(geometry["upper_curve"]) // 2]
        lower_mid = geometry["lower_curve"][len(geometry["lower_curve"]) // 2]
        self.assertAlmostEqual(lower_mid[1] - upper_mid[1], 37.0 * 0.5, places=3)
        self.assertEqual(geometry["open_height"], 37.0 * 0.5)
        curve, flick = gpf.blink_geometry(synthetic_landmarks()[11:17], True)
        self.assertGreater(len(curve), 3)
        self.assertLess(flick[1][0], flick[0][0])

    def test_color_shading_helpers(self):
        lip = (190, 95, 105)
        interior = gpf.mouth_interior_color(lip)
        tongue = gpf.tongue_color(lip)
        self.assertLess(sum(interior), sum(lip))
        self.assertGreater(sum(tongue), sum(interior))
        self.assertGreater(interior[0], interior[1])

    def test_curve2_fill_covers_lash_band_and_alpha_clipped(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            base_path, parts_json = make_workspace(tmp_path)
            base = Image.open(base_path).convert("RGBA")
            landmarks = synthetic_landmarks()
            left_points = landmarks[11:17]
            right_points = landmarks[17:23]
            left_alpha = Image.open(
                parts_json.parent / "eye_left_mask.png"
            ).convert("RGBA").getchannel("A")
            right_alpha = Image.open(
                parts_json.parent / "eye_right_mask.png"
            ).convert("RGBA").getchannel("A")
            left_mask_bool = np.asarray(left_alpha) > 0

            fill = gpf.compute_eye_fill_region(base, left_points, left_alpha)
            rgb = np.asarray(base)[:, :, :3]
            lash_pixels = np.all(rgb == np.array(LASH_COLOR, dtype=np.uint8), axis=2)
            lash_pixels &= left_mask_bool
            self.assertTrue(np.any(lash_pixels))
            self.assertTrue(np.all(fill[lash_pixels]))
            lower_pixels = np.all(
                rgb == np.array(LOWER_LID_COLOR, dtype=np.uint8), axis=2
            ) & left_mask_bool
            self.assertTrue(np.any(lower_pixels))
            self.assertTrue(np.all(fill[lower_pixels]))

            allowed = left_mask_bool | (np.asarray(right_alpha) > 0)
            for method in ("curve2", "squash"):
                part = gpf.render_blink_part(
                    base,
                    left_points,
                    right_points,
                    left_alpha,
                    right_alpha,
                    blink_method=method,
                    squash_ratio=0.18,
                )
                self.assertEqual(part.size, base.size)
                alpha = np.asarray(part.getchannel("A"))
                self.assertTrue(np.all(alpha[~allowed] == 0))
                self.assertTrue(np.any(alpha[allowed] > 0))

    def test_curve2_parameters_match_both_eyes(self):
        with tempfile.TemporaryDirectory() as tmp:
            base_path, parts_json = make_workspace(Path(tmp))
            base = Image.open(base_path).convert("RGBA")
            landmarks = synthetic_landmarks()
            left_points = landmarks[11:17]
            right_points = landmarks[17:23]
            left_alpha = Image.open(
                parts_json.parent / "eye_left_mask.png"
            ).convert("RGBA").getchannel("A")
            right_alpha = Image.open(
                parts_json.parent / "eye_right_mask.png"
            ).convert("RGBA").getchannel("A")
            params = gpf.curve2_parameters(
                base, left_points, right_points, left_alpha, right_alpha
            )
            self.assertEqual(gpf.CURVE2_THICKNESS_SCALE, 0.6)
            self.assertEqual(params["thickness_scale"], 0.6)
            self.assertGreater(params["thickness_px"], 0)
            self.assertAlmostEqual(
                params["thickness_px"],
                max(1.5, params["measured_thickness_px"] * 0.6),
                places=6,
            )
            self.assertEqual(
                params["per_eye_thickness_px"]["eye_left"],
                params["per_eye_thickness_px"]["eye_right"],
            )
            self.assertEqual(
                params["per_eye_thickness_px"]["eye_left"],
                params["thickness_px"],
            )
            self.assertEqual(params["per_eye_drop_ratio"]["eye_left"], gpf.CURVE2_DROP_RATIO)
            self.assertEqual(params["per_eye_drop_ratio"]["eye_right"], gpf.CURVE2_DROP_RATIO)
            self.assertEqual(params["per_eye_drop_px"]["eye_left"], params["drop_px"])
            self.assertEqual(params["per_eye_drop_px"]["eye_right"], params["drop_px"])
            self.assertEqual(
                params["per_eye_arc_curvature_px"]["eye_left"],
                params["per_eye_arc_curvature_px"]["eye_right"],
            )
            self.assertAlmostEqual(
                params["drop_px"],
                params["baseline_eye_height_px"] * gpf.CURVE2_DROP_RATIO,
                places=6,
            )

            scaled = gpf.curve2_parameters(
                base,
                left_points,
                right_points,
                left_alpha,
                right_alpha,
                thickness_scale=0.5,
            )
            self.assertEqual(scaled["thickness_scale"], 0.5)
            self.assertAlmostEqual(
                scaled["thickness_px"],
                max(1.5, scaled["measured_thickness_px"] * 0.5),
                places=6,
            )

            for points, side in ((left_points, "eye_left"), (right_points, "eye_right")):
                upper = gpf.upper_lid_curve(points)
                curve = params["lines"][side]["curve"]
                flick = params["lines"][side]["flick"]
                self.assertAlmostEqual(
                    curve[0][1] - upper[0][1], params["drop_px"], places=6
                )
                self.assertAlmostEqual(
                    curve[-1][1] - upper[-1][1], params["drop_px"], places=6
                )
                chord_mid_y = (curve[0][1] + curve[-1][1]) / 2.0
                midpoint = curve[len(curve) // 2]
                self.assertAlmostEqual(
                    midpoint[1] - chord_mid_y, params["arc_curvature_px"], places=4
                )
                self.assertGreaterEqual(len(flick), 2)

    def test_default_blink_method_is_curve2_and_feather_radius(self):
        self.assertEqual(gpf.DEFAULT_BLINK_METHOD, "curve2")
        self.assertEqual(gpf.FILL_FEATHER_RADIUS, 2.0)
        with tempfile.TemporaryDirectory() as tmp:
            base_path, parts_json = make_workspace(Path(tmp))
            base = Image.open(base_path).convert("RGBA")
            landmarks = synthetic_landmarks()
            left_points = landmarks[11:17]
            right_points = landmarks[17:23]
            left_alpha = Image.open(
                parts_json.parent / "eye_left_mask.png"
            ).convert("RGBA").getchannel("A")
            right_alpha = Image.open(
                parts_json.parent / "eye_right_mask.png"
            ).convert("RGBA").getchannel("A")
            default_part = gpf.render_blink_part(
                base, left_points, right_points, left_alpha, right_alpha
            )
            curve2_part = gpf.render_blink_part(
                base,
                left_points,
                right_points,
                left_alpha,
                right_alpha,
                blink_method="curve2",
            )
            self.assertEqual(
                np.asarray(default_part).tobytes(),
                np.asarray(curve2_part).tobytes(),
            )

        fill = np.zeros((40, 40), dtype=bool)
        fill[10:30, 10:30] = True
        mask = Image.new("L", (40, 40), 255)
        layer = gpf._build_skin_fill_layer(
            Image.new("RGBA", (40, 40), (255, 255, 255, 255)),
            fill,
            mask,
            (235, 190, 170),
        )
        alpha = np.asarray(layer.getchannel("A"))
        self.assertEqual(int(alpha[20, 20]), 255)
        self.assertEqual(int(alpha[2, 2]), 0)
        self.assertTrue(any(0 < value < 255 for value in set(alpha.tobytes())))

    def test_squash_drops_iris_colored_pixels(self):
        with tempfile.TemporaryDirectory() as tmp:
            base_path, parts_json = make_workspace(Path(tmp))
            base = Image.open(base_path).convert("RGBA")
            landmarks = synthetic_landmarks()
            left_points = landmarks[11:17]
            right_points = landmarks[17:23]
            left_alpha = Image.open(
                parts_json.parent / "eye_left_mask.png"
            ).convert("RGBA").getchannel("A")
            right_alpha = Image.open(
                parts_json.parent / "eye_right_mask.png"
            ).convert("RGBA").getchannel("A")
            lash_color = gpf.sample_lash_color(base, left_points)
            iris_sample = np.array([[[*IRIS_COLOR]]], dtype=np.uint8)
            lash_sample = np.array([[[*LASH_COLOR]]], dtype=np.uint8)
            self.assertFalse(bool(gpf.lash_like_mask(iris_sample, lash_color)[0, 0]))
            self.assertTrue(bool(gpf.lash_like_mask(lash_sample, lash_color)[0, 0]))

            part = gpf.render_blink_part(
                base,
                left_points,
                right_points,
                left_alpha,
                right_alpha,
                blink_method="squash",
                squash_ratio=0.18,
            )
            pixels = np.asarray(part)
            opaque = pixels[:, :, 3] > 8
            self.assertTrue(np.any(opaque))
            rgb = pixels[:, :, :3].astype(np.int32)
            iris_distance = np.abs(rgb - np.array(IRIS_COLOR, dtype=np.int32)).sum(axis=2)
            self.assertFalse(np.any(opaque & (iris_distance < 40)))
            blue_dominant = opaque & (rgb[:, :, 2] > rgb[:, :, 0] + 50) & (rgb[:, :, 2] > 140)
            self.assertFalse(np.any(blue_dominant))

    def test_cli_parse_blink_method_options(self):
        args = gpf.parse_args([
            "base.png", "--parts-json", "parts.json", "--out-dir", "out",
            "--blink-method", "squash", "--squash-ratio", "0.2",
            "--curve2-thickness-scale", "0.45", "--blink-only",
        ])
        self.assertEqual(args.blink_method, "squash")
        self.assertEqual(args.squash_ratio, 0.2)
        self.assertEqual(args.curve2_thickness_scale, 0.45)
        self.assertTrue(args.blink_only)
        defaults = gpf.parse_args([
            "base.png", "--parts-json", "parts.json", "--out-dir", "out",
        ])
        self.assertEqual(defaults.blink_method, "curve2")
        self.assertEqual(defaults.curve2_thickness_scale, 0.6)
        self.assertFalse(defaults.blink_only)
        self.assertEqual(defaults.squash_ratio, gpf.DEFAULT_SQUASH_RATIO)


if __name__ == "__main__":
    unittest.main(verbosity=2)
