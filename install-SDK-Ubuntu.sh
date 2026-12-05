#!/usr/bin/env bash
set -Eeuo pipefail

usage() {
  cat <<'EOF'
Usage: ./install-SDK-Ubuntu.sh [--prefix ABSOLUTE_PATH] [--source|--prebuilt] [--dry-run]

Install the PSPDEV/PSPSDK toolchain on Ubuntu.
  x86_64: official PSPDEV prebuilt release by default
  aarch64: official PSPDEV source build by default
  --prefix PATH  SDK location (default: $HOME/pspdev, or existing $PSPDEV)
  --source       build the official PSPDEV environment from source
  --prebuilt     use the official Ubuntu x86_64 archive (x86_64 only)
  --dry-run      report the selected route without changing the system
  -h, --help     show this help

The script installs host build/runtime packages with apt and adds PSPDEV/PATH
exports to ~/.bashrc. It does not run automatically as part of Web2PSP builds.
EOF
}

fail() { printf '[PSPDEV installer] ERROR: %s\n' "$*" >&2; exit 1; }

MODE=auto
DRY_RUN=0
PREFIX="${PSPDEV:-$HOME/pspdev}"
while (($#)); do
  case "$1" in
    --prefix)
      (($# >= 2)) || fail "--prefix requires a path"
      PREFIX="$2"
      shift 2
      ;;
    --source) MODE=source; shift ;;
    --prebuilt) MODE=prebuilt; shift ;;
    --dry-run) DRY_RUN=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) fail "unknown argument: $1" ;;
  esac
done

[[ -r /etc/os-release ]] || fail "cannot identify this Linux distribution"
# shellcheck disable=SC1091
. /etc/os-release
[[ "${ID:-}" == ubuntu ]] || fail "Ubuntu is required (detected: ${ID:-unknown})"
ARCH="$(uname -m)"
case "$ARCH" in
  x86_64) [[ "$MODE" != auto ]] || MODE=prebuilt ;;
  aarch64|arm64) [[ "$MODE" != auto ]] || MODE=source ;;
  *) fail "unsupported host architecture: $ARCH (supported: x86_64 and aarch64)" ;;
esac
[[ "$MODE" != prebuilt || "$ARCH" == x86_64 ]] || fail "the official prebuilt archive is x86_64-only; use --source on $ARCH"

