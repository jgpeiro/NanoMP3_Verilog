CFLAGS = -O2 -Wall -Wextra -Wno-unused-parameter -g
SRC = mp3dec.c ../model/l3model.c ../../fw/mp3/mp3fe.c ../../fw/mp3/mp3file.c
mp3dec: $(SRC) ../model/l3tables.h ../model/l3model.h ../../fw/mp3/mp3fe.h
	$(CC) $(CFLAGS) -o $@ $(SRC)
clean:
	rm -f mp3dec
