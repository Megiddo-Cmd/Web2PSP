#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
VERSION="0.1.0-alpha"
usage(){ echo "Web2PSP $VERSION — Linux web-project analyzer and PSP homebrew demo builder"; echo "Usage: $0 [--check|--analyze DIR_OR_ZIP|--build [PROJECT_DIR]|--help]"; }
log(){ printf '[Web2PSP] %s\n' "$*"; }
fail(){ printf '[Web2PSP] ERROR: %s\n' "$*" >&2; exit 1; }
[[ "$(uname -s)" == Linux ]] || fail "Only Linux is supported in this release."
arch="$(uname -m)"; [[ "$arch" == x86_64 || "$arch" == aarch64 ]] || fail "Unsupported architecture: $arch (x86_64 is the target; aarch64 may run analysis only)."
source "$ROOT/scripts/check_env.sh"
case "${1:---help}" in
 --help|-h) usage;;
 --check) check_env;;
 --analyze) [[ $# -ge 2 ]] || fail "Usage: $0 --analyze DIR_OR_ZIP"; resource_dir="$(python3 "$ROOT/scripts/resource_dir.py" "$2" "$ROOT/output")"; python3 "$ROOT/scripts/analyze.py" "$2" --out "$resource_dir"; log "Analysis resources saved to: $resource_dir";;
 --build) project="${2:-$ROOT/examples/hello-web}"; check_env; bash "$ROOT/scripts/build.sh" "$project" "$ROOT";;
 *) usage; fail "Unknown option: $1";;
esac
