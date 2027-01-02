
# Script Language Reference

**The complete reference for `.gality` DSL.**

This document covers everything you need to write visual novels in Gality.
It is a **technical reference**, not a tutorial. If you're new, start with
[Getting Started](getting_started.md) first.

---

## Table of Contents

1. [File Structure](#1-file-structure)
2. [Directives](#2-directives)
3. [Nodes](#3-nodes)
4. [Dialogue Lines](#4-dialogue-lines)
5. [Choices](#5-choices)
6. [Conditional Branching](#6-conditional-branching)
7. [Variables (Blackboard)](#7-variables-blackboard)
8. [Rich Text Tags](#8-rich-text-tags)
9. [Node Attributes](#9-node-attributes)
10. [Comments](#10-comments)
11. [Grammar Summary](#11-grammar-summary)
12. [Compiler Behavior](#12-compiler-behavior)

---

## 1. File Structure

A `.gality` file is a **plain-text script** with UTF-8 encoding.

### Minimal File

```gality
@start start

[start]
旁白: Hello, world.
-> start
```

### Structure

```
@start <entry_node_id>       ← Entry point (required)
@char_persistence <mode>     ← Optional: persist | legacy

[<node_id>]                  ← Node declaration
<attribute>: <value>         ← Node attributes (optional)
<speaker>: <text>            ← Dialogue line
? [<text>] -> <target>       ← Choice (optional)
-> <next_node_id>            ← Destination (required)

[<another_node>]
...
```

### File Naming

- Extension: `.gality` (required)
- Encoding: UTF-8 (with or without BOM)
- Line endings: LF or CRLF (both work)

---

## 2. Directives

### `@start`

Declares the entry point of the script.

```gality
@start node_01
```

**Rules**:
- Must appear **once**
- Must appear **before any node**
- The target must exist as a node

**Default**: If missing, the compiler uses `node_01`.

### `@char_persistence`

Controls how `char_*` and layered part directives behave when omitted.

```gality
@char_persistence legacy
```

**Values**:

| Value | Behavior |
|---|---|
| `persist` (default) | Omitted `char_*` directives keep the previous slot; empty values clear individual slots; changing/removing a base clears that slot's parts unless re-specified |
| `legacy` | Each dialogue node starts with an empty character stage; only `char_*` listed on that node remain; layered parts are cleared with their slot and may be specified on the same node |

**Rules**:
- Must appear **before any node**
- Defaults to `persist` when omitted
- Compiled into the AST as `"char_persistence"`
- `main_story_multi.gality` uses `@char_persistence legacy` to preserve its
  authored clear-on-omit behavior

### `->` (Advance)

Points to the next node.

```gality
[node_a]
旁白: Some text.
-> node_b
```

**Rules**:
- Appears at the **end of a node**
- Only one `->` per node (except in `IF` branches)
- Target must exist

**Special case**: Self-reference keeps the game on the same node:

```gality
[the_end]
旁白: 故事結束。
-> the_end
```

---

## 3. Nodes

A **node** is the basic unit of a script. Every node has:

- An **ID** (unique within the file)
- **Content** (dialogue, choice, or action)
- **A destination** (`->`)

### Node Declaration

```gality
[node_01]
```

**Rules**:
- Must be enclosed in square brackets `[...]`
- ID can contain: letters, digits, underscore `_`, hyphen `-`
- **Recommended**: `snake_case` (e.g., `node_01`, `choice_after_class`)
- Must be **unique** within the file
- Case-sensitive (`Node_01` ≠ `node_01`)

### Node Types

Gality infers the type from content:

| Type | Detected When | Example |
|---|---|---|
| **Dialogue** | Has `speaker: text` | `學姐: 你好。` |
| **Choice** | Has `? [...]` lines | `? [選項] -> node` |
| **Condition** | Has `IF ... THEN ... ELSE` | `IF flag >= 1 THEN a ELSE b` |
| **Action** | Only has `$ var += N` | `$ favor += 10` |

**You don't declare the type** — Gality figures it out.

### Node IDs

**Valid**:
- `node_01`
- `choice-after-class`
- `chapter_1_intro`
- `N001`

**Invalid**:
- `[node 01]` — no spaces
- `[node.01]` — no dots
- `[節點01]` — no non-ASCII IDs (use ASCII for compatibility)

**Convention**: Use `node_NNN` for sequential nodes, `choice_NNN` for choices.

---

## 4. Dialogue Lines

The most common node content: a speaker and their line.

### Format

```gality
<speaker>: <text>
```

### Examples

**Narration** (no speaker box):

```gality
: 純旁白，沒有名字框。
```

**Named speaker**:

```gality
學姐: 你終於來了！
```

**Narration with label** (shows "旁白" in name box):

```gality
旁白: 春天的風吹過校園。
```

**Speaker with special characters**:

```gality
??? : 誰在說話？
```

### Rules

- **Colon is required**: `:` or `：` (both work)
- **Speaker** must not contain `:` or `：`
- **Text** can contain anything except newline
- **Text** can include rich tags (see [Section 8](#8-rich-text-tags))

### Text Wrapping

- Long text **automatically wraps** to the next line
- Wrapping respects CJK punctuation rules (避頭尾禁則)
- Line breaks in source are **ignored** (except for readability)

**Multi-line text**:

```gality
[node]
旁白: 第一行。
旁白: 第二行。
```

These are **two separate dialogue nodes**? No — they're **one node with two
lines**. The engine shows them sequentially after each advance.

Actually, **each `speaker: text` line is its own sub-node**. To have one
advance show multiple lines, use explicit `\n`:

```gality
[node]
旁白: 第一行。\n第二行。
```

**Note**: Currently, multi-line single nodes are **not supported**. Use
multiple nodes instead.

---

## 5. Choices

Present options to the player.

### Format

```gality
[choice_node]
? [option 1 text] -> target_node_1
? [option 2 text] -> target_node_2
? [option 3 text] -> target_node_3
```

### Rules

- Each choice is on its own line
- Starts with `?`
- Text is enclosed in `[...]`
- Target is prefixed with `->`
- **Minimum 1**, **maximum unlimited** (recommended: 2-5)

### Example

```gality
[choice_01]
? [包在我身上吧！] -> act_accept
? [架構好繁重啊...] -> act_hesitate

[act_accept]
學姐: 太好了！
-> next

[act_hesitate]
學姐: 你怎麼這麼沒信心？
-> next
```

### Choice with Condition

To conditionally show a choice, route through a condition node first:

```gality
[before_choice]
IF has_key >= 1 THEN choice_with_key ELSE choice_without_key

[choice_with_key]
? [打開秘密房間] -> secret_room
? [離開] -> leave

[choice_without_key]
? [離開] -> leave
```

### Choice Text Formatting

Choice text **cannot** include rich tags (currently). Plain text only.

**Special characters**: `[`, `]`, `->` are not allowed inside choice text.

---

## 6. Conditional Branching

Route the story based on variable values.

### Format

```gality
[condition_node]
IF <variable> <op> <value> THEN <then_node> ELSE <else_node>
```

### Operators

| Operator | Meaning |
|---|---|
| `>=` | Greater than or equal |
| `<=` | Less than or equal |
| `>` | Greater than |
| `<` | Less than |
| `==` | Equal to |

### Example

```gality
[route_check]
IF favorability >= 100 THEN good_route ELSE bad_route

[good_route]
旁白: 你走進了好結局。
-> the_end

[bad_route]
旁白: 事情變糟了。
-> the_end
```

### Chained Conditions

For multiple branches, chain condition nodes:

```gality
[route_selector]
IF san_loss >= 60 THEN abyss_route ELSE route_selector_2

[route_selector_2]
IF junior_favor >= 40 THEN junior_route ELSE route_selector_3

[route_selector_3]
IF favorability >= 100 THEN senior_route ELSE tech_route
```

### Supported Values

- **Integer**: `IF flag >= 1 THEN ...`
- **Boolean as int**: `IF has_key >= 1 THEN ...` (1 = true, 0 = false)
- **No strings**: Gality doesn't support string comparison

---

## 7. Variables (Blackboard)

Gality uses a **Blackboard** — a global key-value store for story state.

### Variable Types

- **Integer** (`int`) — numbers, counters, flags
- **Boolean** (`bool`) — true/false (stored as 0/1)

**No strings** — use integers for everything.

### Reading

Read values in conditions:

```gality
IF favorability >= 50 THEN friend_route ELSE stranger_route
```

### Writing

Modify values with `$`:

```gality
[action_node]
$ favorability += 10
-> next
```

### Operators

| Op | Meaning | Example |
|---|---|---|
| `+=` | Add | `$ favor += 10` |
| `-=` | Subtract | `$ san_loss -= 5` |
| `=`  | Assign | `$ has_key = 1` |

### Syntax

```gality
$ <variable_name> <op> <integer>
```

**Rules**:
- Variable names: `snake_case`, ASCII only
- Values: **integers only** (no floats, no strings)
- No spaces between `$` and variable name

### Example: Favorability System

```gality
[good_choice]
$ favorability += 10
-> next

[bad_choice]
$ favorability -= 5
-> next

[check_favor]
IF favorability >= 50 THEN close_ending ELSE distant_ending
```

### Multiple Mutations

Multiple `$` lines execute **in order**:

```gality
[action]
$ favorability += 10
$ san_loss += 5
$ has_met_senior = 1
-> next
```

### Default Values

Uninitialized variables default to **0**.

```gality
[check]
IF never_set >= 1 THEN a ELSE b
```

`never_set` is 0, so this goes to `b`.

### Read-Only Meta Counters (`meta.*` / `profile.*`)

The engine also maintains two layers of counters. Scripts can read them in
conditions, but never write them — they are not ordinary Blackboard variables.

| Counter | Layer | Increments when |
|---|---|---|
| `meta.rollbacks` | Session | a Time Machine rollback succeeds |
| `meta.saves` | Session | a manual save succeeds |
| `meta.autosaves` | Session | an autosave succeeds |
| `meta.loads` | Session | a save is loaded |
| `profile.launches` | Profile | the game boots |
| `profile.playthroughs` | Profile | a new game starts from the title |

**Session layer (`meta.*`)** — scoped to one playthrough. Counters survive
rollback (rolling back does not undo earlier counts). Each save file stores
its own session counters: writing a save counts that save, and loading the
file replaces the session layer with the stored values before adding 1 to
`meta.loads`. Starting a new game resets every `meta.*` counter to 0. Saves
written before meta counters existed load normally with all `meta.*` at 0.

**Profile layer (`profile.*`)** — scoped to the installation and kept across
all saves in `saves/profile_meta.json` (inside the OS writable data
directory). `profile.launches` counts every boot, while
`profile.playthroughs` counts only new-game starts.

Read a counter with the normal `IF` condition syntax:

```gality
[meta_gate]
IF profile.playthroughs >= 2 THEN veteran_route ELSE fresh_route

[lazy_reader]
IF meta.loads >= 5 THEN hint_shown ELSE no_hint
```

**Rules**:
- `meta.*` and `profile.*` are reserved, engine-owned namespaces. Writing to
  them (`$ meta.saves += 1`) fails the compiler and `validate_script.py`, and
  a hand-edited script JSON that writes one is ignored at runtime.
- Only the six names above exist. Reading an unknown `meta.*` / `profile.*`
  key gives a validator warning and evaluates to 0.
- Any other dotted name (for example `metas.saves`) is a compiler error.
- Values are saturating 32-bit integers: an increment at the maximum leaves
  the value there instead of wrapping around.

---

### Variable Naming Convention

Gality's demo uses:

| Pattern | Example | Purpose |
|---|---|---|
| `favorability` | `favorability >= 100` | Romance progress |
| `san_loss` | `san_loss >= 60` | Sanity/horror progress |
| `junior_favor` | `junior_favor >= 40` | Secondary character |
| `has_<item>` | `has_key = 1` | Boolean flags |
| `<character>_<stat>` | `senior_affection` | Character-specific |

**You can use any naming scheme** — these are conventions, not rules.

---

## 8. Rich Text Tags

Rich tags let you style text without leaving the script.

### Syntax

```gality
<tag>text</tag>
<tag=value>text</tag>
```

### Supported Tags

#### `<color=#RRGGBB>`

Changes text color.

```gality
旁白: <color=#FF5555>紅色</color>文字。
旁白: <color=#55FF55>綠色</color>文字。
旁白: <color=#5555FF>藍色</color>文字。
```

**Nested colors**:

```gality
旁白: <color=#FF5555>紅<color=#FFD700>金</color>紅</color>
```

#### `<shake>`

Shakes the text.

```gality
旁白: 這是<shake>震動</shake>文字。
```

#### `<wave>`

Vertical sine wave animation.

```gality
旁白: 這是<wave>波浪</wave>文字。
```

#### `<rainbow>`

Cycles through HSV colors.

```gality
旁白: 這是<rainbow>彩虹</rainbow>文字。
```

#### `<glitch>`

RGB chromatic aberration + jitter.

```gality
旁白: 這是<glitch>故障</glitch>文字。
```

#### `<speed=N>`

Changes typewriter speed for the enclosed text.

```gality
旁白: <speed=0.02>快速文字</speed>
旁白: <speed=0.15>慢速文字</speed>
```

- `N` = seconds per character
- Default: `0.04`

#### `<w=N>`

Pauses the typewriter at this point.

```gality
旁白: 我...<w=1.0>其實...<w=0.5>一直...
```

- `N` = pause duration in seconds
- Unlike `<speed>`, `<w>` inserts a one-time pause

#### `<font=name>`

Switches font for the enclosed text.

```gality
旁白: <font=bold>粗體文字</font>
旁白: <font=italic>斜體文字</font>
```

Font must be registered in `ui_theme.json`.

### Combining Tags

Tags can be nested:

```gality
旁白: <wave><rainbow>波浪彩虹</rainbow></wave>
旁白: <glitch><speed=0.3>慢速故障</speed></glitch>
```

**Order matters for visuals**:
- `<wave>` changes position
- `<rainbow>` changes color
- `<glitch>` adds RGB splitting
- All three can combine

### Self-Closing Tags

Currently, **all tags are paired** (`<tag>...</tag>`). Self-closing tags
(`<tag/>`) are not supported.

### Unknown Tags

If the compiler encounters an unknown tag:

- **Compiles with warning**
- Tag is **rendered literally** (visible to player)

This helps catch typos.

---

## 9. Node Attributes

Attributes configure the node's presentation.

### Common Attributes

| Attribute | Type | Example |
|---|---|---|
| `bg` | string | `bg: assets/bg/classroom.jpg` |
| `bgm` | string | `bgm: assets/audio/bgm_daily.ogg` |
| `cv` | string | `cv: assets/audio/cv_01.ogg` |
| `char` | string | `char: assets/characters/senior_normal.png` |
| `char_left` | string | `char_left: assets/characters/senior.png` |
| `char_center` | string | `char_center: assets/characters/president.png` |
| `char_right` | string | `char_right: assets/characters/junior.png` |
| `blink` / `mouth` / `overlay` | string | `blink: assets/characters/senior_blink.png` |
| `blink_left` / `blink_center` / `blink_right` | string | `blink_center: assets/characters/senior_blink.png` |
| `mouth_left` / `mouth_center` / `mouth_right` | string | `mouth_right: assets/characters/junior_mouth.png` |
| `overlay_left` / `overlay_center` / `overlay_right` | string | `overlay: assets/characters/senior_blush.png` |
| `active_char` | string | `active_char: left` |
| `speaking_char` | string | `speaking_char: none` |
| `weather` | string | `weather: rain` |
| `shake` | float | `shake: 0.5` |
| `fx` | string | `fx: vignette \| strength=0.5` |
| `trans` | string | `trans: diamond` |
| `duration` | float | `duration: 1.5` |
| `no_skip` | bool | `no_skip: true` |
| `wait` | float | `wait: 2.0` |
| `dialogueFont` | string | `dialogueFont: bold` |
| `nameFont` | string | `nameFont: italic` |

### `bg` — Background

```gality
[node]
bg: assets/bg/classroom.jpg
旁白: 這是一間教室。
-> next
```

**Relative path**: Paths are relative to `assets/`.

**When it changes**: The engine detects a new background and triggers a
transition (if `trans` is set).

**To remove background**:

```gality
[node]
bg: 
旁白: 沒有背景。
-> next
```

### `bgm` — Background Music

```gality
[node]
bgm: assets/audio/bgm_daily.ogg
旁白: 播放 BGM。
-> next
```

**Crossfade**: When BGM changes, the engine crossfades automatically (1.5s).

**To stop BGM**:

```gality
[node]
bgm: 
旁白: 停止 BGM。
-> next
```

### `cv` — Character Voice

```gality
[node]
cv: assets/audio/cv_01.ogg
學姐: 這句有配音。
-> next
```

**Playback**: Plays immediately when the line is shown.

**Spatial audio**: The voice is panned based on `active_char` (left/center/right).

### `char` / `char_left` / `char_center` / `char_right`

Show a character sprite.

```gality
[node]
char: assets/characters/senior_normal.png
學姐: 單角色，預設在中央。
-> next
```

**Multi-character**:

```gality
[node]
char_left: assets/characters/senior_normal.png
char_center: assets/characters/president_normal.png
char_right: assets/characters/junior_normal.png
active_char: center
社長: 三個人一起。
-> next
```

**Note**: `char:` is shorthand for `char_center:`.

**Persistence**: Characters persist until changed. Setting `char_left: ` with
empty value removes the left character. Scripts that need the pre-v0.4
clear-on-omit behavior can opt out with `@char_persistence legacy` at the top
of the script.

### Layered Character Parts (`blink`, `mouth`, `overlay`)

Attach transparent PNG layers to a character slot:

```gality
[node]
char: assets/characters/senior_normal.png
blink: assets/characters/senior_blink.png
mouth: assets/characters/senior_mouth_open.png
overlay: assets/characters/senior_blush.png
學姐: 你好。
-> next
```

- `blink`, `mouth` and `overlay` are shorthand for the `center` slot.
- Use `blink_left` / `blink_center` / `blink_right` (and the matching
  `mouth_*` / `overlay_*` names) for explicit slots.
- **Auto-attached parts**: when a node sets a base (`char`, `char_left`,
  `char_center`, or `char_right`), the compiler looks for
  `<base>_blink.<ext>` and `<base>_mouth_open.<ext>` in the same directory with
  the same extension (case-sensitive filename). Each file is checked
  independently: if it exists it is emitted as that slot's `blink_*` /
  `mouth_*` part exactly as if written explicitly; if it does not exist the
  slot gets no derived part, with no error or warning. Explicit
  `blink*`/`mouth*` directives — including an explicit empty value — win and
  skip derivation for that part. Derivation only happens on nodes that set a
  base for the slot (otherwise parts persist as usual), and `overlay_*` is
  never derived.

```gality
[node_auto]
char_left: assets/characters/yuqing_normal.png
旁白: yuqing_normal_blink.png 與 yuqing_normal_mouth_open.png 存在時會自動接上。
-> next
```

- Part PNGs must be transparent and the same dimensions as the base sprite.
- The compiler rejects missing part files. The runtime fallback to the base
  sprite only applies if a part fails to load after compilation.
- Draw order per slot: base → overlay → mouth → blink.
- Parts persist between nodes like `char_*` directives.
- Changing or removing a slot's base character clears that slot's parts unless
  they are re-specified in the same node.
- An empty value removes only that part:

```gality
[node]
blink_center:
旁白: 角色停止眨眼。
-> next
```

Runtime behavior and `characterParts` settings in `ui_theme.json` are
documented in the [Character Guide](character_guide.md#10-layered-character-parts).

### `active_char`

Controls who is "speaking":

```gality
active_char: left
```

**Values**: `left`, `center`, `right`

**Effect**:
- Active character is shown at full brightness
- Others are dimmed
- `none` (or any value other than `left`/`center`/`right`) means nobody is speaking: all visible characters are dimmed equally, typically for an off-screen speaker.

### `speaking_char`

Controls **only** which on-stage slot's mouth animates on this node:

```gality
[node]
char_left: assets/characters/senior_normal.png
char_right: assets/characters/junior_normal.png
active_char: right
speaking_char: none
旁白: 兩人靜靜聽著廣播。
-> next
```

**Values**: `left`, `center`, `right`, `none`
(case-insensitive, whitespace-trimmed; empty or unknown values mean `none`).

**When it is absent**: the mouth falls back to `active_char`, so every script that
does not use `speaking_char` behaves exactly as before.

**Node-scoped**: it applies only to the node that declares it and never carries
over to the next node — omit it on the following node to return to the
`active_char` fallback.

**Mouth only**: it never changes `active_char`, which slot is drawn bright or
dimmed, voice panning, or blinking. Use it when the speaker is off-screen
(narration, the protagonist, a phone call) while the staged character keeps its
`active_char` dimming. Naming a slot that has no mouth part simply keeps every
mouth closed. Choice, condition and action nodes ignore it, exactly like
`active_char`.

### `weather`

Sets the weather effect.

| Value | Effect |
|---|---|
| `none` | No weather (default) |
| `rain` | Rain particles |
| `snow` | Snow particles |
| `sakura` | Cherry blossom petals |

```gality
[node]
weather: rain
旁白: 外面下著雨。
-> next
```

**Persistence**: Weather persists until changed.

### `shake`

Triggers screen shake.

```gality
[node]
shake: 0.5
旁白: 地震了！
-> next
```

**Value**: 0.0 (no shake) to 1.0 (strong shake)

**Duration**: 0.4 seconds

### `fx` — FX Registry Effects

Start, layer or clear post-processing effects registered in the FX Registry.
The built-in effects can be used without writing any C++; see the
[FX Registry tutorial](fx_registry.md#1-use-the-built-in-effects-from-a-script)
for step-by-step examples and custom module authoring.

```gality
@start fx_demo

[fx_demo]
fx: vignette | strength=0.6, radius=0.45
旁白: 角落變暗了。
-> fx_grain

[fx_grain]
fx: film_grain | intensity=0.15, grain=2
旁白: 底片顆粒疊加在暗角上。
-> fx_clear

[fx_clear]
fx: clear
旁白: 關閉所有畫面特效。
-> fx_clear
```

**Syntax**:

```gality
fx: <name>
fx: <name> | key=value, key2=value2
fx: clear
fx: none
```

**Rules** (verified against `gality_compiler.py`):

- `<name>` starts with an ASCII letter, then letters, digits, `_` or `-`
  (regex `^[A-Za-z][A-Za-z0-9_-]*$`). Registry names are lowercase and
  case-sensitive; `fx: Vignette` compiles but is warned as unknown by
  `validate_script.py` and ignored at runtime.
- Parameters are comma-separated `key=value` pairs after `|`. Keys are
  identifiers (`[A-Za-z_][A-Za-z0-9_]*`); values must be non-empty. Surrounding
  whitespace is trimmed and surrounding double quotes on a value are stripped;
  the compiler normalizes the AST value to `name | key=value, key2=value2`.
- `clear` and `none` are equivalent (case-insensitive: `clear`, `none`, `NONE`)
  and are stored as `clear` in the AST. They must be the **entire** value and
  take no parameters. `fx: clear | strength=0.5` is parsed as an effect named
  `clear` with a parameter, warned as unknown, and ignored at runtime.
- An empty `fx:` value is ignored (no change to the chain).
- **One `fx:` per node**: if a node has multiple `fx:` lines, the last one
  wins. Layer effects across consecutive nodes.
- **Attribute order**: the compiler parses attributes anywhere in the node
  (even after the dialogue line), but by convention put `fx:` before the
  dialogue line like other attributes. `fx:` is independent of `trans:` and
  `duration:`: both apply when the node is entered, and the FX pass covers the
  rendered frame including transition frames. `fx = ...` is also accepted by
  the attribute parser, but `fx:` is the standard spelling.
- The compiler validates `fx:` **syntax** and exits with code 1 on malformed
  values. It cannot see C++ registrations, so it does not reject unknown names
  or unknown parameter keys. `validate_script.py` scans `src/fx/*.hpp` for
  `REGISTER_FX` names and warns about unknown names; the engine logs
  `[FXChain] Warning: unknown FX '<name>' (ignored)` and skips them without
  crashing.

**Built-in effects** (parameters and defaults; ranges and behavior are in the
[FX Registry reference](fx_registry.md#10-built-in-module-reference)):

| Name | Parameters (defaults) |
|---|---|
| `vignette` | `strength=0.55`, `radius=0.45`, `softness=0.55` |
| `film_grain` | `intensity=0.12`, `speed=10`, `grain=2` |
| `crt` | `curvature=0.08`, `scanlines=0.25`, `lines=270`, `flicker=0` |
| `chromatic_aberration` | `strength=2`, `angle=0`, `animate=false`, `speed=2` |
| `color_tint` | `mode=sepia`, `color=#ffb347`, `strength=0.6` |

Invalid parameters and values (for example `strength=abc`) are not rejected by
the compiler; each module clamps values or falls back to its default and
ignores unknown keys.

**Invalid example and actual compiler output**:

```gality
[node_bad]
fx: vignette | strength
旁白: 缺少 =value。
-> node_bad
```

```text
$ python3 devtools/scripts/gality_compiler.py bad.gality /tmp/out.json
[GalityCompiler] Error: Invalid FX parameter 'strength' (expected key=value)
$ echo $?
1
```

Other compiler errors: `Invalid FX name '<name>'` (for example `fx: 9bad`),
`Invalid FX parameter key '<key>'`, `Empty value for FX parameter '<key>'`,
and `Empty FX parameter` (for example a trailing comma). A complete list and
more examples are in
[DSL Syntax (Reference)](fx_registry.md#9-dsl-syntax-reference).

**Persistence**: Effects persist across nodes and are saved/loaded/rolled back
with the story (saved under `"fx"`; old saves without the field load with an
empty chain). Add another `fx:` on a later node to layer an effect (chain order
is the order effects were added; reusing a name restarts it in place);
`fx: clear` removes them all. Starting a new game or returning to the title
clears the chain. See
[Persistence](fx_registry.md#12-persistence-save--load--rollback).

**Accessibility**: Motion/flash effects honor `accessibility.reduceMotion`
(`film_grain` freezes, `crt` disables flicker, `chromatic_aberration` freezes
its pulse); static effects are unaffected. Custom modules can use
`FXBase::effectiveShakeScale()` (returns `0` under `reduceMotion`, otherwise
`accessibility.screenShakeScale`); screen shake in `PostFX` uses the same
settings. See [Accessibility](fx_registry.md#11-accessibility).

### `trans` / `duration` — Transition

Controls how the background changes.

```gality
[node]
bg: assets/bg/rooftop.jpg
trans: dissolve
duration: 1.5
旁白: 場景切換。
-> next
```

**Available transitions**:

| Name | Effect |
|---|---|
| `diamond` | Diamond mask reveal |
| `wipe_left` | Horizontal wipe from right |
| `dissolve` | Fade to black, then reveal |
| `clock` | Clock-style circular reveal |

**Duration**: Seconds (default: 1.0)

**Only triggers when `bg` changes**.

### `no_skip` — Forced Read

Prevents skipping during typewriter.

```gality
[node]
no_skip: true
幽靈: 你必須看完這句話。
-> next
```

**Effect**:
- `no_skip: true` — cannot skip during typewriter
- `no_skip: false` (default) — normal behavior

**Skip button**: Auto-stops when entering a `no_skip` node.

### `wait` — Mandatory Delay

Adds a delay after the typewriter completes.

```gality
[node]
no_skip: true
wait: 2.0
旁白: 打完字後還要等 2 秒。
-> next
```

**Effect**: Player cannot advance until `wait` seconds pass.

**Note**: `wait` works independently of `no_skip`.

### `dialogueFont` / `nameFont`

Override fonts for this node.

```gality
[node]
dialogueFont: bold
nameFont: italic
學姐: 這句用粗體，名字用斜體。
-> next
```

### Attribute Order

By convention, list attributes before the dialogue line:

```gality
// ✅ Recommended
[node]
bg: assets/bg/classroom.jpg
char: assets/characters/senior.png
學姐: 你好。
-> next
```

The compiler scans every line of the node, so a known attribute line placed
after dialogue is still parsed into the node, but placing attributes first
keeps scripts easier to read and avoids confusion.

---

## 10. Comments

Comments start with `//` or `#`.

```gality
// This is a comment
# This is also a comment

[node]
bg: assets/bg/classroom.jpg    // Inline comment
旁白: 你好。
-> next
```

**Rules**:
- `//` and `#` both work
- Comments extend to end of line
- Comment-only lines are ignored
- Inline comments are allowed

**Not supported**:
- Block comments (`/* ... */`)
- Nested comments

---

## 11. Grammar Summary

```
<file>          ::= <directive> <node>+

<directive>     ::= "@start" <node_id>
<directive>     ::= "@char_persistence" ("persist" | "legacy")

<node>          ::= "[" <node_id> "]" <attribute>* <content> "->" <node_id>

<attribute>     ::= <attr_name> ":" <value>

<fx_value>      ::= <fx_name> ("|" <fx_param> ("," <fx_param>)*)?
<fx_value>      ::= "clear" | "none"        // case-insensitive
<fx_param>      ::= <fx_key> "=" <non_empty_value>
<fx_name>       ::= [A-Za-z][A-Za-z0-9_-]*
<fx_key>        ::= [A-Za-z_][A-Za-z0-9_]*

<content>       ::= <dialogue> | <choice> | <condition> | <action>

<dialogue>      ::= <speaker> ":" <text>

<choice>        ::= ("?" "[" <text> "]" "->" <node_id>)+

<condition>     ::= "IF" <var> <op> <int> "THEN" <node_id> "ELSE" <node_id>

<action>        ::= ("$" <var> <mut_op> <int>)+

<speaker>       ::= <any_text_without_colon>

<text>          ::= <any_text_with_optional_rich_tags>

<node_id>       ::= <ASCII_identifier>

<var>           ::= <ASCII_identifier>

<op>            ::= ">=" | "<=" | ">" | "<" | "=="

<mut_op>        ::= "+=" | "-=" | "="

<int>           ::= <integer>
```

---

## 12. Compiler Behavior

The `.gality` compiler (`gality_compiler.py`) reads your script and produces
a JSON AST. A separate validator (`validate_script.py`) checks the compiled
JSON and project assets.

### Compilation Steps

1. **Read file**: UTF-8 decoding
2. **Parse lines**: Identify directives, nodes, attributes, choices,
   conditions, mutations and dialogue
3. **Detect node types**: By content
4. **Validate part files and `fx:` syntax**
5. **Generate AST**: JSON output

### What the Compiler Checks

| Check | Result |
|---|---|
| Missing layered part file (`blink_*` / `mouth_*` / `overlay_*`) | ❌ **Error** (exit code 1) |
| Auto-attached part file (`<base>_blink` / `<base>_mouth_open`) absent | Ignored (no derived part) |
| Malformed `fx:` name or parameters | ❌ **Error** (exit code 1) |
| Unknown `@char_persistence` mode | ⚠️ Warning (uses `persist`) |
| Missing `@start` | No error; defaults to `node_01` |
| Duplicate node IDs | Not checked by the compiler |
| Dangling `->` targets | Not checked by the compiler |
| Unknown attributes / rich tags | Not checked by the compiler |
| Malformed `IF` / `$` lines | Not checked by the compiler |

### What `validate_script.py` Checks

`validate_script.py` reads the compiled JSON and warns or fails on:

| Check | Result |
|---|---|
| Dangling `->` targets / references | ❌ Fails validation (prints `[ERROR]`) |
| Dead-end reachable nodes | ❌ Fails validation (prints `[WARN]`) |
| Unexpected unreachable nodes | ❌ Fails validation (prints `[WARN]`; expected nodes can be listed in `devtools/config/validate_ignore.json` or `--ignore-unreachable`) |
| Missing resource references | ❌ Fails validation (prints `[WARN]`; ignore list can suppress intentionally untracked media) |
| Unknown FX names (scanned from `src/fx/*.hpp` `REGISTER_FX`) | ⚠️ Warning |
| `speaking_char` values outside `left`/`center`/`right`/`none` | ⚠️ Warning (runtime treats them as `none`) |
| Endings by naming convention | Information only |

### Error Messages

Compiler error examples (exit code 1):

```
[GalityCompiler] Error: Invalid FX name '9bad'
[GalityCompiler] Error: Invalid FX parameter 'strength' (expected key=value)
[GalityCompiler] Error: Empty value for FX parameter 'strength'
[GalityCompiler] Error: 3 missing character part file(s):
  - node: blink_center = assets/characters/senior_blink.png
```

Compiler warning example:

```
[GalityCompiler] Warning: Unknown char_persistence mode 'weird', using 'persist'
```

### Output

The AST is JSON with this structure:

```json
{
  "start": "node_01",
  "char_persistence": "persist",
  "nodes": [
    {
      "id": "node_01",
      "type": "dialogue",
      "speaker": "學姐",
      "text": "你好。",
      "bg": "assets/bg/classroom.jpg",
      "fx": "",
      "next": "node_02"
    }
  ]
}
```

**You don't need to understand the AST** unless you're extending the compiler.

### Running the Compiler

```bash
python -m devtools.scripts.gality_compiler \
    assets/scripts/my_story.gality \
    assets/scripts/demo_long.json
```

### Compiler Options

Currently, the compiler accepts **positional arguments**:

```
gality_compiler.py <input.gality> <output.json>
```

**No flags or options.**

---

## Appendix: Complete Example

A small but complete script demonstrating all features:

```gality
@start intro

// ============================================================================
// INTRODUCTION
// ============================================================================

[intro]
bg: assets/bg/classroom.jpg
trans: diamond
duration: 1.5
bgm: assets/audio/bgm_daily.ogg
weather: sakura
char_center: assets/characters/senior_normal.png
旁白: 春天的教室，櫻花紛飛。
-> first_line

[first_line]
char_center: assets/characters/senior_smile.png
cv: assets/audio/cv_01.ogg
學姐: 你終於來了！
-> question

// ============================================================================
// CHOICE
// ============================================================================

[question]
char_center: assets/characters/senior_normal.png
學姐: 準備好了嗎？
-> choice_01

[choice_01]
? [準備好了！] -> act_confident
? [讓我想想...] -> act_hesitate

[act_confident]
$ favorability += 10
char_center: assets/characters/senior_happy.png
學姐: <wave>太好了！</wave>
-> final_check

[act_hesitate]
$ favorability -= 5
char_center: assets/characters/senior_pout.png
學姐: 你怎麼這麼沒信心？
-> final_check

// ============================================================================
// CONDITIONAL BRANCHING
// ============================================================================

[final_check]
IF favorability >= 10 THEN good_end ELSE bad_end

[good_end]
bg: assets/bg/rooftop.jpg
trans: dissolve
duration: 1.5
weather: sakura
char: assets/characters/senior_happy.png
no_skip: true
wait: 1.5
旁白: <color=#FFB7C5>你們一起走向了春天。</color>
-> the_end

[bad_end]
bg: assets/bg/classroom.jpg
weather: rain
char: assets/characters/senior_fear.png
shake: 0.3
旁白: <glitch>她轉身離開了。</glitch>
-> the_end

// ============================================================================
// END
// ============================================================================

[the_end]
bgm: 
旁白: 故事結束。
-> the_end
```

---

## Getting Help

- **Compiler errors**: Check the terminal output
- **Syntax questions**: See [Getting Started](getting_started.md)
- **Runtime issues**: See [UI Theme](ui_theme.md)
- **Bugs**: [GitHub Issues](https://github.com/moli0516/Gality/issues)

---

**Last updated**: 2026-12-22
