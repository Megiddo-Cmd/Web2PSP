#!/usr/bin/env bash
set -Eeuo pipefail
check_env(){
  local distro arch; distro="$(. /etc/os-release; echo "${ID:-unknown}")"; arch="$(uname -m)"
  echo "OS: ${PRETTY_NAME:-Linux}; distro=$distro; architecture=$arch"
  case "$distro" in ubuntu|debian) ;; *) echo "WARNING: Ubuntu/Debian are the supported distributions.";; esac
  python3 -c 'import sys; print("Python:",sys.version.split()[0])' || { echo "ERROR: Python 3 required" >&2; return 1; }
  if command -v psp-config >/dev/null 2>&1; then echo "PSPSDK: $(psp-config --pspsdk-path 2>/dev/null || echo installed)"; else echo "PSPSDK: not found (analysis mode remains available)"; fi
  if command -v psp-gcc >/dev/null 2>&1; then psp-gcc --version | head -n1; else echo "PSP compiler: not found"; fi
  if command -v PPSSPP >/dev/null 2>&1 || command -v ppSSPP >/dev/null 2>&1; then echo "PPSSPP: available"; else echo "PPSSPP: not found (optional)"; fi
  echo "No dependencies were installed or remote scripts executed."
}
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then check_env; fi
