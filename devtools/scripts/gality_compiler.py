import re
import json
import os
import sys
from pathlib import Path, PurePosixPath

FX_NAME_PATTERN = re.compile(r'^[A-Za-z][A-Za-z0-9_-]*$')
FX_PARAM_KEY_PATTERN = re.compile(r'^[A-Za-z_][A-Za-z0-9_]*$')

# Variable reference in `$` / `IF` lines: plain identifier, optionally
# namespaced (`meta.rollbacks`, `profile.launches`). The meta namespaces are
# engine-owned counters: readable in IF conditions, never writable by scripts.
VAR_REF_PATTERN = r'[A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)?'
META_NAMESPACE_PREFIXES = ("meta.", "profile.")

SLOT_BASE_KEYS = (
    ("left", "char_left"),
    ("center", "char_center"),
    ("right", "char_right"),
)

DERIVED_PART_SUFFIXES = (
    ("blink", "_blink"),
    ("mouth", "_mouth_open"),
)

SPEAKING_CHAR_VALUES = ("left", "center", "right")


def normalize_speaking_char(value: str) -> str:
    """Canonicalize a `speaking_char:` attribute value.

    Accepted values: left | center | right | none (case-insensitive,
    whitespace-trimmed). Empty or unknown values mean `none`, matching how
    `active_char` treats empty/unknown values.
    """
    lowered = value.strip().lower()
    return lowered if lowered in SPEAKING_CHAR_VALUES else "none"


def split_var_namespace(name: str):
    """Split `ns.key` into ("ns", "key"); plain variables return (None, name)."""
    if "." not in name:
        return None, name
    ns, _, key = name.partition(".")
    return ns, key


def validate_write_var(name: str) -> None:
    """Reject `$ meta.x += 1` (read-only meta counters) and unknown namespaces."""
    ns, _ = split_var_namespace(name)
    if ns is None:
        return
    if (ns + ".") in META_NAMESPACE_PREFIXES:
        raise ValueError(
            f"'{name}' is a read-only meta counter; scripts may only read it "
            "in an IF condition, never write it"
        )
    raise ValueError(
        f"Unknown variable namespace '{ns}.' in '{name}' (expected meta. or profile.)"
    )


def validate_read_var(name: str) -> None:
    """Allow `meta.*` / `profile.*` reads; reject unknown dotted prefixes."""
    ns, _ = split_var_namespace(name)
    if ns is None:
        return
    if (ns + ".") not in META_NAMESPACE_PREFIXES:
        raise ValueError(
            f"Unknown variable namespace '{ns}.' in '{name}' (expected meta. or profile.)"
        )


def normalize_fx_directive(value: str) -> str:
    """Validate and normalize an `fx:` attribute value.

    Accepted forms:
      fx: vignette
      fx: vignette | strength=0.4, radius=0.8
      fx: clear / fx: none

    Raises ValueError on malformed names or parameters.
    """
    value = value.strip()
    if not value:
        return ""
    if value.lower() in ("clear", "none"):
        return "clear"

    if "|" in value:
        name_part, params_part = value.split("|", 1)
    else:
        name_part, params_part = value, ""

    name = name_part.strip()
    if not FX_NAME_PATTERN.match(name):
        raise ValueError(f"Invalid FX name '{name}'")

    normalized_params = []
    if params_part.strip():
        for raw_param in params_part.split(","):
            item = raw_param.strip()
            if not item:
                raise ValueError("Empty FX parameter")
            if "=" not in item:
                raise ValueError(
                    f"Invalid FX parameter '{item}' (expected key=value)"
                )
            key, val = item.split("=", 1)
            key = key.strip()
            val = val.strip().strip('"')
            if not FX_PARAM_KEY_PATTERN.match(key):
                raise ValueError(f"Invalid FX parameter key '{key}'")
            if not val:
                raise ValueError(f"Empty value for FX parameter '{key}'")
            normalized_params.append(f"{key}={val}")

    if normalized_params:
        return f"{name} | " + ", ".join(normalized_params)
    return name


