#!/bin/sh
# End-to-end SoC test: firmware + SD image + Verilator model of the whole SoC.
#  1. boots from the SD card image (boot loader in RAM loads NANOMP3.BIN into SDRAM)
#  2. plays "01 Neon Overture.mp3" through the shell, captures I2S and one LCD frame
#  3. compares the captured PCM with the native decoder's output (must be bit-exact)
set -e
cd "$(dirname "$0")"
make -C ../../fw >/dev/null
make -C ../../tools/native >/dev/null
make >/dev/null
./mkimg.sh >/dev/null
../../tools/native/mp3dec track1.mp3 ref1.wav >/dev/null
./obj_dir/Vtb_top --sd sd.img --script play.txt --max-ms 4000 --wav play.wav 2>&1 | grep -v "^\[tb\] [0-9]* ms"
python3 cmp_play.py play.wav ref1.wav
