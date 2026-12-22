#!/usr/bin/env python3
"""Compare a compiled Gality story against a pre-revamp baseline.

Checks required for the demo revamp:
- No baseline node id may be removed.
- For every baseline node id: speaker, text (including inline tags) and cv must
  be unchanged. Choice option text must also be unchanged.
- Lists added nodes and every changed non-text field (next target, fx, notify,
  condition, plus any other field for transparency).

Exit code 0 only when all required invariants hold.
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile


TEXT_FIELDS = ("speaker", "text", "cv")
REPORT_FIELDS = ("next", "fx", "notify", "condition")


def load_nodes(path):
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data, {n["id"]: n for n in data.get("nodes", [])}


def load_baseline_from_ref(ref):
    story_path = "assets/scripts/main_story_multi.gality"
    source = subprocess.run(
        ["git", "show", f"{ref}:{story_path}"],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    with tempfile.TemporaryDirectory() as tmp:
        src_path = os.path.join(tmp, "baseline.gality")
        json_path = os.path.join(tmp, "baseline.json")
        with open(src_path, "w", encoding="utf-8") as f:
            f.write(source)
        subprocess.run(
            [
                sys.executable,
                "devtools/scripts/gality_compiler.py",
                src_path,
                json_path,
            ],
            check=True,
            capture_output=True,
            text=True,
        )
        with open(json_path, encoding="utf-8") as f:
            return json.load(f)


def choice_texts(node):
    return [c.get("text", "") for c in node.get("choices", [])]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "baseline",
        nargs="?",
        default=None,
        help="Baseline JSON path (or current JSON path when --baseline-ref is used)",
    )
    parser.add_argument(
        "--baseline-ref",
        help="Compile the baseline story from this git ref (e.g. origin/master)",
    )
    parser.add_argument(
        "current",
        nargs="?",
        default=None,
        help="Current JSON path (default: assets/scripts/demo_long.json)",
    )
    parser.add_argument(
        "--allow-added-nodes",
        action="store_true",
        help="Do not fail when added node ids are present",
    )
    args = parser.parse_args()

    if args.baseline_ref:
        baseline_doc = load_baseline_from_ref(args.baseline_ref)
        baseline = {n["id"]: n for n in baseline_doc.get("nodes", [])}
        baseline_label = f"git ref {args.baseline_ref}"
        current_path = args.current or args.baseline or "assets/scripts/demo_long.json"
    else:
        baseline_path = args.baseline or "/tmp/demo_baseline.json"
        baseline_doc, baseline = load_nodes(baseline_path)
        baseline_label = baseline_path
        current_path = args.current or "assets/scripts/demo_long.json"

    current_doc, current = load_nodes(current_path)

    print(f"Baseline: {baseline_label} ({len(baseline)} nodes)")
    print(f"Current : {current_path} ({len(current)} nodes)")
    print(f"Start   : {baseline_doc.get('start')} -> {current_doc.get('start')}")
    print(
        "Persistence: "
        f"{baseline_doc.get('char_persistence')} -> {current_doc.get('char_persistence')}"
    )

    removed = sorted(set(baseline) - set(current))
    added = sorted(set(current) - set(baseline))

    print("\n=== REMOVED NODE IDS ===")
    if removed:
        for nid in removed:
            print(f"REMOVED {nid}")
    else:
        print("NONE (0 removed)")

    print("\n=== TEXT / SPEAKER / CV / CHOICE-TEXT DIFFS (MUST BE 0) ===")
    text_diffs = 0
    for nid in sorted(set(baseline) & set(current)):
        b, c = baseline[nid], current[nid]
        for field in TEXT_FIELDS:
            bv, cv = b.get(field, ""), c.get(field, "")
            if bv != cv:
                text_diffs += 1
                print(
                    f"TEXT_DIFF {nid}.{field}\n  baseline: {bv!r}\n  current : {cv!r}"
                )
        if choice_texts(b) != choice_texts(c):
            text_diffs += 1
            print(
                f"CHOICE_TEXT_DIFF {nid}\n"
                f"  baseline: {choice_texts(b)!r}\n"
                f"  current : {choice_texts(c)!r}"
            )
    print(f"TEXT_DIFF_COUNT {text_diffs}")

    print("\n=== ADDED NODES ===")
    if not added:
        print("NONE (0 added)")
    else:
        print(f"ADDED_NODE_COUNT {len(added)}")
    for nid in added:
        n = current[nid]
        print(f"ADDED {nid} type={n.get('type')} speaker={n.get('speaker', '')!r}")
        if n.get("text"):
            print(f"  text: {n['text']!r}")
        for field in (
            "bg",
            "cg",
            "bgm",
            "cv",
            "weather",
            "fx",
            "notify",
            "shake",
            "active_char",
            "char_left",
            "char_center",
            "char_right",
            "next",
        ):
            if n.get(field) not in (None, "", 0, 0.0, False):
                print(f"  {field}: {n[field]!r}")
        if n.get("choices"):
            print(f"  choices: {n['choices']!r}")

    print("\n=== CHANGED NON-TEXT FIELDS ===")
    report_changes = 0
    other_changes = 0
    for nid in sorted(set(baseline) & set(current)):
        b, c = baseline[nid], current[nid]
        all_keys = set(b) | set(c)
        for field in sorted(all_keys - set(TEXT_FIELDS) - {"choices", "id", "type"}):
            bv = b.get(field)
            cv = c.get(field)
            if bv == cv:
                continue
            if field in REPORT_FIELDS:
                report_changes += 1
                print(f"CHANGED {nid}.{field}: {bv!r} -> {cv!r}")
            else:
                other_changes += 1
                print(f"OTHER_CHANGE {nid}.{field}: {bv!r} -> {cv!r}")
    if report_changes == 0:
        print("NONE (0 changed next/fx/notify/condition)")
    print(f"REPORTED_FIELD_CHANGES {report_changes}")
    print(f"OTHER_FIELD_CHANGES {other_changes}")

    ok = not removed and text_diffs == 0 and (args.allow_added_nodes or not added)
    print("\n=== RESULT ===")
    if added and not args.allow_added_nodes:
        print(f"FAIL: {len(added)} added node(s) without --allow-added-nodes")
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
