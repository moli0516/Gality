# Demo Story Revamp Plan (Phase 1 Audit)

Status: **audit complete, no story edits yet — awaiting approval of one option.**

Phase 2 addendum (after approval): the maintainer replaced Option A items 3–4
with stricter constraints. No existing speaker/text/`cv:`/choice text and no
existing node ids were changed; factual/repetition fixes are listed as known
issues in the PR instead of being applied. Implemented: minimal Reset Ending
reachability fix, `fx:`/`notify:` directives on existing nodes, and no new
nodes (to keep the C++ regression test's reachable-node count intact).

Source of truth: `assets/scripts/main_story_multi.gality` (4,765 lines) compiled to
`assets/scripts/demo_long.json` (ignored/untracked generated file, `.gitignore:51`)
with `devtools/scripts/gality_compiler.py`; graph facts were recomputed directly
from the compiled JSON and cross-checked against the source text.

### Phase 0 baseline (before any change)

| Check | Command | Result |
|---|---|---|
| Compile | `python3 devtools/scripts/gality_compiler.py assets/scripts/main_story_multi.gality assets/scripts/demo_long.json` | 670 valid AST nodes, start `node_01` |
| Validate | `python3 devtools/scripts/validate_script.py assets/scripts/demo_long.json` | PASS: 667/670 reachable (3 expected route-selector nodes), 0 dangling, 0 dead ends, 20 ending-pattern nodes, resources valid, FX names valid |
| Python tests | `python3 -m unittest discover -s devtools/tests -v` | 39 tests, OK (1 skipped: ML dependencies) |
| CMake build | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix)" && cmake --build build -j4` | Built target `gality` (6 non-fatal compiler warnings) |
| C++ tests | CI recipe (`g++ -std=c++17 -DGALITY_DEV_BUILD ...` for `ui_text_mainmenu`, `nine_slice_regression`, `layered_character_parts`, `fx_registry`) | All four exit 0, all assertions PASS |

### Save / settings / screenshot locations (overlap warning)

- **Loose run from repo root** (`build/gality`, `build-dev/gality`, or `./gality`
  with CWD = repo root): saves → `./saves/`, screenshots → `./screenshots/`,
  settings → `./assets/config/settings.json`, theme → `./assets/config/ui_theme.json`.
  The workspace already has tracked-ignored local files in `./saves/`
  (`achievements.json`, `gallery_progress.json`, `save_slot_1.json`, `slot_1.png`).
- **Loose run from `dist-dev/`**: saves/screenshots/settings are all relative to
  `dist-dev/` (`dist-dev/saves/` is currently empty, `dist-dev/assets/config/settings.json`
  differs from the repo copy). This is the safest existing loose target, but it
  is still inside the repo.
- **`build/Gality.app` bundle run**: `ResourcePath` redirects writable data to
  `~/Library/Application Support/Gality/` — `saves/`, `screenshots/`,
  `settings.json` (and `assets/`). That directory currently contains real
  maintainer saves (`autosave_1..3`, `save_slot_1/2`, `slot_*.png`,
  `achievements.json`, `gallery_progress.json`). Do **not** use the `.app` for
  test runs unless using a throwaway backup/HOME override.
- **Overlap risk**: both the repo-root loose run and the `.app` run can write
  into existing saves/achievements/gallery progress/settings. For Phase 2
  testing, copy the runnable files to a throwaway directory (or back up and
  restore `./saves`, `~/Library/Application Support/Gality`, and
  `dist-dev/saves`). Never stage/commit/revert the maintainer's local
  `assets/config/settings.json` or `assets/config/ui_theme.json`.

---

## 1. Current structure

### 1.1 Totals and graph verification

- **Nodes**: 670 = 607 dialogue + 29 action + 20 choice + 14 condition.
- **Edges**: 709 = 636 `next` (`->`) + 45 choice targets + 28 condition branches
  (14 `IF/THEN/ELSE` × 2).
- **Start**: `node_01`. Stage mode: `@char_persistence legacy` (stage is cleared
  every dialogue node; every node must re-declare characters/parts).
- **Acyclic except the restart loop**: `end_choice` has two identical options
  both targeting `node_01`. Treating those as terminal, topological order covers
  all 670 nodes.
