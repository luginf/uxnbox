/* Remplissage de la couche de fond, 68000, disposition Atari ST (plans entrelaces, p1 = 2) :
   void vid_fill_pairs(u8 *G, u8 *F, u8 *S, long npairs, long stride, long full0w, long full1w,
                       long nrows, long linestride)
   G = couche de fond, F = premier plan, S = ecran, tous a l'octet de la premiere colonne paire de
   la premiere ligne ; chaque paire de colonnes (16 pixels) fait stride octets (mots plan 0 et
   plan 1 a la suite) ; nrows lignes de linestride octets. Les adresses doivent etre paires.
   Si le premier plan est vide sur la paire (cas courant), l'ecran recoit directement la couleur :
   une ecriture de 32 bits par couche. */
	.text
	.even
	.globl _vid_fill_pairs
_vid_fill_pairs:
	movem.l %d2-%d7/%a2-%a4,-(%sp)   /* 9 registres : arguments a 40(%sp) */
	move.l 40(%sp),%a0               /* G */
	move.l 44(%sp),%a1               /* F */
	move.l 48(%sp),%a2               /* S */
	move.l 52(%sp),%d7               /* npairs */
	move.l 56(%sp),%d5               /* stride */
	move.w 62(%sp),%d3               /* full0w */
	swap %d3
	move.w 66(%sp),%d3               /* d3 = full0w:full1w */
	move.l 68(%sp),%d0               /* nrows */
	move.l 72(%sp),%a4               /* linestride */
	subq.l #1,%d7
	bmi 9f
	move.l %d0,-(%sp)                /* 4(%sp) = lignes restantes */
	move.l %d7,-(%sp)                /* (%sp) = npairs - 1 */
	suba.l %a3,%a3                   /* a3 = decalage du debut de ligne */
0:	move.l (%sp),%d7
	move.l %a3,%d1
1:
	move.l %d3,(%a0,%d1.l)           /* fond */
	move.l (%a1,%d1.l),%d0           /* premier plan */
	bne 2f
	move.l %d3,(%a2,%d1.l)           /* rien devant : ecran = fond */
	add.l %d5,%d1
	dbra %d7,1b
	bra 3f
2:	/* premier plan non vide : ecran = f | (couleur & ~(f0|f1)) pour chaque plan */
	move.l %d0,%d4
	swap %d4
	or.w %d0,%d4
	not.w %d4                        /* m */
	move.l %d3,%d6
	swap %d6
	and.w %d4,%d6
	move.l %d0,%d2
	swap %d2
	or.w %d2,%d6                     /* plan 0 */
	move.w %d3,%d2
	and.w %d4,%d2
	or.w %d0,%d2                     /* plan 1 */
	move.w %d6,(%a2,%d1.l)
	move.w %d2,2(%a2,%d1.l)
	add.l %d5,%d1
	dbra %d7,1b
3:	adda.l %a4,%a3
	subq.l #1,4(%sp)
	bne 0b
	addq.l #8,%sp
9:
	movem.l (%sp)+,%d2-%d7/%a2-%a4
	rts

/* Tuile 8x8 en 1 bit par pixel, couche de fond, colonne alignee, couleur 0 opaque, sans retournement
   horizontal, entierement visible, disposition ST (p1 = 2) :
   void vid_tile_rows(u8 *G, u8 *F, u8 *S, const u8 *src, long dir, long stride,
                      long a0, long b0, long a1, long b1)
   G, F, S : octet de la premiere ligne dans le fond, le premier plan et l'ecran ;
   src : premiere ligne de la tuile (dir = +1 ou -1 si retournee verticalement) ;
   stride : octets par ligne de l'ecran ;
   pour chaque plan, bits = (ch1 & a) ^ b : (a, b) = (0, 0) couleur 0 ou (0, ff) couleur 1 pour les deux
   couleurs du bit, (ff, 0) le bit tel quel, (ff, ff) le bit inverse.
   Ecran = f | (bits & ~(f des deux plans)), et on a f0 | (b0 & ~(f0|f1)) = f0 | (b0 & ~f1). */
	.globl _vid_tile_rows
