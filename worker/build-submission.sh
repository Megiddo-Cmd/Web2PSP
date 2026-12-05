#!/bin/sh
set -eu
ARCHIVE="${1:?usage: build-submission.sh ZIP WORKDIR}"
WORKDIR="${2:?usage: build-submission.sh ZIP WORKDIR}"
SOURCE=/src
if PROJECT="$(python3 "$SOURCE/scripts/prepare_submission.py" --archive "$ARCHIVE" --destination "$WORKDIR/unpacked")"; then
  :
else
  printf '%s' invalid_zip > "$WORKDIR/failure-code"
  exit 2
fi
if python3 "$SOURCE/scripts/check_offline_project.py" "$PROJECT"; then
  :
else
  printf '%s' offline_unsupported > "$WORKDIR/failure-code"
  exit 20
fi
mkdir -p "$WORKDIR/output" "$WORKDIR/result"
if WEB2PSP_OUTPUT_ROOT="$WORKDIR/output" \
  WEB2PSP_EBOOT_OUTPUT="$WORKDIR/result/EBOOT.PBP" \
  WEB2PSP_PRECOMPILER_MODULES=/opt/web2psp-precompile-tools/node_modules \
  "$SOURCE/Web2PSP.sh" --offline --build "$PROJECT"; then
  :
else
  printf '%s' build_failed > "$WORKDIR/failure-code"
  exit 21
fi

RESULT="$WORKDIR/result/EBOOT.PBP"
if [ ! -f "$RESULT" ]; then
  printf '%s' build_failed > "$WORKDIR/failure-code"
  echo 'ERROR: build did not produce EBOOT.PBP' >&2
  exit 3
fi
if python3 - "$WORKDIR/result/EBOOT.PBP" <<'PY'
import os, pathlib, sys
p=pathlib.Path(sys.argv[1])
if p.is_symlink() or not p.is_file():
    raise SystemExit('ERROR: build result is not a regular file')
size=p.stat().st_size
if size < 4 or size > 100*1024*1024:
    raise SystemExit('ERROR: build result size is outside the allowed range')
with p.open('rb') as f:
    if f.read(4) != b'\x00PBP':
        raise SystemExit('ERROR: build result is not a PBP file')
PY
then
  :
else
  printf '%s' build_failed > "$WORKDIR/failure-code"
  exit 3
fi
