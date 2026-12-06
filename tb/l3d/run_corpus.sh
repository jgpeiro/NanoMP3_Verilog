#!/bin/sh
# Runs every file of test/corpus through the C model and the L3D RTL and compares the PCM.
cd "$(dirname "$0")"
fail=0
for f in ../../test/corpus/*.mp3; do
  b=$(basename $f .mp3)
  ../../tools/native/mp3dec $f /tmp/l3d_$b.wav -t /tmp/l3d_$b.txt 2>/dev/null
  ./obj_dir/Vl3d_top /tmp/l3d_$b.txt /tmp/l3d_$b.wav "$@" | tail -1 | sed "s/^/$b: /" || fail=1
done
exit $fail
