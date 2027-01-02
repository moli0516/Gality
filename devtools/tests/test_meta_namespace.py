# Meta namespace (`meta.*` / `profile.*`) tests.
#
# Scripts may READ meta counters in IF conditions but never write them; the
# engine owns the values (see docs/script_language.md, script variables).
#
# Run from repo root:
#   python3 -m unittest discover -s devtools/tests -v

from __future__ import annotations

import contextlib
import io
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

KNOWN_META_KEYS = {
    "meta.rollbacks",
    "meta.saves",
    "meta.autosaves",
    "meta.loads",
    "profile.launches",
    "profile.playthroughs",
}


def compile_node(body_lines: str, capture=None) -> dict:
    source = (
        "@start node_a\n"
        "\n"
        "[node_a]\n"
        f"{body_lines}\n"
        "旁白: hello\n"
        "-> node_a\n"
    )
    if capture is None:
        result = gc.GalityCompiler().compile(source)
    else:
        with contextlib.redirect_stdout(capture):
            result = gc.GalityCompiler().compile(source)
    return result["nodes"][0]


class MetaNamespaceCompilerTests(unittest.TestCase):
    def test_accepts_meta_read_in_if(self):
        node = compile_node("IF meta.rollbacks >= 1 THEN node_a ELSE node_a")
        self.assertEqual(node.get("condition"), {
            "var": "meta.rollbacks",
            "op": ">=",
            "val": 1,
            "then": "node_a",
            "else": "node_a",
        })

    def test_accepts_profile_read_in_if(self):
        node = compile_node("IF profile.launches == 3 THEN node_a ELSE node_a")
        self.assertEqual(node.get("condition", {}).get("var"), "profile.launches")
        self.assertEqual(node.get("condition", {}).get("op"), "==")
        self.assertEqual(node.get("condition", {}).get("val"), 3)

    def test_plain_variables_are_unchanged(self):
        node = compile_node("IF favorability >= 80 THEN node_a ELSE node_a")
        self.assertEqual(node.get("condition", {}).get("var"), "favorability")

    def test_rejects_write_to_meta_namespace(self):
        for line in ("$ meta.rollbacks += 1", "$ meta.saves = 0", "$ meta.loads -= 1"):
            with self.subTest(line=line):
                with self.assertRaises(ValueError):
                    compile_node(line)

    def test_rejects_write_to_profile_namespace(self):
        with self.assertRaises(ValueError):
            compile_node("$ profile.playthroughs = 99")

    def test_rejects_unknown_namespace_in_if(self):
        with self.assertRaises(ValueError):
            compile_node("IF metas.rollbacks >= 1 THEN node_a ELSE node_a")

    def test_rejects_unknown_namespace_in_write(self):
        with self.assertRaises(ValueError):
            compile_node("$ stats.rollbacks += 1")

    def test_plain_writes_still_compile(self):
        node = compile_node("$ favorability += 10")
        self.assertEqual(node.get("mutations"), [
            {"var": "favorability", "op": "+=", "val": 10}
        ])

    def test_malformed_if_warns_and_is_ignored(self):
        buffer = io.StringIO()
        node = compile_node("IF meta.rollbacks = 1 THEN node_a ELSE node_a", buffer)
        self.assertNotIn("condition", node)
        self.assertIn("malformed IF line ignored", buffer.getvalue())

    def test_malformed_dollar_warns_and_is_ignored(self):
        buffer = io.StringIO()
        node = compile_node("$ favorability ++", buffer)
        self.assertNotIn("mutations", node)
        self.assertIn("malformed $ line ignored", buffer.getvalue())

    def test_warnings_do_not_change_compiled_output(self):
        baseline = compile_node("$ favorability += 10")
        with_warning = compile_node("$ favorability += 10\n$ broken line", io.StringIO())
        self.assertEqual(baseline, with_warning)


