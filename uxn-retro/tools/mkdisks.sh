#!/bin/sh
# Construit les images de disquette pour une release : dist/UXN-ST.st (Atari ST, 720 Ko, FAT12)
# et dist/UXN-AMIGA.adf (Amiga, 880 Ko, bootable). Necessite mtools et python3.
# Usage : tools/mkdisks.sh        (apres : make UXN.PRG UXN.AMI)
# Les ROM viennent des jeux du depot (xo, xo5, defender), voir ROMS ci-dessous.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(dirname "$HERE")
REPO=$(dirname "$ROOT")
OUT=${OUT:-$ROOT/dist}
ROMS="$REPO/xo/xo.rom:XO.ROM $REPO/xo/xo5.rom:XO5.ROM $REPO/defender/defender.rom:DEFENDER.ROM"
for f in "$ROOT/UXN.PRG" "$ROOT/UXN.AMI"; do
    [ -f "$f" ] || { echo "manque $f : lancez make UXN.PRG UXN.AMI" >&2; exit 1; }
done
for r in $ROMS; do
    [ -f "${r%%:*}" ] || { echo "manque ${r%%:*}" >&2; exit 1; }
done
mkdir -p /tmp/claude "$OUT"
W=$(mktemp -d /tmp/claude/mkdisks.XXXXXX)
trap 'rm -rf "$W"' EXIT

# ---- Atari ST : A:\\AUTO\\UXN.PRG demarre le selecteur au boot, A:\\UXN.PRG pour le bureau ----
cat > "$W/README.TXT" <<'EOT'
uxn-retro : Uxn/Varvara pour Atari ST (uxntari)
https://github.com/luginf/uxnbox

Demarrer sur cette disquette lance le selecteur de ROM (dossier AUTO).
Fleches haut/bas et Return, ou clic. Undo ou [ Quit ] revient au bureau.
UXN.PRG est aussi a la racine : double-clic depuis le bureau.
Ajoutez vos .ROM (noms 8.3) a la racine de la disquette.
Manette : fleches, Control = A, Alt = B, Shift = Select, Home = Start.
EOT
ST="$OUT/UXN-ST.st"
rm -f "$ST"
mformat -C -i "$ST" -f 720 -v UXN ::
mmd -i "$ST" ::AUTO
mcopy -i "$ST" "$ROOT/UXN.PRG" ::AUTO/UXN.PRG
mcopy -i "$ST" "$ROOT/UXN.PRG" ::UXN.PRG
for r in $ROMS; do mcopy -i "$ST" "${r%%:*}" "::${r##*:}"; done
mcopy -i "$ST" "$W/README.TXT" ::README.TXT
mcopy -i "$ST" "$ROOT/LICENSE" ::LICENSE.TXT
mcopy -i "$ST" "$ROOT/NOTICE" ::NOTICE.TXT

# ---- Amiga : disque bootable, S/Startup-sequence enchaine les ROM (Amiga droite + Q passe a la suivante) ----
cat > "$W/README" <<'EOT'
uxn-retro : Uxn/Varvara pour Amiga (UXN.AMI)
https://github.com/luginf/uxnbox

Demarrez sur cette disquette (Kickstart 2.0 ou plus, Workbench inutile) : les ROM
se lancent l'une apres l'autre. Amiga droite + Q passe a la suivante.
Avec un Workbench : UXN.AMI [-h] [rom.rom]. Sans ROM, un selecteur de fichiers
s'ouvre (asl.library). -h : 640x256. Manette : fleches, Control = A, Alt = B,
Shift = Select, Aide = Start.
EOT
: > "$W/startup"
for r in $ROMS; do echo "DF0:UXN.AMI DF0:${r##*:}" >> "$W/startup"; done
set -- UXN.AMI="$ROOT/UXN.AMI" README="$W/README" LICENSE="$ROOT/LICENSE" NOTICE="$ROOT/NOTICE" "S/Startup-sequence=$W/startup"
for r in $ROMS; do set -- "$@" "${r##*:}=${r%%:*}"; done
python3 "$HERE/mkadf.py" "$OUT/UXN-AMIGA.adf" UXN "$@"

ls -l "$OUT"
