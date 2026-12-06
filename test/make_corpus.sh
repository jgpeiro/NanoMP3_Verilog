#!/bin/sh
# Builds the MP3 test corpus (LAME through ffmpeg) and the float reference decodes (ffmpeg mp3float).
# Files are written without a Xing/LAME tag so that the reference is not trimmed for gapless playback.
set -e
cd "$(dirname "$0")"
mkdir -p corpus
SIG="aevalsrc=exprs='0.35*sin(2*PI*220*t)*(1+0.3*sin(2*PI*0.5*t))+0.2*sin(2*PI*660*t+sin(2*PI*3*t))+0.15*sin(2*PI*(400+3000*mod(t,2))*t)+0.6*exp(-30*mod(t,0.5))*sin(2*PI*1800*t)|0.3*sin(2*PI*330*t)+0.25*sin(2*PI*1320*t)*(0.5+0.5*sin(2*PI*0.7*t))+0.5*exp(-25*mod(t+0.25,0.5))*(random(0)-0.5)+0.1*sin(2*PI*7000*t)':s=48000:d=6"
enc() { # name rate channels ffmpeg-args...
  n=$1; r=$2; c=$3; shift 3
  ffmpeg -v error -y -f lavfi -i "$SIG" -ar $r -ac $c -c:a libmp3lame "$@" -write_xing 0 -id3v2_version 0 corpus/$n.mp3
  if [ $c = 1 ]; then AF="-af pan=stereo|c0=c0|c1=c0"; else AF=""; fi
  ffmpeg -v error -y -i corpus/$n.mp3 $AF -c:a pcm_f32le -f f32le corpus/$n.ref
}
enc s44_128_js   44100 2 -b:a 128k
enc s44_320_st   44100 2 -b:a 320k -joint_stereo 0
enc s48_192_js   48000 2 -b:a 192k
enc s32_96_js    32000 2 -b:a 96k
enc s44_vbr2     44100 2 -q:a 2
enc s44_vbr7     44100 2 -q:a 7
enc s44_64_mono  44100 1 -b:a 64k
enc s22_64_js    22050 2 -b:a 64k
enc s24_48_mono  24000 1 -b:a 48k
enc s16_32_js    16000 2 -b:a 32k
enc s11_24_js    11025 2 -b:a 24k
enc s12_16_mono  12000 1 -b:a 16k
enc s8_8_mono     8000 1 -b:a 8k
ls -la corpus | head -40
