#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Whether Android's loader would start an executable the runner can't
# (maestro-termux.yml): an arm64 PIE for /system/bin/linker64, that only asks
# for libraries every Android has, with its TLS segment aligned to 64 bytes
# (src/tls_align.cpp says why).
#
#   .github/termux-elf.sh <executable>
set -euo pipefail

file=$1
readelf=readelf
command -v llvm-readelf-23 > /dev/null && readelf=llvm-readelf-23
fail() { echo "::error::$file: $1"; exit 1; }

ls -l "$file"
header=$("$readelf" -h "$file")
grep -q 'Machine:.*AArch64' <<< "$header" || fail "it isn't arm64"
grep -Eq 'Type:.*DYN' <<< "$header" || fail "it isn't a PIE, which Android refuses"
segments=$("$readelf" -lW "$file")
grep -q '/system/bin/linker64' <<< "$segments" || fail "its loader isn't Android's"
align=$(awk '$1 == "TLS" { print $NF }' <<< "$segments")
echo "TLS alignment: ${align:-no TLS}"
[ -n "$align" ] && [ $((align)) -ge 64 ] || fail "its TLS segment is aligned to ${align:-nothing}, not 64"
needed=$("$readelf" -d "$file" | sed -n 's/.*(NEEDED).*\[\(.*\)\].*/\1/p')
echo "needs:" $needed
while read -r library; do
  case $library in
    libc.so | libm.so | libdl.so | liblog.so | libz.so) ;;
    *) fail "it asks for $library, which isn't Android's" ;;
  esac
done <<< "$needed"