- **Unreachable from `@start`** (static): 3 nodes, all intentionally in
  `devtools/config/validate_ignore.json`:
  - `node_route_selector`
  - `node_route_selector_2`
  - `node_route_selector_3`
  They are the commented "備援分歧（存檔相容）" chain and nothing targets them.
- **Cross-check against compiler output**:
  - 670 source node ids == 670 compiled node ids, no differences.
  - 636 source `->` lines == 636 compiled `next` fields, all targets match.
  - 45 source `? [...] ->` options == 45 compiled choice options, all targets match.
  - 14 source `IF` lines == 14 compiled `condition` objects; all 14 parse and
    their `THEN`/`ELSE` targets match. No malformed/ignored control-flow lines.
- **Existing helper**: `devtools/scripts/private/gality_graph.py` is a DOT
  visualizer only. It parses the `.gality` source with regexes, does **not**
  read the compiler output, does **not** emit `IF/THEN/ELSE` edges, and does not
  validate targets; it was not used for the counts below (it was only checked
  and found unsuitable for verification).

### 1.2 Chapters / source regions

| Region (source lines) | Nodes | Choice nodes | Condition nodes | Notes |
|---|---:|---:|---:|---|
| Prologue: 櫻花之春與底層工程的萌芽 (1–1104) | 169 | 7 | 0 | setup, 7 favorability choices |
| Act 1: 四人集結 (1105–2052) | 117 | 3 | 0 | introduces junior/president; first 2-slot staging |
| Act 2: 校園祭前夕的異常日常 (2053–2468) | 56 | 3 | 1 | ghost log/666MB; branch to library/infirmary/rooftop |
| Corrupt progression segment (2469–2720) | 33 | 0 | 0 | only entered at `san_loss >= 20` |
| Act 2: 校園祭當日 (2721–2889) | 24 | 0 | 0 | build/festival; no choices |
| Act 3 / final choice (2890–3131) | 29 | 2 | 4 | corrupt checkpoint + final choices; 3 orphan route selectors |
| Extra scenes: rooftop / library / infirmary (3132–3325) | 24 | 0 | 0 | optional side scenes (3 of the 20 choices) |
| Routes (3326–3665) | 54 | 4 | 9 | tech/senior/junior/abyss route logic + ending evals |
| Data-stream space (3666–3719) | 7 | 0 | 0 | `node_datastream_01..07` → abyss route |
| Endings 1–10 (3720–4751) | 155 | 0 | 0 | 10 endings, 10 ending evaluators |
| Ending menu (4752–4765) | 2 | 1 | 0 | `node_end_menu` → `end_choice` → restart |

### 1.3 Routes and ending flow

Entry to routes:

1. `node_final_precheck`: `IF san_loss >= 60 THEN node_final_corrupted ELSE node_final_normal`.
2. Normal path: `node_final_normal → … → choice_final` (4 options directly):
   - `相信學姐` → `node_r_senior_start`
   - `相信羽月` → `node_r_junior_start`
   - `相信自己` → `node_r_tech_start`
   - `相信黑暗` → `node_datastream_01` (7 nodes → `node_r_abyss_start`)
3. Corrupted path: `node_final_corrupted → … → choice_final_corrupted`:
   - First 3 options all → `node_final_corrupted_forced` → `node_r_abyss_start`
   - Fourth (`相信黑暗`) → `node_datastream_01` → `node_r_abyss_start`

Route sizes (reachable from route entry, excluding the restart loop):
tech = 48 nodes, senior = 85, junior = 71, abyss = 71, datastream = 78 (includes
shared abyss tail/endings).

All endings reach `node_end_menu → end_choice → node_01`. Static graph reports
20 "ending-pattern" ids because it also counts the 10 `node_ending_*_eval`
condition nodes; the actual ending nodes are the 10 below.

