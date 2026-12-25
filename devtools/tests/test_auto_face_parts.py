# Compiler auto-attach of blink/mouth parts by naming convention.
#
# Run from repo root:
#   python3 -m unittest discover -s devtools/tests -v

from __future__ import annotations

import contextlib
import hashlib
import io
import json
import os
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS_DIR = ROOT / "devtools" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import gality_compiler as gc  # noqa: E402


def write_png(path: Path) -> None:
    """Write a tiny valid 2x2 RGBA PNG."""
    path.parent.mkdir(parents=True, exist_ok=True)
    width = height = 2
    raw = b"".join(
        b"\x00" + bytes([255, 0, 0, 255]) * width for _ in range(height)
    )

    def chunk(tag: bytes, data: bytes) -> bytes:
        body = tag + data
        return (
            struct.pack(">I", len(data))
            + body
            + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)
        )

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


class AutoFacePartTests(unittest.TestCase):
    def compile_quiet(self, tmp: Path, source: str) -> tuple[dict, str]:
        out = io.StringIO()
        err = io.StringIO()
        old_cwd = os.getcwd()
        os.chdir(tmp)
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                result = gc.GalityCompiler().compile(source)
        finally:
            os.chdir(old_cwd)
        return result, out.getvalue() + err.getvalue()

    def write_base_with_parts(self, tmp: Path) -> None:
        write_png(tmp / "chars" / "base.png")
        write_png(tmp / "chars" / "base_blink.png")
        write_png(tmp / "chars" / "base_mouth_open.png")

    def test_derives_both_parts_for_every_slot(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            self.write_base_with_parts(tmp)

            source = """
@start n
[n]
char_left: chars/base.png
char_center: chars/base.png
char_right: chars/base.png
旁白: left, center, right
-> n2
[n2]
char: chars/base.png
旁白: char shorthand
-> n3
[n3]
char_center: chars/base.png
旁白: explicit center
-> n
"""
            result, output = self.compile_quiet(tmp, source)
            self.assertEqual(output, "")
            all_slots, shorthand, explicit_center = result["nodes"]
            for slot in ("left", "center", "right"):
                self.assertEqual(
                    all_slots.get(f"blink_{slot}"), "chars/base_blink.png",
                    f"all_slots blink_{slot}",
                )
                self.assertEqual(
                    all_slots.get(f"mouth_{slot}"), "chars/base_mouth_open.png",
                    f"all_slots mouth_{slot}",
                )
            for node in (shorthand, explicit_center):
                self.assertEqual(
                    node.get("blink_center"), "chars/base_blink.png",
                    f"{node['id']} blink_center",
                )
                self.assertEqual(
                    node.get("mouth_center"), "chars/base_mouth_open.png",
                    f"{node['id']} mouth_center",
                )
                self.assertNotIn("blink_left", node)
                self.assertNotIn("mouth_right", node)

    def test_only_blink_exists_derives_only_blink(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            write_png(tmp / "chars" / "base.png")
            write_png(tmp / "chars" / "base_blink.png")

            source = "[n]\nchar: chars/base.png\n旁白: hi\n-> n\n"
            result, output = self.compile_quiet(tmp, source)
            self.assertEqual(output, "")
            node = result["nodes"][0]
            self.assertEqual(node.get("blink_center"), "chars/base_blink.png")
            self.assertNotIn("mouth_center", node)

    def test_no_sibling_files_derives_nothing(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            write_png(tmp / "chars" / "base.png")

            source = "[n]\nchar: chars/base.png\n旁白: hi\n-> n\n"
            result, output = self.compile_quiet(tmp, source)
            self.assertEqual(output, "")
            node = result["nodes"][0]
            for key in (
                "blink_left", "blink_center", "blink_right",
                "mouth_left", "mouth_center", "mouth_right",
            ):
                self.assertNotIn(key, node)

    def test_explicit_parts_override_derived(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            self.write_base_with_parts(tmp)
            write_png(tmp / "chars" / "custom_blink.png")
            write_png(tmp / "chars" / "custom_mouth.png")

            source = """
@start a
[a]
char_left: chars/base.png
blink_left: chars/custom_blink.png
mouth_left: chars/custom_mouth.png
char: chars/base.png
blink: chars/custom_blink.png
mouth: chars/custom_mouth.png
旁白: explicit wins
-> b
[b]
char_center: chars/base.png
blink_center: chars/custom_blink.png
旁白: explicit blink, derived mouth
-> c
[c]
char_right: chars/base.png
mouth_right: chars/custom_mouth.png
旁白: derived blink, explicit mouth
-> a
"""
            result, _ = self.compile_quiet(tmp, source)
            left_node, center_node, right_node = result["nodes"]
            self.assertEqual(left_node.get("blink_left"), "chars/custom_blink.png")
            self.assertEqual(left_node.get("mouth_left"), "chars/custom_mouth.png")
            self.assertEqual(left_node.get("blink_center"), "chars/custom_blink.png")
            self.assertEqual(left_node.get("mouth_center"), "chars/custom_mouth.png")
            self.assertEqual(center_node.get("blink_center"), "chars/custom_blink.png")
            self.assertEqual(
                center_node.get("mouth_center"), "chars/base_mouth_open.png"
            )
            self.assertEqual(
                right_node.get("blink_right"), "chars/base_blink.png"
            )
            self.assertEqual(right_node.get("mouth_right"), "chars/custom_mouth.png")

    def test_explicit_empty_suppresses_one_part(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            self.write_base_with_parts(tmp)

            source = """
@start n
[n]
char_left: chars/base.png
blink_left:
char: chars/base.png
blink:
旁白: empty suppresses only blink
-> n
"""
            result, output = self.compile_quiet(tmp, source)
            self.assertEqual(output, "")
            node = result["nodes"][0]
            self.assertEqual(node.get("blink_left"), "")
            self.assertEqual(
                node.get("mouth_left"), "chars/base_mouth_open.png"
            )
            self.assertEqual(node.get("blink_center"), "")
            self.assertEqual(
                node.get("mouth_center"), "chars/base_mouth_open.png"
            )

    def test_node_without_base_gets_no_derivation(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            self.write_base_with_parts(tmp)

            source = """
@start n1
[n1]
char: chars/base.png
旁白: base node
-> n2
[n2]
旁白: no base directive
-> n1
"""
            result, _ = self.compile_quiet(tmp, source)
            first, second = result["nodes"]
            self.assertEqual(
                first.get("blink_center"), "chars/base_blink.png"
            )
            for key in (
                "blink_left", "blink_center", "blink_right",
                "mouth_left", "mouth_center", "mouth_right",
            ):
                self.assertNotIn(key, second)

    def test_matching_extension_is_used(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            write_png(tmp / "chars" / "pic.webp")
            write_png(tmp / "chars" / "pic_blink.webp")
            write_png(tmp / "chars" / "pic_mouth_open.webp")
            write_png(tmp / "chars" / "photo.jpg")
            write_png(tmp / "chars" / "photo_blink.jpg")
            write_png(tmp / "chars" / "photo_mouth_open.jpg")
            write_png(tmp / "chars" / "multi.png")
            write_png(tmp / "chars" / "multi_blink.webp")

            source = """
@start n1
[n1]
char: chars/pic.webp
旁白: webp
-> n2
[n2]
char: chars/photo.jpg
旁白: jpg
-> n3
[n3]
char: chars/multi.png
旁白: mismatched extension
-> n1
"""
            result, _ = self.compile_quiet(tmp, source)
            webp_node, jpg_node, mismatch_node = result["nodes"]
            self.assertEqual(
                webp_node.get("blink_center"), "chars/pic_blink.webp"
            )
            self.assertEqual(
                webp_node.get("mouth_center"), "chars/pic_mouth_open.webp"
            )
            self.assertEqual(
                jpg_node.get("blink_center"), "chars/photo_blink.jpg"
            )
            self.assertEqual(
                jpg_node.get("mouth_center"), "chars/photo_mouth_open.jpg"
            )
            self.assertNotIn("blink_center", mismatch_node)
            self.assertNotIn("mouth_center", mismatch_node)

    def test_case_sensitive_filename_match(self):
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            write_png(tmp / "chars" / "base.png")
            write_png(tmp / "chars" / "Base_Blink.png")

            source = "[n]\nchar: chars/base.png\n旁白: hi\n-> n\n"
            result, _ = self.compile_quiet(tmp, source)
            self.assertNotIn("blink_center", result["nodes"][0])

    def test_tracked_scripts_compile_to_identical_json(self):
        expected = {
            "assets/scripts/layered_parts_demo.gality": (
                "575d1b540c3b450959a29691ab92b162"
                "e8cba65cb96c80393ae74b0abda92b14"
            ),
            "assets/scripts/main_story_multi.gality": (
                "adddf26e383df3a1ccdd979a9e620500"
                "d0ea70aa8c6e3abbe2a18cbd2348e4fc"
            ),
        }
        old_cwd = os.getcwd()
        os.chdir(ROOT)
        try:
            for rel, expected_hash in expected.items():
                with self.subTest(script=rel):
                    source = (ROOT / rel).read_text(encoding="utf-8")
                    result = gc.GalityCompiler().compile(source)
                    dumped = json.dumps(result, ensure_ascii=False, indent=2)
                    digest = hashlib.sha256(dumped.encode("utf-8")).hexdigest()
                    self.assertEqual(digest, expected_hash)
        finally:
            os.chdir(old_cwd)

    def test_explicit_parts_unchanged_when_siblings_exist(self):
        source = """
@start n
[n]
char: chars/base.png
blink: chars/custom_blink.png
mouth: chars/custom_mouth.png
旁白: explicit
-> n
"""
        with tempfile.TemporaryDirectory() as tmp_name:
            tmp = Path(tmp_name)
            empty = tmp / "empty"
            populated = tmp / "populated"
            for root in (empty, populated):
                write_png(root / "chars" / "base.png")
                write_png(root / "chars" / "custom_blink.png")
                write_png(root / "chars" / "custom_mouth.png")
            write_png(populated / "chars" / "base_blink.png")
            write_png(populated / "chars" / "base_mouth_open.png")

            without_siblings, _ = self.compile_quiet(empty, source)
            with_siblings, _ = self.compile_quiet(populated, source)
            self.assertEqual(without_siblings, with_siblings)


if __name__ == "__main__":
    unittest.main()
