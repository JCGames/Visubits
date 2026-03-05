#!/bin/bash
ELF=.pio/build/esp32-s3-devkitc-1/firmware.elf
ADDR2LINE=~/.platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-addr2line

ADDRS="$@"

$ADDR2LINE -pfiaC -e "$ELF" $ADDRS