| # | Ending node | Eval condition (source) | Feasible? | Notes |
|---:|---|---|---|---|
| 1 | `node_ending_true` | `soulmate_eval`: favorability >= 130 | Yes (30 states) | Senior route → soulmate choice |
| 2 | `node_ending_commercial` | `commercial_eval`: favorability >= 100; `academic_eval` else; `soulmate_eval` else | Yes | Tech / senior branches |
| 3 | `node_ending_indie` | `opensource_eval`: junior_favor >= 40; `survivor_eval` else | Yes via opensource only | `survivor_eval` else is dead |
| 4 | `node_ending_academic` | `academic_eval`: favorability >= 80; `commercial_eval` else; `opensource_eval` else | Yes | |
| 5 | `node_ending_pointer` | `pointer_eval`: san_loss >= 100; `parasite_eval` else | Yes via pointer_eval only | `parasite_eval` else is dead |
| 6 | `node_ending_parasite` | `parasite_eval`: san_loss >= 110 | Yes (504 states) | always satisfied at eval |
| 7 | `node_ending_segfault` | `segfault_eval`: san_loss >= 80; `pointer_eval` else | Yes via segfault_eval only | `pointer_eval` else is dead |
| 8 | `node_ending_ascendance` | `ascendance_eval`: san_loss >= 80 | Yes (84 states) | always satisfied at eval |
| 9 | `node_ending_survivor` | `survivor_eval`: san_loss >= 60 | Yes (84 states) | always satisfied at eval |
| 10 | `node_ending_reset` | `ascendance_eval` else; `segfault_eval` else | **No — unreachable in play** | Both `else` branches require san_loss < 80, but values at those evals are always >= 105/95 |

**Unreachable endings**: `node_ending_reset` (1 of 10) is statically reachable
so `validate_script.py` lists it as reachable, but value-range analysis shows
zero valid paths. Equal implication: `survivor_eval`, `ascendance_eval`,
`pointer_eval`, `parasite_eval`, and `segfault_eval` each have a dead `ELSE`
branch (the exact five branches are listed in §1.6).

### 1.4 Variables

Only three integer variables exist (all start at 0; no `$ var = 1` flags).

| Variable | Mutated (nodes) | Read by conditions | Value range at `node_final_precheck` | Thresholds in conditions |
|---|---:|---:|---|---|
| `favorability` | 23 | 4 | 0 .. 130 | 100 (route_selector_3, commercial_eval), 80 (academic_eval), 130 (soulmate_eval) |
| `junior_favor` | 5 | 2 | -5 .. 30 | 40 (route_selector_2, opensource_eval) |
| `san_loss` | 23 | 8 | 55 .. 115 | 20 (corrupt_check), 60 (final_precheck, survivor_eval), 80 (ascendance_eval, segfault_eval), 100 (pointer_eval), 110 (parasite_eval) |

Ending-eval value ranges observed during reachability DP:
`commercial_eval` fav 35–150; `academic_eval` fav 25–140;
`soulmate_eval` fav 55–170; `opensource_eval` jun 25–50;
`survivor_eval` san 75–75; `ascendance_eval` san 105–105;
`pointer_eval` san 105–190; `parasite_eval` san 115–200;
`segfault_eval` san 95–180.

Dead/unused mutation findings:
- `act_end_survivor` adds `favorability += 20`, never read on that path
  (`survivor_eval` reads only `san_loss`).
- `act_end_quant` / `act_end_commercial` / `act_end_soulmate` values are only
  meaningful on their respective route; `favorability` is never read on the
  abyss/datastream route, and `junior_favor` is only read by
  `opensource_eval` on the senior route.
- The three route-selector nodes read all three variables but are never reached.
- No variable is wholly dead globally; there are no reads of a variable that is
  never written.

### 1.5 Choices (20 choice nodes, 45 options)

Fourteen choices lead to mutation action nodes; six do not mutate variables.
`choice_final_corrupted` has three options with identical targets (deliberate
"no choice" beat, but visually duplicate), and `end_choice` has two identical
restart options.

