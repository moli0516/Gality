# FX Registry DSL tests.
#
# Run from repo root:
#   python3 -m unittest discover -s devtools/tests -v

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPTS_DIR = ROOT / "devtools" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import gality_compiler as gc  # noqa: E402
import validate_script as vs  # noqa: E402


class FxDirectiveParsingTests(unittest.TestCase):
    def test_valid_name_only(self):
        self.assertEqual(gc.normalize_fx_directive("vignette"), "vignette")
        self.assertEqual(gc.normalize_fx_directive("  crt  "), "crt")
        self.assertEqual(
            gc.normalize_fx_directive("my-effect_2"), "my-effect_2"
        )

    def test_valid_parameters_are_normalized(self):
        self.assertEqual(
            gc.normalize_fx_directive(
                "vignette | strength=0.4,radius=0.8 , softness=0.6"
            ),
            "vignette | strength=0.4, radius=0.8, softness=0.6",
        )
        self.assertEqual(
            gc.normalize_fx_directive(
                'color_tint | mode=sepia, color="#ffb347", strength=1'
            ),
            "color_tint | mode=sepia, color=#ffb347, strength=1",
        )

    def test_clear_and_none(self):
        self.assertEqual(gc.normalize_fx_directive("clear"), "clear")
        self.assertEqual(gc.normalize_fx_directive("none"), "clear")
        self.assertEqual(gc.normalize_fx_directive("NONE"), "clear")
        self.assertEqual(gc.normalize_fx_directive("   "), "")

    def test_invalid_names_raise(self):
        for value in ("9bad", "-crt", "bad name", "bad.name", "| strength=1"):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    gc.normalize_fx_directive(value)

    def test_invalid_parameters_raise(self):
        for value in (
            "vignette | strength",
            "vignette | =0.5",
            "vignette | 9key=0.5",
            "vignette | strength=",
            "vignette | strength=0.5,",
        ):
            with self.subTest(value=value):
                with self.assertRaises(ValueError):
                    gc.normalize_fx_directive(value)


class FxCompilerTests(unittest.TestCase):
    def test_compile_emits_fx_field(self):
        source = """
@start node_a

[node_a]
fx: vignette | strength=0.3, radius=0.6
旁白: hello
-> node_b

[node_b]
fx: clear
旁白: bye
-> node_a
"""
        result = gc.GalityCompiler().compile(source)
        self.assertEqual(len(result["nodes"]), 2)
        self.assertEqual(
            result["nodes"][0]["fx"], "vignette | strength=0.3, radius=0.6"
        )
        self.assertEqual(result["nodes"][1]["fx"], "clear")

    def test_compile_defaults_fx_to_empty(self):
        source = "[node_a]\n旁白: hi\n-> node_a\n"
        result = gc.GalityCompiler().compile(source)
        self.assertEqual(result["nodes"][0]["fx"], "")

    def test_compile_rejects_bad_fx(self):
        source = "[node_a]\nfx: 9bad\n旁白: hi\n-> node_a\n"
        with self.assertRaises(ValueError):
            gc.GalityCompiler().compile(source)

    def test_compiler_cli_reports_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp) / "bad.gality"
            out = Path(tmp) / "bad.json"
            script.write_text(
                "@start n\n\n[n]\nfx: vignette | strength\n旁白: hi\n-> n\n",
                encoding="utf-8",
            )
            proc = subprocess.run(
                [sys.executable, str(SCRIPTS_DIR / "gality_compiler.py"),
                 str(script), str(out)],
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("Invalid FX parameter", proc.stdout + proc.stderr)


class FxValidatorTests(unittest.TestCase):
    def test_known_fx_names_from_src_fx(self):
        names = vs.load_known_fx_names(str(ROOT / "src" / "fx"))
        for expected in (
            "vignette",
            "film_grain",
            "crt",
            "chromatic_aberration",
            "color_tint",
        ):
            self.assertIn(expected, names)

    def test_find_unknown_fx_directives(self):
        data = {
            "nodes": [
                {"id": "n1", "fx": "vignette | strength=0.5"},
                {"id": "n2", "fx": "clear"},
                {"id": "n3", "fx": ""},
                {"id": "n4", "fx": "not_a_real_fx | x=1"},
            ]
        }
        unknown = vs.find_unknown_fx_directives(
            data, {"vignette", "film_grain"}
        )
        self.assertEqual(unknown, [("n4", "not_a_real_fx")])

    def test_find_unknown_fx_skips_when_names_unavailable(self):
        data = {"nodes": [{"id": "n1", "fx": "vignette"}]}
        self.assertEqual(vs.find_unknown_fx_directives(data, set()), [])


if __name__ == "__main__":
    unittest.main()