class MetaNamespaceValidatorTests(unittest.TestCase):
    def test_known_meta_keys_scan_matches_registry(self):
        keys = vs.load_known_meta_keys(str(ROOT / "src" / "core" / "MetaKeys.hpp"))
        self.assertEqual(keys, KNOWN_META_KEYS)

    def test_valid_meta_read_produces_no_issues(self):
        data = {"nodes": [{
            "id": "n1",
            "type": "condition",
            "condition": {"var": "meta.rollbacks", "op": ">=", "val": 1,
                          "then": "n1", "else": "n1"},
        }]}
        errors, warnings = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(errors, [])
        self.assertEqual(warnings, [])

    def test_write_to_meta_is_an_error(self):
        data = {"nodes": [{
            "id": "n1",
            "mutations": [{"var": "meta.rollbacks", "op": "+=", "val": 1}],
        }]}
        errors, warnings = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(len(errors), 1)
        self.assertIn("read-only", errors[0][1])
        self.assertEqual(warnings, [])

    def test_legacy_flag_write_is_an_error(self):
        data = {"nodes": [{"id": "n1", "flag": "profile.playthroughs", "value": 1}]}
        errors, _ = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(len(errors), 1)
        self.assertIn("read-only", errors[0][1])

    def test_unknown_namespace_read_is_an_error(self):
        data = {"nodes": [{
            "id": "n1",
            "condition": {"var": "metas.rollbacks", "op": ">=", "val": 1,
                          "then": "n1", "else": "n1"},
        }]}
        errors, _ = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(len(errors), 1)
        self.assertIn("unknown namespace", errors[0][1])

    def test_unknown_meta_key_is_warning_only(self):
        data = {"nodes": [{
            "id": "n1",
            "condition": {"var": "meta.turbo_mode", "op": ">=", "val": 1,
                          "then": "n1", "else": "n1"},
        }]}
        errors, warnings = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(errors, [])
        self.assertEqual(len(warnings), 1)
        self.assertIn("meta.turbo_mode", warnings[0][1])

    def test_choice_condition_meta_is_checked(self):
        data = {"nodes": [{
            "id": "n1",
            "choices": [{"text": "go", "target": "n1",
                         "condition_var": "meta.rollbacks", "condition_val": 1}],
        }]}
        errors, warnings = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(errors, [])
        self.assertEqual(warnings, [])

    def test_plain_variables_are_unaffected(self):
        data = {"nodes": [{
            "id": "n1",
            "mutations": [{"var": "favorability", "op": "+=", "val": 10}],
            "condition": {"var": "favorability", "op": ">=", "val": 80,
                          "then": "n1", "else": "n1"},
        }]}
        errors, warnings = vs.find_meta_namespace_issues(data, KNOWN_META_KEYS)
        self.assertEqual(errors, [])
        self.assertEqual(warnings, [])

    @staticmethod
    def _run_validator(script: Path) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(SCRIPTS_DIR / "validate_script.py"),
             str(script), "--no-config"],
            capture_output=True,
            text=True,
            cwd=str(ROOT),
        )

    def test_valid_script_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            document = {
                "start": "node_a",
                "nodes": [{
                    "id": "node_a",
                    "type": "condition",
                    "condition": {"var": "meta.rollbacks", "op": ">=", "val": 1,
                                  "then": "node_a", "else": "node_a"},
                }],
            }
            script = Path(tmp) / "script.json"
            script.write_text(json.dumps(document, ensure_ascii=False), encoding="utf-8")
            proc = self._run_validator(script)
            output = proc.stdout + proc.stderr
            self.assertEqual(proc.returncode, 0, output)
            self.assertIn("All meta key references exist in the engine registry", output)

    def test_script_writing_meta_fails_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            document = {
                "start": "node_a",
                "nodes": [{
                    "id": "node_a",
                    "type": "action",
                    "mutations": [{"var": "meta.rollbacks", "op": "+=", "val": 1}],
                    "next": "node_a",
                }],
            }
            script = Path(tmp) / "script.json"
            script.write_text(json.dumps(document, ensure_ascii=False), encoding="utf-8")
            proc = self._run_validator(script)
            output = proc.stdout + proc.stderr
            self.assertEqual(proc.returncode, 1, output)
            self.assertIn("read-only", output)


if __name__ == "__main__":
    unittest.main()
