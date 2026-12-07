#!/usr/bin/env python3
"""Cree une disquette Amiga bootable (ADF de 880 Ko, systeme de fichiers OFS), sans dependance.

  python3 mkadf.py sortie.adf NOM_DU_DISQUE chemin_sur_disque=fichier_local [...]

Un chemin sur disque a au plus un niveau de dossier : "S/Startup-sequence" cree le dossier S.
Le disque demarre avec le bloc de boot standard (il cherche dos.library) : sur un Kickstart 2.0 ou
plus, il execute S/Startup-sequence. Verifier avec : unadf -r sortie.adf
"""
import struct
import sys

BLOCK = 512
NBLOCKS = 1760            # 80 cylindres x 2 faces x 11 secteurs
ROOT = NBLOCKS // 2       # 880
BITMAP = ROOT + 1
HT = 72
DAYS = 17040              # jours depuis le 1er janvier 1978 (date fixe : l'image est reproductible)

# bloc de boot standard : FindResident("dos.library"), renvoie son point d'entree
BOOT_CODE = bytes.fromhex(
    "43fa00184eaeffa04a80670a20402068001670004e7570ff60fa"
    "646f732e6c696272617279" "00")


def checksum_fix(blk, off):
    """Ecrit dans le long a l'offset off la valeur qui rend la somme de tous les longs nulle."""
    struct.pack_into(">I", blk, off, 0)
    s = sum(struct.unpack(">128I", bytes(blk))) & 0xFFFFFFFF
    struct.pack_into(">I", blk, off, (-s) & 0xFFFFFFFF)


def name_hash(name):
    h = len(name)
    for c in name.upper():
        h = (h * 13 + ord(c)) & 0x7FF
    return h % HT


def put_name(blk, name):
    raw = name.encode("latin-1")
    assert 0 < len(raw) <= 30, name
    blk[432] = len(raw)
    blk[433:433 + len(raw)] = raw


def put_date(blk, off):
    struct.pack_into(">III", blk, off, DAYS, 600, 0)


