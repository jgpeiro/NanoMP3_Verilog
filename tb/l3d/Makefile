RTL = ../../rtl/l3d
SRC = $(RTL)/l3d_top.v $(RTL)/l3d_spe.v $(RTL)/l3d_syn.v $(RTL)/l3d_bitrd.v $(RTL)/l3d_bandw.v $(RTL)/l3d_mem.v
obj_dir/Vl3d_top: $(SRC) tb_l3d.cpp
	verilator --cc --exe --build -j 2 -O3 --trace --public-flat-rw -Wno-fatal -Wno-WIDTH -I$(RTL) --top-module l3d_top \
	  $(SRC) tb_l3d.cpp -CFLAGS -O2 >/dev/null
clean:
	rm -rf obj_dir
