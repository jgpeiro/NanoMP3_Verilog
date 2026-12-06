# NanoMP3, by Opus 5.5

An MP3 player for the Sipeed **Tang Nano 20K** (Gowin GW2AR-18): a PicoRV32 CPU reads MP3 files
from the TF card with FatFs, a dedicated Layer III decoding accelerator (**L3D**) turns them into
PCM, and the on-board MAX98357A amplifier plays them over I2S. A 480×272 RGB LCD shows a GUI with
a hardware spectrum analyzer, and a shell on the on-board USB serial port (BL616) controls everything.

The design is described in `doc/NanoMP3_Design_and_Architecture.pdf` (the Detailed Design
Document); its appendix "As-Built Notes" lists where version 1.0 differs from the original plan.

## Status

Everything below is verified **in simulation**; the design has not yet been run on a board.

| What | How it is checked | Result |
|---|---|---|
| Fixed-point decoder model vs. a float decoder | `tools/cmpwav.py` on 13 streams (8–48 kHz, mono/stereo/joint, CBR/VBR) | RMS error 0.31–0.33 LSB, max 1–2 LSB |
| L3D RTL vs. the model | `make test-l3d`: Verilator, bus traces from the native decoder | bit-exact on all 13 streams |
| Whole SoC | `make test-soc`: boot from an SD image, shell, playback, I2S capture | PCM bit-exact with the native decoder |
| GUI, shell, playlist, ID3, seek, gapless repeat, keys | SoC simulation scripts in `tb/soc` | as expected (LCD frames captured to PNG) |
| Implementation | Yosys + nextpnr-himbaechel | placed and routed: 81 % LUT4, 46/46 BSRAM, 67 MHz on the 54 MHz system clock; bitstream packed |

## Repository layout

```
rtl/        Verilog: soc/ (SoC, SYS, UART, GPIO, clock mux), cpu/ (PicoRV32), l3d/ (decoder),
            aud/ (I2S output), disp/ (LCD, text, visualizer, blitter), sd/ (SPI SD host),
            sdram/ (controller), board/ (Tang Nano 20K top level)
constr/     pin constraints (tangnano20k.cst)
fw/         firmware: boot loader, drivers (hal/), MP3 front end (mp3/), player, playlist, ID3,
            GUI, shell, FatFs R0.16 (ff/)
tools/      table and font generators, bit-accurate C model (model/), native decoder (native/),
            image tools, nanomp3ctl.py (PC controller)
tb/l3d      Verilator bench: L3D against the model
tb/soc      Verilator bench: the whole SoC with SD card, UART, I2S and LCD models
test/       test corpus generator (ffmpeg + LAME)
syn/        open-source bitstream flow (Yosys, nextpnr-himbaechel, Apicula)
doc/        design document and its sources
```

## Building

Tools: clang/lld 18 (RISC-V target), Python 3 with NumPy and Pillow, Verilator 5, ffmpeg with
libmp3lame (test corpus only), mtools and dosfstools (SD image for the simulation), and for the
bitstream `pip install yowasp-yosys yowasp-nextpnr-himbaechel-gowin apycula`.

```
make fw          # fw/build/fw0..3.hex (on-chip RAM image) and fw/build/NANOMP3.BIN
make corpus      # test streams (needed by the tests)
make test-l3d    # decoder RTL vs. model
make test-soc    # whole SoC, about two minutes of Verilator time
make bitstream   # syn/nanomp3.fs
```

The firmware has two parts. The bitstream carries a 16 KB RAM image with the boot loader, the
drivers and the MP3 front end; the rest of the firmware is the file `NANOMP3.BIN`, which the boot
loader loads from the card into SDRAM. Both parts come from the same build and the boot loader
refuses a file from another build (the file header holds a CRC of the RAM image).

## Preparing the card

Format a TF card with FAT32 (FAT16 also works), copy `fw/build/NANOMP3.BIN` to the root folder
and put music in `/MUSIC` (folders inside are fine). Long names and ID3v1/v2 tags are supported.

## Programming

```
openFPGALoader -b tangnano20k syn/nanomp3.fs        # SRAM, lost at power-off
openFPGALoader -b tangnano20k -f syn/nanomp3.fs     # flash
```

Audio clocks: the design expects 22.5792 MHz on pin 11 and 24.576 MHz on pin 13 from the
board's MS5351 clock generator. If they are missing, the firmware notices it (SYS measures both
pins) and falls back to an NCO running from the 54 MHz system clock, which works with a little
more jitter; `clk` in the shell shows what was found.

## Using it

Keys: S1 is play/pause (Now Playing) or "down" (lists), S2 is next/open/change, a long press of S2
goes back or to Browse, a long press of S1 changes the page (Now Playing, Browse, Settings with a
10-band equalizer, System). The GPIO block and the GUI also support a KY-040 encoder on pins
18–20, but this board top level drives those pins as LEDs 3–5.

Shell (115200 baud on the BL616 serial port), one command per line, every answer ends with `OK`
or `ERR <code> <text>`:

```
> ls
  0 D - ..
  1 D - Bonus
  2 F 97120 01 Neon Overture.mp3
OK
> events on
OK
> play 2
OK
! PLAY 2 "01 Neon Overture.mp3" 6.0
> info
mpeg 1 layer 3, 128 kbps CBR, 44100 Hz, joint stereo
frames 231, position 00:01.3 / 00:06.0
OK
```

`help` lists the commands (ls, cd, pwd, play, pause, stop, next, prev, seek, vol, eq, mode, info,
tag, stat, sd, clk, page, shot, bench, tone, peek, poke, events, baud, reset).
`tools/nanomp3ctl.py -p /dev/ttyUSB1` is an interactive client that also runs scripts.

## Licences of included third-party code and data

- PicoRV32 (`rtl/cpu/picorv32.v`): ISC licence, Claire Xenia Wolf.
- FatFs R0.16 (`fw/ff/`): FatFs licence (BSD-style), ChaN.
- Huffman tables extracted from minimp3 (CC0) by `tools/extract_tables.py`.
- Text-layer glyphs rendered from GNU Unifont (SIL OFL 1.1 / GPL with font exception).
