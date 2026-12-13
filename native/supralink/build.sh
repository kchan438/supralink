#!/usr/bin/env bash
# Build the offline guest package using the local F32 framework libraries.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=${1:?staged firmware root}
out=${2:?output directory}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gateway_flags=(-DSUPRALINK_EMULATOR)
if [[ ${SUPRALINK_VEHICLE_GATEWAY:-} == installer ]]; then
    gateway_flags=(-DSUPRALINK_INSTALLER_GATEWAY)
elif [[ -n ${SUPRALINK_VEHICLE_GATEWAY:-} ]]; then
    # A separate build can target the IPv4 address from supra-can's ENET discovery.
    # No discovery or connection occurs during compilation.
    ip_bytes=$(python3 -c 'import ipaddress,sys; print(",".join(map(str,ipaddress.IPv4Address(sys.argv[1]).packed)))' "$SUPRALINK_VEHICLE_GATEWAY")
    gateway_flags=("-DVEHICLE_GATEWAY_BYTES=$ip_bytes")
fi
cc=${IDRIVE_QNX_CLANG:-clang}
ld=${IDRIVE_QNX_LD:-ld.lld}
flags=(--target=armv7-none-eabi -mfloat-abi=softfp -mfpu=vfpv3-d16 -mno-unaligned-access -fno-vectorize -fno-slp-vectorize -O2 -fno-stack-protector -ffreestanding -fPIC)
for symbol in _init_libc __get_errno_ptr clock_gettime usleep snprintf setenv getppid open mkstemp fsync unlink pipe read write close poll dlopen dlclose dlsym pthread_create pthread_join _exit fopen fclose rename fread fwrite spawn kill waitpid strcmp memset memcpy free ClockId stat statvfs realpath getpid _syspage_ptr; do
    printf 'void %s(void){}\n' "$symbol"
done > "$tmp/libc.c"
"$cc" "${flags[@]}" -c "$tmp/libc.c" -o "$tmp/import.o"
"$ld" -m armelf -shared -soname libc.so.3 "$tmp/import.o" -o "$tmp/libc.so.3"
mkdir -p "$out/SupraLink"
python3 "$here/footer_icons.py" --image-database "$out/SupraLink/SupraLink_ALL_Images.zip"
python3 "$here/fullscreen_art.py" "$out/SupraLink" "$out/fullscreen_atlas.inc"
# The transport uses QNX pthreads, signals and the dynamically loaded DSI library.
# Use the same hosted QNX runtime and compiler configuration as the stock worker.
export QNX_HOST="${QNX_HOST:-/opt/qnx650/host/linux/x86}"
export QNX_TARGET="${QNX_TARGET:-/opt/qnx650/target/qnx6}"
export QNX_CONFIGURATION="${QNX_CONFIGURATION:-/etc/qnx}"
export PATH="$QNX_HOST/usr/bin:$PATH"
src="$here/../src"
qcc -V4.4.2,gcc_ntoarmv7le -Wc,-std=c99 -O2 -Wall -Wextra -Werror -I"$src" \
    "${gateway_flags[@]}" "$here/collector.c" "$here/factory_tire_worker.c" "$here/mhd_maps_worker.c" "$here/exhaust_flap_worker.c" "$here/bootmod3_suite_worker.c" "$here/mg_flasher_worker.c" "$src/diag_link.c" "$src/gauge_core.c" \
    "$src"/most/*.c -lm -lsocket -o "$out/SupraLink/supralink-collector-qnx"
"$cc" "${flags[@]}" "${gateway_flags[@]}" -std=gnu++98 -fno-exceptions -nostdinc++ -I"$here/bench-include" -I"$here/../sdk" -I"$out" -I"$here/../../assets/generated" -c "$here/plugin.cpp" -o "$tmp/plugin.o"
"$cc" "${flags[@]}" -c "$here/arm_memory.c" -o "$tmp/arm_memory.o"
"$cc" "${flags[@]}" -fno-builtin -c "$here/../../tools/clang/arm-builtins.c" -o "$tmp/arm-builtins.o"
"$ld" -m armelf -shared --hash-style=sysv -z defs --allow-shlib-undefined -soname libSupraLink.so -o "$out/SupraLink/libSupraLink.so" "$tmp/plugin.o" "$tmp/arm_memory.o" "$tmp/arm-builtins.o" "$root/opt/hmi/ID5/lib/libAppFramework.A.so" "$root/opt/hmi/ID5/lib/libCoreFramework.A.so" "$root/lib/libstdc++.so.6" "$root/lib/libsocket.so.3" "$root/lib/libz.so.2" "$tmp/libc.so.3"
cp "$here/../plugin/SupraLink.manifest" "$out/SupraLink/"
