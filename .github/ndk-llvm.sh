#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Puts another LLVM in an Android NDK's place (the user's request of
# 2026-11-29: clang 22 everywhere, the phone's ~/llvm-22 and the cloud's
# apt.llvm.org packages; no NDK ships it yet, r30's is 21). The phone's NDK
# gets the same from ~/android-sdk/termux-patch-ndk.sh.
#
# - clang and clang++ become a wrapper around the given LLVM's, with the
#   NDK's resource dir: its compiler-rt and libunwind for Android, which an
#   LLVM for Linux doesn't have;
# - that resource dir's builtin headers (arm_neon.h…) become the given
#   clang's own: they are generated for one compiler, and NDK r29's broke
#   Termux's newer clang ("incompatible constant for this __builtin_neon
#   function", 2026-10-18). The NDK's stay in include.ndk;
# - every other tool the LLVM has (ld.lld, llvm-ar, llvm-strip…) becomes a
#   link to its: lld 21 cannot read clang 22's bitcode, which ThinLTO links;
# - its libc++.modules.json is set aside: no `import std` (below).
#
#   .github/ndk-llvm.sh <ndk dir> <llvm prefix, e.g. /usr/lib/llvm-23>
set -euo pipefail

ndk=$1
llvm=$2
toolchain=$(echo "$ndk"/toolchains/llvm/prebuilt/*)
bin=$toolchain/bin
[ -x "$llvm/bin/clang" ] || { echo "no clang in $llvm/bin" >&2; exit 2; }
resources=("$toolchain"/lib/clang/*)
[ ${#resources[@]} -eq 1 ] || { echo "expected one resource dir: ${resources[*]}" >&2; exit 2; }
res=${resources[0]}

# The driver's own name says C or C++; -cc1 is its internal call, which
# the driver makes on its own binary, never through here, but CMake may.
# A link gets the NDK's runtime, compiler-rt and libunwind: apt.llvm.org's
# clang is built with libgcc as its default ("unable to find library
# -lgcc", 2026-11-29), which Android doesn't have. Only a link: a compile
# would warn that the options are unused. And the NDK's sysroot first (a
# later --sysroot wins): the NDK's clang finds it beside itself, so some
# builds pass none (libvpx's configure: "cannot open crtbegin_dynamic.o").
wrapper=$bin/clang-wrapper
cat >"$wrapper" <<EOF
#!/bin/sh
# Written by .github/ndk-llvm.sh: $("$llvm/bin/clang" --version | head -n 1),
# with the NDK's resource dir.
case \$1 in -cc1*) exec "$llvm/bin/clang" "\$@" ;; esac
case \${0##*/} in *++) c=clang++ ;; *) c=clang ;; esac
link="--rtlib=compiler-rt --unwindlib=libunwind"
for a; do case \$a in -c|-S|-E|-M|-MM) link= ;; esac; done
exec "$llvm/bin/\$c" --no-default-config --sysroot="$toolchain/sysroot" -resource-dir "$res" \$link "\$@"
EOF
chmod 755 "$wrapper"

for f in "$bin"/*; do
  name=${f##*/}
  case $name in
    clang-wrapper) ;;
    clang | clang++ | clang-[0-9]*) ln -sfn clang-wrapper "$f" ;;
    *)
      if [ -e "$llvm/bin/$name" ]; then
        rm -f "$f"
        ln -s "$llvm/bin/$name" "$f"
      fi
      ;;
  esac
done

headers=$("$llvm/bin/clang" -print-resource-dir)/include
if [ -d "$res/include" ] && [ ! -L "$res/include" ]; then
  mv "$res/include" "$res/include.ndk"
fi
ln -sfn "$headers" "$res/include"

# No `import std` with the NDK (the user, 2026-12-12: "tira o import std e
# usa include normal"), as on the phone (termux-patch-ndk.sh). CMake 4.5 asks
# clang for libc++.modules.json and, when it gets one, sets up the std module
# even in C++ try_compile checks. The NDK's lib/libc++.modules.json is a link
# into x86_64-unknown-linux-gnu/, whose relative paths CMake reads from lib/:
# "Cannot find source file .../prebuilt/share/libc++/v1/std.compat.cppm"
# stopped reflectcpp's configure on the phone (its find_package(bson) runs
# FindThreads). The runner's CMake 3.31 doesn't do this yet; a newer one
# won't either. Nothing here imports std: every build includes the headers.
modules=$toolchain/lib/libc++.modules.json
if [ -e "$modules" ] || [ -L "$modules" ]; then
  mv -f "$modules" "$modules.ndk"
  echo "set aside: $modules (no import std)"
fi

"$bin/clang++" --version | head -n 1
"$bin/ld.lld" --version