_vid_tile_rows:
	movem.l %d2-%d7/%a2-%a5,-(%sp)   /* 10 registres : arguments a 44(%sp) */
	move.l 44(%sp),%a0               /* G */
	move.l 48(%sp),%a1               /* F */
	move.l 52(%sp),%a2               /* S */
	move.l 56(%sp),%a3               /* src */
	move.l 60(%sp),%a4               /* dir */
	move.l 64(%sp),%a5               /* stride */
	move.b 71(%sp),%d2               /* a du plan 0 */
	move.b 75(%sp),%d3               /* b du plan 0 */
	move.b 79(%sp),%d4               /* a du plan 1 */
	move.b 83(%sp),%d6               /* b du plan 1 */
	moveq #0,%d5                     /* decalage de la ligne */
	.rept 8
	move.b (%a3),%d0                 /* ch1 */
	adda.l %a4,%a3
	move.b %d0,%d1
	and.b %d2,%d0
	eor.b %d3,%d0                    /* plan 0 */
	and.b %d4,%d1
	eor.b %d6,%d1                    /* plan 1 */
	move.b %d0,(%a0,%d5.l)
	move.b %d1,2(%a0,%d5.l)
	move.b (%a1,%d5.l),%d0           /* f0 */
	move.b 2(%a1,%d5.l),%d1          /* f1 */
	move.b %d1,%d7
	not.b %d7
	and.b (%a0,%d5.l),%d7
	or.b %d0,%d7
	move.b %d7,(%a2,%d5.l)           /* ecran plan 0 */
	not.b %d0
	and.b 2(%a0,%d5.l),%d0
	or.b %d1,%d0
	move.b %d0,2(%a2,%d5.l)          /* ecran plan 1 */
	add.l %a5,%d5
	.endr
	movem.l (%sp)+,%d2-%d7/%a2-%a5
	rts

/* Tuile 8x8 generale, disposition ST (p1 = 2), entierement visible : 1 ou 2 bits par pixel, fond ou
   premier plan, toutes fusions, retournements, colonne alignee ou non.
   void vid_tile_gen(const struct tile_args *a)   (voir vid.c)
   Chaque bit de chaque plan est une fonction des deux bits du pixel (c0 = ch1, c1 = ch2) :
   sortie = K ^ (A & c0) ^ (B & c1) ^ (C & c0 & c1), coefficients 0 ou 0xff dans coef[plan * 4].
   Une ecriture d'octet : couche cible = (cible & ~masque) | bits, puis l'ecran est recompose :
   plan 0 = f0 | (g0 & ~f1), plan 1 = f1 | (g1 & ~f0) (equivalent a f | (g & ~(f0|f1))). */
	.set L_STRIDE, 0
	.set L_DELTA, 4
	.set L_DIR, 8
	.set L_SHIFT, 12
	.set L_FLAGS, 19      /* octet : bit 0 = 2 bits/pixel, bit 1 = retournement horizontal, bit 2 = opaque */
	.set L_REV, 20
	.set L_COUNT, 24

	.macro PUTBYTE
	not.b %d0
	move.b (%a0,%d5.l),%d7
	and.b %d0,%d7
	or.b %d1,%d7
	move.b %d7,(%a0,%d5.l)
	move.b 2(%a0,%d5.l),%d7
	and.b %d0,%d7
	or.b %d4,%d7
	move.b %d7,2(%a0,%d5.l)
	move.b 2(%a1,%d5.l),%d7
	not.b %d7
	and.b (%a2,%d5.l),%d7
	or.b (%a1,%d5.l),%d7
	move.b %d7,(%a3,%d5.l)
	move.b (%a1,%d5.l),%d7
	not.b %d7
	and.b 2(%a2,%d5.l),%d7
	or.b 2(%a1,%d5.l),%d7
	move.b %d7,2(%a3,%d5.l)
	.endm

	.globl _vid_tile_gen
_vid_tile_gen:
	movem.l %d2-%d7/%a2-%a6,-(%sp)   /* 11 registres : argument a 48(%sp) */
	move.l 48(%sp),%a6
	move.l (%a6)+,%a0                /* cible (couche ecrite) */
	move.l (%a6)+,%a1                /* premier plan */
	move.l (%a6)+,%a2                /* fond */
	move.l (%a6)+,%a3                /* ecran */
	move.l (%a6)+,%a4                /* source */
	move.l (%a6)+,%d0                /* dir */
	move.l (%a6)+,%d1                /* stride */
	move.l (%a6)+,%d2                /* delta de l'octet suivant */
	move.l (%a6)+,%a5                /* coefficients */
	move.l (%a6)+,%d3                /* table de retournement */
	move.l (%a6)+,%d4                /* drapeaux */
	move.l (%a6)+,%d6                /* decalage */
	moveq #8,%d7
	move.l %d7,-(%sp)                /* L_COUNT */
	move.l %d3,-(%sp)                /* L_REV */
	move.l %d4,-(%sp)                /* L_FLAGS */
	move.l %d6,-(%sp)                /* L_SHIFT */
	move.l %d0,-(%sp)                /* L_DIR */
	move.l %d2,-(%sp)                /* L_DELTA */
	move.l %d1,-(%sp)                /* L_STRIDE */
	moveq #0,%d5                     /* decalage de la ligne */
