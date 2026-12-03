#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# LLVM's own apt repository (apt.llvm.org) for the runner's Ubuntu, so a
# workflow can install clang <version> (the user's request of 2026-11-20:
# the cloud's Linux builds on the phone's compiler instead of the runner's
# GCC; clang 22 since 2026-11-29, the phone's ~/llvm-22). Only the source and
# its key: the packages come from the workflow's list (.github/apt-install.sh),
# which runs apt-get update itself when its cache misses. Then CC and CXX for
# the rest of the job, unless --no-env (build-apk.yml: its clang is the NDK's,
# .github/ndk-llvm.sh, and vcpkg's host tools keep the runner's GCC).
#
#   .github/llvm-apt.sh <version> [--no-env]
set -euo pipefail

version=$1
env=${2:-}
codename=$(. /etc/os-release && echo "$VERSION_CODENAME")

curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key |
  sudo tee /etc/apt/trusted.gpg.d/apt.llvm.org.asc >/dev/null
echo "deb http://apt.llvm.org/$codename/ llvm-toolchain-$codename-$version main" |
  sudo tee /etc/apt/sources.list.d/llvm-$version.list >/dev/null

[ "$env" = --no-env ] && exit 0

# For CMake and vcpkg's ports alike. With the runner's libstdc++: the desktop
# Qt from install-qt-action is built with GCC against it, so libc++ would not
# link with it.
{
  echo "CC=clang-$version"
  echo "CXX=clang++-$version"
} >>"$GITHUB_ENV"
