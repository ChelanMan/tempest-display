#!/bin/sh
# Collects the files for a release from a finished build. Usage: package.sh <build folder> <output folder>
set -eu
out=$(mkdir -p "$2" && cd "$2" && pwd)
cd "$1"
# underscores: understood by esptool 4 and 5
E="python -m esptool --chip esp32s3 merge_bin --flash_mode dio --flash_freq 80m --flash_size 16MB"
$E -o "$out/tempest-display.bin" @flash_args                 # first install, at 0x0: erases saved settings
cp tempest_display.bin "$out/tempest-display-update.bin"     # what displays download by themselves
# Updating by cable without losing settings takes two files, because the settings are stored between them.
$E -o "$out/cable-update-1-at-0x0.bin" 0x0 bootloader/bootloader.bin 0x8000 partition_table/partition-table.bin
$E --target-offset 0xf000 -o "$out/cable-update-2-at-0xf000.bin" 0xf000 ota_data_initial.bin 0x20000 tempest_display.bin
