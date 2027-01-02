#!/usr/bin/env python3
"""
Gality Script Validator

Static analysis tool for compiled .gality scripts.

Checks:
- Reachability (detect unreachable nodes / islands)
- Dangling references (-> target must exist)
- Endings (by naming convention: *ending*, end_*)
- Dead ends (nodes with no exit)
- Missing resources (bg, bgm, cv, char_* files)

Usage:
    python -m devtools.scripts.validate_script <script.json>
    python -m devtools.scripts.validate_script <script.json> --ignore-unreachable node_a,node_b

Exit codes:
    0 — All checks passed
    1 — Issues found

Configuration:
    devtools/config/validate_ignore.json (optional)
    {
        "unreachable": ["node_backup_1", "node_backup_2"],
        "missing_resources": ["assets/audio/placeholder.ogg"]
    }
"""

import json
import re
import sys
import argparse
from collections import deque
from pathlib import Path


# ============================================================================
# Configuration
# ============================================================================

def load_ignore_config():
    """
    Load default ignore list from devtools/config/validate_ignore.json

    Returns:
        (unreachable_set, missing_resources_set)
    """
    config_path = Path("devtools/config/validate_ignore.json")
    if not config_path.exists():
        return set(), set()

    try:
        with open(config_path, "r", encoding="utf-8") as f:
            cfg = json.load(f)
        unreachable = set(cfg.get("unreachable", []))
        resources = set(cfg.get("missing_resources", []))
        return unreachable, resources
    except Exception as e:
        print(f"[WARN] Failed to load ignore config: {e}")
        return set(), set()


# ============================================================================
# Script Loading
# ============================================================================

def load_script(path):
    """Load compiled script JSON."""
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


# ============================================================================
# Graph Analysis
# ============================================================================

def get_outgoing_targets(node):
    """
    Return all nodes this node can transition to.

    Returns:
        List of (ref_type, target_id) tuples
    """
    targets = []

    # Default next
    if node.get("next"):
        targets.append(("next", node["next"]))

    # Choices
    for choice in node.get("choices", []):
        if choice.get("target"):
            targets.append(("choice", choice["target"]))

    # Condition
    cond = node.get("condition")
    if cond:
        if cond.get("then"):
            targets.append(("then", cond["then"]))
        if cond.get("else"):
            targets.append(("else", cond["else"]))

    return targets


def is_ending_node(node_id):
    """
    Check if a node ID looks like an ending (by naming convention).

    Patterns:
    - *ending* (anywhere)
    - end_* (prefix)
    - *_end (suffix)
    """
    lower = node_id.lower()
    return (
        "ending" in lower or
        lower.startswith("end_") or
        lower.endswith("_end")
    )


# ============================================================================
# Resource Checking
# ============================================================================

def find_asset_root():
    """
    Find the correct asset root directory.

    Checks:
    - assets/ (packed source)
    - dist-dev/assets/ (built output)
    - dist/assets/
    - ../Gality/assets (benchmark situation)

    Returns:
        Path to asset root, or None if not found
    """
    candidates = [
        Path("assets"),
        Path("dist-dev/assets"),
        Path("dist/assets"),
        Path("../Gality/assets"),
    ]

    for c in candidates:
        if c.exists() and c.is_dir():
            # Confirm it looks like an assets directory
            if (c / "bg").exists() or (c / "scripts").exists():
                return c

    return None


