#!/usr/bin/env bash
set -Eeuo pipefail
PROJECT="$(realpath "${1:?Usage: build.sh PROJECT ROOT}")"
ROOT="$(realpath "${2:?Usage: build.sh PROJECT ROOT}")"
OUT_ROOT="$ROOT/output"; mkdir -p "$OUT_ROOT"
RESOURCE_DIR="$(python3 "$ROOT/scripts/resource_dir.py" "$PROJECT" "$OUT_ROOT")"
[[ -d "$PROJECT" ]] || { echo "ERROR: build input must be a project directory." >&2; exit 2; }
[[ -f "$PROJECT/index.html" ]] || { echo "ERROR: Phase 1 requires $PROJECT/index.html" >&2; exit 2; }
python3 "$ROOT/scripts/analyze.py" "$PROJECT" --out "$RESOURCE_DIR"
command -v psp-gcc >/dev/null 2>&1 && command -v psp-config >/dev/null 2>&1 && command -v make >/dev/null 2>&1 || { echo "ERROR: PSPDEV/PSPSDK is required for the EBOOT build." >&2; exit 2; }
if [[ -n "${WEB2PSP_FONT:-}" ]]; then FONT="$(realpath "$WEB2PSP_FONT")"
elif [[ -f "$ROOT/fonts/NotoSansCJK-Regular.ttc" ]]; then FONT="$ROOT/fonts/NotoSansCJK-Regular.ttc"
elif [[ -f /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc ]]; then FONT=/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc
else echo "ERROR: set WEB2PSP_FONT to a Unicode TTF/OTF/TTC font file." >&2; exit 2; fi
[[ -f "$FONT" ]] || { echo "ERROR: font file not found: $FONT" >&2; exit 2; }
python3 -c 'from PIL import Image,ImageFont' || { echo "ERROR: host Python Pillow is required to rasterize page glyphs." >&2; exit 2; }
BUILD="$(mktemp -d "$RESOURCE_DIR/.build.XXXXXXXX")"
echo "Build work directory: $BUILD"
INCLUDE_SERVER="${WEB2PSP_INCLUDE_SERVER:-no}"
OFFLINE="${WEB2PSP_OFFLINE:-0}"
PACK_PROJECT="$PROJECT"
if [[ -d "$PROJECT/node_modules" ]]; then
  command -v node >/dev/null 2>&1 || { echo "ERROR: Node.js is required to precompile local node_modules dependencies." >&2; exit 2; }
  node "$ROOT/scripts/precompile_project.js" "$PROJECT" "$BUILD/project" "$INCLUDE_SERVER"
  PACK_PROJECT="$BUILD/project"
elif [[ "$OFFLINE" == 1 ]]; then
  python3 - "$PROJECT" <<'PY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
remote = re.compile(r'<script\b[^>]*\bsrc\s*=\s*["\']\s*(?:https?:)?//', re.I)
for html in root.rglob('*.html'):
    if {'node_modules', '.git', 'output'} & set(html.relative_to(root).parts):
        continue
    if remote.search(html.read_text(encoding='utf-8', errors='replace')):
        raise SystemExit(f'ERROR: --offline forbids remote script/CDN references: {html}')
