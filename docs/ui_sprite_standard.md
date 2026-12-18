# UI Sprite Standard

This document defines the standard for **new** nine-slice UI sprites used by
`assets/config/ui_theme.json`.

The standard applies to sprites named `ui_*.png`. Legacy UI art
(`choice_normal.png`, `choice_hover.png`, `dialogue_box.png`, `name_box.png`)
is kept for compatibility and is reported by the validator as warnings.

---

## File Format

| Property | Requirement |
|---|---|
| Container | PNG |
| Bit depth | 8-bit per channel |
| Color type | RGBA (PNG color type 6 / PNG-32) |
| Color space | sRGB |
| Alpha | Straight (non-premultiplied) alpha |
| Interlacing | None |
| Design scale | Authored at 1× design resolution (1920×1080 logical px) |
| @2x variants | Optional later; use `pixelScale` in `ui_theme.json` to fit them |

Do not use palette PNGs, 16-bit PNGs, interlaced PNGs, or premultiplied alpha.
Use transparent pixels around rounded corners and glows.

---

## Naming and Location

Place UI sprites in `assets/ui/` using:

```
ui_<element>_<state>.png
```

Standard filenames:

| Element | State | Filename |
|---|---|---|
| Dialogue box background | default | `ui_dialogue_box.png` |
| Speaker name box | default | `ui_name_box.png` |
| Choice button | normal | `ui_choice_normal.png` |
| Choice button | hover | `ui_choice_hover.png` |
| Main menu button | normal | `ui_menu_button_normal.png` |
| Main menu button | hover | `ui_menu_button_hover.png` |
| Dialogue HUD button | normal | `ui_hud_button_normal.png` |
| Dialogue HUD button | hover | `ui_hud_button_hover.png` |
| Dialogue function button (optional) | normal | `ui_dialogue_button_normal.png` |
| Dialogue function button (optional) | hover | `ui_dialogue_button_hover.png` |
| Dialogue function button (optional) | active | `ui_dialogue_button_active.png` |
| Dialogue function button (optional) | disabled | `ui_dialogue_button_disabled.png` |

All states of the same element must share the same texture size and the same
border values.

---

## Recommended Sizes and Borders

Source dimensions are in logical pixels (1×). Borders are
`left / right / top / bottom` in source pixels.

| Element | Source size | Borders (L/R/T/B) | Center region | Notes |
|---|---|---|---|---|
| Dialogue box (`ui_dialogue_box.png`) | 512×256 | 70 / 70 / 70 / 70 | 372×116 | All decorative corner work inside 70 px |
| Name box (`ui_name_box.png`) | 256×96 | 20 / 20 / 20 / 20 | 216×56 | Rounded corners / badge frame |
| Choice normal (`ui_choice_normal.png`) | 256×96 | 40 / 40 / 15 / 15 | 176×66 | Same size/borders as hover |
| Choice hover (`ui_choice_hover.png`) | 256×96 | 40 / 40 / 15 / 15 | 176×66 | Gold or accent outline |
| Main menu button normal (`ui_menu_button_normal.png`) | 240×72 | 32 / 32 / 24 / 24 | 176×24 | Optional `mainMenu.buttonsLarge/buttonsSmall.normalImage` |
| Main menu button hover (`ui_menu_button_hover.png`) | 240×72 | 32 / 32 / 24 / 24 | 176×24 | Same size/borders as normal; hover outline |
| Dialogue HUD button normal (`ui_hud_button_normal.png`) | 96×36 | 16 / 16 / 12 / 12 | 64×12 | `dialogueButtons.normalImage`; applies to all HUD buttons |
| Dialogue HUD button hover (`ui_hud_button_hover.png`) | 96×36 | 16 / 16 / 12 / 12 | 64×12 | `dialogueButtons.hoverImage`; same size/borders as normal |
| Dialogue button normal (`ui_dialogue_button_normal.png`) | 128×48 | 12 / 12 / 12 / 12 | 104×24 | Optional |
| Dialogue button hover (`ui_dialogue_button_hover.png`) | 128×48 | 12 / 12 / 12 / 12 | 104×24 | Optional, same size as normal |
| Dialogue button active (`ui_dialogue_button_active.png`) | 128×48 | 12 / 12 / 12 / 12 | 104×24 | Optional, same size as normal |
| Dialogue button disabled (`ui_dialogue_button_disabled.png`) | 128×48 | 12 / 12 / 12 / 12 | 104×24 | Optional, same size as normal |