def check_resources(node, project_root, ignore_resources=None):
    """
    Check resource references.

    Args:
        node: JSON node dict
        project_root: Base path for resolution
        ignore_resources: Set of resource paths to skip

    Returns:
        List of (key, val) tuples for missing resources
    """
    if ignore_resources is None:
        ignore_resources = set()

    missing = []

    resources = {
        "bg": node.get("bg"),
        "bgm": node.get("bgm"),
        "cv": node.get("cv"),
        "char": node.get("char_center"),
        "char_left": node.get("char_left"),
        "char_right": node.get("char_right"),
        "blink_left": node.get("blink_left"),
        "blink_center": node.get("blink_center", node.get("blink")),
        "blink_right": node.get("blink_right"),
        "mouth_left": node.get("mouth_left"),
        "mouth_center": node.get("mouth_center", node.get("mouth")),
        "mouth_right": node.get("mouth_right"),
        "overlay_left": node.get("overlay_left"),
        "overlay_center": node.get("overlay_center", node.get("overlay")),
        "overlay_right": node.get("overlay_right"),
    }

    for key, val in resources.items():
        if not val:
            continue

        # Skip ignored resources
        if val in ignore_resources:
            continue

        # Path is relative to project root
        path = project_root / val
        if not path.exists():
            missing.append((key, val))

    return missing


# ============================================================================
# FX Registry checks
# ============================================================================

FX_REGISTER_PATTERN = re.compile(
    r'REGISTER_FX\s*\(\s*[A-Za-z_][A-Za-z0-9_]*\s*,\s*"([^"]+)"\s*\)'
)


def load_known_fx_names(fx_dir="src/fx"):
    """Scan src/fx/*.hpp for REGISTER_FX(Class, "name") declarations."""
    names = set()
    root = Path(fx_dir)
    if not root.exists() or not root.is_dir():
        return names
    for header in sorted(root.glob("*.hpp")):
        try:
            text = header.read_text(encoding="utf-8")
        except OSError:
            continue
        for match in FX_REGISTER_PATTERN.finditer(text):
            names.add(match.group(1))
    return names


def find_unknown_fx_directives(data, known_names):
    """Return (node_id, fx_name) for directives not matching known module names.

    The compiler cannot see C++ registrations, and the engine warns at
    runtime; validate_script scans src/fx/*.hpp so authors get an early hint.
    """
    unknown = []
    if not known_names:
        return unknown
    for node in data.get("nodes", []):
        raw = node.get("fx", "")
        if not isinstance(raw, str) or not raw.strip():
            continue
        value = raw.strip()
        if value.lower() in ("clear", "none"):
            continue
        name = value.split("|", 1)[0].strip()
        if name and name not in known_names:
            unknown.append((node.get("id", "?"), name))
    return unknown


# ============================================================================
# Meta namespace checks (meta.* / profile.*)
# ============================================================================

META_NAMESPACE_PREFIXES = ("meta.", "profile.")
META_KEY_SCAN_PATTERN = re.compile(
    r'\bX\s*\(\s*"?([A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)?)"?\s*\)'
)


def load_known_meta_keys(header_path="src/core/MetaKeys.hpp"):
    """Scan the GALITY_META_COUNTERS(X) macro in src/core/MetaKeys.hpp.

    Mirrors load_known_fx_names(): the C++ side owns the registry, the
    validator reads it so the two cannot drift apart.
    """
    names = set()
    path = Path(header_path)
    try:
        lines = path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return names

    in_macro = False
    for line in lines:
        if line.lstrip().startswith("#define") and "GALITY_META_COUNTERS(X)" in line:
            in_macro = True
            continue
        if not in_macro:
            continue
        names.update(META_KEY_SCAN_PATTERN.findall(line))
        if not line.rstrip().endswith("\\"):
            break
    return names