| Choice node (source line) | Options → targets [mutations] |
|---|---|
| `choice_01` (78) | `act_favor_up1` [favorability+10]; `act_favor_down1` [favorability-5] |
| `choice_02` (204) | `act_tech_json` [favorability-5]; `act_tech_dsl` [favorability+15] |
| `choice_03` (286) | `act_cafe` [favorability+10]; `act_train_home` [favorability+0] |
| `choice_04` (586) | `act_showoff` [favorability+10]; `act_modest` [favorability+5] |
| `choice_05` (672) | `act_sprint` [favorability+15]; `act_delay` [favorability-10] |
| `choice_06` (774) | `act_pillow` [favorability+15]; `act_push` [favorability-5] |
| `choice_07` (983) | `act_demo_perf` [favorability+10]; `act_demo_visual` [favorability+15] |
| `choice_101` (1158) | `act_listen_junior` [junior_favor+10, favorability+5]; `act_defend_engine` [junior_favor-5, favorability+10] |
| `choice_102` (1352) | `act_sit_senior` [favorability+15]; `act_sit_team` [junior_favor+10, favorability+5] |
| `choice_dive_reaction` (1919) | `act_pull_plug` [favorability+15]; `act_read_corrupt_memory` [san_loss+35, junior_favor+10] |
| `choice_library` (2207) | `node_library_01`; `node_265` |
| `choice_infirmary` (2333) | `node_infirmary_01`; `node_281` |
| `choice_rooftop` (2395) | `node_rooftop_01`; `node_290` |
| `choice_final` (2973) | `node_r_senior_start`; `node_r_junior_start`; `node_r_tech_start`; `node_datastream_01` |
| `choice_final_corrupted` (3075) | `node_final_corrupted_forced` ×3; `node_datastream_01` |
| `choice_tech_career` (3402) | `act_end_commercial` [favorability+20]; `act_end_quant` [favorability+10] |
| `choice_senior_destiny` (3487) | `act_end_soulmate` [favorability+40]; `act_end_opensource` [junior_favor+30] |
| `choice_junior_escape` (3559) | `act_end_survivor` [favorability+20, san_loss+20]; `act_end_ascendance` [san_loss+50] |
| `choice_abyss_fate` (3640) | `act_end_pointer` [san_loss+50]; `act_end_parasite` [san_loss+60]; `act_end_segfault` [san_loss+40] |
| `end_choice` (4764) | `node_01`; `node_01` (duplicate) |

### 1.6 Every conditional jump and its feasibility

Column `then/else` shows whether any reachable state can take that branch;
`dead` means static edge exists but no valid path satisfies the condition.

| Node | IF line (source) | Condition | THEN → target | ELSE → target | Feasibility |
|---|---:|---|---|---|---|
| `node_corrupt_check` | 2467 | `san_loss >= 20` | `node_corrupt_progression_01` | `node_298` | both reachable (168/168 states) |
| `node_final_precheck` | 2984 | `san_loss >= 60` | `node_final_corrupted` | `node_final_normal` | both reachable (252/84) |
| `node_route_selector` | 3124 | `san_loss >= 60` | `node_r_abyss_start` | `node_route_selector_2` | node unreachable — **dead chain** |
| `node_route_selector_2` | 3127 | `junior_favor >= 40` | `node_r_junior_start` | `node_route_selector_3` | node unreachable — **dead chain** |
| `node_route_selector_3` | 3130 | `favorability >= 100` | `node_r_senior_start` | `node_r_tech_start` | node unreachable — **dead chain** |
| `node_ending_commercial_eval` | 3415 | `favorability >= 100` | `node_ending_commercial` | `node_ending_academic` | both reachable (38/46) |
| `node_ending_academic_eval` | 3418 | `favorability >= 80` | `node_ending_academic` | `node_ending_commercial` | both reachable (46/38) |
| `node_ending_soulmate_eval` | 3500 | `favorability >= 130` | `node_ending_true` | `node_ending_commercial` | both reachable (30/54) |
| `node_ending_opensource_eval` | 3503 | `junior_favor >= 40` | `node_ending_indie` | `node_ending_academic` | both reachable (42/42) |
| `node_ending_survivor_eval` | 3573 | `san_loss >= 60` | `node_ending_survivor` | `node_ending_indie` | THEN always (84); **ELSE dead** |
| `node_ending_ascendance_eval` | 3576 | `san_loss >= 80` | `node_ending_ascendance` | `node_ending_reset` | THEN always (84); **ELSE dead** |
| `node_ending_pointer_eval` | 3658 | `san_loss >= 100` | `node_ending_pointer` | `node_ending_segfault` | THEN always (504); **ELSE dead** |
| `node_ending_parasite_eval` | 3661 | `san_loss >= 110` | `node_ending_parasite` | `node_ending_pointer` | THEN always (504); **ELSE dead** |
| `node_ending_segfault_eval` | 3664 | `san_loss >= 80` | `node_ending_segfault` | `node_ending_reset` | THEN always (504); **ELSE dead** |

---

## 2. Feature coverage matrix

