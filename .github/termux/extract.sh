#!/data/data/com.termux/files/usr/bin/bash
# SPDX-License-Identifier: MIT
#
# A copy of github.com/JoaoRoch4/termux-llvm's extract.sh (commit 8436370),
# the script that unpacked the phone's ~/llvm-22: build.sh unpacks the same
# .deb files with it, the same way (a project's scripts stay in the project).
#
# Unpacks the .deb files of a build (the workflow's artifact) into a folder
# of their own, beside Termux's LLVM, without installing them: the system's
# libLLVM stays, so Mesa, Rust and Qt's tools, built against it, keep
# working. Run it in Termux itself (not in a proot).
#
#   ./extract.sh <folder with the .deb files> [target, default ~/llvm-<major>]
#   source ~/llvm-22/env.sh     # its clang, clang-format… first in PATH
#
# The binaries look for libLLVM.so and libclang-cpp.so (unversioned names)
# in this folder's lib/ first: their RUNPATH is set to it below, ahead of the
# $PREFIX/lib they were built with, so they run without env.sh too (an
# NDK's links to them, termux-patch-ndk.sh); the rest (libc++, zlib, zstd,
# libxml2…) still comes from Termux.
set -euo pipefail

debs=${1:?usage: extract.sh <folder with the .deb files> [target]}
[ -d "$debs" ] || { echo "no folder $debs" >&2; exit 2; }
command -v dpkg-deb >/dev/null || { echo "dpkg-deb missing: run in Termux" >&2; exit 2; }

if [ -f "$debs/SHA256SUMS" ]; then
  (cd "$debs" && sha256sum -c SHA256SUMS)
fi

clang_deb=$(find "$debs" -maxdepth 1 -name 'clang_*.deb' | head -n 1)
[ -n "$clang_deb" ] || { echo "no clang_*.deb in $debs" >&2; exit 2; }
version=$(dpkg-deb -f "$clang_deb" Version)
major=${version%%.*}
target=${2:-$HOME/llvm-$major}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for deb in "$debs"/*.deb; do
  dpkg-deb -x "$deb" "$work"
done
usr="$work/data/data/com.termux/files/usr"
[ -d "$usr/bin" ] || { echo "unexpected layout in the .deb files" >&2; exit 2; }

rm -rf "$target"
mkdir -p "$target"
cp -a "$usr"/. "$target"/

# Termux's clang has a sysroot relative to itself (DEFAULT_SYSROOT="../.."):
# from $PREFIX/bin that is $PREFIX/.., whose usr/ is $PREFIX, with libc++'s
# headers (usr/include/c++/v1), Bionic's and Android's libraries; from here
# it would be $HOME/.., which has none of them. Clang reads a <driver>.cfg
# beside its executable, so these give it Termux's.
prefix=${PREFIX:-/data/data/com.termux/files/usr}
for driver in clang clang++ clang-cpp; do
  printf -- '--sysroot=%s\n' "${prefix%/usr}" > "$target/bin/$driver.cfg"
done

# The binaries need libLLVM.so and libclang-cpp.so, unversioned, and their
# RUNPATH is $PREFIX/lib, where those names are Termux's own LLVM: started
# without env.sh (an NDK's ld.lld or llvm-ar, run by CMake or by clang), they
# would load it and fail to link. This folder's lib/ goes first.
while IFS= read -r -d '' elf; do
  [ "$(head -c 4 "$elf" | tail -c 3)" = ELF ] || continue
  patchelf --print-rpath "$elf" 2>/dev/null | grep -q . || continue
  patchelf --set-rpath "$target/lib:$prefix/lib" "$elf"
done < <(find "$target/bin" "$target/lib" -maxdepth 1 -type f -print0)

cat > "$target/env.sh" <<EOF
# LLVM $version (built by github.com/JoaoRoch4/termux-llvm), ahead of
# Termux's own: source it in a shell that should use it.
export PATH="$target/bin:\$PATH"
export LD_LIBRARY_PATH="$target/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
EOF

echo "LLVM $version in $target"
# shellcheck disable=SC1091
. "$target/env.sh"
for tool in clang clang-format clang-tidy clangd ld.lld; do
  if [ -x "$target/bin/$tool" ]; then
    printf '%-13s %s\n' "$tool" "$("$target/bin/$tool" --version 2>&1 | grep -m1 -i -E 'version|^LLD')"
  fi
done
