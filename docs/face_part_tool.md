# Face Part Detector (Optional Dev Tool)

`devtools/scripts/detect_face_parts.py` is an optional analysis-only authoring aid that locates eye and mouth regions on an anime character image and writes same-canvas helper masks, preview images, and landmark metadata. It is intended to speed up drawing `blink_*`, `mouth_*`, and expression overlay PNGs for layered character parts.

The tool **does not generate or alter artwork**. It only writes masks, previews, and JSON metadata for human reference.

The tool is **not** part of the game build, CMake targets, or Release binary. Python ML dependencies are isolated in `devtools/requirements-ml.txt` and are never added to the game's main requirements files.

## Install (external venv)

`anime-face-detector==0.1.0` requires Python 3.12 or newer. Create the virtual environment outside the repository:

```bash
python3 -m venv ~/gality_venvs/face_parts
~/gality_venvs/face_parts/bin/python -m pip install --upgrade pip
~/gality_venvs/face_parts/bin/python -m pip install -r devtools/requirements-ml.txt
```

Run the tool with that interpreter. Do not create a `.venv` inside the repository.

```bash
~/gality_venvs/face_parts/bin/python devtools/scripts/detect_face_parts.py \
  assets/characters/senior_normal.png \
  --out-dir /tmp/gality_face_parts/senior_normal \
  --padding 4 \
  --device auto
```

Options:

- `INPUT.png`: input image (RGBA inputs are composited onto white for detection; outputs stay at the original canvas size).
- `--out-dir DIR`: required output directory.
- `--padding N`: backward-compatible base mask dilation in pixels (default `4`).
- `--eye-padding N`: eye mask dilation in pixels for `eyes_mask.png`, `eye_left_mask.png`, and `eye_right_mask.png` (default: same as `--padding`).
- `--mouth-padding N`: mouth dilation in pixels for `mouth_mask.png` and `mouth_open_mask.png` (default: same as `--padding`).
- `--include-brows`: include the matching eyebrow landmarks in each eye mask (default: off). Eyebrows are index 5–7 for its image-left eye and 8–10 for its image-right eye. Each contour group is convex-hulled separately; the eye mask is the union of its eye hull and optional eyebrow hull.
- `--mouth-extend-down N`: downward extension in pixels for `mouth_open_mask.png`. Default: `0.6 x mouth width`, with a minimum of `12 px`, where mouth width is the inclusive pixel width of the mouth landmark bounding box (`x1 - x0 + 1`). The default scales conservatively with mouth size while guaranteeing enough room for a visible open-mouth edit on small mouths.
- `--mouth-extend-side N`: sideways extension in pixels per side for `mouth_open_mask.png`. Default: `0.15 x mouth width`. The default gives a modest margin for the corners of an open mouth without covering neighboring cheeks.
- `--min-landmark-score S`: warn for eye/mouth landmarks with confidence below `S` (default `0.3`). Warnings never fail the run and do not change detector thresholds.
- `--strict`: still write all outputs, but exit with code `2` and print a stderr message listing the reviewed regions if any of `eye_left`, `eye_right`, `mouth`, or `mouth_open` has `quality: "review"`. Without `--strict`, the tool keeps the default behavior: warnings are printed and the exit code remains `0`.
- `--device auto|cpu|mps`: PyTorch device selection (default `auto`).

The tool never modifies input files. If no face is detected or detector confidence is below `0.5`, it exits non-zero with a clear message and writes nothing. There is no silent fallback. Low landmark confidence is reported as warnings and `review` quality fields rather than failure, unless `--strict` is used.

## Outputs

All PNG outputs use the exact input canvas dimensions:

