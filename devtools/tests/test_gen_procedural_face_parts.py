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
    draw.line([(82, 108), (96, 100), (110, 107)], fill=LASH_COLOR + (255,), width=4)
    draw.line([(132, 107), (146, 100), (158, 108)], fill=LASH_COLOR + (255,), width=4)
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


if __name__ == "__main__":
    unittest.main(verbosity=2)