def find_meta_namespace_issues(data, known_keys):
    """Return (errors, warnings) for meta/profile usage in compiled JSON.

    Errors (fail the run):
      - a write to a reserved namespace (`mutations[].var`, legacy `flag`)
      - a dotted read with an unknown namespace prefix (e.g. `metas.x`)
    Warnings (informational):
      - a reserved-namespace read of a key that is not in the engine registry;
        such reads resolve to 0 at runtime.
    """
    errors = []
    warnings = []

    def check_read(node_id, where, name):
        if not isinstance(name, str) or "." not in name:
            return
        if not name.startswith(META_NAMESPACE_PREFIXES):
            errors.append((node_id, f"unknown namespace in {where} '{name}'"))
        elif known_keys and name not in known_keys:
            warnings.append((node_id, f"unknown meta key '{name}' in {where}"))

    def check_write(node_id, name):
        if not isinstance(name, str) or "." not in name:
            return
        if name.startswith(META_NAMESPACE_PREFIXES):
            errors.append((node_id, f"write to read-only meta counter '{name}'"))
        else:
            errors.append((node_id, f"unknown namespace in write '{name}'"))

    for node in data.get("nodes", []):
        node_id = node.get("id", "?")

        mutations = node.get("mutations")
        if isinstance(mutations, list):
            for mut in mutations:
                if isinstance(mut, dict):
                    check_write(node_id, mut.get("var", ""))
        if isinstance(node.get("flag"), str):
            check_write(node_id, node["flag"])

        cond = node.get("condition")
        if isinstance(cond, dict):
            check_read(node_id, "condition", cond.get("var", cond.get("flag", "")))

        choices = node.get("choices")
        if isinstance(choices, list):
            for choice in choices:
                if isinstance(choice, dict):
                    ref = choice.get("condition_var", "")
                    if ref:
                        check_read(node_id, "choice condition", ref)

    return errors, warnings


# ============================================================================
# speaking_char checks
# ============================================================================

SPEAKING_CHAR_VALUES = ("left", "center", "right", "none")


def find_unknown_speaking_char_directives(data):
    """Return (node_id, value) for `speaking_char` values outside the known set.

    Warn-only: the compiler already normalizes empty/unknown values to `none`,
    so this only surfaces hand-written JSON or compiler drift.
    """
    unknown = []
    for node in data.get("nodes", []):
        if "speaking_char" not in node:
            continue
        raw = node.get("speaking_char")
        value = raw.strip().lower() if isinstance(raw, str) else ""
        if value in SPEAKING_CHAR_VALUES:
            continue
        unknown.append((node.get("id", "?"), raw if isinstance(raw, str) else repr(raw)))
    return unknown


# ============================================================================
# Main
# ============================================================================