[[ "$PREFIX" == /* ]] || fail "SDK prefix must be an absolute path: $PREFIX"
[[ "$PREFIX" =~ ^[A-Za-z0-9_./-]+$ ]] || fail "SDK prefix must contain only Latin letters, digits, slash, dot, underscore, or hyphen: $PREFIX"
[[ "$PREFIX" != "/" ]] || fail "refusing to use / as the SDK prefix"
PREFIX="$(realpath -m -- "$PREFIX")"

printf '[PSPDEV installer] Ubuntu: %s\n' "${VERSION_ID:-unknown}"
printf '[PSPDEV installer] Architecture: %s\n' "$ARCH"
printf '[PSPDEV installer] Method: %s\n' "$MODE"
printf '[PSPDEV installer] Prefix: %s\n' "$PREFIX"
if ((DRY_RUN)); then
  echo '[PSPDEV installer] Dry run only; no packages, files, or shell configuration were changed.'
  exit 0
fi

if [[ -x "$PREFIX/bin/psp-gcc" && -x "$PREFIX/bin/psp-config" ]]; then
  echo "PSPDEV already appears installed at $PREFIX; leaving it unchanged."
  exit 0
fi
if [[ -e "$PREFIX" ]] && [[ -n "$(find "$PREFIX" -mindepth 1 -maxdepth 1 -print -quit 2>/dev/null)" ]]; then
  fail "prefix exists and is not an empty PSPDEV installation; refusing to overwrite: $PREFIX"
fi

SUDO=()
if ((EUID != 0)); then
  command -v sudo >/dev/null 2>&1 || fail "sudo is required to install Ubuntu packages"
  SUDO=(sudo)
fi

# Follow the official PSPDEV Ubuntu source-build prerequisites and add the
# official prebuilt archive helpers and basic host build tools.
PACKAGES=(
  build-essential cmake pkg-config git patch texinfo flex bison gettext wget curl
  fakeroot libgsl-dev libgmp-dev libmpfr-dev libmpc-dev libusb-1.0-0-dev
  libreadline-dev libarchive-dev libarchive-tools libgpgme-dev libssl-dev libtool
  libcurl4-openssl-dev libncurses-dev automake zlib1g-dev meson ninja-build
)
printf '[PSPDEV installer] Installing Ubuntu dependencies with apt...\n'
"${SUDO[@]}" apt-get update
"${SUDO[@]}" apt-get install -y "${PACKAGES[@]}"

PARENT="$(dirname -- "$PREFIX")"
mkdir -p -- "$PARENT"
[[ -w "$PARENT" ]] || fail "SDK parent directory is not writable by the current user: $PARENT (create it and grant your user ownership, then retry)"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/web2psp-pspdev.XXXXXXXX")"
cleanup() { rm -rf -- "$TMP"; }
trap cleanup EXIT

if [[ "$MODE" == prebuilt ]]; then
  ARCHIVE="$TMP/pspdev.tar.gz"
  URL="https://github.com/pspdev/pspdev/releases/latest/download/pspdev-ubuntu-latest-x86_64.tar.gz"
  echo '[PSPDEV installer] Downloading the official Ubuntu x86_64 release archive...'
  curl --fail --location --retry 3 --retry-delay 2 --output "$ARCHIVE" "$URL"
  mkdir "$TMP/extract"
  tar -xzf "$ARCHIVE" -C "$TMP/extract"
  if [[ -d "$TMP/extract/pspdev" ]]; then
    STAGED="$TMP/extract/pspdev"
  elif [[ -x "$TMP/extract/bin/psp-gcc" ]]; then
    STAGED="$TMP/extract"
  else
    fail "official archive did not contain the expected pspdev/bin toolchain"
  fi
  [[ ! -e "$PREFIX" || -z "$(find "$PREFIX" -mindepth 1 -maxdepth 1 -print -quit)" ]] || fail "prefix became non-empty during install; refusing to overwrite"
  [[ ! -e "$PREFIX" ]] || rmdir -- "$PREFIX"
  mv -- "$STAGED" "$PREFIX"
else
  SRC="$TMP/pspdev-src"
  echo '[PSPDEV installer] Cloning the official pspdev/pspdev source installer...'
  git clone --depth 1 https://github.com/pspdev/pspdev.git "$SRC"
  mkdir -p -- "$PREFIX"
  export PSPDEV="$PREFIX"
  export PATH="$PSPDEV/bin:$PATH"
  if [[ "$ARCH" == aarch64 || "$ARCH" == arm64 ]]; then
    # Upstream supports building the whole environment locally instead of
    # consuming host-architecture-specific binary packages.
    export LOCAL_PACKAGE_BUILD=1
  fi
  (cd "$SRC" && ./build-all.sh)
fi

[[ -x "$PREFIX/bin/psp-gcc" && -x "$PREFIX/bin/psp-config" ]] || fail "installation finished without psp-gcc/psp-config; inspect the build output before retrying"

BASHRC="$HOME/.bashrc"
MARKER="# >>> Web2PSP PSPDEV >>>"
if [[ -f "$BASHRC" ]] && grep -Fq "$MARKER" "$BASHRC"; then
  grep -Fq "export PSPDEV=\"$PREFIX\"" "$BASHRC" || fail "$BASHRC already contains a Web2PSP PSPDEV block for another prefix; update that block manually before retrying"
else
  {
    printf '\n%s\n' "$MARKER"
    printf 'export PSPDEV="%s"\n' "$PREFIX"
    printf 'export PATH="$PSPDEV/bin:$PATH"\n'
    printf '%s\n' '# <<< Web2PSP PSPDEV <<<'
  } >> "$BASHRC"
fi

printf '[PSPDEV installer] Installed and verified: %s\n' "$PREFIX"
printf '[PSPDEV installer] Current shell: export PSPDEV="%s"; export PATH="$PSPDEV/bin:$PATH"\n' "$PREFIX"
printf '[PSPDEV installer] Open a new Bash shell or run: source ~/.bashrc\n'
