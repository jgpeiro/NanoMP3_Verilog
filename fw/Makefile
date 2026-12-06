# NanoMP3 firmware: clang/lld for RV32IC + Zmmul (multiply, no divide), output as four byte-lane hex files for the SoC RAM.
CC      = clang
OBJCOPY = llvm-objcopy
SIZE    = llvm-size
ARCH    = --target=riscv32-unknown-elf -march=rv32ic_zmmul -mabi=ilp32
CFLAGS  = $(ARCH) -Oz -ffreestanding -fno-builtin -nostdlib -ffunction-sections -fdata-sections \
          -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -I. -Iff -Iinclude -MMD
LDFLAGS = -fuse-ld=lld -nostdlib -static -Wl,-T,link.ld -Wl,--gc-sections -Wl,-Map,build/fw.map

SRCS = crt0.S boot.c main.c player.c playlist.c gui.c shell.c id3.c lib.c \
       hal/uart.c hal/sd.c hal/aud.c hal/disp.c hal/l3d_hal.c \
       mp3/mp3fe.c mp3/mp3file.c ff/ff.c ff/ffunicode.c ff/diskio.c
OBJS = $(patsubst %,build/%.o,$(basename $(SRCS)))

all: build/fw0.hex build/NANOMP3.BIN

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
build/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ARCH) -c $< -o $@

build/fw.elf: $(OBJS) link.ld
	$(CC) $(ARCH) $(LDFLAGS) $(OBJS) -o $@
	@$(SIZE) $@

build/fw.bin: build/fw.elf
	$(OBJCOPY) -O binary --only-section=.text --only-section=.rodata --only-section=.data $< $@
build/xfw.bin: build/fw.elf
	$(OBJCOPY) -O binary --only-section=.xtext --only-section=.xrodata $< $@

build/fw0.hex: build/fw.bin ../tools/bin2lanes.py
	python3 ../tools/bin2lanes.py $< build/fw 16384
build/NANOMP3.BIN: build/xfw.bin build/fw.bin ../tools/mkimage.py
	python3 ../tools/mkimage.py build/fw.bin $< $@ $$(llvm-nm build/fw.elf | awk '/ __ro_end$$/ {print $$1}')

clean:
	rm -rf build

-include $(OBJS:.o=.d)
