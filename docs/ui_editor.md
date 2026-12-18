# Dev-only UI Theme Editor

Gality includes an optional **visual theme editor** for `assets/config/ui_theme.json`.
It is built with SFML 3.x and the engine's native vector UI style — no third-party
GUI framework is used.

> **This is not a story editor.** Story authoring stays in VS Code + the `.gality` DSL.
> The theme editor only edits `ui_theme.json` and is intended to make visual UI
> tweaking faster during development.

---

## Availability

- **Dev builds only** (`GALITY_DEV_BUILD` defined, e.g. `build_dev.bat`).
  Release builds do not compile or link any editor code.
- **Disabled inside the macOS `.app` bundle.** The bundle is Release-only and
  read-only; run the Dev binary from the repository root instead.
- Run from the repository root so the loose `assets/` directory is available.

In Dev builds, `assets/config/ui_theme.json` is read from the **loose file**
first, falling back to `data.pak` if the loose file is missing. The log prints
which source was used.

---

## Opening the Editor

Press **F3** while the game is running.

- The editor opens as a full-screen overlay in the 1920×1080 design space.
- Press **F3** again to close it. If there are unsaved changes, a
  **Save / Discard / Cancel** confirmation modal appears.
- The same confirmation modal appears when quitting the application with
  unsaved changes.

Layout:

| Area | Contents |
|---|---|
| Left | Element list |
| Center | Live preview (real DialogueBox, ChoiceUI, dialogue buttons, notifications) |
| Right | Property inspector |
| Bottom | Status bar (path, unsaved marker, validation errors, hints) |

---

## What You Can Edit

- **Preview** — choose a background from `assets/bg`.
- **Dialogue Box** — position, size, background/border colors, text color,
  font size, line spacing, padding (left/top/right/bottom), outline/shadow
  colors + thickness/offset, legacy text shadow/outline, background nine-slice
  image. In the preview the padded text rectangle is drawn as a dashed overlay
  with four draggable edge handles (snaps to integers, clamps to non-negative,
  keeps a minimum text area). Text wraps and clips to that rectangle live.
- **Name Box** — position, size, colors, font, name text color/font size,
  `Align` (`left`/`center`), padding with the same dashed draggable overlay,
  optional outline/shadow, name box nine-slice image.
- **Main Menu** — select **Main Menu** in the preview scene switch to edit the
  real `TitleMenu`: title, subtitle, version text/font/color/outline/shadow/
  anchor/offset/alignment; large and small button groups (size, spacing,
  layout, anchor/offset, per-state colors, fontSize, optional normal/hover
  nine-slice images, editable button labels). The preview renders the real
  `TitleMenu` code path.
- **Choice UI** — width, height, spacing, start Y, font size, colors, normal/hover
  nine-slice images.
- **Dialogue Buttons** — enabled flag, position, button size, spacing, font size,
  skip interval, colors, **Normal Image** / **Hover Image** nine-slice sections
  (applied to all HUD buttons as a group), and the **buttons list** (add,
  remove, reorder, edit label, toggle enabled).
- **Notification Corner / Chapter / Settings** — sizes, offsets, colors, accents,
  font sizes, durations, sound names (from `assets/config/ui_sounds.json`).
- **Character Scaling** — `single`, `double`, `triple`, `bottomOffset`.
- **Fonts** — default font name (fonts are listed from `fonts.available`).

Optional keys absent from the current file (for example `dialogueBox.textShadow`,
`dialogueBox.textOutline`, `dialogueBox.dialogueFont`, `dialogueBox.nameFont`,
`dialogueBox.text.*`, `dialogueBox.nameBox.text.*`, `mainMenu.*`) are created
only when you edit them.

---

## Inspector Widgets

- **Number field** — drag horizontally to scrub, or click to type a value
  (Enter/Tab commits, Esc cancels).
- **Color picker** — click the swatch to expand RGBA sliders; edit the hex field
  (`#RRGGBB` or `#RRGGBBAA`) directly.
- **Dropdown** — fonts, notification sounds, and textures from `assets/ui`.
- **Checkbox** — enabled flags, text shadow/outline toggles.
- **Text field** — button labels.
- **Nine-slice editor** — texture preview with draggable left/right/top/bottom
  margin handles, `Edge Mode` / `Center Mode` dropdowns (`stretch` or `tile`),
  `Pixel Snap` checkbox, `Pixel Scale` number field, and three live sliced
  previews (small, wide, tall) so seams are visible.

---

## Direct Manipulation on the Preview

The preview renders the real UI classes using the in-memory theme, so edits
appear immediately.