Counts are nodes/occurrences in the compiled 670-node story.

| Engine feature | Used? | Count / detail | Notes |
|---|---|---|---|
| Inline text `<color>` | Yes | 63 open tags | Main styling tag |
| Inline `<shake>` | Yes | 35 open tags | |
| Inline `<glitch>` | Yes | 32 open tags | Concentrated in corrupt/ghost scenes |
| Inline `<speed=N>` | Yes | 36 open tags | |
| Inline `<w=...>` pauses | Yes | 90 open tags | |
| Inline `<wave>` | **No** | 0 | Documented engine feature, unused |
| Inline `<rainbow>` | **No** | 0 | Documented engine feature, unused |
| `no_skip: true` | Yes | 31 nodes | 30 also set `wait`; `node_300` only `no_skip` |
| `wait: N` | Yes | 30 nodes (0.8–3.0 s) | Corrupt/ghost/final/abyss scenes |
| Weather | Yes, but short-lived | 30 nodes: sakura 16, rain 9, snow 5 | See §3: compiler defaults every node to `weather: none`; only `node_01→node_02` has the same weather on consecutive nodes |
| Transitions (`trans:` + `duration:`) | Yes | 88 nodes: dissolve 46, wipe_left 18, diamond 13, clock 11 | All 4 masks in `assets/masks/` used |
| Multi-slot characters | Yes (2 slots only) | `char_left` 93, `char_center` 182, `char_right` 91; 87 nodes with 2 slots | **0 nodes with 3 slots**; no 3-character composition |
| `active_char` | Yes | 87 nodes: left 49, right 38 | Together with the 2-slot staging nodes (never center-specified) |
| Layered blink parts | Yes (placeholders) | 61 nodes: center 30, left 24, right 20 | 50 senior / 24 junior / 13 both (matches `docs/character_guide.md`) |
| Layered mouth parts | Yes (placeholders) | 61 nodes: center 30, left 24, right 20 | Same slots as blink |
| Layered `overlay` parts | **No** | 0 | Used only in `layered_parts_demo.gality` |
| `cg:` CG display | Yes | 17 CG nodes = 17 unique CGs, each shown once; 17 `cg: clear` nodes | All 17 match `assets/config/gallery.json` exactly; 7 story CGs + 10 ending CGs |
| `notify:` | Yes | 21 nodes: chapter 4, info 1, warning 3, error 3, achievement 10 | No info/warning beats in early chapters; achievement notifications are the ending flow |
| `shake:` attribute | Yes | 67 nodes, values 0.2–1.0 | Some scenes also use `<shake>` tags; no `fx:` scenes |
| `fx:` FX Registry | **No** | **0 nodes** | None of `vignette`, `film_grain`, `crt`, `chromatic_aberration`, `color_tint` used; no `fx: clear` |
| Rollback | Runtime only | 128-step history (`ConfigManager`/`StoryExecutor`); 46 mutation nodes / 14 conditions can be rolled back | No script directive; mentioned in text (`node_19`) but not demonstrated as a showcase beat |
| Saves / autosave | Runtime only | `saves/save_slot_*.json`, `saves/autosave_*`; snapshot includes vars, slots, parts, FX, weather | No script directive; story mentions save/load (`node_07`, `node_17`) |
| Backlog | Runtime only | All 607 dialogue lines feed `BacklogUI`; mentioned in `node_17` | No script directive |
| Choices with variables | Yes | 20 choice nodes / 45 options; 14 choices lead to mutation nodes; 46 nodes carry mutations | 6 choices are pure branch choices with no variable change (library/infirmary/rooftop/final/final_corrupted/end_choice) |
| Backgrounds / BGM / CV | Yes | `bg` 607 nodes (13 unique), `bgm` 79 (8 unique), `cv` 250 (227 unique) | All referenced files exist |
| `@char_persistence legacy` | Yes | Top-level directive | Every dialogue node repeats base/parts; documented behavior |

---

## 3. Verifiable content problems

### 3.1 Graph / logic

1. **Reset Ending 10/10 is unreachable in play** (`node_ending_reset`, CG
   `assets/cg/ending_reset.png`, achievement `強制重置`). Only reachable from
   `ascendance_eval` else (`san_loss < 80`) or `segfault_eval` else
   (`san_loss < 80`); the route actions add +50/+40 to a base `san_loss` of at
   least 55, so those evals see 105 and 95–180. All 5 dead `ELSE` branches and
   the orphan route-selector chain are in §1.6.
