#!/usr/bin/env python3
"""Genere core/uxn68k.S : interpreteur uxn en assembleur 68000 (syntaxe gas), meme interface
que uxn_eval de core/uxn.c.  Usage : python3 tools/gen68k.py > core/uxn68k.S

Registres pendant l'evaluation :
  a0 = ram      a1 = stk[0]   a2 = stk[1]   a3 = table de saut   a5 = pc (pointeur dans ram)
  d4 = indice du sommet de la pile de travail (sp0-1, 8 bits, bits 8-31 a zero)
  d5 = idem pour la pile de retour (sp1-1)
  d0 d1 d2 d3 d6 d7 a4 a6 = scratch
Les indices de pile s'incrementent/decrementent avec addq.b/subq.b : le bouclage a 8 bits est
celui de l'interpreteur C.  Les pointeurs sp[] du C sont mis a jour avant chaque appel de
on_dei/on_deo et relus apres.  Limite : pc et les adresses LDR/STR ne bouclent pas a 64 Ko.
"""
import sys

out = []
def e(s=""):
    out.append(s)

SB = ["%a1", "%a2"]
SI = ["%d4", "%d5"]

class H:
    """un handler : pile S (travail ou retour), T = l'autre, mode court/garde"""
    def __init__(self, name, short, keep, ret):
        self.name, self.short, self.keep, self.ret = name, short, keep, ret
        self.sb, self.si = SB[ret], SI[ret]
        self.tb, self.ti = SB[1 - ret], SI[1 - ret]
        self.sz = 2 if short else 1
        self.idx = "%d6" if keep else self.si  # indice de depilage
        self.started = False

    def begin_pops(self):
        if self.keep and not self.started:
            e(f"\tmove.w {self.si},%d6")
        self.started = True

    def pop(self, reg, size=None, sb=None, idx=None):
        """depile une valeur de `size` octets dans reg (propre sur 16 bits)"""
        size = size or self.sz
        self.begin_pops()
        idx = idx or self.idx
        sb = sb or self.sb
        e(f"\tmoveq #0,{reg}")
        e(f"\tmove.b ({sb},{idx}.w),{reg}")
        e(f"\tsubq.b #1,{idx}")
        if size == 2:
            e(f"\tmove.b ({sb},{idx}.w),%d7")
            e(f"\tsubq.b #1,{idx}")
            e(f"\tlsl.w #8,%d7")
            e(f"\tor.w %d7,{reg}")

    def push(self, reg, size=None, tb=None, ti=None):
        size = size or self.sz
        tb = tb or self.sb
        ti = ti or self.si
        if size == 2:
            e(f"\tmove.w {reg},%d7")
            e(f"\tlsr.w #8,%d7")
            e(f"\taddq.b #1,{ti}")
            e(f"\tmove.b %d7,({tb},{ti}.w)")
        e(f"\taddq.b #1,{ti}")
        e(f"\tmove.b {reg},({tb},{ti}.w)")

    def pushb(self, reg, tb=None, ti=None):
        self.push(reg, 1, tb, ti)

def next_():
    e("\tmoveq #0,%d0")
    e("\tmove.b (%a5)+,%d0")
    e("\tlsl.w #2,%d0")
    e("\tmove.l (%a3,%d0.w),%a6")
    e("\tjmp (%a6)")

def spill():
    # sp[r] = d(4/5) + 1
    e("\tmove.b %d4,%d0")
    e("\taddq.b #1,%d0")
    e("\tmove.b %d0,_sp")
    e("\tmove.b %d5,%d0")
    e("\taddq.b #1,%d0")
    e("\tmove.b %d0,_sp+1")

def reload():
    e("\tlea _ram,%a0")
    e("\tlea _stk,%a1")
    e("\tlea 256(%a1),%a2")
    e("\tmoveq #0,%d4")
    e("\tmove.b _sp,%d4")
    e("\tsubq.b #1,%d4")
    e("\tmoveq #0,%d5")
    e("\tmove.b _sp+1,%d5")
    e("\tsubq.b #1,%d5")

