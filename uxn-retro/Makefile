# Atari ST : make            (m68k-atari-mint-gcc)  -> UXN.PRG
# Amiga    : make amiga      (m68k-amigaos-gcc)     -> UXN.AMI
# Hote     : make host-test  (gcc, voir tests/run.sh)
CC = m68k-atari-mint-gcc
CFLAGS = -O2 -Wall -Wextra -Wno-unused-value -std=gnu99 -Icore
CORE = core/uxn.c core/dev.c core/vid.c core/file.c core/audio.c
HDR = core/uxn.h core/dev.h core/vid.h core/file.h core/audio.h

# Chaine Amiga installee hors du depot (voir PORTAGES.md)
AMIGA_BIN ?= /media/eric/sauvegardes/claude-tools/m68k-amigaos-gcc/bin
AMIGA_CC = $(AMIGA_BIN)/m68k-amigaos-gcc
AMIGA_FLAGS = -O2 -m68000 -noixemul -Wall -Wextra -Wno-unused-value -std=gnu99 -Icore -DVID_BYTES=40960 -DVID_MAXROWS=256 -DUXN_OWN_DATETIME

UXN.PRG: atari/st.c $(CORE) $(HDR)
	$(CC) $(CFLAGS) -s -o $@ atari/st.c $(CORE)

amiga: UXN.AMI

UXN.AMI: amiga/amiga.c $(CORE) $(HDR)
	PATH=$(AMIGA_BIN):$$PATH $(AMIGA_CC) $(AMIGA_FLAGS) -s -o $@ amiga/amiga.c $(CORE)

host-test:
	tests/run.sh

audio-test:
	tests/audio.sh

clean:
	rm -f UXN.PRG UXN.AMI
