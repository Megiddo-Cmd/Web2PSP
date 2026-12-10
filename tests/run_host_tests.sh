#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
CC="${CC:-cc}"
PYTHON="${PYTHON:-python3}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cd "$ROOT"
FLAGS=(-std=c99 -Wall -Wextra -Werror)
"$CC" "${FLAGS[@]}" -Isrc/runtime tests/test_html.c src/runtime/html.c src/runtime/layout.c -o "$TMP/test_html"
"$TMP/test_html"
"$CC" "${FLAGS[@]}" -Isrc/runtime tests/test_graphics.c src/runtime/graphics.c -lm -o "$TMP/test_graphics"
"$TMP/test_graphics"
"$CC" "${FLAGS[@]}" -Isrc/runtime tests/test_graphics3d.c src/runtime/graphics3d.c src/runtime/graphics.c -lm -o "$TMP/test_graphics3d"
"$TMP/test_graphics3d"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Isrc/runtime tests/test_input.c src/runtime/input.c -o "$TMP/test_input"
"$TMP/test_input"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Isrc/runtime -c src/runtime/audio.c -o "$TMP/audio.o"
"$CC" -std=c99 -w -Ithird_party/audio -Isrc/runtime -c src/runtime/audio_codecs.c -o "$TMP/audio_codecs.o"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Ithird_party/audio -Isrc/runtime tests/test_audio.c "$TMP/audio.o" "$TMP/audio_codecs.o" -lm -o "$TMP/test_audio"
"$TMP/test_audio"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Isrc/runtime tests/test_storage.c tests/mock_psp_io.c src/runtime/storage.c -o "$TMP/test_storage"
"$TMP/test_storage"
mkdir -p "$TMP/js-project/scripts" "$TMP/js-project/libs" "$TMP/js-project/assets" "$TMP/js-project/styles"
printf '%s' 'var loadedValue = 6 * 7;' > "$TMP/js-project/scripts/game.js"
cp examples/hello-web/scripts/game.js "$TMP/js-project/scripts/sample.js"
cp examples/hello-web/libs/Web2PSP.js "$TMP/js-project/libs/Web2PSP.js"
printf '%s' 'asset-ok' > "$TMP/js-project/assets/message.txt"
cp examples/hello-web/assets/greeting.txt "$TMP/js-project/assets/greeting.txt"
cat > "$TMP/js-project/assets/triangle.obj" <<'OBJ'
v 0 0 0
v 1 0 0
v 0 1 0
f 1 2 3
OBJ
cp examples/hello-web/assets/icon.bmp "$TMP/js-project/assets/sample-icon.bmp"
cp examples/hello-web/assets/icon.bmp "$TMP/js-project/assets/icon.bmp"
printf '%s' '.title { color: #ff0000; }' > "$TMP/js-project/styles/game.css"
python3 - "$TMP/js-project/assets/pixel.bin" <<'PY'
import pathlib,sys
pathlib.Path(sys.argv[1]).write_bytes(bytes([0,255,17,34]))
PY
python3 - "$TMP/js-project/assets/test.wav" <<'PY'
import pathlib,struct,sys
samples=bytes([128,255,128,0])
fmt=struct.pack('<HHIIHH',1,1,44100,44100,1,8)
data=b'RIFF'+struct.pack('<I',36+len(samples))+b'WAVEfmt '+struct.pack('<I',16)+fmt+b'data'+struct.pack('<I',len(samples))+samples
pathlib.Path(sys.argv[1]).write_bytes(data)
PY
python3 - "$TMP/js-project/assets/icon.bmp" <<'PY'
import pathlib,struct,sys
# 2x2, 24-bit bottom-up BMP: top row red/green, bottom row blue/white.
rows=bytes([255,0,0,255,255,255,0,0, 0,0,255,0,255,0,0,0])
hdr=b'BM'+struct.pack('<IHHI',54+len(rows),0,0,54)
dib=struct.pack('<IiiHHIIiiII',40,2,2,1,24,0,len(rows),2835,2835,0,0)
pathlib.Path(sys.argv[1]).write_bytes(hdr+dib+rows)
PY
"$PYTHON" scripts/bundle_project.py "$TMP/js-project" --archive "$TMP/project.bundle.zip" --assembly "$TMP/project_bundle.S"
"$CC" -std=c99 -w -Ithird_party/duktape -c third_party/duktape/duktape.c -o "$TMP/duktape.o"
(cd "$TMP" && "$CC" -std=c99 -c project_bundle.S -o project_bundle.o)
"$CC" "${FLAGS[@]}" -Ithird_party/duktape -Isrc/runtime -c src/runtime/bundle_fs.c -o "$TMP/bundle_fs.o"
"$CC" "${FLAGS[@]}" -Ithird_party/duktape -Isrc/runtime -c src/runtime/page_loader.c -o "$TMP/page_loader.o"
"$CC" "${FLAGS[@]}" -Ithird_party/duktape -Isrc/runtime -c src/runtime/html.c -o "$TMP/html.o"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Ithird_party/duktape -Isrc/runtime -c src/runtime/js_runtime.c -o "$TMP/js_runtime.o"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Isrc/runtime -c src/runtime/storage.c -o "$TMP/storage_runtime.o"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Isrc/runtime -c tests/mock_psp_io.c -o "$TMP/mock_psp_io.o"
"$CC" "${FLAGS[@]}" -Isrc/runtime -c src/runtime/graphics.c -o "$TMP/graphics.o"
"$CC" "${FLAGS[@]}" -Isrc/runtime -c src/runtime/graphics3d.c -o "$TMP/graphics3d.o"
"$CC" "${FLAGS[@]}" -Isrc/runtime -c src/runtime/canvas2d.c -o "$TMP/canvas2d.o"
cat > "$TMP/font_data.h" <<'H'
#ifndef TEST_FONT_DATA_H
#define TEST_FONT_DATA_H
#include <stdint.h>
typedef struct { uint32_t cp; uint16_t x,y,w,h,advance; uint8_t bold,color_emoji; } FontGlyph;
#define FONT_TEX_W 512
#define FONT_TEX_H 2
#define FONT_GLYPH_COUNT 1
static const FontGlyph font_glyphs[1]={{63,0,0,1,1,1,0,0}};
static const uint32_t font_pixels[FONT_TEX_W*FONT_TEX_H]={0xffffffffu};
#endif
H
"$CC" "${FLAGS[@]}" -I"$TMP" -Isrc/runtime -c src/runtime/canvas_text.c -o "$TMP/canvas_text.o"
"$CC" "${FLAGS[@]}" -Itests/psp_stubs -Ithird_party/duktape -Isrc/runtime -c tests/test_js_runtime.c -o "$TMP/test_js_runtime.o"
"$CC" "$TMP/test_js_runtime.o" "$TMP/js_runtime.o" "$TMP/storage_runtime.o" "$TMP/mock_psp_io.o" "$TMP/graphics.o" "$TMP/graphics3d.o" "$TMP/canvas2d.o" "$TMP/canvas_text.o" "$TMP/bundle_fs.o" "$TMP/page_loader.o" "$TMP/html.o" "$TMP/project_bundle.o" "$TMP/duktape.o" -lm -o "$TMP/test_js_runtime"
"$TMP/test_js_runtime"
if command -v node >/dev/null 2>&1; then
  node --experimental-default-type=module tests/test_reservations.mjs
  node --test tests/test_worker_retry_policy.mjs
  node --test tests/test_blob_etag.mjs
  WEB2PSP_PRECOMPILER_MODULES="$ROOT/worker/node_modules" node tests/test_precompile_security.cjs
else
  echo 'Precompiler security tests skipped: Node.js is not installed.'
fi
"$PYTHON" -m unittest discover -s tests -p 'test_*.py' -v
"$PYTHON" -m py_compile scripts/*.py tests/*.py
for script in Web2PSP.sh install-SDK-Ubuntu.sh scripts/*.sh tests/*.sh; do bash -n "$script"; done
bash tests/test_cli_guards.sh
