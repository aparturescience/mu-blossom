#!/usr/bin/env bash
# Shared build environment for the blossom Mu tree.
#
# Override any of these from the caller:
#   CROSS_PREFIX   aarch64-none-elf- (default) or aarch64-linux-gnu-
#   TOOLCHAIN_DIR  directory that holds bin/${CROSS_PREFIX}gcc
#   BUILD_TARGET   DEBUG (default) or RELEASE
#   BLOSSOM_CONSOLE_UART  set to 1 for the UART console instead of the panel
#   EXTRA_BUILD_ARGS      extra flags passed to build
set +u
set -o pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

export WORKSPACE="${WORKSPACE:-$ROOT/workspace}"
export PACKAGES_PATH="$ROOT/mu_basecore:$ROOT"
export EDK_TOOLS_PATH="$ROOT/mu_basecore/BaseTools"
export CONF_PATH="${CONF_PATH:-$ROOT/workspace/Conf}"

CROSS_PREFIX="${CROSS_PREFIX:-aarch64-none-elf-}"
if [ -n "${TOOLCHAIN_DIR:-}" ]; then
  export PATH="$TOOLCHAIN_DIR/bin:$PATH"
fi
export GCC5_AARCH64_PREFIX="$CROSS_PREFIX"

if ! command -v "${CROSS_PREFIX}gcc" >/dev/null 2>&1; then
  echo "error: ${CROSS_PREFIX}gcc not found in PATH." >&2
  echo "       install a cross toolchain or set CROSS_PREFIX/TOOLCHAIN_DIR." >&2
  exit 1
fi
if ! command -v iasl >/dev/null 2>&1; then
  echo "error: iasl not found in PATH (needed for the ACPI tables)." >&2
  echo "       apt install acpica-tools" >&2
  exit 1
fi

# Mu ships BuildEnv instead of edksetup.sh, and BuildEnv expects the Conf
# templates to have been seeded already.
mkdir -p "$CONF_PATH"
for f in target tools_def build_rule; do
  if [ ! -f "$CONF_PATH/$f.txt" ]; then
    cp "$ROOT/mu_basecore/BaseTools/Conf/$f.template" "$CONF_PATH/$f.txt"
  fi
done

# Mu's BinWrappers/PosixLike/* fall back to a bare `python`, which many
# distros no longer ship, and BuildEnv reads RECONFIG without a default.
export PYTHON_COMMAND="${PYTHON_COMMAND:-python3}"
export RECONFIG="${RECONFIG:-FALSE}"

# shellcheck disable=SC1091
source "$ROOT/mu_basecore/BaseTools/BuildEnv" >/dev/null
