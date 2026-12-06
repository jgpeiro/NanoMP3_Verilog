#!/bin/sh
# Builds the FAT32 SD card image for the SoC simulation: the firmware file and a small music library
# (corpus files with ID3v2.3/2.4 tags, long and non-ASCII names, a Xing VBR file in a subfolder).
set -e
cd "$(dirname "$0")"
C=../../test/corpus
T=$(mktemp -d)
ffmpeg -v error -y -i $C/s44_128_js.mp3 -c copy -id3v2_version 3 -metadata title="Neon Overture" \
  -metadata artist="The Test Signals" -metadata album="Synthetic Nights" -metadata date=2026 -metadata track=1 "$T/a.mp3"
ffmpeg -v error -y -i $C/s48_192_js.mp3 -c copy -id3v2_version 4 -metadata title="Night Drive — Café Ñoño (Extended Mix with a very long title)" \
  -metadata artist="Señor Sine" -metadata album="Synthetic Nights" -metadata date=2026 -metadata track=2 "$T/b.mp3"
cp $C/s22_64_js.mp3 "$T/c.mp3"
ffmpeg -v error -y -f lavfi -i "sine=f=440:d=3:r=44100,aformat=channel_layouts=stereo" -c:a libmp3lame -q:a 4 "$T/d.mp3"
rm -f sd.img
dd if=/dev/zero of=sd.img bs=1M count=40 status=none
mkfs.fat -F 32 -s 1 -n NANOMP3 sd.img >/dev/null
export MTOOLS_SKIP_CHECK=1
mcopy -i sd.img ../../fw/build/NANOMP3.BIN ::/NANOMP3.BIN
mmd -i sd.img ::/MUSIC ::/MUSIC/Bonus
mcopy -i sd.img "$T/a.mp3" "::/MUSIC/01 Neon Overture.mp3"
mcopy -i sd.img "$T/b.mp3" "::/MUSIC/02 Night Drive (Extended Mix).mp3"
mcopy -i sd.img "$T/c.mp3" "::/MUSIC/03 Low Rate.mp3"
mcopy -i sd.img "$T/d.mp3" "::/MUSIC/Bonus/A440 VBR.mp3"
cp "$T/a.mp3" track1.mp3; cp "$T/b.mp3" track2.mp3; cp "$T/d.mp3" track4.mp3
rm -rf "$T"
mdir -i sd.img -/ ::/ | grep -v "^$"
