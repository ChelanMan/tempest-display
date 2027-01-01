#!/bin/sh
# Downloads the latest real release from GitHub with the real update code, in an emulator. Needs ESP-IDF's environment and qemu-xtensa.
# Behind a proxy: LIVE_DNS is a name server for the emulator, LIVE_CONFIG a file with more sdkconfig lines.
set -eu
cd "$(dirname "$0")/live"
d="$PWD/sdkconfig.defaults"
[ -z "${LIVE_CONFIG:-}" ] || d="$d;$LIVE_CONFIG"
cmake -G Ninja -B build -DIDF_TARGET=esp32s3 -DSDKCONFIG=build/sdkconfig "-DSDKCONFIG_DEFAULTS=$d" > build.log 2>&1 && ninja -C build >> build.log 2>&1 || { tail -30 build.log; exit 1; }
cd build
python -m esptool --chip esp32s3 merge_bin -o flash.bin @flash_args > /dev/null
truncate -s 16M flash.bin
rm -f out.log; touch out.log
qemu-system-xtensa -nographic -monitor none -serial file:out.log -machine esp32s3 -drive file=flash.bin,if=mtd,format=raw -nic user,model=open_eth &
q=$!
trap 'kill $q 2>/dev/null || true' EXIT
i=0
until grep -aqE "LIVE (PASSED|FAILED)" out.log || [ $i -ge 900 ]; do sleep 1; i=$((i + 1)); done
grep -aE "LIVE|update:|esp-tls|crt-bundle|Guru|abort" out.log || tail -20 out.log
grep -aq "LIVE PASSED" out.log
