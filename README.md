# NanoMP3_Verilog, by Opus 5.5

**An MP3 player on a small FPGA board, with the MP3 decoder built as hardware.**

NanoMP3 turns the Sipeed **Tang Nano 20K** (Gowin GW2AR-18) into a stand-alone music player. A
PicoRV32 RISC-V CPU reads MP3 files from the TF card, a dedicated Layer III decoding
accelerator (**L3D**) turns them into PCM, and the on-board MAX98357A amplifier plays them over
I2S. A 480×272 LCD shows a GUI with a hardware spectrum analyzer, and a shell on the board's USB
serial port controls everything from a PC.

![The NanoMP3 GUI, captured from the LCD pins of the SoC simulation](doc/img/gui_simulation.png)

*The four GUI pages as the hardware draws them: frames captured from the LCD pins of the
simulated SoC (Now Playing, Browse, Settings with the equalizer, System).*

The whole design is described in the **Detailed Design Document**,
[`doc/NanoMP3_Design_and_Architecture.pdf`](doc/NanoMP3_Design_and_Architecture.pdf) (72 pages:
block diagrams, timing diagrams, register maps, the GUI design and the verification plan). The
figures in this README come from it. They show the design as planned; Appendix D of the
document, "As-Built Notes", lists what version 1.0 changed to fit the device (summarised
[below](#what-changed-from-the-plan)).

## Features

- **Hardware MP3 decoding.** MPEG-1, MPEG-2 and MPEG-2.5 Layer III, 8 to 48 kHz, mono, stereo,
  joint stereo (M/S and intensity), CBR and VBR, long, short and mixed blocks. A 24-bit
  fixed-point datapath, bit-exact with a C reference model and within 0.33 LSB RMS of a
  floating-point decoder.
- **SD card and FAT.** FatFs R0.16 (read-only) with long file names on FAT16 and FAT32, a 256 KB
  read-ahead buffer in SDRAM, ID3v1 and ID3v2.2–2.4 tags, Xing/Info and VBRI headers for
  duration and seeking.
- **Player.** Play, pause, stop, next, previous, seek, repeat (off, one, all), shuffle, a
  10-band equalizer with presets, 32-step volume with click-free ramps, track changes at the
  same sample rate without stopping the audio output.
- **Audio output.** I2S to the MAX98357A from the board's MS5351 clock generator (22.5792 MHz
  for 44.1 kHz, 24.576 MHz for 48 kHz), with a fallback to a numerically controlled oscillator
  from the system clock.
- **GUI.** 480×272 RGB LCD at 60 Hz: a framebuffer in SDRAM drawn by a blitter, a text layer
  with marquee scrolling, big digits, a 32-band spectrum analyzer with peak markers fed directly
  by the decoder, and four pages driven by the two buttons.
- **Command interface.** A shell over the BL616 USB-serial bridge: browse, play, seek, volume,
  equalizer, status, benchmarks, a text dump of the screen, memory peek and poke, and
  asynchronous events for scripts.
- **Open toolchain.** Yosys, nextpnr-himbaechel and Apicula for the bitstream, clang for the
  firmware, Verilator for the simulation.

## How it works

### The system

![System block diagram](doc/img/system.png)

Everything except the audio serializer runs in one 54 MHz clock domain. The PicoRV32 is the only
bus master: it runs the file system, the player, the GUI and the shell, and it feeds the decoder.
The 8 MB SDRAM inside the FPGA package holds the framebuffer, the read-ahead buffer, the
directory cache and most of the firmware. L3D writes its PCM output straight into the audio
block's FIFO, which crosses into the audio clock domain, and its spectrum bins go straight to
the display's visualizer: the CPU never touches a sample.

### Who does what

![Decoding chain and hardware/software split](doc/img/chain.png)

MP3 decoding splits cleanly by cost. The parts that run once per frame or per granule (frame
sync, side information, the bit reservoir bookkeeping, scalefactors, gain tables) are a few
thousand instructions and stay in firmware. The parts that run per spectral line or per output
sample (Huffman decoding, requantization with |x|<sup>4/3</sup>, stereo processing, alias
reduction, the IMDCT and the polyphase filterbank) are nearly all of the work and run in L3D.
The firmware describes each granule to L3D with a descriptor (table selects, region bounds and a
per-band gain table) and a short list of commands.

### The decoder: L3D

![L3D block diagram](doc/img/l3d.png)

L3D has two engines that work on alternate granule buffers. The **spectral engine (SPE)** reads
the main data from a 4 KB bit-reservoir RAM, decodes the Huffman codes with a table walker,
requantizes one line per clock (a 1024-entry |x|<sup>4/3</sup> ROM with interpolation, times
2<sup>m/12</sup>), and runs the M/S, intensity-stereo and alias butterflies in place. The
**synthesis engine (SYN)** then takes the full buffer through the IMDCT, windowing, overlap-add
and the 32-band polyphase filterbank with a single 24 × 18-bit multiply-accumulate unit, and
pushes stereo PCM pairs into the audio FIFO.

![One MPEG-1 frame through L3D](doc/img/w_l3sched.png)

One stereo frame as L3D sees it: the firmware queues the commands of a granule (two HUFFs, the
stereo pass, two ALIAS passes, COMMIT), SPE finishes in about 9 000 clocks (the design
estimate), and COMMIT hands
the buffer to SYN while SPE starts on the next granule. At 44.1 kHz and 128 kbps L3D is busy
about 6 % of the time.

### The GUI

![Now Playing page as designed](doc/img/gui_now.png)

The Now Playing page as designed in the document. The hardware composes three layers per pixel:
the framebuffer (panels, gradients, the record and the big digits, drawn by the blitter), the
spectrum bars (computed by the display controller itself from L3D's bins, with decay and peak
hold) and the 60 × 17 text layer with a 16-colour palette. The firmware only rewrites what
changes, mostly once per second. The pages built in
version 1.0 are shown in the capture at the top of this README.

## Status

Everything below is verified **in simulation**; the design has not yet been run on a board.

| What | How it is checked | Result |
|---|---|---|
| Fixed-point decoder model vs. a float decoder | `tools/cmpwav.py` on 13 streams (8–48 kHz, mono/stereo/joint, CBR/VBR) | RMS error 0.31–0.33 LSB, max 1–2 LSB |
| L3D RTL vs. the model | `make test-l3d`: Verilator, bus traces from the native decoder | bit-exact on all 13 streams |
| Whole SoC | `make test-soc`: boot from an SD image, shell, playback, I2S capture | PCM bit-exact with the native decoder |
| GUI, shell, playlist, ID3, seek, repeat, keys | SoC simulation scripts in `tb/soc` | as expected (LCD frames captured to PNG) |
| Not covered yet | intensity stereo and mixed blocks (LAME does not produce them), the board itself | — |
| Implementation | Yosys + nextpnr-himbaechel | placed and routed: 81 % LUT4, 46/46 BSRAM, 67 MHz on the 54 MHz system clock; bitstream packed |

Measured in the simulation: at 44.1 kHz and 128 kbps the CPU is busy 26 % of the time and L3D
6 %; `bench` decodes 4.4 times faster than real time.

### What changed from the plan

The first full netlist was about 30 % too large for the GW2AR-18, so version 1.0 differs from the
document's chapters in a few places (Appendix D has the full list and the reasons):

- The CPU is RV32IC with a hardware multiplier but no divider and no interrupts, with 16 KB of
  on-chip RAM. The firmware is split: the bitstream holds a boot loader, the drivers and the MP3
  front end, and the rest runs from SDRAM, loaded from `NANOMP3.BIN` on the card.
- The firmware reads scalefactors in software, so L3D has one bit reader instead of two.
- Short-block lines are written in subband order by SPE (no reorder RAM), and the spectral
  memory is two single-port banks.
- The display has no sprite layer, the SD host is read-only, and the optional dither was dropped.
- The board top level drives pins 18–20 as LEDs, so the optional rotary encoder is not available
  in this build.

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
doc/        design document (PDF), its sources (src/) and the README figures (img/)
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