def jump_rel_or_abs(h, reg="%d0"):
    if h.short:
        e(f"\tlea (%a0,{reg}.l),%a5")
    else:
        e(f"\text.w {reg}")
        e(f"\tlea (%a5,{reg}.w),%a5")

def pc16(reg):
    e(f"\tmove.l %a5,{reg}")
    e(f"\tsub.l %a0,{reg}")

lbl = [0]
def newlabel():
    lbl[0] += 1
    return f".L{lbl[0]}"

# ---------------------------------------------------------------- opcodes de base
# versions a la main des operations d'octet les plus frequentes (sans garde) : instructions
# memoire-registre, pas de registres temporaires
def f_inc(h, S):
    e(f"\taddq.b #1,{S}")
def f_nip(h, S):
    e(f"\tmove.b {S},%d0"); e(f"\tsubq.b #1,{h.si}"); e(f"\tmove.b %d0,{S}")
def f_dup(h, S):
    e(f"\tmove.b {S},%d0"); e(f"\taddq.b #1,{h.si}"); e(f"\tmove.b %d0,{S}")
def f_swp(h, S):
    e(f"\tmove.w {h.si},%d6"); e("\tsubq.b #1,%d6"); e(f"\tmove.b {S},%d0")
    e(f"\tmove.b ({h.sb},%d6.w),{S}"); e(f"\tmove.b %d0,({h.sb},%d6.w)")
def f_ovr(h, S):
    e(f"\tmove.w {h.si},%d6"); e("\tsubq.b #1,%d6"); e(f"\taddq.b #1,{h.si}")
    e(f"\tmove.b ({h.sb},%d6.w),{S}")
def f_bin(ins):
    def f(h, S):
        e(f"\tmove.b {S},%d0"); e(f"\tsubq.b #1,{h.si}"); e(f"\t{ins} %d0,{S}")
    return f
# versions 16 bits : valables quand l'octet de poids fort du sommet est a un indice pair (acces mot,
# le tableau est pair), sinon on retombe sur le code general. d6 = cet indice ; il avance par pas de 2.
def W(h, r="%d6"):
    return f"({h.sb},{r}.w)"
def g_inc2(h):
    e(f"\taddq.w #1,{W(h)}")
def g_nip2(h):
    e(f"\tmove.w {W(h)},%d0"); e(f"\tsubq.b #2,{h.si}"); e("\tsubq.b #2,%d6"); e(f"\tmove.w %d0,{W(h)}")
def g_dup2(h):
    e(f"\tmove.w {W(h)},%d0"); e(f"\taddq.b #2,{h.si}"); e("\taddq.b #2,%d6"); e(f"\tmove.w %d0,{W(h)}")
def g_swp2(h):
    e(f"\tmove.w {W(h)},%d0"); e("\tsubq.b #2,%d6"); e(f"\tmove.w {W(h)},%d1")
    e(f"\tmove.w %d0,{W(h)}"); e("\taddq.b #2,%d6"); e(f"\tmove.w %d1,{W(h)}")
def g_ovr2(h):
    e("\tsubq.b #2,%d6"); e(f"\tmove.w {W(h)},%d0"); e("\taddq.b #4,%d6"); e(f"\taddq.b #2,{h.si}"); e(f"\tmove.w %d0,{W(h)}")
def g_rot2(h):
    e(f"\tmove.w {W(h)},%d0"); e("\tsubq.b #2,%d6"); e(f"\tmove.w {W(h)},%d1"); e("\tsubq.b #2,%d6"); e(f"\tmove.w {W(h)},%d2")
    e(f"\tmove.w %d1,{W(h)}"); e("\taddq.b #2,%d6"); e(f"\tmove.w %d0,{W(h)}"); e("\taddq.b #2,%d6"); e(f"\tmove.w %d2,{W(h)}")