Minimum center size: **8 px in each axis**. The center region must never be
squashed to zero.

---

## Slice Rules

```text
┌──────────┬────────────────────┬──────────┐
│  Corner  │   Top edge strip   │  Corner  │
├──────────┼────────────────────┼──────────┤
│ Left     │                    │ Right    │
│ edge     │      Center        │ edge     │
│ strip    │                    │ strip    │
├──────────┼────────────────────┼──────────┤
│  Corner  │  Bottom edge strip │  Corner  │
└──────────┴────────────────────┴──────────┘
↑ left                            right ↑
```

- **Corners** — contain all non-uniform decoration (ornaments, diagonal lines,
  corner highlights, rounded corners, glows). Nothing decorative may cross
  from a corner into an edge strip or center.
- **Edge strips** — must be uniform along the stretch axis when using
  `edgeMode: "stretch"`:
  - top/bottom strips: each horizontal row must be constant across X;
  - left/right strips: each vertical column must be constant across Y.
  - Variation across the border thickness (e.g. an outline row followed by a
    fill row) is allowed.
  - For `edgeMode: "tile"`, the edge strip must be seamlessly tileable along
    the stretch axis.
- **Center** — must be flat, a gradient along one axis only, or seamlessly
  tileable when `centerMode: "tile"`. Do not put text or busy patterns in it.
- **Same element states** — normal/hover/active/disabled must use the same
  texture size and the same borders so the geometry does not jump on hover.
- **Transparent padding** — shadows and glows must be inside the border area,
  never extending past the texture edges or into the stretchable center.

---

## Transparent Padding and Color Bleed

Bilinear filtering (`setSmooth(true)`) samples neighboring texels. At the
outer edge of a sprite, transparent pixels with RGB `(0,0,0)` can create dark
halos.

- Keep at least the glow/shadow inside the border region; do not let a glow
  extend into the center or beyond the image.
- **Dilate RGB into fully transparent pixels**: fill RGB of `alpha == 0`
  pixels with the nearest opaque color (or the main fill color). Keep alpha at
  `0`. This is the color-bleed fix used by the placeholder generator.
- Export with straight alpha (do not premultiply RGB by alpha).

---

## Measuring Borders and a Worked Example

1. Open the sprite in an image editor (or use the validator output).
2. Find the largest decorative corner element (ornament, rounded corner,
   outline curve). Set `left`/`right`/`top`/`bottom` to enclose it.
3. Check that the remaining center region is at least 8×8 px.
4. Check that edge strips between corners are uniform along the stretch axis.
5. Run:

```bash
python3 devtools/scripts/validate_ui_sprites.py
```

### Worked example: `ui_choice_normal.png`

- Image size: **256×96**
- Rounded radius: 12 px; outline: 2 px; outline/fill start at y=0..1 and x=0..1
- Measure the corner/outline curve: it fits within **40 px** horizontally and
  **15 px** vertically → borders `40 / 40 / 15 / 15`
- Center region: `256 - 40 - 40 = 176 px` wide, `96 - 15 - 15 = 66 px` tall
  (both ≥ 8 px)
- Edge strips: top/bottom strips are constant across X; left/right strips are
  constant across Y

Put these values in `assets/config/ui_theme.json`:

```json
"choiceUI": {
  "normalImage": {
    "enabled": true,
    "texturePath": "assets/ui/ui_choice_normal.png",
    "left": 40,
    "right": 40,
    "top": 15,
    "bottom": 15,
    "edgeMode": "stretch",
    "centerMode": "stretch",
    "pixelSnap": true,
    "pixelScale": 1.0
  }
}
```

The validator prints the measured center size and strip variance, e.g.:

```
OK ui_choice_normal.png 256x96 borders 40/40/15/15 center 176x66
```