2. **Orphan fallback chain**: `node_route_selector` / `_2` / `_3` have no
   incoming edge. They are ignored by the validator but remain dead code (their
   comment says "備援分歧（存檔相容）" — keep only if old-save compatibility is
   intended).
3. **Duplicate restart option**: `end_choice` has two identical
   `重新體驗故事 (Restart from Beginning) -> node_01` options.
4. **Duplicate corrupted options**: `choice_final_corrupted` has three options
   all targeting `node_final_corrupted_forced` (intentional forced-choice
   illusion or leftover; needs an author decision).

### 3.2 Outdated or unverifiable engine facts in narration

In-story meta-narration describes features; some no longer match the repo:

| Node(s) | Claim | Repo fact |
|---|---|---|
| `node_06`, `node_17` | `Command 模式` interface | No matches for `command` in `src/`; no Command mode in docs or config |
| `node_r_tech_07`, `node_comm_02`, `node_acad_01` | `無鎖佇列` / `高併發無鎖` / `多執行緒無鎖佇列` | No `std::thread`, `std::atomic`, or lock-free queue in `src/`; `grep` finds no threading code |
| `node_116`, `node_seg_06` | `DLL 函式庫` / `SFML DLL` | Project now builds a macOS `.app` with dylibs (`build_game.sh`, `ResourcePath`); Windows DLL is only one platform |
| `node_133`, `node_surv_09` | `v1.0.0-release`, `Gality v1.0.0 正式發布` | Repo release docs: `CHANGELOG.md` latest is 0.3.1, README badge 0.3.0; v1.0.0 is a roadmap item |
| `node_r_tech_01` | `120 FPS 無抖動` / `99.8%` cache hit | README/perf docs target/verify 60 FPS; 120 FPS/99.8% are unverifiable demo hype |
| `node_163`, `node_164`, `node_275` | BGM/BGS/voice independent mix; per-character voice volume sliders | `ConfigManager` has master/bgm/voice/sfx only; no BGS channel and no per-character volume; `node_275` ("音訊混音測試...通過") implies otherwise |
| `node_93` | F1 jump to node and edit favorability | **Accurate**: `DebugOverlay` has NodeJumper and Blackboard integer editing (`commitInputValue`), F1 default key is set in config |
| `node_147_listen` / `node_188` | stage has "沒有角色多槽位立繪" then "三槽位加即時暗調" | Engine supports 3 slots/active dim and the story later claims it; but the demo itself never uses all 3 slots together in any node (0 of 670) |
| `node_04`, `node_36`, `node_44`, `node_59` | SFML 3.x, C++17, GLSL blur, Data-Driven UI Theme | Accurate per `src/` and docs |

Also outside the story (maintainer-facing config, not edited in Phase 2):
`assets/config/title_menu.json` version text is `v0.1.0`, `assets/config/app.json`
says `0.3.0`, README badge 0.3.0, CHANGELOG 0.3.1 — a project-wide version
inconsistency worth a separate cleanup.

### 3.3 Engine semantics that limit current content

1. **Weather is effectively one-line**: the compiler initializes every node with
   `"weather": "none"`, and `main.cpp` calls `weatherSystem.setWeather(...)` on
   every node. The docs say "Weather persists until changed", but only
   `node_01`→`node_02` (both explicitly `sakura`) keeps it for two nodes; the
   other 28 explicit weather nodes are immediately reset to `none` on the next
   node. Fixing the compiler is out of Phase 2 scope, so the content workaround
   is to repeat `weather:` on every node of a weather scene (or accept
   one-line flashes).
2. **`@char_persistence legacy`** forces repeating `char_*`/`blink_*`/`mouth_*`
   on every dialogue node. That explains the 4,765-line source and makes
   multi-slot/scene edits verbose; switching to `persist` is a behavior change
   (characters would stay until cleared) and should only be done if an approved
   option explicitly changes it.
3. **Layered parts are tiny placeholders**: the four tracked part PNGs
   (`senior_normal_blink/mouth_open`, `junior_normal_blink/mouth_open`) are
   64×96 solid-color placeholders versus 864×1152 base sprites
   (`docs/character_guide.md` documents this). The compiler requires them, but
   they cannot show real blinking/mouth animation; they are referenced on 61
   nodes.