def g_bin2(ins):
    def f(h):
        e(f"\tmove.w {W(h)},%d0"); e("\tsubq.b #2,%d6"); e(f"\t{ins} %d0,{W(h)}"); e(f"\tsubq.b #2,{h.si}")
    return f
def g_cmp2(cc):
    def f(h):
        e(f"\tmove.w {W(h)},%d0"); e("\tsubq.b #2,%d6"); e(f"\tmove.w {W(h)},%d1")
        e("\tcmp.w %d0,%d1"); e(f"\t{cc} %d2"); e("\tneg.b %d2"); e(f"\tsubq.b #3,{h.si}"); e(f"\tmove.b %d2,({h.sb},{h.si}.w)")
    return f
def g_lda2(h):
    l = newlabel(); l2 = newlabel()
    e("\tmoveq #0,%d0"); e(f"\tmove.w {W(h)},%d0")
    e("\tbtst #0,%d0"); e(f"\tbne {l}")
    e("\tmove.w (%a0,%d0.l),%d1"); e(f"\tbra {l2}")
    e(f"{l}:"); e("\tmove.b (%a0,%d0.l),%d1"); e("\tlsl.w #8,%d1"); e("\taddq.w #1,%d0"); e("\tmove.b (%a0,%d0.l),%d1")
    e(f"{l2}:"); e(f"\tmove.w %d1,{W(h)}")
def g_sta2(h):
    l = newlabel(); l2 = newlabel()
    e("\tmoveq #0,%d0"); e(f"\tmove.w {W(h)},%d0"); e("\tsubq.b #2,%d6"); e(f"\tmove.w {W(h)},%d1"); e(f"\tsubq.b #4,{h.si}")
    e("\tbtst #0,%d0"); e(f"\tbne {l}")
    e("\tmove.w %d1,(%a0,%d0.l)"); e(f"\tbra {l2}")
    e(f"{l}:"); e("\tmove.w %d1,%d2"); e("\tlsr.w #8,%d2"); e("\tmove.b %d2,(%a0,%d0.l)"); e("\taddq.w #1,%d0"); e("\tmove.b %d1,(%a0,%d0.l)")
    e(f"{l2}:")
def g_jmp2(h):
    e("\tmoveq #0,%d0"); e(f"\tmove.w {W(h)},%d0"); e(f"\tsubq.b #2,{h.si}"); e("\tlea (%a0,%d0.l),%a5")
def g_jcn2(h):
    l = newlabel()
    e("\tmoveq #0,%d0"); e(f"\tmove.w {W(h)},%d0"); e("\tsubq.b #1,%d6"); e(f"\tsubq.b #3,{h.si}")
    e(f"\ttst.b {W(h)}"); e(f"\tbeq {l}"); e("\tlea (%a0,%d0.l),%a5"); e(f"{l}:")
def g_sth2(h):
    e(f"\tmove.w {W(h)},%d0"); e(f"\tsubq.b #2,{h.si}"); h.push("%d0", 2, h.tb, h.ti)
FAST16 = {"INC": g_inc2, "NIP": g_nip2, "DUP": g_dup2, "SWP": g_swp2, "OVR": g_ovr2, "ROT": g_rot2,
          "ADD": g_bin2("add.w"), "SUB": g_bin2("sub.w"), "AND": g_bin2("and.w"), "ORA": g_bin2("or.w"), "EOR": g_bin2("eor.w"),
          "EQU": g_cmp2("seq"), "NEQ": g_cmp2("sne"), "GTH": g_cmp2("shi"), "LTH": g_cmp2("scs"),
          "LDA": g_lda2, "STA": g_sta2, "JMP": g_jmp2, "JCN": g_jcn2, "STH": g_sth2}
