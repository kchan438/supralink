#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=build/scanner
src=native/src
files=(native/scanner/main.c "$src"/diag_link.c "$src"/gauge_core.c "$src"/most/*.c)
cc -std=c99 -Wall -Wextra -Werror -O2 -pthread -DMOST_HOST -I"$src" -I"$out" -Inative/tests "${files[@]}" native/tests/{fake_most_env,fake_dsi,fake_dme}.c -lm -o "$out/host-scanner"
python3 -B native/scanner/test.py "$out/host-scanner"
root="${STAGED_ROOT:-$HOME/.cache/bimmulator/supra-t24081i-stock/staged-root}"
inputs="${SUPRALINK_LOCAL_INPUTS:-local-inputs}"
cc="${IDRIVE_QNX_CLANG:-$(command -v clang-21 || command -v clang)}"
ld="${IDRIVE_QNX_LD:-$(command -v ld.lld-21 || command -v ld.lld)}"
"$cc" --version | head -1
"$ld" --version
flags=(--target=armv7-none-eabi -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp -marm -O2 -fPIC -fno-stack-protector -fno-vectorize -fno-slp-vectorize -mno-unaligned-access -fno-builtin -ffunction-sections -fdata-sections)
"$cc" "${flags[@]}" -c "$inputs/libc-imports.S" -o "$out/imports.o"
"$ld" -shared -m armelf --hash-style=sysv -soname libc.so.3 "$out/imports.o" -o "$out/libc-import.so"
objects=()
for f in "${files[@]}" native/supralink/arm_memory.c tools/clang/arm-builtins.c; do
  obj="$out/$(basename "$f" .c).o"
  "$cc" "${flags[@]}" -std=c99 -nostdinc -isystem "$("$cc" -print-resource-dir)/include" -Itools/clang/include -I"$src" -I"$out" -Wall -Wextra -Werror -c "$f" -o "$obj"
  objects+=("$obj")
done
crt="$inputs/crt"
bin=installer/cmd/scanner/data/most.qnx
"$ld" -m armelf --hash-style=sysv --image-base=0x100000 -z max-page-size=4096 --gc-sections -e _start --dynamic-linker /usr/lib/ldqnx.so.2 --allow-shlib-undefined -o "$bin" "$crt/crt1.o" "$crt/crti.o" "$crt/crtbegin.o" "${objects[@]}" "$root/lib/libsocket.so.3" "$out/libc-import.so" "$crt/crtend.o" "$crt/crtn.o"
readelf -h "$bin" | grep 'Machine:.*ARM'
readelf -d "$bin" | grep NEEDED