class GalityCompiler:
    def __init__(self, project_root: str = "."):
        self.project_root = project_root
        self.nodes = []
        self.start_node = "node_01"
        self.char_persistence = "persist"

    def _asset_file_exists(self, asset_path: str, dir_cache: dict) -> bool:
        candidate = Path(self.project_root) / asset_path
        parent = candidate.parent
        key = str(parent)
        names = dir_cache.get(key)
        if names is None:
            try:
                names = set(os.listdir(parent))
            except OSError:
                names = set()
            dir_cache[key] = names
        return candidate.name in names and candidate.is_file()

    def _derive_slot_parts(self, node: dict, slot: str, base_key: str,
                           dir_cache: dict) -> None:
        base = node.get(base_key)
        if not isinstance(base, str) or not base.strip():
            return
        base_path = PurePosixPath(base.replace("\\", "/"))
        for part_kind, suffix in DERIVED_PART_SUFFIXES:
            key = f"{part_kind}_{slot}"
            if key in node:
                continue
            candidate_name = f"{base_path.stem}{suffix}{base_path.suffix}"
            candidate = str(base_path.with_name(candidate_name))
            if self._asset_file_exists(candidate, dir_cache):
                node[key] = candidate

    def compile(self, source_code: str) -> dict:
        self.nodes = []
        self.char_persistence = "persist"
        lines = source_code.splitlines()

        current_node = None

        def finalize_current_node():
            nonlocal current_node
            if current_node:
                # 若節點含有 choices，標記型別為 choice
                if current_node.get("choices"):
                    current_node["type"] = "choice"
                # 若節點含有 condition，標記型別為 condition
                elif current_node.get("condition"):
                    current_node["type"] = "condition"
                # 若節點含有 mutations 且無 text/choices，標記為 action
                elif current_node.get("mutations") and not current_node.get("text"):
                    current_node["type"] = "action"
                else:
                    current_node["type"] = "dialogue"

                self.nodes.append(current_node)
                current_node = None

        for raw_line in lines:
            line = raw_line.strip()
            # 略過空行與註解
            if not line or line.startswith("//") or line.startswith("#"):
                continue

            # 1. 解析 @start 入口標籤
            if line.startswith("@start"):
                parts = line.split()
                if len(parts) >= 2:
                    self.start_node = parts[1].strip()
                continue

            if line.startswith("@char_persistence"):
                parts = line.split()
                mode = parts[1].strip().lower() if len(parts) >= 2 else "persist"
                if mode in ("legacy", "persist"):
                    self.char_persistence = mode
                else:
                    print(f"[GalityCompiler] Warning: Unknown char_persistence mode '{mode}', using 'persist'")
                    self.char_persistence = "persist"
                continue

            # 2. 解析節點標籤 [node_id] (排除選項標籤如 ? [選項])
            if line.startswith("[") and line.endswith("]") and not line.startswith("?"):
                finalize_current_node()
                node_id = line[1:-1].strip()
                current_node = {
                    "id": node_id,
                    "type": "dialogue",
                    "speaker": "",
                    "text": "",
                    "bg": "",
                    "cg": "",
                    "fx": "",
                    "notify": "",
                    "bgm": "",
                    "cv": "",
                    "weather": "none",
                    "shake": 0.0,
                    "transition_mask": "",
                    "transition_duration": 1.0,
                    "next": "",
                    "no_skip": False,     # ⚠️ 新增
                    "wait": 0.0           # ⚠️ 新增
                }
                continue

            # 確保有活躍節點可填充屬性
            if not current_node:
                continue

            # 3. 解析指向目標 -> next_node
            if line.startswith("->"):
                target = line[2:].strip()
                current_node["next"] = target
                continue

            # 4. 解析分支選項 ? [選項文字] -> target_node
            if line.startswith("?"):
                choice_match = re.match(r'^\?\s*\[(.*?)\]\s*->\s*([\w\-]+)', line)
                if choice_match:
                    text, target = choice_match.groups()
                    if "choices" not in current_node:
                        current_node["choices"] = []
                    current_node["choices"].append({
                        "text": text.strip(),
                        "target": target.strip()
                    })
                continue

            # 5. 解析變數賦值 $ favorability += 10  (meta.* / profile.* 唯讀，禁止寫入)
            if line.startswith("$"):
                mut_match = re.match(
                    rf'^\$\s*({VAR_REF_PATTERN})\s*(\+=|-=|=)\s*(-?\d+)', line
                )
                if not mut_match:
                    # 只警告、不改變輸出：此行與以往一樣被忽略
                    print(f"[GalityCompiler] Warning: malformed $ line ignored: {line}")
                    continue
                var_name, op, val = mut_match.groups()
                validate_write_var(var_name)
                if "mutations" not in current_node:
                    current_node["mutations"] = []
                current_node["mutations"].append({
                    "var": var_name,
                    "op": op,
                    "val": int(val)
                })
                continue

            # 6. 解析條件分支 IF favorability >= 80 THEN node_tier_high ELSE node_tier_low
            #    IF meta.rollbacks >= 1 THEN ... / IF profile.launches == 3 THEN ...
            if line.startswith("IF "):
                cond_match = re.match(
                    rf'^IF\s+({VAR_REF_PATTERN})\s*(>=|<=|>|<|==)\s*(-?\d+)\s+THEN\s+(\w+)\s+ELSE\s+(\w+)',
                    line, re.IGNORECASE)
                if not cond_match:
                    # 只警告、不改變輸出：此行與以往一樣被忽略
                    print(f"[GalityCompiler] Warning: malformed IF line ignored: {line}")
                    continue
                var_name, op, val, t_next, f_next = cond_match.groups()
                validate_read_var(var_name)
                current_node["condition"] = {
                    "var": var_name,
                    "op": op,
                    "val": int(val),
                    "then": t_next,
                    "else": f_next
                }
                continue

            # 7. 解析單行屬性 key: value
            # 嚴格匹配白名單屬性，避免把角色名冒號誤判為屬性
            attr_match = re.match(
                r'^(bg|bgm|cv|trans|transition|duration|weather|shake|char|character|char_left|char_center|char_right|active_char|speaking_char|blink|mouth|overlay|blink_left|blink_center|blink_right|mouth_left|mouth_center|mouth_right|overlay_left|overlay_center|overlay_right|cg|fx|notify|no_skip|wait)\s*[:=]\s*(.*)$',
                line
            )
            if attr_match:
                key, val = attr_match.groups()
                val = val.strip().strip('"')

                if key == "bg":
                    current_node["bg"] = val
                elif key == "cg":
                    current_node["cg"] = val
                elif key == "fx":
                    current_node["fx"] = normalize_fx_directive(val)
                elif key == "notify":
                    current_node["notify"] = val
                elif key == "bgm":
                    current_node["bgm"] = val
                elif key == "cv":
                    current_node["cv"] = val
                elif key in ("trans", "transition"):
                    current_node["transition_mask"] = val
                elif key == "duration":
                    try:
                        current_node["transition_duration"] = float(val)
                    except ValueError:
                        current_node["transition_duration"] = 1.0
                elif key == "weather":
                    current_node["weather"] = val
                elif key == "shake":
                    try:
                        current_node["shake"] = float(val)
                    except ValueError:
                        current_node["shake"] = 0.0
                elif key in ("char", "character"):
                    current_node["char_center"] = val
                elif key == "blink":
                    current_node["blink_center"] = val
                elif key == "mouth":
                    current_node["mouth_center"] = val
                elif key == "overlay":
                    current_node["overlay_center"] = val
                elif key == "speaking_char":
                    current_node["speaking_char"] = normalize_speaking_char(val)
                elif key in ("char_left", "char_center", "char_right", "active_char",
                             "blink_left", "blink_center", "blink_right",
                             "mouth_left", "mouth_center", "mouth_right",
                             "overlay_left", "overlay_center", "overlay_right"):
                    current_node[key] = val
                # ⚠️ 新增
                elif key == "no_skip":
                    current_node["no_skip"] = val.lower() in ("true", "1", "yes")
                elif key == "wait":
                    try:
                        current_node["wait"] = float(val)
                    except ValueError:
                        current_node["wait"] = 0.0
                continue

            # 8. 解析對話台詞：說話者: 台詞 (例如 "學姐: 你好！" 或 "旁白: 春天來了。")
            dialogue_match = re.match(r'^([^:：\s]+)\s*[:：]\s*(.*)$', line)
            if dialogue_match:
                speaker, text = dialogue_match.groups()
                current_node["speaker"] = speaker.strip()
                current_node["text"] = text.strip()
                continue

            # 9. 無說話者的純旁白文本
            if current_node["text"]:
                current_node["text"] += "\n" + line
            else:
                current_node["text"] = line

        finalize_current_node()

        dir_cache = {}
        for node in self.nodes:
            for slot, base_key in SLOT_BASE_KEYS:
                self._derive_slot_parts(node, slot, base_key, dir_cache)

        return {
            "start": self.start_node,
            "char_persistence": self.char_persistence,
            "nodes": self.nodes
        }

