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
