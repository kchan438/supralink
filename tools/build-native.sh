#!/usr/bin/env bash
set -euo pipefail
base="$(cd "$(dirname "$0")/.." && pwd)"
out="$base/build/native"
known="$base/tools/clang"
src="$base/native"
root="${STAGED_ROOT:-$HOME/.cache/bimmulator/supra-t24081i-stock/staged-root}"
inputs="${SUPRALINK_LOCAL_INPUTS:-$base/local-inputs}"
crt="$inputs/crt"
# NC-218's previous objects identify Clang 21.1.8. Ubuntu can install LLVM
# with versioned commands only, or under a version-specific prefix.
resolve_tool() {
  local override=$1 name=$2 candidate
  if [[ -n $override ]]; then
    command -v "$override" || { echo "Configured $name executable is unavailable: $override" >&2; return 1; }
    return
  fi
  shift 2
  for candidate in "$@" "$name" "$name-21" /usr/lib/llvm-21/bin/"$name" \
      /usr/bin/"$name"-[0-9]* /usr/lib/llvm-*/bin/"$name" \
      "$HOME"/.local/bin/"$name" "$HOME"/.local/opt/*/bin/"$name" /opt/*/bin/"$name"; do
    if command -v "$candidate" >/dev/null 2>&1; then command -v "$candidate"; return; fi
  done
  echo "Missing $name. Install the WSL build dependencies on Ubuntu with: sudo apt-get update && sudo apt-get install clang lld binutils python3-pil" >&2
  return 1
}
cc=$(resolve_tool "${IDRIVE_QNX_CLANG:-}" clang)
ld=$(resolve_tool "${IDRIVE_QNX_LD:-}" ld.lld "$(dirname "$cc")/ld.lld")
export IDRIVE_QNX_CLANG="$cc" IDRIVE_QNX_LD="$ld" SUPRALINK_VEHICLE_GATEWAY=installer
"$cc" --version | head -1
"$ld" --version
if [[ ! -r "$root/opt/hmi/ID5/lib/libAppFramework.A.so" ]]; then
  echo "Missing T24081I framework under $root. Set STAGED_ROOT in WSL to the staged firmware directory." >&2
  exit 1
fi
mkdir -p "$out"/{SupraLink,obj,tools}
cp "$base/assets/generated"/*.inc "$out/"
cp "$base/installer/payload/SupraLink"/{SupraLink.xml,SupraLink_ALL_Images.zip} "$out/SupraLink/"
python3 - "$src/supralink" "$out" <<'PY'
from pathlib import Path
from shlex import quote
import sys
src,out=map(Path,sys.argv[1:])
s=(src/'build.sh').read_text().replace('here=$(cd "$(dirname "$0")" && pwd)', 'here='+quote(str(src)))
a=s.index('# The transport uses QNX pthreads')
b=s.index('"$cc" "${flags[@]}" "${gateway_flags[@]}" -std=gnu++98',a)
(out/'dashboard.sh').write_text(s[:a]+s[b:])
PY
bash "$out/dashboard.sh" "$root" "$out"
# Exercise the host renderer against the exact sprite atlas just compiled.
c++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$out" "$src/supralink/test_fullscreen.cpp" -lz -o "$out/test-fullscreen"
"$out/test-fullscreen"
echo "Fullscreen renderer and footer focus checks passed."
flags=(--target=armv7-none-eabi -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp -marm -O2 -fPIC -fno-stack-protector -fno-vectorize -fno-slp-vectorize -mno-unaligned-access -fno-builtin -ffunction-sections -fdata-sections)
"$cc" "${flags[@]}" -c "$inputs/libc-imports.S" -o "$out/obj/imports.o"
"$ld" -shared -m armelf --hash-style=sysv -soname libc.so.3 "$out/obj/imports.o" -o "$out/obj/libc-import.so"
objects=()
for file in "$src/supralink/collector.c" "$src/supralink/factory_tire_worker.c" "$src/src/diag_link.c" "$src/src/gauge_core.c" "$src/src/most/"*.c "$src/supralink/arm_memory.c" "$known/arm-builtins.c"; do
  obj="$out/obj/$(basename "$file" .c).o"
  "$cc" "${flags[@]}" -std=c99 -nostdinc -isystem "$("$cc" -print-resource-dir)/include" -I"$known/include" -I"$src/src" -DSUPRALINK_INSTALLER_GATEWAY -Wall -Wextra -Werror -c "$file" -o "$obj"
  objects+=("$obj")
done
link_executable() {
  local executable=$1
  shift
  "$ld" -m armelf --hash-style=sysv --image-base=0x100000 -z max-page-size=4096 --gc-sections -e _start --dynamic-linker /usr/lib/ldqnx.so.2 --allow-shlib-undefined -o "$executable" "$crt/crt1.o" "$crt/crti.o" "$crt/crtbegin.o" "$@" "$out/obj/libc-import.so" "$crt/crtend.o" "$crt/crtn.o"
}
link_executable "$out/SupraLink/supralink-collector-qnx" "${objects[@]}" "$root/lib/libsocket.so.3"
"$cc" "${flags[@]}" -std=c99 -nostdinc -isystem "$("$cc" -print-resource-dir)/include" -I"$known/include" -Wall -Wextra -Werror -c "$base/installer/native/journal-lock.c" -o "$out/obj/journal-lock.o"
link_executable "$out/tools/supralink-journal-lock" "$out/obj/journal-lock.o"
readelf -d "$out/tools/supralink-journal-lock" | grep NEEDED
readelf -d "$out/SupraLink/supralink-collector-qnx" | grep NEEDED
readelf -d "$out/SupraLink/libSupraLink.so" | grep NEEDED