def main():
    parser = argparse.ArgumentParser(
        description="Gality Script Validator",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
    python -m devtools.scripts.validate_script assets/scripts/demo_long.json
    python -m devtools.scripts.validate_script assets/scripts/demo_long.json --ignore-unreachable node_a,node_b

Configuration file (optional):
    devtools/config/validate_ignore.json
        {
            "unreachable": ["node_backup_1"],
            "missing_resources": ["assets/audio/placeholder.ogg"]
        }
        """
    )
    parser.add_argument(
        "script",
        nargs="?",
        default="assets/scripts/demo_long.json",
        help="Path to compiled JSON script (default: assets/scripts/demo_long.json)"
    )
    parser.add_argument(
        "--ignore-unreachable",
        default="",
        help="Comma-separated list of node IDs to ignore as expected unreachable"
    )
    parser.add_argument(
        "--no-config",
        action="store_true",
        help="Skip loading devtools/config/validate_ignore.json"
    )
    parser.add_argument(
        "--quiet",
        action="store_true",
        help="Only print errors (for CI)"
    )

    args = parser.parse_args()

    # ========================================================================
    # Load ignore configuration
    # ========================================================================
    if args.no_config:
        cfg_unreachable, cfg_resources = set(), set()
    else:
        cfg_unreachable, cfg_resources = load_ignore_config()

    # Merge CLI and config
    ignore_list = set(filter(None, args.ignore_unreachable.split(","))) | cfg_unreachable

    # ========================================================================
    # Header
    # ========================================================================
    if not args.quiet:
        print(f"=== Gality Script Validator ===")
        print(f"Script: {args.script}")
        print()

    # ========================================================================
    # Load script
    # ========================================================================
    try:
        data = load_script(args.script)
    except FileNotFoundError:
        print(f"[ERROR] Script not found: {args.script}")
        return 1
    except json.JSONDecodeError as e:
        print(f"[ERROR] Invalid JSON: {e}")
        return 1

    nodes = {n["id"]: n for n in data["nodes"]}
    start_id = data.get("start", "node_01")
    project_root = Path(".")
    asset_root = find_asset_root()

    if not args.quiet:
        print(f"Total nodes: {len(nodes)}")
        print(f"Start node: {start_id}")
        print(f"Project root: {project_root.absolute()}")
        print(f"Asset root: {asset_root or '(not found)'}")
        if ignore_list:
            print(f"Ignore list: {len(ignore_list)} node(s)")
        if cfg_resources:
            print(f"Ignore resources: {len(cfg_resources)} path(s)")
        print()

    # ========================================================================
    # 1. Reachability Analysis
    # ========================================================================
    if not args.quiet:
        print("--- Reachability Analysis ---")

    if start_id not in nodes:
        print(f"[ERROR] Start node '{start_id}' does not exist!")
        return 1

    reachable = set()
    queue = deque([start_id])

    while queue:
        node_id = queue.popleft()
        if node_id in reachable:
            continue
        reachable.add(node_id)

        node = nodes.get(node_id)
        if not node:
            continue

        for _, target in get_outgoing_targets(node):
            if target and target not in reachable:
                queue.append(target)

    unreachable = set(nodes.keys()) - reachable
    expected_unreachable = unreachable & ignore_list
    unexpected_unreachable = unreachable - ignore_list

    if not args.quiet:
        print(f"Reachable: {len(reachable)}")
        print(f"Unreachable: {len(unreachable)}")

    if expected_unreachable and not args.quiet:
        print()
        print(f"[INFO] {len(expected_unreachable)} expected unreachable node(s):")
        for nid in sorted(expected_unreachable):
            print(f"  - {nid}")

    if unexpected_unreachable:
        print()
        print(f"[WARN] {len(unexpected_unreachable)} unexpected unreachable node(s):")
        for nid in sorted(unexpected_unreachable)[:20]:
            print(f"  - {nid}")
        if len(unexpected_unreachable) > 20:
            print(f"  ... and {len(unexpected_unreachable) - 20} more")

    if not args.quiet:
        print()

    # ========================================================================
    # 2. Dangling References
    # ========================================================================
    if not args.quiet:
        print("--- Dangling References ---")

    dangling = []
    for node_id, node in nodes.items():
        for ref_type, target in get_outgoing_targets(node):
            if target and target not in nodes:
                dangling.append((node_id, ref_type, target))

    if dangling:
        print(f"[ERROR] {len(dangling)} dangling reference(s):")
        for src, typ, target in dangling[:20]:
            print(f"  - {src} -> ({typ}) {target}")
        if len(dangling) > 20:
            print(f"  ... and {len(dangling) - 20} more")
    elif not args.quiet:
        print("[OK] No dangling references")

    if not args.quiet:
        print()

    # ========================================================================
    # 3. Endings Analysis
    # ========================================================================
    if not args.quiet:
        print("--- Endings Analysis (by naming convention) ---")

    endings = [nid for nid in nodes.keys() if is_ending_node(nid)]
    endings.sort()

    if not args.quiet:
        print(f"Detected {len(endings)} ending(s):")
        for end in endings:
            marker = " (reachable)" if end in reachable else " (UNREACHABLE)"
            print(f"  - {end}{marker}")
        print()

    # ========================================================================
    # 4. Dead Ends
    # ========================================================================
    if not args.quiet:
        print("--- Dead Ends ---")

    dead_ends = []
    for node_id, node in nodes.items():
        if node_id not in reachable:
            continue
        if not get_outgoing_targets(node):
            dead_ends.append(node_id)

    if dead_ends:
        print(f"[WARN] {len(dead_ends)} dead-end node(s):")
        for nid in dead_ends[:20]:
            print(f"  - {nid}")
        if len(dead_ends) > 20:
            print(f"  ... and {len(dead_ends) - 20} more")
    elif not args.quiet:
        print("[OK] No dead ends")

    if not args.quiet:
        print()

    # ========================================================================
    # 5. Missing Resources
    # ========================================================================
    if not args.quiet:
        print("--- Missing Resource References ---")

    missing_map = {}

    if not asset_root:
        if not args.quiet:
            print("[SKIP] Asset root not found — cannot check resources")
    else:
        for node_id, node in nodes.items():
            if node_id not in reachable:
                continue
            missing = check_resources(node, project_root, cfg_resources)
            if missing:
                missing_map[node_id] = missing

        if missing_map:
            total = sum(len(v) for v in missing_map.values())
            print(f"[WARN] {total} missing resource(s):")
            for nid, missings in list(missing_map.items())[:10]:
                for key, val in missings:
                    print(f"  - {nid}: {key} = {val}")
            if len(missing_map) > 10:
                print(f"  ... and {len(missing_map) - 10} more nodes")
        elif not args.quiet:
            print("[OK] All resource references valid")

    if not args.quiet:
        print()

    # ========================================================================
    # 6. FX Registry references (warn only; runtime ignores unknown names)
    # ========================================================================
    known_fx = load_known_fx_names()
    unknown_fx = find_unknown_fx_directives(data, known_fx)
    if unknown_fx:
        print(f"[WARN] {len(unknown_fx)} unknown FX name(s):")
        for node_id, name in unknown_fx[:20]:
            print(f"  - {node_id}: fx = {name}")
        if len(unknown_fx) > 20:
            print(f"  ... and {len(unknown_fx) - 20} more")
    elif not args.quiet and known_fx:
        print("[OK] All FX directives reference registered modules")

    if not args.quiet:
        print()

    # ========================================================================
    # 7. speaking_char values (warn only; unknown values behave like `none`)
    # ========================================================================
    unknown_speaking = find_unknown_speaking_char_directives(data)
    if unknown_speaking:
        print(f"[WARN] {len(unknown_speaking)} unknown speaking_char value(s):")
        for node_id, value in unknown_speaking[:20]:
            print(f"  - {node_id}: speaking_char = {value}")
        if len(unknown_speaking) > 20:
            print(f"  ... and {len(unknown_speaking) - 20} more")
    elif not args.quiet:
        print("[OK] All speaking_char directives use left/center/right/none")

    if not args.quiet:
        print()

    # ========================================================================
    # 8. Meta namespaces (meta.* / profile.*)
    #    read-only: writes are errors, unknown keys are warnings
    # ========================================================================
    known_meta = load_known_meta_keys()
    meta_errors, meta_warnings = find_meta_namespace_issues(data, known_meta)

    if meta_errors:
        print(f"[ERROR] {len(meta_errors)} meta namespace issue(s):")
        for node_id, message in meta_errors[:20]:
            print(f"  - {node_id}: {message}")
        if len(meta_errors) > 20:
            print(f"  ... and {len(meta_errors) - 20} more")
    elif not args.quiet:
        print("[OK] No meta namespace write/prefix violations")

    if meta_warnings:
        print(f"[WARN] {len(meta_warnings)} unknown meta key reference(s):")
        for node_id, message in meta_warnings[:20]:
            print(f"  - {node_id}: {message}")
        if len(meta_warnings) > 20:
            print(f"  ... and {len(meta_warnings) - 20} more")
    elif not args.quiet and known_meta:
        print("[OK] All meta key references exist in the engine registry")

    if not args.quiet:
        print()

    # ========================================================================
    # Summary
    # ========================================================================
    if not args.quiet:
        print("=== Summary ===")

    ok = (
        len(unexpected_unreachable) == 0 and
        len(dangling) == 0 and
        len(dead_ends) == 0 and
        len(missing_map) == 0 and
        len(meta_errors) == 0
    )

    if ok:
        print("[PASS] Script is valid")
        return 0
    else:
        print("[FAIL] Issues found")
        return 1


if __name__ == "__main__":
    sys.exit(main())