FAST8 = {"INC": f_inc, "NIP": f_nip, "DUP": f_dup, "SWP": f_swp, "OVR": f_ovr,
         "ADD": f_bin("add.b"), "SUB": f_bin("sub.b"), "AND": f_bin("and.b"), "ORA": f_bin("or.b"), "EOR": f_bin("eor.b")}

def gen_op(base, mnem, h):
    d = h.short
    sz = h.sz
    S = f"({h.sb},{h.si}.w)"
    if not d and not h.keep and mnem in FAST8:
        FAST8[mnem](h, S)
        next_()
        return
    if d and not h.keep and mnem in FAST16:
        slow = newlabel()
        e(f"\tmove.w {h.si},%d6"); e("\tsubq.b #1,%d6"); e("\tbtst #0,%d6"); e(f"\tbne {slow}")
        FAST16[mnem](h)
        next_()
        e(f"{slow}:")
    if mnem == "INC":
        h.pop("%d0"); e("\taddq.w #1,%d0"); h.push("%d0")
    elif mnem == "POP":
        if not h.keep:
            e(f"\tsubq.b #{sz},{h.si}")
    elif mnem == "NIP":
        h.pop("%d0"); h.pop("%d1"); h.push("%d0")
    elif mnem == "SWP":
        h.pop("%d0"); h.pop("%d1"); h.push("%d0"); h.push("%d1")
    elif mnem == "ROT":
        h.pop("%d0"); h.pop("%d1"); h.pop("%d2"); h.push("%d1"); h.push("%d0"); h.push("%d2")
    elif mnem == "DUP":
        h.pop("%d0"); h.push("%d0"); h.push("%d0")
    elif mnem == "OVR":
        h.pop("%d0"); h.pop("%d1"); h.push("%d1"); h.push("%d0"); h.push("%d1")
    elif mnem in ("EQU", "NEQ", "GTH", "LTH"):
        h.pop("%d0"); h.pop("%d1")
        e("\tcmp.w %d0,%d1")  # d1 - d0
        cc = {"EQU": "seq", "NEQ": "sne", "GTH": "shi", "LTH": "scs"}[mnem]
        e(f"\t{cc} %d2")
        e("\tneg.b %d2")
        h.pushb("%d2")
    elif mnem == "JMP":
        h.pop("%d0"); jump_rel_or_abs(h)
    elif mnem == "JCN":
        h.pop("%d0"); h.pop("%d1", 1)
        l = newlabel()
        e("\ttst.b %d1")
        e(f"\tbeq {l}")
        jump_rel_or_abs(h)
        e(f"{l}:")
    elif mnem == "JSR":
        h.pop("%d0")
        pc16("%d1")
        h.push("%d1", 2, h.tb, h.ti)
        jump_rel_or_abs(h)
    elif mnem == "STH":
        h.pop("%d0"); h.push("%d0", sz, h.tb, h.ti)
    elif mnem == "LDZ":
        h.pop("%d0", 1)
        e("\tmove.b (%a0,%d0.w),%d1")
        h.pushb("%d1")
        if d:
            e("\taddq.b #1,%d0")
            e("\tmove.b (%a0,%d0.w),%d1")
            h.pushb("%d1")
    elif mnem == "STZ":
        h.pop("%d0", 1); h.pop("%d1")
        if d:
            e("\tmove.w %d1,%d2"); e("\tlsr.w #8,%d2")
            e("\tmove.b %d2,(%a0,%d0.w)")
            e("\taddq.b #1,%d0")
        e("\tmove.b %d1,(%a0,%d0.w)")
    elif mnem == "LDR":
        h.pop("%d0", 1)
        e("\text.w %d0")
        e("\tlea (%a5,%d0.w),%a6")
        e("\tmove.b (%a6)+,%d1")
        h.pushb("%d1")
        if d:
            e("\tmove.b (%a6),%d1")
            h.pushb("%d1")
    elif mnem == "STR":
        h.pop("%d0", 1); h.pop("%d1")
        e("\text.w %d0")
        e("\tlea (%a5,%d0.w),%a6")
        if d:
            e("\tmove.w %d1,%d2"); e("\tlsr.w #8,%d2")
            e("\tmove.b %d2,(%a6)+")
        e("\tmove.b %d1,(%a6)")
    elif mnem == "LDA":
        h.pop("%d0", 2)
        e("\tmove.b (%a0,%d0.l),%d1")
        h.pushb("%d1")
        if d:
            e("\taddq.w #1,%d0")
            e("\tmove.b (%a0,%d0.l),%d1")
            h.pushb("%d1")
    elif mnem == "STA":
        h.pop("%d0", 2); h.pop("%d1")
        if d:
            e("\tmove.w %d1,%d2"); e("\tlsr.w #8,%d2")
            e("\tmove.b %d2,(%a0,%d0.l)")
            e("\taddq.w #1,%d0")
        e("\tmove.b %d1,(%a0,%d0.l)")
    elif mnem == "DEI":
        h.pop("%d2", 1)
        spill()
        e("\tmove.l %d2,-(%sp)")
        e("\tmove.l _on_dei,%a4")
        e("\tjsr (%a4)")
        e("\taddq.l #4,%sp")
        e("\tand.l #255,%d0")
        e("\tmove.l %d0,%d7")
        if d:
            e("\tmove.l %d2,%d1")
            e("\taddq.b #1,%d1")
            e("\tand.l #255,%d1")
            e("\tlea _dev,%a4")
            e("\tmove.b (%a4,%d1.l),%d6")
        reload()
        h.pushb("%d7")
        if d:
            h.pushb("%d6")
    elif mnem == "DEO":
        h.pop("%d2", 1); h.pop("%d1")
        e("\tlea _dev,%a4")
        if d:
            e("\tmove.w %d1,%d0"); e("\tlsr.w #8,%d0")
            e("\tmove.b %d0,(%a4,%d2.l)")
            e("\taddq.b #1,%d2")
            e("\tand.l #255,%d2")
        e("\tmove.b %d1,(%a4,%d2.l)")
        spill()
        e("\tmove.l %d2,-(%sp)")
        e("\tmove.l _on_deo,%a4")
        e("\tjsr (%a4)")
        e("\taddq.l #4,%sp")
        reload()
    elif mnem in ("ADD", "SUB", "AND", "ORA", "EOR", "MUL"):
        h.pop("%d0"); h.pop("%d1")
        ins = {"ADD": "add.w", "SUB": "sub.w", "AND": "and.w", "ORA": "or.w", "EOR": "eor.w", "MUL": "mulu.w"}[mnem]
        e(f"\t{ins} %d0,%d1")
        h.push("%d1")
    elif mnem == "DIV":
        h.pop("%d0"); h.pop("%d1")
        l = newlabel()
        e("\ttst.w %d0")
        e(f"\tbne {l}")
        e("\tmoveq #0,%d1")
        l2 = newlabel()
        e(f"\tbra {l2}")
        e(f"{l}:")
        e("\tdivu.w %d0,%d1")
        e(f"{l2}:")
        h.push("%d1")
    elif mnem == "SFT":
        h.pop("%d0", 1); h.pop("%d1")
        e("\tmove.w %d0,%d2")
        e("\tand.w #15,%d2")
        e("\tlsr.w %d2,%d1")
        e("\tlsr.w #4,%d0")
        e("\tlsl.w %d0,%d1")
        h.push("%d1")
    else:
        raise SystemExit("op ?" + mnem)
    next_()