PY
fi
python3 "$ROOT/scripts/bundle_project.py" "$PACK_PROJECT" --archive "$BUILD/project.bundle.zip" --assembly "$BUILD/project_bundle.S" --include-server "$INCLUDE_SERVER"
python3 "$ROOT/scripts/font_pack.py" "$PROJECT/index.html" --font "$FONT" --out-dir "$BUILD"
python3 "$ROOT/scripts/save_id.py" "$PROJECT" --header "$BUILD/project_data.h"
python3 "$ROOT/scripts/input_config.py" --project-input "$PROJECT/input.json" --out "$BUILD/input_profile.h"
for f in main.c html.c html.h layout.c layout.h render.c render.h graphics.c graphics.h graphics3d.c graphics3d.h canvas2d.c canvas2d.h canvas_text.c canvas_text.h input.c input.h audio.c audio.h audio_codecs.c audio_codecs.h storage.c storage.h bundle_fs.c project_bundle.h page_loader.c page_loader.h js_runtime.c js_runtime.h Makefile; do cp "$ROOT/src/runtime/$f" "$BUILD/$f"; done
mkdir -p "$BUILD/third_party/audio"
for f in minimp3.h stb_vorbis.c; do cp "$ROOT/third_party/audio/$f" "$BUILD/third_party/audio/$f"; done
for f in duktape.c duktape.h duk_config.h; do cp "$ROOT/third_party/duktape/$f" "$BUILD/$f"; done
# Keep critical transitive headers explicit and fail before invoking make if a copy regresses.
cp "$ROOT/src/runtime/input.h" "$BUILD/input.h"
[[ -s "$BUILD/input.h" ]] || { echo "ERROR: input.h was not staged in $BUILD" >&2; exit 2; }
[[ -s "$BUILD/input_profile.h" ]] || { echo "ERROR: generated input_profile.h is missing" >&2; exit 2; }
make -C "$BUILD" clean all
[[ -f "$BUILD/EBOOT.PBP" ]] || { echo "ERROR: PSPSDK make did not produce EBOOT.PBP" >&2; exit 1; }
cp "$BUILD/EBOOT.PBP" "$RESOURCE_DIR/EBOOT.PBP"
sha256sum "$RESOURCE_DIR/EBOOT.PBP" > "$RESOURCE_DIR/EBOOT.PBP.sha256"
{
  echo 'Web2PSP Phase 1 PSP HTML/Canvas subset build: PASS'
  echo "Project: $PROJECT"
  echo "Resources: $RESOURCE_DIR"
  echo "EBOOT: $RESOURCE_DIR/EBOOT.PBP"
  echo "Font: $FONT"
  echo 'The ZIP_STORED project archive and Duktape engine are embedded in EBOOT; classic inline/relative scripts execute and local CSS files are applied.'
  echo "--offline: $OFFLINE; local node_modules precompile: $([[ -d "$PROJECT/node_modules" ]] && echo yes || echo no); server/ files included as inert bundle data: $INCLUDE_SERVER."
  echo 'Implemented JS subset: Canvas 2D rectangles, paths (arc/ellipse/fill), gradients, fillText, BMP drawImage with scaling/cropping, fixed 480x272 Canvas sizing, bounded timers, PSP keyboard and raw button events, Web2PSP.js dynamic button-to-action mapping, Web2PSP audio playback/microphone capture, and a basic synchronous Web Audio oscillator/gain subset.'
  echo 'Audio supports PCM WAV resampling plus memory-decoded MP3/Ogg Vorbis, subject to the decoder PCM memory cap. Microphone capture depends on compatible PSP hardware/accessory and can fail at runtime. Canvas is rendered 1:1 at a fixed 480x272 size; alternate Canvas and screen dimensions are rejected.'
  echo 'WebGL/Three.js, CDN/network script loading, full DOM/browser event loop, Canvas transforms, PNG/JPEG/GIF decoding, and full browser Web Audio scheduling/graphs remain unsupported.'
  echo 'Software 3D subset: CPU perspective triangles, model transform, near/far clipping, inverse-depth buffering, Lambert/toon/unlit shading, materials, bilinear uncompressed BMP texturing, OBJ loading and keyframe transform helpers; see docs/3d-rendering.md. PSP target behavior is not tested here.'
  echo 'Node.js server processes cannot run on PSP; optional server/ files are embedded only as data. A reachable external HTTP server and protocol are needed for Wi-Fi remote saves.'
  echo "PPSSPP runtime test: run $RESOURCE_DIR/EBOOT.PBP in PPSSPP; emulator is not invoked automatically."
} > "$RESOURCE_DIR/build-report.txt"
rm -rf "$BUILD"
echo "Build output saved to: $RESOURCE_DIR"
cat "$RESOURCE_DIR/build-report.txt"