### 3.4 Placeholder / repeated text and empty nodes

- Exact duplicate dialogue lines (3):
  - `明天就是週五截稿日了，我們一定能如期交付對吧？` — `node_109`, `node_seg_03`
  - `社辦的空氣瞬間凝結。` — `node_213`, `node_270`
  - `怎麼了？` — `node_277`, `node_library_05`
- `node_end_menu` uses `=== Gality Engine 完整篇章 ===` as a display heading
  and feeds into the duplicated `end_choice`.
- No dialogue node has empty text; all 29 actions, 20 choices, and 14 conditions
  are intentional control nodes. No missing asset references: validator passes;
  compiler part validation passes; all 17 gallery CGs exist.
- The ending CG `ending_reset.png` and its gallery entry exist but the ending is
  unreachable in normal play (see §3.1), so that gallery slot cannot be unlocked
  without debug jumps.

---

## 4. Revamp options

All options preserve the story premise, existing cast, all endings and route
logic *unless explicitly stated*. No new endings/characters/plot branches are
proposed. Any `fx:` work will use only the five registered effects, at most two
stacked, with `fx: clear` ending every effect scene; every new scene will be
checked with `accessibility.reduceMotion: true` and `false`.

### Option A — Minimal: FX/CG/notify showcase + factual fixes

- **Scope**: no restructuring. Add small showcase beats using existing assets
  and nodes; fix the verifiable errors in place.
- **Proposed changes**:
  - Add 2–3 short `fx:` beats (e.g., `vignette` + `film_grain` for the 666MB /
    ghost discovery; `crt` + `chromatic_aberration` for the corrupted terminal;
    `color_tint` for a memory/flashback beat), each with `fx: clear` and no more
    than 2 effects stacked. Add `notify:` info/warning lines where narrative
    beats already exist (e.g., 666MB discovery, festival deadline).
  - Use existing CGs on a few additional story beats (no new image assets) and
    fix the wrong/outdated factual lines listed in §3.2 (Command mode, DLL,
    v1.0.0, 120 FPS, lock-free/multithread, audio claims); fix the duplicate
    `end_choice` option.
  - Optional (needs explicit approval): fix weather by repeating `weather:` per
    node for 2–3 key scenes; fix `node_ending_reset` reachability by adjusting
    ending thresholds (this one *does* change route logic and is not included by
    default).
- **Estimated nodes**: 670 → **~690–700** (+20–30 showcase nodes; existing node
  ids preserved).
- **Risks**: Low. No route logic change; no existing node id renamed/removed.
  Save files remain node-id compatible.
- **Asset needs**: None (reuse 13 backgrounds, 17 CGs, existing character sprites,
  existing UI). No new media or gitignore changes.
- **Unchanged**: all 10 endings, all routes, all 14 conditions, 3 variables and
  their thresholds, 20 choice nodes, 670 existing node ids, `@char_persistence
  legacy`.

### Option B — Medium: restructure tech-demo chapters (recommended balance)

- **Scope**: Option A plus a structural cleanup of the demo pacing so each
  chapter demonstrates a different feature set; condense repetitive early
  exposition, add one short in-story "feature showcase" sequence, use 3-slot
  staging and missing text tags.
- **Proposed changes**:
  - Merge/condense ~50–80 low-value dialogue nodes in the prologue and Act 1
    (preserving every choice, route entry, ending, and key story beat).
  - Add ~35–45 nodes of showcase beats: a 3-slot character composition using
    `active_char`, `<wave>` / `<rainbow>` text moments, `fx:` vignette/film
    grain/CRT/chromatic aberration/color tint with `fx: clear`, expanded
    `notify:` info/warning, weather repeated across full scenes, and one
    `cg:` + `notify:` beat using an existing CG.
  - Fix the same factual errors as Option A and the duplicate restart choice.
  - Keep all variable semantics and ending evaluation thresholds unchanged;
    optionally include the Reset Ending fix as a separately approved sub-item
    (explicit route-logic change).
- **Estimated nodes**: 670 → **~620–660** net (remove/merge 50–80, add 35–45);
  target ~640 nodes.