.Lrow:
	moveq #0,%d0
	move.b (%a4),%d0                 /* ch1 */
	moveq #0,%d1
	btst #0,L_FLAGS(%sp)
	beq .Lno2
	move.b 8(%a4),%d1                /* ch2 */
.Lno2:
	adda.l L_DIR(%sp),%a4
	btst #1,L_FLAGS(%sp)
	beq .Lnoflip
	move.l L_REV(%sp),%a6
	move.b (%a6,%d0.w),%d0
	move.b (%a6,%d1.w),%d1
.Lnoflip:
	move.b %d0,%d2
	or.b %d1,%d2                     /* m = ch1 | ch2 */
	btst #2,L_FLAGS(%sp)
	beq .Lnoopq
	moveq #-1,%d2                    /* couleur 0 opaque : tout le tuile */
.Lnoopq:
	btst #0,L_FLAGS(%sp)
	bne .L2bpp
	move.b 1(%a5),%d3                /* 1 bit par pixel (ch2 = 0) : K ^ (A & ch1) */
	and.b %d0,%d3
	move.b (%a5),%d6
	eor.b %d6,%d3
	and.b %d2,%d3                    /* d3 = b0 & m */
	move.b 5(%a5),%d6
	and.b %d0,%d6
	move.b 4(%a5),%d7
	eor.b %d7,%d6
	and.b %d2,%d6                    /* d6 = b1 & m */
	bra .Lplanes
.L2bpp:
	move.b %d0,%d4
	and.b %d1,%d4                    /* ch1 & ch2 */
	move.b 1(%a5),%d3                /* plan 0 */
	and.b %d0,%d3
	move.b 2(%a5),%d6
	and.b %d1,%d6
	eor.b %d6,%d3
	move.b 3(%a5),%d6
	and.b %d4,%d6
	eor.b %d6,%d3
	move.b (%a5),%d6
	eor.b %d6,%d3
	and.b %d2,%d3                    /* d3 = b0 & m */
	move.b 5(%a5),%d6                /* plan 1 */
	and.b %d0,%d6
	move.b 6(%a5),%d7
	and.b %d1,%d7
	eor.b %d7,%d6
	move.b 7(%a5),%d7
	and.b %d4,%d7
	eor.b %d7,%d6
	move.b 4(%a5),%d7
	eor.b %d7,%d6
	and.b %d2,%d6                    /* d6 = b1 & m */
.Lplanes:
	move.l L_SHIFT(%sp),%d7
	bne .Lshifted
	move.b %d2,%d0
	move.b %d3,%d1
	move.b %d6,%d4
	PUTBYTE
	bra .Lnext
.Lshifted:
	move.b %d2,%d0
	lsr.b %d7,%d0                    /* masque de l'octet de gauche */
	move.b %d3,%d1
	lsr.b %d7,%d1
	and.b %d0,%d1
	move.b %d6,%d4
	lsr.b %d7,%d4
	and.b %d0,%d4
	PUTBYTE
	moveq #8,%d7
	sub.l L_SHIFT(%sp),%d7
	move.b %d2,%d0
	lsl.b %d7,%d0                    /* octet de droite */
	beq .Lnext
	move.b %d3,%d1
	lsl.b %d7,%d1
	and.b %d0,%d1
	move.b %d6,%d4
	lsl.b %d7,%d4
	and.b %d0,%d4
	add.l L_DELTA(%sp),%d5
	PUTBYTE
	sub.l L_DELTA(%sp),%d5
.Lnext:
	add.l L_STRIDE(%sp),%d5
	subq.l #1,L_COUNT(%sp)
	bne .Lrow
	lea 28(%sp),%sp
	movem.l (%sp)+,%d2-%d7/%a2-%a6
	rts
