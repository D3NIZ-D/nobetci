#!/bin/sh
# Single-file install image (flashed at 0x0): build/nobetci-<version>-cyd.bin
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/.*NOBETCI_VERSION = "\(.*\)".*/\1/p' src/board.h)
P="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
B=.pio/build/cyd
mkdir -p build
"$P/penv/bin/python" -m esptool --chip esp32 merge-bin -o "build/nobetci-$V-cyd.bin" \
  --flash-mode dio --flash-freq 40m --flash-size 4MB \
  0x1000 $B/bootloader.bin 0x8000 $B/partitions.bin \
  0xe000 "$P/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" 0x10000 $B/firmware.bin
cp $B/firmware.bin "build/nobetci-$V-update.bin"  # flashed at 0x10000, keeps the settings