PART_DIRECTIVE_KEYS = (
    "blink_left", "blink_center", "blink_right",
    "mouth_left", "mouth_center", "mouth_right",
    "overlay_left", "overlay_center", "overlay_right",
)


def validate_part_files(result: dict, project_root: str = ".") -> list:
    """Return (node_id, key, path) tuples for missing character part files."""
    missing = []
    for node in result.get("nodes", []):
        node_id = node.get("id", "?")
        for key in PART_DIRECTIVE_KEYS:
            value = node.get(key, "")
            if not value:
                continue
            path = os.path.join(project_root, value)
            if not os.path.isfile(path):
                missing.append((node_id, key, value))
    return missing


def main():
    input_path = "assets/scripts/main_story_multi.gality"
    output_path = "assets/scripts/demo_long.json"

    if len(sys.argv) >= 2:
        input_path = sys.argv[1]
    if len(sys.argv) >= 3:
        output_path = sys.argv[2]

    if not os.path.exists(input_path):
        print(f"[Compiler Error] Source file not found: {input_path}")
        return 1

    with open(input_path, "r", encoding="utf-8") as f:
        source_code = f.read()

    compiler = GalityCompiler()
    try:
        result = compiler.compile(source_code)
    except ValueError as e:
        print(f"[GalityCompiler] Error: {e}")
        return 1

    missing = validate_part_files(result)
    if missing:
        print(f"[GalityCompiler] Error: {len(missing)} missing character part file(s):")
        for node_id, key, value in missing[:20]:
            print(f"  - {node_id}: {key} = {value}")
        return 1

    os.makedirs(os.path.dirname(output_path) or ".", exist_ok=True)
    with open(output_path, "w", encoding="utf-8") as f:
        json.dump(result, f, ensure_ascii=False, indent=2)

    print(f"[GalityCompiler] Successfully compiled '{input_path}' -> '{output_path}'")
    print(f"[GalityCompiler] Generated {len(result['nodes'])} valid AST nodes. Start node: '{result['start']}'")
    return 0

if __name__ == "__main__":
    sys.exit(main())