- `eyes_mask.png`: white RGB with feathered alpha for the union of both eye regions; transparent outside.
- `eye_left_mask.png`: mask for the image-left eye (landmarks 11–16, plus 5–7 with `--include-brows`).
- `eye_right_mask.png`: mask for the image-right eye (landmarks 17–22, plus 8–10 with `--include-brows`).
- `mouth_mask.png`: mask for the closed-mouth region (landmarks 24–27).
- `mouth_open_mask.png`: derived from the mouth region, extended downward by `--mouth-extend-down` and widened by `--mouth-extend-side` in canvas pixels, clamped to the canvas.
- `preview.png`: input composited on white, with distinct colored outlines for left eye, right eye, mouth, and mouth-open masks; region labels; all landmark indices; low-confidence landmarks in red; and a legend.
- `overlay.png`: original image (alpha-aware on white) with each of the four masks tinted semi-transparently in its preview color for placement review.
- `parts.json`: all 28 landmark coordinates and confidences, detector confidence, face bbox, per-region polygons, inclusive mask bounding boxes `[x0, y0, x1, y1]` (`mask_bbox`), tight canvas bounding boxes `[x, y, width, height]` (`mask_bbox_xywh`), quality fields, low-confidence warnings, top-level `usable_for_parts` boolean, top-level `notes` list, padding/mouth extension settings, and tool/model versions.

Mask pixels are rasterized from convex hull polygons (not bounding rectangles), dilated with a square maximum filter using the region padding, then feathered with a Gaussian blur (`radius = 2.0`). The mouth-open polygon is the mouth hull extruded downward and widened, then convex-hulled and clamped to the canvas.

