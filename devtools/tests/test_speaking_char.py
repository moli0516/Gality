# Per-node `speaking_char` directive tests.
#
# Run from repo root:
#   python3 -m unittest discover -s devtools/tests -v

from __future__ import annotations

import json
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


def compile_single(attribute_lines: str) -> dict:
    source = (
        "@start node_a\n"
        "\n"
        "[node_a]\n"
        f"{attribute_lines}\n"
        "旁白: hello\n"
        "-> node_a\n"
    )
    return gc.GalityCompiler().compile(source)["nodes"][0]


class SpeakingCharCompilerTests(unittest.TestCase):
    def test_emits_speaking_char_for_all_slots(self):
        for value in ("left", "center", "right", "none"):
            with self.subTest(value=value):
                node = compile_single(f"speaking_char: {value}")
                self.assertEqual(node.get("speaking_char"), value)

    def test_normalizes_case_and_whitespace(self):
        cases = {
            "  LEFT  ": "left",
            "CeNtEr": "center",
            "\tright\t": "right",
            " NONE ": "none",
        }
        for raw, expected in cases.items():
            with self.subTest(raw=raw):
                node = compile_single(f"speaking_char: {raw}")
                self.assertEqual(node.get("speaking_char"), expected)

    def test_empty_and_unknown_values_compile_to_none(self):
        for raw in ("", "   ", "middle", "leftish", "left right", '"center"'):
            expected = "none" if raw.strip('"') not in ("center",) else "center"
            with self.subTest(raw=raw):
                node = compile_single(f"speaking_char: {raw}")
                self.assertEqual(node.get("speaking_char"), expected)

    def test_absent_directive_emits_no_field(self):
        node = compile_single("active_char: right")
        self.assertNotIn("speaking_char", node)
        self.assertEqual(node.get("active_char"), "right")

    def test_speaking_char_does_not_touch_active_char(self):
        node = compile_single("active_char: right\nspeaking_char: left")
        self.assertEqual(node.get("active_char"), "right")
        self.assertEqual(node.get("speaking_char"), "left")

    def test_compile_does_not_invent_field_for_other_nodes(self):
        source = (
            "@start first\n"
            "\n"
            "[first]\n"
            "speaking_char: none\n"
            "旁白: one\n"
            "-> second\n"
            "\n"
            "[second]\n"
            "旁白: two\n"
            "-> first\n"
        )
        nodes = gc.GalityCompiler().compile(source)["nodes"]
        self.assertEqual(len(nodes), 2)
        self.assertEqual(nodes[0].get("speaking_char"), "none")
        self.assertNotIn("speaking_char", nodes[1])


class SpeakingCharValidatorTests(unittest.TestCase):
    def _write_script(self, tmp: str, speaking_char: str, active_char: str = "left") -> Path:
        document = {
            "start": "node_a",
            "nodes": [
                {
                    "id": "node_a",
                    "type": "dialogue",
                    "speaker": "旁白",
                    "text": "hello",
                    "active_char": active_char,
                    "speaking_char": speaking_char,
                    "next": "node_a",
                }
            ],
        }
        path = Path(tmp) / "script.json"
        path.write_text(json.dumps(document, ensure_ascii=False), encoding="utf-8")
        return path

    def test_find_unknown_speaking_char_directives(self):
        data = {
            "nodes": [
                {"id": "n_left", "speaking_char": "left"},
                {"id": "n_center", "speaking_char": "center"},
                {"id": "n_right", "speaking_char": "right"},
                {"id": "n_none", "speaking_char": "none"},
                {"id": "n_absent"},
                {"id": "n_unknown", "speaking_char": "middle"},
                {"id": "n_empty", "speaking_char": ""},
            ]
        }
        self.assertEqual(
            vs.find_unknown_speaking_char_directives(data),
            [("n_unknown", "middle"), ("n_empty", "")],
        )

    def test_valid_values_produce_no_warning_and_exit_zero(self):
        with tempfile.TemporaryDirectory() as tmp:
            script = self._write_script(tmp, "right")
            proc = subprocess.run(
                [sys.executable, str(SCRIPTS_DIR / "validate_script.py"),
                 str(script), "--no-config"],
                capture_output=True,
                text=True,
                cwd=str(ROOT),
            )
            output = proc.stdout + proc.stderr
            self.assertEqual(proc.returncode, 0, output)
            self.assertNotIn("[WARN]", output)
            self.assertIn("All speaking_char directives use left/center/right/none", output)

    def test_unknown_value_warns_but_does_not_fail(self):
        with tempfile.TemporaryDirectory() as tmp:
            script = self._write_script(tmp, "middle")
            proc = subprocess.run(
                [sys.executable, str(SCRIPTS_DIR / "validate_script.py"),
                 str(script), "--no-config"],
                capture_output=True,
                text=True,
                cwd=str(ROOT),
            )
            output = proc.stdout + proc.stderr
            self.assertEqual(proc.returncode, 0, output)
            self.assertIn("speaking_char", output)
            self.assertIn("middle", output)
            self.assertIn("node_a", output)


if __name__ == "__main__":
    unittest.main()
