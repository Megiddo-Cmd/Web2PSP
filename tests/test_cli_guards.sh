#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
TMP="$(mktemp -d)"
PROJECT="$ROOT/projects/.cli-online-test-$$"
cleanup() { rm -rf -- "$TMP" "$PROJECT"; }
trap cleanup EXIT

for script in "$ROOT/Web2PSP.sh" "$ROOT/install-SDK-Ubuntu.sh"; do bash -n "$script"; done
mkdir -p "$PROJECT"
printf '%s\n' '<html><body>online gate test</body></html>' > "$PROJECT/index.html"

if "$ROOT/Web2PSP.sh" --offline --online --build "$PROJECT" >"$TMP/mutual.log" 2>&1; then
  echo 'FAIL: --offline and --online were accepted together' >&2
  exit 1
fi
grep -q -- '--offline and --online are mutually exclusive' "$TMP/mutual.log"

output_directory_count() {
  if [[ ! -d "$ROOT/output" ]]; then printf '0\n'; return; fi
  find "$ROOT/output" -mindepth 1 -maxdepth 1 -type d -print | wc -l
}
before="$(output_directory_count)"
if "$ROOT/Web2PSP.sh" --online --build "$PROJECT" >"$TMP/online.log" 2>&1; then
  echo 'FAIL: --online build passed without a validated secure RNG' >&2
  exit 1
fi
grep -q 'intentionally blocked' "$TMP/online.log"
grep -q 'cryptographically secure user-mode entropy source' "$TMP/online.log"
after="$(output_directory_count)"
[[ "$before" == "$after" ]] || { echo 'FAIL: online gate created build output' >&2; exit 1; }

"$ROOT/install-SDK-Ubuntu.sh" --help > "$TMP/help.log"
"$ROOT/install-SDK-Ubuntu.sh" --dry-run > "$TMP/dry-run.log"
grep -q 'Dry run only; no packages, files, or shell configuration were changed' "$TMP/dry-run.log"
if [[ "$(uname -m)" == aarch64 || "$(uname -m)" == arm64 ]]; then
  if "$ROOT/install-SDK-Ubuntu.sh" --prebuilt --dry-run >"$TMP/arch.log" 2>&1; then
    echo 'FAIL: x86_64 prebuilt was accepted on ARM64' >&2
    exit 1
  fi
  grep -q 'x86_64-only' "$TMP/arch.log"
fi

echo 'CLI online safety gate and Ubuntu installer dry-run tests passed.'
