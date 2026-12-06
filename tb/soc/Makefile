# NanoMP3 SoC simulation (Verilator). Build: make; run: make run (see run_soc.sh)
R   = ../../rtl
SRC = tb_top.v sdram_model.v $(R)/soc/soc.v $(R)/soc/sys.v $(R)/soc/uart.v $(R)/soc/gpio.v $(R)/sd/sd_spi.v \
      $(R)/sdram/sdram_ctrl.v $(R)/aud/aud.v $(R)/disp/disp.v $(R)/cpu/picorv32.v \
      $(R)/l3d/l3d_top.v $(R)/l3d/l3d_spe.v $(R)/l3d/l3d_syn.v $(R)/l3d/l3d_bitrd.v $(R)/l3d/l3d_bandw.v $(R)/l3d/l3d_mem.v
HEX = huff_rom.hex pow43_rom.hex coef_rom.hex font.hex

obj_dir/Vtb_top: $(SRC) tb_soc.cpp $(HEX)
	verilator --cc --exe --build -j 4 -O3 --trace -Wno-fatal -Wno-WIDTH -Wno-PINMISSING -I$(R)/l3d --top-module tb_top \
	  -GRAM_INIT='"../../fw/build/fw"' $(SRC) tb_soc.cpp -CFLAGS -O2 >build.log 2>&1 || (tail -30 build.log; false)

$(HEX): $(wildcard $(R)/l3d/*.hex) $(R)/disp/font.hex
	cp $(R)/l3d/*_rom.hex $(R)/disp/font.hex .

clean:
	rm -rf obj_dir build.log *.hex