class Disk:
    def __init__(self, label):
        self.img = bytearray(NBLOCKS * BLOCK)
        self.used = {0, 1, ROOT, BITMAP}
        self.next = BITMAP + 1
        self.label = label
        self.root = self.new_block()
        self.dirs = {}  # nom de dossier -> (numero de bloc, bloc)

    def new_block(self):
        return bytearray(BLOCK)

    def alloc(self):
        n = self.next
        assert n < NBLOCKS, "disque plein"
        self.next += 1
        self.used.add(n)
        return n

    def write(self, n, blk):
        self.img[n * BLOCK:(n + 1) * BLOCK] = blk

    def add_to_hash(self, parent_no, parent_blk, name, no, blk):
        """Insere l'entree dans la table de hachage du parent (chainage par nextSameHash)."""
        h = name_hash(name)
        off = 24 + 4 * h
        first = struct.unpack_from(">I", parent_blk, off)[0]
        if first == 0:
            struct.pack_into(">I", parent_blk, off, no)
        else:
            # ajoute en tete de chaine
            struct.pack_into(">I", blk, 496, first)
            struct.pack_into(">I", parent_blk, off, no)
        struct.pack_into(">I", blk, 500, parent_no)

    def mkdir(self, name):
        no = self.alloc()
        blk = self.new_block()
        struct.pack_into(">II", blk, 0, 2, no)
        put_date(blk, 420)
        put_name(blk, name)
        struct.pack_into(">i", blk, 508, 2)
        self.add_to_hash(ROOT, self.root, name, no, blk)
        self.dirs[name] = (no, blk)
        return no

    def add_file(self, path, data):
        if "/" in path:
            d, name = path.split("/", 1)
            if d not in self.dirs:
                self.mkdir(d)
            parent_no, parent_blk = self.dirs[d]
        else:
            name, parent_no, parent_blk = path, ROOT, self.root
        # blocs de donnees OFS : 488 octets utiles chacun
        chunks = [data[i:i + 488] for i in range(0, len(data), 488)] or [b""]
        hdr_no = self.alloc()
        data_nos = [self.alloc() for _ in chunks]
        n_ext = max(0, (len(data_nos) - 1) // HT)
        ext_nos = [self.alloc() for _ in range(n_ext)]
        for i, (no, chunk) in enumerate(zip(data_nos, chunks)):
            blk = self.new_block()
            nxt = data_nos[i + 1] if i + 1 < len(data_nos) else 0
            struct.pack_into(">IIIII", blk, 0, 8, hdr_no, i + 1, len(chunk), nxt)
            blk[24:24 + len(chunk)] = chunk
            checksum_fix(blk, 20)
            self.write(no, blk)
        # blocs d'extension (au dela de 72 blocs de donnees)
        for e, eno in enumerate(ext_nos):
            part = data_nos[HT * (e + 1):HT * (e + 2)]
            blk = self.new_block()
            nxt = ext_nos[e + 1] if e + 1 < len(ext_nos) else 0
            struct.pack_into(">III", blk, 0, 16, eno, len(part))
            for j, dn in enumerate(part):
                struct.pack_into(">I", blk, 24 + 4 * (HT - 1 - j), dn)
            struct.pack_into(">I", blk, 500, hdr_no)
            struct.pack_into(">I", blk, 504, nxt)
            struct.pack_into(">i", blk, 508, -3)
            checksum_fix(blk, 20)
            self.write(eno, blk)
        # en-tete du fichier
        blk = self.new_block()
        first = data_nos[:HT]
        struct.pack_into(">III", blk, 0, 2, hdr_no, len(first))
        struct.pack_into(">I", blk, 16, data_nos[0])
        for j, dn in enumerate(first):
            struct.pack_into(">I", blk, 24 + 4 * (HT - 1 - j), dn)
        struct.pack_into(">I", blk, 320, 0)  # protection : tous les droits
        struct.pack_into(">I", blk, 324, len(data))
        put_date(blk, 420)
        put_name(blk, name)
        if ext_nos:
            struct.pack_into(">I", blk, 504, ext_nos[0])
        struct.pack_into(">i", blk, 508, -3)
        self.add_to_hash(parent_no if parent_no != ROOT else ROOT, parent_blk, name, hdr_no, blk)
        checksum_fix(blk, 20)
        self.write(hdr_no, blk)

    def finish(self):
        # dossiers : checksum, puis ecriture (leur table de hachage est complete)
        for no, blk in self.dirs.values():
            checksum_fix(blk, 20)
            self.write(no, blk)
        # bloc racine
        r = self.root
        struct.pack_into(">III", r, 0, 2, 0, 0)
        struct.pack_into(">I", r, 12, HT)
        struct.pack_into(">i", r, 312, -1)          # bitmap valide
        struct.pack_into(">I", r, 316, BITMAP)      # premier bloc de bitmap
        put_date(r, 420)
        put_name(r, self.label)
        struct.pack_into(">III", r, 472, DAYS, 600, 0)
        struct.pack_into(">III", r, 484, DAYS, 600, 0)
        struct.pack_into(">i", r, 508, 1)
        checksum_fix(r, 20)
        self.write(ROOT, r)
        # bitmap : un bit a 1 par bloc libre, le bit 0 du premier long est le bloc 2
        bm = bytearray(BLOCK)
        words = [0] * 55
        for b in range(2, NBLOCKS):
            if b not in self.used:
                words[(b - 2) // 32] |= 1 << ((b - 2) % 32)
        struct.pack_into(">55I", bm, 4, *words)
        checksum_fix(bm, 0)
        self.write(BITMAP, bm)
        # bloc de boot : "DOS\0" (OFS), somme de controle, bloc racine, code
        boot = bytearray(2 * BLOCK)
        boot[0:4] = b"DOS\x00"
        struct.pack_into(">I", boot, 8, ROOT)
        boot[12:12 + len(BOOT_CODE)] = BOOT_CODE
        s = 0
        for i in range(0, 1024, 4):
            s += struct.unpack_from(">I", boot, i)[0]
            if s > 0xFFFFFFFF:
                s = (s & 0xFFFFFFFF) + 1
        struct.pack_into(">I", boot, 4, (~s) & 0xFFFFFFFF)
        self.img[0:2 * BLOCK] = boot
        return bytes(self.img)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    out, label = sys.argv[1], sys.argv[2]
    d = Disk(label)
    for spec in sys.argv[3:]:
        path, local = spec.split("=", 1)
        d.add_file(path, open(local, "rb").read())
    open(out, "wb").write(d.finish())


if __name__ == "__main__":
    main()