---

## Switching `ui_theme.json` to Standard Sprites

Existing configurations keep working unchanged. To switch an element to the
standard `ui_*.png` files:

Before (legacy):

```json
"choiceUI": {
  "normalImage": {
    "enabled": true,
    "texturePath": "assets/ui/choice_normal.png",
    "left": 40,
    "right": 40,
    "top": 15,
    "bottom": 15
  },
  "hoverImage": {
    "enabled": true,
    "texturePath": "assets/ui/choice_hover.png",
    "left": 50,
    "right": 50,
    "top": 15,
    "bottom": 15
  }
}
```

After (standard placeholders; note matching size/borders):

```json
"choiceUI": {
  "normalImage": {
    "enabled": true,
    "texturePath": "assets/ui/ui_choice_normal.png",
    "left": 40,
    "right": 40,
    "top": 15,
    "bottom": 15,
    "edgeMode": "stretch",
    "centerMode": "stretch",
    "pixelSnap": true,
    "pixelScale": 1.0
  },
  "hoverImage": {
    "enabled": true,
    "texturePath": "assets/ui/ui_choice_hover.png",
    "left": 40,
    "right": 40,
    "top": 15,
    "bottom": 15,
    "edgeMode": "stretch",
    "centerMode": "stretch",
    "pixelSnap": true,
    "pixelScale": 1.0
  }
}
```

For dialogue box/name box, change `backgroundImage.texturePath` and
`nameBoxImage.texturePath` similarly, and set `enabled: true` if you want the
nine-slice image to replace the solid fill.

Placeholder assets can be generated at any time:

```bash
python3 devtools/scripts/gen_placeholder_ui.py
python3 devtools/scripts/gen_placeholder_ui.py --force   # overwrite existing
```

The generator never overwrites existing files without `--force`.

---

## Validator

```bash
python3 devtools/scripts/validate_ui_sprites.py
python3 devtools/scripts/validate_ui_sprites.py --strict
python3 devtools/scripts/validate_ui_sprites.py --config path/to/ui_theme.json
```

- New `ui_*.png` files: violations are **errors** and exit code 1.
- Legacy files (names not starting with `ui_`): violations are **warnings**
  and exit code 0. Each legacy file gets one summary line with dimensions,
  borders, center squash factor at the configured display size, edge strip
  variance and state-size mismatch details.
- `--strict` turns warnings into errors (exit code 1).
- Checks: file exists, PNG 8-bit RGBA non-interlaced, borders non-negative and
  fit the texture, center ≥ 8 px each axis, edge strips uniform along the
  stretch axis (max per-row/per-column variance reported), corner alpha not
  entirely empty, matching sizes across states of one element.
- Uses only the Python standard library for 8-bit RGBA PNGs. If an unusual PNG
  layout needs Pillow, it is imported lazily and prints
  `python -m pip install Pillow` when missing.

---

## Checklist Before Committing a Sprite

- [ ] PNG-32 RGBA, sRGB, straight alpha, non-interlaced
- [ ] Authored at 1× (1920×1080 logical px)
- [ ] Named `ui_<element>_<state>.png` in `assets/ui/`
- [ ] Same size and borders for all states of the element
- [ ] Borders enclose all corner decoration and glows/shadows
- [ ] Center region is at least 8×8 px
- [ ] Edge strips are uniform along the stretch axis (or seamless for tile)
- [ ] Center is flat / one-axis gradient / seamless tileable
- [ ] RGB dilated into fully transparent pixels (no dark halo)
- [ ] `python3 devtools/scripts/validate_ui_sprites.py` passes with 0 errors
- [ ] `ui_theme.json` borders match the measured values

---

## AI image generation workflow

<!-- PLACEHOLDER: the author will paste the final AI image generation workflow here. -->

### Master style block

_TODO — placeholder for the final master style prompt/block._

### Per-sprite prompts

_TODO — placeholder for per-sprite generation prompts and parameters._

### Post-processing steps

_TODO — placeholder for resize, dilation, border measurement and export steps._

### Common failures

_TODO — placeholder for common generation failures and fixes._
