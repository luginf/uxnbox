#!/bin/sh
# Construit les images de disquette pour une release : dist/UXN-ST.st (Atari ST, 720 Ko, FAT12)
# dist/UXN-AMIGA.adf (Amiga, 880 Ko, bootable) et dist/UXN-DOS.img (PC DOS, 1,44 Mo, non bootable :
# a lancer depuis un DOS). Necessite mtools et python3.
# Usage : tools/mkdisks.sh        (apres : make UXN.PRG UXN-ASM.PRG UXN.AMI UXN.EXE)
# Les ROM viennent du depot (xo, xo5, defender, roms/breakout.rom), voir ROMS ci-dessous.
# CWSDPMI (serveur DPMI sans lequel UXN.EXE ne demarre pas sous DOS pur) n'est pas dans le depot :
# CWSDPMI_DIR (defaut : le dossier out/dos de lugforth) doit contenir CWSDPMI.EXE et cwsdpmi.doc.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(dirname "$HERE")
REPO=$(dirname "$ROOT")
OUT=${OUT:-$ROOT/dist}
ROMS="$REPO/xo/xo.rom:XO.ROM $REPO/xo/xo5.rom:XO5.ROM $REPO/defender/defender.rom:DEFENDER.ROM $REPO/roms/breakout.rom:BREAKOUT.ROM"
# disquette ST : toutes les ROM de roms/ (exemples tiers sous licence MIT), dans le dossier ROMS
ST_ROMS="$ROMS"
for f in "$REPO"/roms/*.rom; do
    n=$(basename "$f" .rom | tr a-z A-Z)
    [ "$n" = BREAKOUT ] || ST_ROMS="$ST_ROMS $f:$n.ROM"
done
CWSDPMI_DIR=${CWSDPMI_DIR:-/home/alan/src/lugforth/out/dos}
for f in "$ROOT/UXN.PRG" "$ROOT/UXN-ASM.PRG" "$ROOT/UXN.AMI" "$ROOT/UXN.EXE"; do
    [ -f "$f" ] || { echo "manque $f : lancez make UXN.PRG UXN-ASM.PRG UXN.AMI UXN.EXE" >&2; exit 1; }
done
for r in $ROMS; do
    [ -f "${r%%:*}" ] || { echo "manque ${r%%:*}" >&2; exit 1; }
done
mkdir -p /tmp/claude "$OUT"
W=$(mktemp -d /tmp/claude/mkdisks.XXXXXX)
trap 'rm -rf "$W"' EXIT

# ---- Atari ST : pas d'autoboot, on choisit UXN.PRG (C) ou UXN-ASM.PRG (assembleur 68000) au bureau ----
cat > "$W/README.TXT" <<'EOT'
uxn-retro : Uxn/Varvara pour Atari ST (uxntari)
https://github.com/luginf/uxnbox

Pas de demarrage automatique : double-cliquez sur UXN-ASM.PRG (interpreteur et rendu en
assembleur 68000, environ deux fois plus rapide) ou sur UXN.PRG (version en C) depuis le bureau.
Un selecteur s'ouvre : fleches haut/bas et Return, ou clic ; [ROMS] est un dossier (Return pour l'ouvrir,
Backspace ou [..] pour remonter). Undo ou [ Quit ] revient au bureau.
Les ROM de ROMS\ sont des programmes tiers sous licence MIT (voir NOTICE.TXT).
F10 ou Undo quitte la ROM en cours et revient a la liste.
Ajoutez vos .ROM (noms 8.3) a la racine ou dans ROMS.
Manette : fleches, Control = A, Alt = B, Shift = Select, Home = Start.
EOT
ST="$OUT/UXN-ST.st"
rm -f "$ST"
mformat -C -i "$ST" -f 720 -v UXN ::
mcopy -i "$ST" "$ROOT/UXN.PRG" ::UXN.PRG
mcopy -i "$ST" "$ROOT/UXN-ASM.PRG" ::UXN-ASM.PRG
mmd -i "$ST" ::ROMS
for r in $ST_ROMS; do mcopy -i "$ST" "${r%%:*}" "::ROMS/${r##*:}"; done
mcopy -i "$ST" "$W/README.TXT" ::README.TXT
mcopy -i "$ST" "$ROOT/LICENSE" ::LICENSE.TXT
mcopy -i "$ST" "$ROOT/NOTICE" ::NOTICE.TXT

# ---- Amiga : disque bootable, S/Startup-sequence lance UXN.AMI : menu texte des ROM (Amiga droite + Q y revient) ----
cat > "$W/README" <<'EOT'
uxn-retro : Uxn/Varvara pour Amiga (UXN.AMI)
https://github.com/luginf/uxnbox

Demarrez sur cette disquette (Kickstart 2.0 ou plus, Workbench inutile) : un menu
liste les ROM et les tiroirs (nom/) ; tapez un numero puis Return (0 = tiroir parent). Les ROM
d'exemple sont dans le tiroir ROMS. F10 (ou Amiga droite + Q) revient au menu.
Avec un Workbench : UXN.AMI [-h] [rom.rom]. Sans ROM, un selecteur de fichiers
s'ouvre (asl.library). -h : 640x256. Manette : fleches, Control = A, Alt = B,
Shift = Select, Aide = Start.
EOT
: > "$W/startup"
echo "UXN.AMI" >> "$W/startup"
set -- UXN.AMI="$ROOT/UXN.AMI" README="$W/README" LICENSE="$ROOT/LICENSE" NOTICE="$ROOT/NOTICE" "S/Startup-sequence=$W/startup"
for r in $ST_ROMS; do set -- "$@" "ROMS/${r##*:}=${r%%:*}"; done
python3 "$HERE/mkadf.py" "$OUT/UXN-AMIGA.adf" UXN "$@"

# ---- PC DOS : disquette 1,44 Mo, UXN.EXE + CWSDPMI.EXE (inchange, avec sa documentation) ----
cat > "$W/README.TXT" <<'EOT'
uxn-retro : Uxn/Varvara pour PC DOS (386 ou plus, VGA, DJGPP)
https://github.com/luginf/uxnbox

Lancez UXN.EXE depuis le DOS : sans argument, un menu liste les dossiers [..] et les .ROM du dossier
courant (les ROM d'exemple sont dans ROMS : Return pour ouvrir, Backspace pour remonter).
UXN.EXE [-l] [-z 1|2|3] rom.rom [args]   -l : 320x200 (mode 0Dh) au lieu de 640x480 (mode 12h).
Zoom : -z N agrandit chaque pixel N fois (2 par defaut ; -z 1 pour les ecrans de ROM plus grands que 320x240).
Manette : fleches, Control = A, Alt = B, Shift = Select, F1 = Start. F10 quitte la ROM.
Souris : INT 33h (pilote de souris DOS). Son : Sound Blaster (variable BLASTER).

CWSDPMI.EXE (Charles W. Sandmann, release 7) est joint sans modification, avec cwsdpmi.doc :
il fournit le DPMI si le DOS n'en a pas. Ses sources sont dans l'archive DJGPP (csdpmi7s.zip,
https://www.delorie.com/djgpp/). Vous avez le droit de recevoir ses sources.
EOT
DOS="$OUT/UXN-DOS.img"
rm -f "$DOS"
mformat -C -i "$DOS" -f 1440 -v UXN ::
mcopy -i "$DOS" "$ROOT/UXN.EXE" ::UXN.EXE
if [ -f "$CWSDPMI_DIR/CWSDPMI.EXE" ] && [ -f "$CWSDPMI_DIR/cwsdpmi.doc" ]; then
    mcopy -i "$DOS" "$CWSDPMI_DIR/CWSDPMI.EXE" ::CWSDPMI.EXE
    mcopy -i "$DOS" "$CWSDPMI_DIR/cwsdpmi.doc" ::CWSDPMI.DOC
else
    echo "attention : CWSDPMI.EXE absent de $CWSDPMI_DIR, image DOS sans lui" >&2
fi
mmd -i "$DOS" ::ROMS
for r in $ST_ROMS; do mcopy -i "$DOS" "${r%%:*}" "::ROMS/${r##*:}"; done
mcopy -i "$DOS" "$W/README.TXT" ::README.TXT
mcopy -i "$DOS" "$ROOT/LICENSE" ::LICENSE.TXT
mcopy -i "$DOS" "$ROOT/NOTICE" ::NOTICE.TXT

ls -l "$OUT"
