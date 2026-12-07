#!/bin/sh
# Lance UXN.AMI dans Amiberry : dossier de travail dans /tmp/claude, Kickstart seul (sans Workbench).
# Usage : amiga/run.sh rom.rom [-h]       (ou : make amiga-run ROM=rom.rom [HIRES=1])
# Variables : AMIBERRY, KICKSTART, UXN_AMI. Fermer la fenetre d'Amiberry pour quitter.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(dirname "$HERE")
TOOLS=${CLAUDE_TOOLS:-/media/eric/sauvegardes/claude-tools}
AMIBERRY=${AMIBERRY:-$TOOLS/amiberry-src/build/amiberry}
KICKSTART=${KICKSTART:-$TOOLS/amiga-roms/kick31.rom}
UXN_AMI=${UXN_AMI:-$ROOT/UXN.AMI}
ROM=$1
FLAG=$2
[ -n "$ROM" ] && [ -f "$ROM" ] || { echo "usage: $0 rom.rom [-h]" >&2; exit 1; }
for f in "$AMIBERRY" "$KICKSTART" "$UXN_AMI"; do
    [ -e "$f" ] || { echo "introuvable : $f" >&2; exit 1; }
done
W=/tmp/claude/uxn-amiga
mkdir -p "$W/dh0/S"
cp "$UXN_AMI" "$W/dh0/UXN.AMI"
NAME=$(basename "$ROM" | tr 'a-z' 'A-Z')
cp "$ROM" "$W/dh0/$NAME"
echo "DH0:UXN.AMI $FLAG DH0:$NAME" > "$W/dh0/S/Startup-sequence"
cat > "$W/amiberry.uae" <<EOT
use_gui=no
kickstart_rom_file=$KICKSTART
cpu_model=68000
chipset=ocs
chipmem_size=1
bogomem_size=2
floppy0type=-1
filesystem2=rw,DH0:uxn:$W/dh0,1
middle_mouse=true
EOT
echo "Amiberry : F12 = menu et liberation de la souris, clic milieu = capture ou liberation."
# Amiberry cherche son dossier data/ par rapport au repertoire courant
cd "$(dirname "$AMIBERRY")/.."
exec "$AMIBERRY" -f "$W/amiberry.uae"
