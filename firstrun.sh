#!/usr/bin/env bash
# One-time setup: fetch the Mu base tree (if missing) and build BaseTools.
set -eo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

MU_REF="${MU_REF:-release/202511}"

if [ ! -d mu_basecore ]; then
  echo "==> cloning microsoft/mu_basecore ($MU_REF)"
  git clone --depth 1 -b "$MU_REF" https://github.com/microsoft/mu_basecore.git
fi

echo "==> syncing mu_basecore submodules"
git -C mu_basecore submodule update --init --depth 1

# shellcheck disable=SC1091
source scripts/env.sh
echo "==> building BaseTools"
# GCC 15 defaults to C23, where strstr() returns const char *; the BaseTools
# sources are built with -Werror and no longer compile under it. Pin the
# host tools to gnu17.
make -C mu_basecore/BaseTools -j"$(nproc)" BUILD_OPTFLAGS="-O2 -std=gnu17"
echo "==> done"