- **Risks**: Medium. Node ids removed/merged may invalidate saves pointing at
  those nodes; must re-verify all 10 endings and all 14 conditions; dialogue
  pacing and tone need maintainer review; more scenes to test with
  `reduceMotion`.
- **Asset needs**: Reuse existing media. If a new showcase CG/background is
  desired, add one clearly named placeholder under `assets/` and `git add -f`
  that path (media is gitignored); not required for Option B.
- **Unchanged**: ending set and route logic, variable names/thresholds, final
  choice targets, all 14 conditions (unless the optional Reset fix is approved),
  `@char_persistence legacy` (unless separately approved to switch to `persist`).
- **Save-compat note**: any node id removed or renamed will be listed at
  implementation time; older saves may not match those ids.

### Option C — Full rewrite of early chapters (prologue + Act 1)

- **Scope**: Option A/B plus rewrite the 286 nodes of the prologue (169) and
  Act 1 (117) as a tighter, feature-first technical narrative, then keep Act 2,
  routes and endings intact.
- **Proposed changes**:
  - Rewrite `node_01`–`node_141` (prologue, 169 nodes) and
    `node_142`–`node_245` (Act 1, 117 nodes) with a new pacing and feature
    showcase; preserve choice ids
    (`choice_01`..`choice_07`, `choice_101`, `choice_102`) and all choice
    targets where practical, or document renamed ids explicitly.
  - Showcase multi-slot/3-slot staging, layered parts, weather persistence,
    `fx:` scenes, CGs, notify types, `<wave>`/`<rainbow>`, and consistent
    engine facts (C++17, SFML 3.x, 60 FPS target, 128-step rollback, LRU, UI
    theme, FX Registry, layered parts).
  - Keep all variables, mutations on choice targets, conditions, routes, and 10
    endings unchanged; optionally include the Reset Ending fix as a separately
    approved sub-item.
- **Estimated nodes**: 670 → **~700–760** (early chapters rewritten to ~310–360
  nodes; net +30–90).
- **Risks**: High. Narrative rewrite needs author review; many node ids change
  (save compatibility for early chapters); all routes and endings still need
  full regression; larger review surface for text/asset references.
- **Asset needs**: Reuse existing media; optional 1–2 placeholder
  backgrounds/CGs and real layered-part art (current 64×96 placeholders cannot
  show the feature properly) if the maintainer wants visual proof. Any new
  ignored media must be force-added explicitly.
- **Unchanged**: all 10 endings, route logic, variables/thresholds, final
  choice targets, Act 2/routes/endings content, `@char_persistence legacy`
  (unless separately approved).

### Recommendation

**Option B** gives the best balance between showcasing the current engine
(FX Registry, 3-slot staging, unused text tags, notify/weather language) and
limiting save-compatibility and review risk. Option A is the smallest safe
increment; Option C is best if the maintainer wants to re-author the opening
experience rather than patch it. The Reset Ending fix is intentionally split
out as an explicit route-logic decision for the maintainer.

---

## 5. Implementation guardrails after approval

- Edit only `assets/scripts/*.gality` (and small clearly named placeholder assets
  under `assets/` only if the approved option requires them; remember media is
  gitignored and must be added by explicit path, never `git add -A`).
- Do not modify `src/`, `CMakeLists.txt`, `.github/`, `devtools/scripts/`, engine
  docs, or the maintainer's local `assets/config/{settings,ui_theme}.json`.
- Preserve existing node ids where practical; list every renamed/removed id and
  state save impact.
- After each batch: compile (`gality_compiler.py`), validate
  (`validate_script.py`), confirm no dangling/unreachable nodes, re-run Python
  tests and four C++ tests, and play the changed section from a throwaway
  working directory (never the `.app` against real saves).
- `fx:` rules: registered names only (`vignette`, `film_grain`, `crt`,
  `chromatic_aberration`, `color_tint`), at most 2 stacked, end each effect
  scene with `fx: clear`, no strong effects over long dialogue, and verify
  `reduceMotion` on/off behavior.
- Optional Python test (only if no engine change is needed): compile the
  story and assert node count, all ending reachability, and no unknown `fx:`
  names.
- Open a PR from `demo/revamp` to `master` titled `feat(demo): ...` after
  Phase 2; do not merge. Include exact commands run and observed results.
