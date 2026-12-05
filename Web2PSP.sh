#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
VERSION="0.1.0-alpha"
usage(){ echo "Web2PSP $VERSION — Linux web-project analyzer and PSP homebrew demo builder"; echo "Usage: $0 [--offline] --build [PROJECT_DIR]"; echo "       $0 [--offline] --check|--analyze DIR_OR_ZIP|--help"; echo "--offline  Use only local tools; reject projects with server/, WebSocket use, or remote/CDN scripts."; }
log(){ printf '[Web2PSP] %s\n' "$*"; }
fail(){ printf '[Web2PSP] ERROR: %s\n' "$*" >&2; exit 1; }
[[ "$(uname -s)" == Linux ]] || fail "Only Linux is supported in this release."
arch="$(uname -m)"; [[ "$arch" == x86_64 || "$arch" == aarch64 ]] || fail "Unsupported architecture: $arch (x86_64 is the target; aarch64 may run analysis only)."
source "$ROOT/scripts/check_env.sh"
offline=0
args=()
for arg in "$@"; do
  if [[ "$arg" == "--offline" ]]; then offline=1; else args+=("$arg"); fi
done
command="${args[0]:---help}"
case "$command" in
 --help|-h) usage;;
 --check) [[ "$offline" == 0 ]] || log "--offline has no effect on environment inspection."; check_env;;
 --analyze) [[ ${#args[@]} -ge 2 ]] || fail "Usage: $0 --analyze DIR_OR_ZIP"; resource_dir="$(python3 "$ROOT/scripts/resource_dir.py" "${args[1]}" "$ROOT/output")"; python3 "$ROOT/scripts/analyze.py" "${args[1]}" --out "$resource_dir"; log "Analysis resources saved to: $resource_dir";;
 --build)
   project="${args[1]:-$ROOT/examples/hello-web}"
   [[ ${#args[@]} -le 2 ]] || fail "Unexpected build arguments: ${args[*]:2}"
   if [[ "$offline" == 1 ]]; then python3 "$ROOT/scripts/check_offline_project.py" "$project"; fi
   check_env
   include_server=no
   if [[ -d "$project/server" ]]; then
     if [[ -t 0 ]]; then
       while true; do
         read -r -p "프로젝트의 server/ 로직을 EBOOT 안에 데이터로 포함할까요? [y/n] " answer
         case "${answer,,}" in y|yes) include_server=yes; break;; n|no|"") include_server=no; break;; esac
         echo "y 또는 n을 입력하세요."
       done
     else
       log "Non-interactive build: server/는 기본적으로 EBOOT에서 제외됩니다 (포함하려면 대화형으로 실행하세요)."
     fi
   fi
   WEB2PSP_INCLUDE_SERVER="$include_server" WEB2PSP_OFFLINE="$offline" bash "$ROOT/scripts/build.sh" "$project" "$ROOT"
   ;;
 *) usage; fail "Unknown option: $command";;
esac
