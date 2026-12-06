#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# LLVM's own apt repository (apt.llvm.org) for the runner's Ubuntu, so a
# workflow can install clang <version>: maestro.yml builds maestro as a
# Linux program with clang 23, the LLVM of the phone's ~/llvm-23 and of the
# proot's Fedora (back on 2026-12-06, from 5c6ab41, when the cloud left
# termux-docker). Only the source and its key: the packages come from the
# workflow's list (.github/apt-install.sh), which runs apt-get update itself
# when its cache misses. Then CC and CXX for the rest of the job, unless
# --no-env.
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

# For CMake and vcpkg's ports alike, with the runner's libstdc++, as the
# preset fedora has Fedora's.
{
  echo "CC=clang-$version"
  echo "CXX=clang++-$version"
} >>"$GITHUB_ENV"
