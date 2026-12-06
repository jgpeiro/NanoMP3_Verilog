# NanoMP3: top-level build and test targets.
#   make tables     regenerate the ROM images and C tables (tools/gen_tables.py, tools/gen_font.py)
#   make fw         firmware: fw/build/fw0..3.hex (RAM image) and fw/build/NANOMP3.BIN (SD card)
#   make model      native decoder = firmware front end + bit-accurate L3D model
#   make corpus     test streams and float references (needs ffmpeg with libmp3lame)
#   make test-l3d   L3D RTL against the model on the whole corpus (bit-exact)
#   make test-soc   whole SoC in Verilator: SD boot, shell, playback, PCM compared bit-exact
#   make bitstream  Yosys + nextpnr-himbaechel + Apicula -> syn/nanomp3.fs
.PHONY: tables fw model corpus test-l3d test-soc bitstream clean

tables:
	python3 tools/gen_tables.py
	python3 tools/gen_font.py
fw:
	$(MAKE) -C fw
model:
	$(MAKE) -C tools/native
corpus:
	sh test/make_corpus.sh
test-l3d: model
	$(MAKE) -C tb/l3d
	sh tb/l3d/run_corpus.sh
test-soc:
	sh tb/soc/run_soc.sh
bitstream: fw
	$(MAKE) -C syn
clean:
	$(MAKE) -C fw clean
	$(MAKE) -C tools/native clean
	$(MAKE) -C tb/l3d clean
	$(MAKE) -C tb/soc clean
	$(MAKE) -C syn clean