- **Scene switch** — `Game UI` / `Main Menu` in the preview toolbar. The left
  element list follows the active scene; Main Menu lists Title, Subtitle,
  Large Buttons, Small Buttons and Version and renders the real `TitleMenu`.
- **Preview toggles** (Game UI scene) — show/hide each sample layer:
  `Show dialogue`, `Show choices`, `Show corner notification`,
  `Show chapter notification`. The chapter notification is off by default so
  its full-screen overlay does not dim the other samples. Selecting an element
  in the left list turns that element's sample layer on automatically.
- **Padding handles** — selecting Dialogue Box or Name Box draws the text area
  as a dashed rectangle; drag its left/right/top/bottom handles to adjust
  `dialogueBox.text.padding.*` or `dialogueBox.nameBox.text.padding.*` live.
- **Click** an element to select it (also selects it in the left list).
- **Drag** inside the selection to move it.
- **Drag a handle** to resize it.
- **Hold Shift** while dragging to lock to one axis.
- **Arrow keys** nudge the selected element by 1 px (**Shift = 10 px**).
- **Snap to grid** — toggle the `Snap 8px` checkbox in the preview header
  (enabled by default).
- **Esc** deselects.

Supported direct-manipulation elements:

| Element | Move | Resize |
|---|---|---|
| Dialogue Box | yes | yes (plus padding handles) |
| Name Box | yes | yes (plus padding handles) |
| Main Menu title / subtitle / version | yes (`offsetX`/`offsetY`) | no |
| Main Menu large / small button groups | yes (`offsetX`/`offsetY`) | no |
| Choice UI | vertical (`startY`) | width / height |
| Dialogue Buttons | no | button width / height |
| Notification Corner | yes (`marginX` / `marginY`) | width / height |

Other elements are edited through the inspector.

All drags and nudges write through `ThemeDocument`; **one drag gesture is one
undo step**.

---

## Shortcuts

| Action | Shortcut |
|---|---|
| Toggle editor | **F3** |
| Save | **Ctrl+S** / **Cmd+S** |
| Undo | **Ctrl+Z** / **Cmd+Z** |
| Redo | **Ctrl+Shift+Z** / **Cmd+Shift+Z** |
| Deselect / cancel field | **Esc** |
| Commit field | **Enter** / **Tab** |
| Nudge selected element | **Arrow keys** (Shift = 10 px) |

---

## Saving and Validation

- Saving writes pretty-printed JSON (4-space indent) to
  `assets/config/ui_theme.json` **atomically** (temporary file, then rename).
- One backup is kept as `assets/config/ui_theme.json.bak`.
- Unknown keys, key order, and untouched values are preserved. Loading and
  saving without edits produces a byte-identical file.
- Before writing, values are validated:
  - colors are 3–4 integers in `0..255`;
  - sizes are `> 0`;
  - nine-slice margins are `>= 0`;
  - nine-slice modes are `"stretch"` or `"tile"`;
  - `pixelSnap` is a boolean; `pixelScale` is `> 0`;
  - borders fit the PNG texture dimensions (left+right <= width,
    top+bottom <= height);
  - `texturePath` exists under `assets/` and is a readable PNG;
  - text padding values are `>= 0`, font sizes `> 0`, outline thicknesses
    `>= 0`, and the padded text area is not empty;
  - name box `align` is `"left"`/`"center"`; main menu anchors, alignment and
    group layout use supported values; group `buttons` have `action` and `text`.
- Invalid values block saving and show the errors in the status bar / modal.
- After a successful save, the editor reloads the theme into the live game UI
  so you can see the result without restarting.

> Saving updates the loose file only. **Release packaging still requires the
> packer** (`gality_packer`); the normal build scripts already run it.

---

## Limitations

- Not compiled or linked into Release builds.
- Disabled inside the macOS `.app` bundle.
- Not a story/script editor; `.gality` files remain VS Code-authored.
- Saving edits the loose `assets/config/ui_theme.json`; run `gality_packer`
  before producing a Release package.
- The editor's live reload applies theme values directly. In normal startup,
  `settings.json` text settings (font size, shadow/outline toggles, box opacity)
  still override the theme unless the corresponding `dialogueBox.text` /
  `nameBox.text` keys are present in `ui_theme.json`.
- Adding a new font entry loads it live; replacing the file behind an already
  loaded font name requires a restart.
- The preview uses sample text (including CJK) and three sample choices; it is
  not a full story preview.
- Legacy UI sprites (filenames not starting with `ui_`) are kept for
  compatibility; see [UI Sprite Standard](ui_sprite_standard.md) for new art.
- Only one backup (`.bak`) is maintained.