MN = ["", "INC", "POP", "NIP", "SWP", "ROT", "DUP", "OVR", "EQU", "NEQ", "GTH", "LTH", "JMP", "JCN", "JSR", "STH",
      "LDZ", "STZ", "LDR", "STR", "LDA", "STA", "DEI", "DEO", "ADD", "SUB", "MUL", "DIV", "AND", "ORA", "EOR", "SFT"]

def main():
    e("/* GENERE par tools/gen68k.py : ne pas modifier a la main */")
    e("\t.text")
    e("\t.even")
    e("\t.globl _uxn_eval")
    e("_uxn_eval:")
    e("\tmovem.l %d2-%d7/%a2-%a6,-(%sp)")
    e("\tmove.l 48(%sp),%d0")
    e("\tand.l #0xffff,%d0")
    e("\tlea _ram,%a0")
    e("\tlea (%a0,%d0.l),%a5")
    e("\tlea _stk,%a1")
    e("\tlea 256(%a1),%a2")
    e("\tlea uxn_table(%pc),%a3")
    e("\tmoveq #0,%d4")
    e("\tmove.b _sp,%d4")
    e("\tsubq.b #1,%d4")
    e("\tmoveq #0,%d5")
    e("\tmove.b _sp+1,%d5")
    e("\tsubq.b #1,%d5")
    next_()
    e("")
    # BRK
    e("H_00:")
    spill()
    e("\tmovem.l (%sp)+,%d2-%d7/%a2-%a6")
    e("\tmoveq #1,%d0")
    e("\trts")
    # lecture d'un decalage 16 bits : d0 = word
    def rd16():
        e("\tmoveq #0,%d0")
        e("\tmove.b (%a5)+,%d0")
        e("\tlsl.w #8,%d0")
        e("\tmove.b (%a5)+,%d0")
    def rel16():
        # pc = (pc + d0) mod 65536 : le decalage 16 bits boucle, il n'est pas signe sur 16 bits
        pc16("%d1")
        e("\tadd.w %d0,%d1")
        e("\tand.l #0xffff,%d1")
        e("\tlea (%a0,%d1.l),%a5")
    e("H_20:")  # JCI
    rd16()
    l = newlabel()
    e("\tmoveq #0,%d1")
    e("\tmove.b (%a1,%d4.w),%d1")
    e("\tsubq.b #1,%d4")
    e("\ttst.b %d1")
    e(f"\tbeq {l}")
    rel16()
    e(f"{l}:")
    next_()
    e("H_40:")  # JMI
    rd16()
    rel16()
    next_()
    e("H_60:")  # JSI
    rd16()
    pc16("%d1")
    e("\tmove.w %d1,%d2"); e("\tlsr.w #8,%d2")
    e("\taddq.b #1,%d5"); e("\tmove.b %d2,(%a2,%d5.w)")
    e("\taddq.b #1,%d5"); e("\tmove.b %d1,(%a2,%d5.w)")
    e("\tadd.w %d0,%d1")
    e("\tand.l #0xffff,%d1")
    e("\tlea (%a0,%d1.l),%a5")
    next_()
    # LIT, LI2, LIr, L2r
    for opc, short, ret in ((0x80, 0, 0), (0xa0, 1, 0), (0xc0, 0, 1), (0xe0, 1, 1)):
        e(f"H_{opc:02x}:")
        sb, si = SB[ret], SI[ret]
        for _ in range(2 if short else 1):
            e(f"\taddq.b #1,{si}")
            e(f"\tmove.b (%a5)+,({sb},{si}.w)")
        next_()
    handlers = {}
    for base in range(1, 32):
        for mode in range(8):
            short, ret, keep = mode & 1, (mode >> 1) & 1, (mode >> 2) & 1
            opc = base | (0x20 if short else 0) | (0x40 if ret else 0) | (0x80 if keep else 0)
            e(f"H_{opc:02x}:")
            gen_op(base, MN[base], H(f"H_{opc:02x}", short, keep, ret))
    e("")
    e("\t.even")
    e("uxn_table:")
    for i in range(256):
        e(f"\t.long H_{i:02x}")
    sys.stdout.write("\n".join(out) + "\n")

main()
