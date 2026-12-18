# Face Part Detector (Optional Dev Tool)

`devtools/scripts/detect_face_parts.py` is an optional authoring spike that locates eye and mouth regions on an anime character image and writes same-canvas helper masks, a preview image, and landmark metadata. It is intended to speed up creating `blink_*`, `mouth_*`, and expression overlay PNGs for layered character parts.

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
- `--padding N`: mask dilation in pixels around the detected polygons (default `4`).
- `--device auto|cpu|mps`: PyTorch device selection (default `auto`).

The tool never modifies input files. If no face is detected or detector confidence is below `0.5`, it exits non-zero with a clear message and writes nothing. There is no silent fallback.

## Outputs

All PNG outputs use the exact input canvas dimensions:

- `eyes_mask.png`: white RGB with feathered alpha. White/opaque marks the eye region; pixels outside are transparent.
- `mouth_mask.png`: same convention for the mouth region.
- `preview.png`: input composited on white, with landmark points, index labels, polygon outlines, and mask edge overlays.
- `parts.json`: all 28 landmark coordinates and confidences, eye/mouth bounding boxes (inclusive pixel `[x0, y0, x1, y1]`), polygon points, mask bounding boxes, detector confidence, face bbox, padding/feather settings, and tool/model versions.

Mask pixels are rasterized from convex hulls of the eye and mouth landmark groups, dilated with a square maximum filter (`--padding`), then feathered with a Gaussian blur (`radius = 2.0`).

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

The eye masks use indices 11-22; the mouth mask uses indices 24-27.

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
- The tool only detects near-frontal face regions; it does not identify blink frames, produce closed-eye art, or generate the final layered PNG assets automatically.

## Tests

Pure-Python unit tests use synthetic landmarks and do not require ML dependencies or a GPU:

```bash
python3 devtools/tests/test_detect_face_parts.py
```

One optional CLI smoke test is skipped unless the ML dependencies and `assets/characters/senior_normal.png` are available:

```bash
~/gality_venvs/face_parts/bin/python devtools/tests/test_detect_face_parts.py
```
