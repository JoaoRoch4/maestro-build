#!/data/data/com.termux/files/usr/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
#
# maestro's build and tests inside termux-docker (aarch64, on GitHub's arm64
# runner), on the phone's own tools (the user, 2026-12-05: the cloud as
# OwlView's, "usa o llvm 22 do termux"): Termux's packages, the phone's
# LLVM (JoaoRoch4/termux-llvm's .deb files, unpacked by extract.sh into
# ~/llvm-<major> as on the phone), vcpkg at the phone's commit with the
# triplet arm64-termux (triplets/), and the preset termux itself, unchanged
# (.github/workflows/maestro.yml). OwlView's .github/termux/build.sh is the
# model.
#
#   build.sh <termux-llvm run>
#
# The repository is mounted at ~/maestro-build and the caches at ~/ci-cache
# (the LLVM's .deb files in llvm-debs/, vcpkg's binary archives and tool,
# ccache), which the workflow keeps between runs.
set -euo pipefail

# termux-exec, as Termux's login turns it on: scripts name /bin/sh and
# /usr/bin/env, which Termux doesn't have (vcpkg's bootstrap, its ports). It
# only rewrites the exec calls of a process started with it loaded, so the
# script starts itself again that way.
if [ -z "${LD_PRELOAD:-}" ]; then
  for lib in libtermux-exec-ld-preload.so libtermux-exec.so; do
    if [ -f "$PREFIX/lib/$lib" ]; then
      LD_PRELOAD=$PREFIX/lib/$lib exec bash "$0" "$@"
    fi
  done
fi
echo "LD_PRELOAD=${LD_PRELOAD:-none}"

llvm_run=$1
source_dir=$HOME/maestro-build
cache=$HOME/ci-cache

echo "==> Termux's packages"
# Termux's origin repository (behind Cloudflare), not a mirror pkg picks at
# random: a mirror in the middle of its sync failed a run (2026-12-05: "File
# has unexpected size ... Mirror sync in progress?"). pkg reads the group
# from chosen_mirrors; a second try covers a hiccup of the origin itself.
rm -rf "$PREFIX/etc/termux/chosen_mirrors"
ln -s "$PREFIX/etc/termux/mirrors/default" "$PREFIX/etc/termux/chosen_mirrors"
for attempt in 1 2 3; do
  # yes dies of SIGPIPE once pkg is done: not a failure under pipefail.
  (yes || true) | pkg update -o Dpkg::Options::=--force-confnew >/dev/null &&
    break
  [ "$attempt" -lt 3 ] || exit 1
  echo "pkg update failed: again in 30 s"
  sleep 30
done
grep -v '^#' "$source_dir/.github/termux/packages.txt" | xargs pkg install -y \
  >/dev/null
clang --version | head -n 1
cmake --version | head -n 1

# The tests link Android's liblog (CMakeLists.txt, MAESTRO_TERMUX), which
# Termux has no stub of: the system's.
ls -l /system/lib64/liblog.so

# The phone's LLVM, as the phone unpacked it: the preset's compiler is
# ~/llvm-<major>/bin/clang++.
echo "==> LLVM (termux-llvm's run $llvm_run)"
bash "$source_dir/.github/termux/extract.sh" "$cache/llvm-debs"

# The preset's toolchain file: Termux's ~/vcpkg, at the commit the phone's
# is (.github/vcpkg-commit), its tool built from source (-musl: the
# bootstrap's download is a glibc binary) and kept in the cache.
echo "==> vcpkg"
commit=$(cat "$source_dir/.github/vcpkg-commit")
# The whole history without the files' contents: the manifest's baseline is
# another commit of it, which vcpkg reads with git show.
if [ ! -d "$HOME/vcpkg/.git" ]; then
  git clone -q --filter=blob:none https://github.com/microsoft/vcpkg \
    "$HOME/vcpkg"
fi
git -C "$HOME/vcpkg" checkout -q "$commit"
if [ -x "$cache/vcpkg-tool/vcpkg" ]; then
  cp "$cache/vcpkg-tool/vcpkg" "$HOME/vcpkg/vcpkg"
else
  (cd "$HOME/vcpkg" && bash ./bootstrap-vcpkg.sh -musl -disableMetrics)
  mkdir -p "$cache/vcpkg-tool"
  cp "$HOME/vcpkg/vcpkg" "$cache/vcpkg-tool/vcpkg"
fi
# Downloads GitHub refuses the runners (.github/vcpkg-downloads/README.md).
mkdir -p "$HOME/vcpkg/downloads"
cp "$source_dir"/.github/vcpkg-downloads/*.patch "$HOME/vcpkg/downloads/"

export VCPKG_BINARY_SOURCES="clear;files,$cache/vcpkg-archives,readwrite"
export VCPKG_DISABLE_METRICS=1
# The compiler is unpacked afresh each run, so its files' dates are new: it
# is known by the termux-llvm run it came from. The checkout's files are new
# each run too (the preset's CCACHE_SLOPPINESS covers their dates).
export CCACHE_DIR=$cache/ccache CCACHE_MAXSIZE=1G
export CCACHE_BASEDIR=$source_dir CCACHE_NOHASHDIR=1
export CCACHE_COMPILERCHECK=string:termux-llvm-$llvm_run
mkdir -p "$cache/vcpkg-archives" "$CCACHE_DIR"

cd "$source_dir"
echo "==> configure (preset termux)"
cmake --preset termux

# The C++ library maestro is built on: Termux's libc++, the phone's
# (_LIBCPP_VERSION 210000 on 2026-12-05). Another value means Termux moved
# it: the phone gets it with pkg upgrade, and this line with it.
compiler=$(sed -n 's/^CMAKE_CXX_COMPILER:[A-Z]*=//p' build-termux/CMakeCache.txt)
"$compiler" --version | head -n 1
libcxx=$(echo '#include <version>' | "$compiler" -dM -E -x c++ - |
  sed -n 's/^#define _LIBCPP_VERSION //p')
echo "_LIBCPP_VERSION: ${libcxx:-none}"
test "$libcxx" = 210000

echo "==> build (preset termux)"
ccache --zero-stats >/dev/null
cmake --build --preset termux -j "$(nproc)"
ccache --show-stats | head -12

echo "==> tests"
ctest --test-dir build-termux -j "$(nproc)" --output-on-failure
