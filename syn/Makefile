# NanoMP3 bitstream with the open-source flow: Yosys (synth_gowin), nextpnr-himbaechel, Apicula.
# Uses the YoWASP builds (pip install yowasp-yosys yowasp-nextpnr-himbaechel-gowin apycula).
# The firmware RAM image (fw/build/fw0..3.hex) is part of the bitstream: build the firmware first.
R      = ../rtl
DEVICE = GW2AR-LV18QN88C8/I7
FAMILY = GW2A-18C
SRC = $(R)/board/nanomp3_top.v $(R)/soc/clk_mux.v $(R)/soc/soc.v $(R)/soc/sys.v $(R)/soc/uart.v $(R)/soc/gpio.v \
      $(R)/sd/sd_spi.v $(R)/sdram/sdram_ctrl.v $(R)/aud/aud.v $(R)/disp/disp.v $(R)/cpu/picorv32.v \
      $(R)/l3d/l3d_top.v $(R)/l3d/l3d_spe.v $(R)/l3d/l3d_syn.v $(R)/l3d/l3d_bitrd.v $(R)/l3d/l3d_bandw.v $(R)/l3d/l3d_mem.v
HEX = fw0.hex fw1.hex fw2.hex fw3.hex huff_rom.hex pow43_rom.hex coef_rom.hex font.hex

all: nanomp3.fs

$(HEX): ../fw/build/fw0.hex $(wildcard $(R)/l3d/*.hex) $(R)/disp/font.hex
	cp ../fw/build/fw?.hex $(R)/l3d/*_rom.hex $(R)/disp/font.hex .

nanomp3.json: $(SRC) $(HEX)
	yowasp-yosys -q -l synth.log -p "read_verilog -defer -DSYNTHESIS -I$(R)/l3d $(SRC); hierarchy -top nanomp3_top; \
	  synth_gowin -family gw2a -top nanomp3_top -json $@; tee -o utilization.txt stat"

pnr.json: nanomp3.json ../constr/tangnano20k.cst
	yowasp-nextpnr-himbaechel-gowin --json $< --write $@ --device $(DEVICE) --vopt family=$(FAMILY) \
	  --vopt cst=../constr/tangnano20k.cst --freq 54 --log pnr.log

nanomp3.fs: pnr.json
	gowin_pack -d $(FAMILY) -o $@ $<

# program the SRAM (volatile) or the flash with openFPGALoader
load: nanomp3.fs
	openFPGALoader -b tangnano20k $<
flash: nanomp3.fs
	openFPGALoader -b tangnano20k -f $<

clean:
	rm -f *.json *.log *.fs *.hex utilization.txt
