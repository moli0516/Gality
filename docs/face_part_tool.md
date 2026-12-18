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
  [--force] [--mouth-open-ratio 0.5] [--preview-dir DIR]
```

The tool reads the 28 landmarks and mask PNGs recorded by `detect_face_parts.py`. It refuses to run when `parts.json` has `usable_for_parts` not equal to `true`, and refuses to overwrite an existing output unless `--force` is supplied. It does not modify the base image or any existing input.

Output naming convention (full base canvas size, RGBA, transparent outside the drawn region; clipped to the detector masks):

- `<base stem>_blink.png`: eye-region skin fill with a curved closed-eye line and small outer lash flick, using colors sampled from the base image. `eye_left_mask.png` and `eye_right_mask.png` clip the corresponding eyes.
- `<base stem>_mouth_open.png`: open-mouth interior with darker red-brown shading, a lighter tongue ellipse, and a thin upper-lip line. Width follows the detected mouth width; open height is `--mouth-open-ratio` times mouth width (default `0.5`). `mouth_open_mask.png` clips it.

An optional `--preview-dir DIR` writes verification previews outside the repository: `base_crop.png`, `blink_composite.png`, `mouth_composite.png`, and `compare.png` (side-by-side 3x face crops with labels).

Limitations:

- Hair strands crossing an eye or mouth will be covered by the procedural fill; the tool does not erase hair strands outside the eye/mouth polygons.
- **Glasses are unsupported.** Glasses frames can be overwritten or confused by the eye fill and closed-eye line; do not run this tool for characters such as `president_normal.png` without expecting cleanup work.
- Characters with unusable detection results should not use these parts. For example, `senior_corrupt.png` has `review` mouth/mouth-open regions and should be rejected rather than run.
- The result is a simple placeholder look (flat skin fill, simple curved lash line, simple mouth shape), suitable for demos and engine tests but not final art. Hand-drawn parts are recommended for final character art.
- This tool produces only placeholder PNG parts; it does not generate or alter final artwork.
