# Atari ST : make            (m68k-atari-mint-gcc)  -> UXN.PRG
#            make asm        interpreteur et rendu en assembleur 68000 -> UXN-ASM.PRG
#            make bench      bancs d'essai (BENCH.PRG en C, BENCH-ASM.PRG) : voir tests/bench/README.md
# Amiga    : make amiga      (m68k-amigaos-gcc)     -> UXN.AMI
# Amiberry: make amiga-run ROM=x.rom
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
	$(CC) $(CFLAGS) -s -o $@ atari/st.c $(CORE) -lgem

# Variante assembleur 68000 : core/uxn68k.S (genere par tools/gen68k.py) et core/vid68k.S
ASM_FLAGS = -DUXN_ASM -DVID_ASM
ASM_SRC = core/uxn68k.S core/vid68k.S

core/uxn68k.S: tools/gen68k.py
	python3 tools/gen68k.py > $@

asm: UXN-ASM.PRG

UXN-ASM.PRG: atari/st.c $(CORE) $(HDR) $(ASM_SRC)
	$(CC) $(CFLAGS) $(ASM_FLAGS) -s -o $@ atari/st.c $(CORE) $(ASM_SRC) -lgem

bench: BENCH.PRG BENCH-ASM.PRG

BENCH.PRG: atari/bench.c $(CORE) $(HDR)
	$(CC) $(CFLAGS) -s -o $@ atari/bench.c $(CORE)

BENCH-ASM.PRG: atari/bench.c $(CORE) $(HDR) $(ASM_SRC)
	$(CC) $(CFLAGS) $(ASM_FLAGS) -s -o $@ atari/bench.c $(CORE) $(ASM_SRC)

# PC DOS : DJGPP (cross-compilateur i586-pc-msdosdjgpp), VGA 640x480 plans 0 et 1
DJGPP_BIN ?= /opt/djgpp-x/djgpp/bin
DOS_CC = $(DJGPP_BIN)/i586-pc-msdosdjgpp-gcc
DOS_FLAGS = -O2 -march=i386 -mtune=i486 -Wall -Wextra -std=gnu99 -Icore -DVID_BYTES=76800 -DVID_MAXROWS=480
dos: UXN.EXE

UXN.EXE: dos/dos.c $(CORE) $(HDR)
	$(DOS_CC) $(DOS_FLAGS) -s -o uxndos.exe dos/dos.c $(CORE)
	mv -f uxndos.exe $@

amiga: UXN.AMI

UXN.AMI: amiga/amiga.c $(CORE) $(HDR)
	PATH=$(AMIGA_BIN):$$PATH $(AMIGA_CC) $(AMIGA_FLAGS) -s -o $@ amiga/amiga.c $(CORE)

# Lance UXN.AMI dans Amiberry : make amiga-run ROM=noodle.rom [HIRES=1]
amiga-run: UXN.AMI
	amiga/run.sh $(ROM) $(if $(HIRES),-h)

# Images de disquette pour une release : dist/UXN-ST.st et dist/UXN-AMIGA.adf (mtools, python3)
disks: UXN.PRG UXN.AMI UXN.EXE
	tools/mkdisks.sh

host-test:
	tests/run.sh

audio-test:
	tests/audio.sh

clean:
	rm -f UXN.PRG UXN-ASM.PRG BENCH.PRG BENCH-ASM.PRG UXN.AMI UXN.EXE UXN.exe uxndos.exe
	rm -rf dist