`eye_left` and `eye_right` refer to **image-left and image-right** (viewer's perspective, smaller/larger x coordinates), not the character's anatomical left/right. `parts.json` records this explicitly in `eyes.naming` and in each eye's `image_side` field.

Each eye, mouth, and mouth-open region includes:

```json
"quality": "ok",
"quality_reason": "all mouth landmarks >= min-landmark-score 0.3"
```

A region gets `"quality": "review"` when any of its eye/mouth landmarks is below `--min-landmark-score`. Each low-confidence landmark is listed under `low_confidence` with its index, name, group (`left eye`, `right eye`, `mouth`), coordinates, and score, and the same details are printed as `WARNING` lines on stderr. `mouth_open.quality` mirrors `mouth.quality` because it is derived from the mouth region.

`parts.json` also includes `usable_for_parts`, which is `true` only when all four regions (`eye_left`, `eye_right`, `mouth`, and `mouth_open`) have quality `ok`, and a `notes` list describing naming, reference-only usage, confidence caveats, and any regions marked `review`. With `--strict`, a false `usable_for_parts` causes exit code `2` after all outputs are written.

## Landmark Layout

The 28 landmark indices follow the official `hysts/anime-face-detector` `demo.ipynb` "Contour Definition" layout:

| Indices | Contour |
|---|---|
| 0-4 | `FACE_BOTTOM_OUTLINE` |
| 5-7 | `LEFT_EYEBROW` |
| 8-10 | `RIGHT_EYEBROW` |
| 11-13 | `LEFT_EYE_TOP` |
| 14-16 | `LEFT_EYE_BOTTOM` |
| 17-19 | `RIGHT_EYE_TOP` |
| 20-22 | `RIGHT_EYE_BOTTOM` |
| 23 | `NOSE` |
| 24-27 | `MOUTH_OUTLINE` |

The eye masks use indices 11-22; the mouth mask uses indices 24-27. `eye_left_mask.png` uses indices 11-16 (the image-left eye) and `eye_right_mask.png` uses indices 17-22 (the image-right eye), with matching eyebrow groups 5-7 and 8-10 when `--include-brows` is enabled.

## Using the Masks When Drawing Blink and Mouth Parts

The masks are drawing guides only; this tool does not produce final part PNGs.

- Draw only inside the mask region, on a transparent canvas of the **same size as the base character sprite**. Do not crop the final part canvas unless your layered-part pipeline expects cropped art; the mask bounding boxes in `parts.json` are provided only as a reference for the exported mask regions.
- For a closed-eye/blink part, use `eye_left_mask.png` and `eye_right_mask.png` to locate each eye. Keep eyelashes and glasses frames in the closed-eye part so the closed expression remains visually consistent with the base sprite.
- For a mouth-open part, draw the open mouth inside `mouth_open_mask.png`, which extends the closed-mouth region downward and sideways to leave room for the open shape. Keep the closed-mouth region as the base frame.
- Inspect `overlay.png` to judge placement and `preview.png` to review region outlines and low-confidence landmarks before drawing.

## License and Provenance

- Tool and detector code: [hysts/anime-face-detector](https://github.com/hysts/anime-face-detector) is released under the MIT License. Its vendored code under `anime_face_detector/_vendor/` is derived from mmpose v0.29.0, mmdetection v2.28.2, and mmcv v1.7.0 under the Apache License 2.0 (see upstream `THIRD_PARTY_LICENSES.md`).
- Pretrained weights: the YOLOv3 face detector and HRNetV2 landmark weights are hosted on Hugging Face Hub and released under the MIT License, like the upstream code. As stated in the upstream model cards and license: the weights were trained by hysts and are provided as is, without warranty of any kind, including with respect to the provenance of the training data.
- Weights are downloaded by `anime-face-detector` on first use (Hugging Face Hub cache). They are **not** committed to this repository.

## Limitations

- The detector is trained for **near-frontal** anime faces. Profile faces, strong head tilts, and extreme angles are not reliably supported.
- Glasses frames across the eyes and narrow/squinting eyes can reduce landmark accuracy.
- Heavy occlusion (hair over the face, hands, props), dark/black eyes, and glitch/visual-effect artifacts can reduce accuracy or cause detection failure. Failures are reported as non-zero exits rather than guessed fallbacks.
- Landmark confidence values are detector outputs and are not calibrated probabilities; values may exceed 1.0.
- Low-resolution or very large character images may need manual review of `preview.png` and manual cleanup of the generated masks. The masks are starting points, not final production parts.
- Regions with low-confidence landmarks are marked `review`; the detector threshold is not retuned automatically. Check `preview.png` and `overlay.png` before using a `review` region.
- Quality `"ok"` only means the detector scores passed the landmark-confidence threshold, **not** that the mask is meaningful or suitable for drawing parts. A high detector score can still place a mask over the wrong visual feature.
- Unsuitable images include fully black or missing eyes, a mouth that is already wide open in the base sprite, heavy hair occlusion over the eyes or mouth, and glitch/visual-effect artifacts. `senior_corrupt.png` is an example of an unsuitable image: it produces a high face-detection score but has low-confidence mouth landmarks and a wide corrupt grin, so its mouth/mouth-open regions are marked `review`. Such characters should not use blink/mouth parts; drawing parts over them would not produce a coherent layered animation.
- Use `--strict` in automation or batch checks to exit with code `2` when any of `eye_left`, `eye_right`, `mouth`, or `mouth_open` is marked `review`; inspect the regions listed in the stderr message. `usable_for_parts` in `parts.json` is `true` only when all four regions are `ok`, but even `true` requires visual confirmation in `preview.png` and `overlay.png`.
- The tool only detects near-frontal face regions; it does not identify blink frames, produce closed-eye art, or generate or alter final layered PNG artwork.

## Tests

Pure-Python unit tests use synthetic landmarks and do not require ML dependencies or a GPU:

```bash
python3 devtools/tests/test_detect_face_parts.py
```

One optional CLI smoke test is skipped unless the ML dependencies and `assets/characters/senior_normal.png` are available:

```bash
~/gality_venvs/face_parts/bin/python devtools/tests/test_detect_face_parts.py
```

## Procedural placeholder parts

`devtools/scripts/gen_procedural_face_parts.py` creates simple placeholder blink and mouth-open PNG part layers for characters whose detector result is usable. It is a **procedural drawing script using Pillow and numpy only**. It is **not** a generative AI or diffusion model, and it adds no ML dependencies.

Run the detector first with `--strict` into a temporary directory, then run the procedural tool:

```bash
~/gality_venvs/face_parts/bin/python devtools/scripts/detect_face_parts.py \
  assets/characters/senior_normal.png \
  --out-dir /tmp/gality_face_parts/senior_normal --strict

python3 devtools/scripts/gen_procedural_face_parts.py \
  assets/characters/senior_normal.png \
  --parts-json /tmp/gality_face_parts/senior_normal/parts.json \
  --out-dir assets/characters \
  [--force] [--blink-only] [--blink-method curve2|curve|squash] \
  [--curve2-thickness-scale 0.6] [--squash-ratio 0.18] \
  [--mouth-open-ratio 0.5] [--preview-dir DIR]
```

The tool reads the 28 landmarks and mask PNGs recorded by `detect_face_parts.py`. It refuses to run when `parts.json` has `usable_for_parts` not equal to `true`, and refuses to overwrite an existing output unless `--force` is supplied. It does not modify the base image or any existing input. `--blink-only` writes only the blink output so existing mouth-open files remain untouched.

Output naming convention (full base canvas size, RGBA, transparent outside the drawn region; clipped to the detector masks):

- `<base stem>_blink.png`: blink part. The selected `--blink-method` controls the eye rendering. `eye_left_mask.png` and `eye_right_mask.png` clip the corresponding eyes.
- `<base stem>_mouth_open.png`: open-mouth interior with darker red-brown shading, a lighter tongue ellipse, and a thin upper-lip line. Width follows the detected mouth width; open height is `--mouth-open-ratio` times mouth width (default `0.5`). `mouth_open_mask.png` clips it.

### Blink methods

The generator supports three procedural blink methods. `curve2` is the default. `curve` is retained for comparison, and `squash` is experimental: on `senior_normal.png` and `junior_normal.png` it does not produce a visible closed-eye line.

- `--blink-method curve`: previous default; fills the eye landmark hull and draws a simple closed-eye arc with a fixed thin line and outer lash flick. It can leave the original thick upper-lash band or lower-lid line visible as a ghost/double line when the fill hull is smaller than the drawn eye.
- `--blink-method curve2` (default): measures a full eye fill region from the eye hull plus connected dark lash/outline pixels inside the eye mask (restricted to the mask, using connected components), covers the whole eye including the original upper-lash band and lower lid, then draws a lowered closed-eye curve. The closed-eye line uses one shared eye-height-relative baseline: both eyes drop by the same relative `35%` of the average measured eye height from their measured upper-lid line, and both use the averaged upper-lid arc curvature. Thickness is the shared median measured lash-band thickness scaled by `--curve2-thickness-scale` (default `0.6`); color is sampled from the original lash line; the outer lash flick is retained. Rendering uses 4x supersampling, mask clipping, and a `2.0 px` fill-edge feather so the skin fill blends less visibly. Trade-off: removes the double-line problem and keeps both eyes consistent, but the redrawn line is still simpler than hand-drawn lashes and depends on the relative-darkness threshold.
- `--blink-method squash` (experimental): uses the same measured full eye region, squashes the original eye pixels vertically toward the upper-lash boundary by `--squash-ratio` (default `0.18`), keeps only dark low-saturation lash/outline pixels relative to the sampled lash color (dropping iris/sclera colors), and composites them over a feathered skin-colored fill of the original region. The same ratio and lash-color thresholds are used for both eyes; rendering uses 4x supersampling and mask clipping. It is experimental because it can drop fine lashes or retain dark non-lash pixels, and in testing did not produce a visible closed-eye line on the sample characters.

An optional `--preview-dir DIR` writes verification previews outside the repository: `base_crop.png`, `blink_composite.png`, `mouth_composite.png`, and `compare.png` (side-by-side 3x face crops with labels).

Limitations:

- Hair strands crossing an eye or mouth will be covered by the procedural fill; the tool does not erase hair strands outside the eye/mouth polygons. Hair pixels inside the eye mask may be overpainted, while hair outside the mask is left untouched.
- **Glasses are unsupported.** Glasses frames can be overwritten or confused by the eye fill and closed-eye line; do not run this tool for characters such as `president_normal.png` without expecting cleanup work.
- Characters with unusable detection results should not use these parts. For example, `senior_corrupt.png` has `review` mouth/mouth-open regions and should be rejected rather than run.
- The result is a simple placeholder look (flat skin fill, simple curved lash line, simple mouth shape), suitable for demos and engine tests but not final art. Hand-drawn parts are recommended for final character art.
- Both `curve2` and `squash` rely on darkness/saturation thresholds relative to sampled skin and lash colors; they are meant as placeholder demos, not production-quality replacements for hand-drawn blink frames.
- This tool produces only placeholder PNG parts; it does not generate or alter final artwork.
