#include <string.h>
#include "vid.h"

int vid_w, vid_h, vid_maxw, vid_maxh;
int vid_ymin = 0x7fff, vid_ymax = -1;


/* blend[mode][couche][couleur] : voir screen_deo_sprite de la reference */
static const u8 blend_lut[16][2][4] = {
	{{0, 0, 1, 2}, {0, 0, 4, 8}},
	{{0, 1, 2, 3}, {0, 4, 8, 12}},
	{{0, 2, 3, 1}, {0, 8, 12, 4}},
	{{0, 3, 1, 2}, {0, 12, 4, 8}},
	{{1, 0, 1, 2}, {4, 0, 4, 8}},
	{{1, 1, 2, 3}, {4, 4, 8, 12}},
	{{1, 2, 3, 1}, {4, 8, 12, 4}},
	{{1, 3, 1, 2}, {4, 12, 4, 8}},
	{{2, 0, 1, 2}, {8, 0, 4, 8}},
	{{2, 1, 2, 3}, {8, 4, 8, 12}},
	{{2, 2, 3, 1}, {8, 8, 12, 4}},
	{{2, 3, 1, 2}, {8, 12, 4, 8}},
	{{3, 0, 1, 2}, {12, 0, 4, 8}},
	{{3, 1, 2, 3}, {12, 4, 8, 12}},
	{{3, 2, 3, 1}, {12, 8, 12, 4}},
	{{3, 3, 1, 2}, {12, 12, 4, 8}}};

static u8 *scr;
void
vid_set_screen(u8 *s)
{
	scr = s;
}

void
vid_dirty_clear(void)
{
	vid_ymin = 0x7fff;
	vid_ymax = -1;
}
static u8 lay[2][VID_BYTES] __attribute__((aligned(2))); /* 0 = fond, 1 = premier plan */
static int col_off[160]; /* offset d'un octet de 8 pixels dans une ligne : evite les decalages variables */
static int planes, line_b, step_sh, p1; /* step_sh : log2 des octets par groupe de 16 pixels ; p1 : decalage du plan 1 */
static u8 rev[256];
#ifdef VID_ASM
static u8 tile_coef[2][16][8]; /* [couche][fusion] : K A B C du plan 0 puis du plan 1 (voir vid68k.S) */
static u8 tile_ab[16][4]; /* par fusion, couche de fond, 1 bit : a0, b0, a1, b1 de vid_tile_rows */
#endif
static long row_off[VID_MAXROWS]; /* offset de chaque ligne */
static const u8 mod5[16] = {0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 1, 0}; /* blend % 5 != 0 */

void
vid_clear(void)
{
	memset(lay, 0, sizeof lay);
	memset(scr, 0, VID_BYTES);
}

/* Disposition entrelacee de l'Atari ST : nplanes = 4 (basse resolution, seuls les plans 0 et 1
   servent), 2 (moyenne resolution) ou 1 (haute resolution, monochrome) */
void
vid_layout_st(struct vid_layout *l, int nplanes)
{
	l->planes = nplanes == 1 ? 1 : 2;
	l->maxw = nplanes == 4 ? 320 : 640;
	l->maxh = nplanes == 1 ? 400 : 200;
	l->line_b = nplanes == 1 ? 80 : 160;
	l->step_sh = nplanes == 4 ? 3 : nplanes;
	l->p1 = 2;
}

/* Disposition en plans separes (Amiga) : le plan 1 suit le plan 0 en memoire,
   chaque plan fait (w / 8) * h octets. nplanes = 1 ou 2. */
void
vid_layout_planar(struct vid_layout *l, int w, int h, int nplanes)
{
	l->planes = nplanes == 1 ? 1 : 2;
	l->maxw = w;
	l->maxh = h;
	l->line_b = w >> 3;
	l->step_sh = 1;
	l->p1 = (w >> 3) * h;
}

void
vid_init(u8 *s, const struct vid_layout *l)
{
	int i, j, v;
	scr = s;
	planes = l->planes;
	vid_maxw = l->maxw;
	vid_maxh = l->maxh;
	vid_w = vid_maxw;
	vid_h = vid_maxh;
	line_b = l->line_b;
	step_sh = l->step_sh;
	p1 = l->p1;
	for(i = 0; i < VID_MAXROWS; i++)
		row_off[i] = (long)i * line_b;
	for(i = 0; i < 160; i++)
		col_off[i] = ((i >> 1) << step_sh) + (i & 1);
	for(i = 0; i < 256; i++) {
		for(v = 0, j = 0; j < 8; j++)
			if(i & (1 << j)) v |= 128 >> j;
		rev[i] = v;
	}
#ifdef VID_ASM
	for(i = 0; i < 16; i++) {
		int p00 = blend_lut[i][0][0], p01 = blend_lut[i][0][1];
		int a00 = (planes >= 2 ? p00 & 1 : p00) ? 0xff : 0, a01 = (planes >= 2 ? p01 & 1 : p01) ? 0xff : 0;
		int a10 = planes >= 2 && (p00 & 2) ? 0xff : 0, a11 = planes >= 2 && (p01 & 2) ? 0xff : 0;
		tile_ab[i][0] = a00 ^ a01;
		tile_ab[i][1] = a00;
		tile_ab[i][2] = a10 ^ a11;
		tile_ab[i][3] = a10;
		for(j = 0; j < 2; j++) {
			int pa[2][4], c;
			for(c = 0; c < 4; c++) {
				int v = blend_lut[i][j][c], idx = j ? v >> 2 : v;
				pa[0][c] = (planes >= 2 ? idx & 1 : idx) ? 0xff : 0;
				pa[1][c] = planes >= 2 && (idx & 2) ? 0xff : 0;
			}
			for(c = 0; c < 2; c++) {
				tile_coef[j][i][c * 4] = pa[c][0];
				tile_coef[j][i][c * 4 + 1] = pa[c][0] ^ pa[c][1];
				tile_coef[j][i][c * 4 + 2] = pa[c][0] ^ pa[c][2];
				tile_coef[j][i][c * 4 + 3] = pa[c][0] ^ pa[c][1] ^ pa[c][2] ^ pa[c][3];
			}
		}
	}
#endif
	vid_clear();
	vid_dirty_clear();
}

/* Change la taille logique : efface tout, comme la reference */
void
vid_resize(int w, int h)
{
	if(w > vid_maxw) w = vid_maxw;
	if(h > vid_maxh) h = vid_maxh;
	if(w != vid_w || h != vid_h) {
		vid_w = w;
		vid_h = h;
		vid_clear();
		vid_ymin = 0;
		vid_ymax = vid_maxh - 1;
	}
}

/* Pose les bits mask de l'octet de colonne col, ligne row, dans la couche,
   avec les valeurs b0 et b1 des deux plans, puis recompose l'ecran. */
static void
put_bits(int layer, int row, int col, int mask, int b0, int b1)
{
	int o, m, f0, f1, g0, g1, keep;
	if(row < 0 || row >= vid_h || col < 0 || (col << 3) >= vid_w) return;
	if(((col + 1) << 3) > vid_w)
		mask &= (0xff << (((col + 1) << 3) - vid_w)) & 0xff;
	if(!mask) return;
	b0 &= mask;
	b1 &= mask;
	o = row_off[row] + ((col >> 1) << step_sh) + (col & 1);
	keep = mask ^ 0xff;
	lay[layer][o] = (lay[layer][o] & keep) | b0;
	f0 = lay[1][o];
	g0 = lay[0][o];
	if(planes >= 2) {
		lay[layer][o + p1] = (lay[layer][o + p1] & keep) | b1;
		f1 = lay[1][o + p1];
		g1 = lay[0][o + p1];
		m = (f0 | f1) ^ 0xff;
		scr[o] = f0 | (g0 & m);
		scr[o + p1] = f1 | (g1 & m);
	} else
		scr[o] = f0 | g0;
}

/* Ecrit un octet entier de la couche (valeurs b0 et b1 des deux plans), sans masque */
/* Remplit les colonnes [xa, xb) et les lignes [ya, yb) d'une couche avec la couleur idx.
   Les octets entierement couverts passent par put_full : un fond d'ecran est le cas courant. */
/* Octets entiers d'une ligne [cf0, cf1) : sans test de bord, les couches et l'ecran en pointeurs.
   Sur un 68000 chaque operation sur un int de 32 bits coute cher : ce chemin est la boucle chaude. */
#ifdef VID_ASM
struct tile_args { /* lu par vid_tile_gen : l'ordre est celui de vid68k.S */
	u8 *target, *F, *G, *S;
	const u8 *src;
	long dir, stride, delta;
	const u8 *coef, *rev;
	long flags, shift;
};
void vid_tile_gen(const struct tile_args *a);
void vid_tile_rows(u8 *G, u8 *F, u8 *S, const u8 *src, long dir, long stride, long a0, long b0, long a1, long b1);
void vid_fill_pairs(u8 *G, u8 *F, u8 *S, long npairs, long stride, long full0w, long full1w, long nrows, long linestride);
#endif

static void
fill_cols_c(int row, int cf0, int cf1, int layer, int full0, int full1)
{
	long base = row_off[row];
	u8 *F = lay[1] + base, *G = lay[0] + base, *S = scr + base;
	const int *co = col_off + cf0, *ce = col_off + cf1;
	int o, f0, f1, m;
	if(planes < 2) {
		u8 *L = layer ? F : G;
		for(; co < ce; co++) {
			o = *co;
			L[o] = full0;
			S[o] = F[o] | G[o];
		}
	} else if(layer) {
		m = ~(full0 | full1);
		for(; co < ce; co++) {
			o = *co;
			F[o] = full0;
			F[o + p1] = full1;
			S[o] = full0 | (G[o] & m);
			S[o + p1] = full1 | (G[o + p1] & m);
		}
	} else {
		for(; co < ce; co++) {
			o = *co;
			G[o] = full0;
			G[o + p1] = full1;
			f0 = F[o];
			f1 = F[o + p1];
			m = ~(f0 | f1);
			S[o] = f0 | (full0 & m);
			S[o + p1] = f1 | (full1 & m);
		}
	}
}

#ifdef VID_ASM
/* ST (plans entrelaces, p1 = 2), couche de fond : paires de colonnes alignees par l'assembleur */
static void
fill_cols(int row, int cf0, int cf1, int layer, int full0, int full1)
{
	if(planes >= 2 && p1 == 2 && !layer) {
		long base = row_off[row];
		if(cf0 & 1) { /* colonne impaire de tete */
			fill_cols_c(row, cf0, cf0 + 1, layer, full0, full1);
			cf0++;
		}
		if(cf1 - cf0 >= 2) {
			int np = (cf1 - cf0) >> 1, o = col_off[cf0];
			vid_fill_pairs(lay[0] + base + o, lay[1] + base + o, scr + base + o, np, 1 << step_sh,
				(full0 * 0x101) & 0xffff, (full1 * 0x101) & 0xffff, 1, 0);
			cf0 += np << 1;
		}
		if(cf0 < cf1) fill_cols_c(row, cf0, cf1, layer, full0, full1);
	} else
		fill_cols_c(row, cf0, cf1, layer, full0, full1);
}
#else
#define fill_cols fill_cols_c
#endif

static void
fill_edge(int row, int col, int xa, int xb, int layer, int full0, int full1)
{
	int lo = col << 3, a, b, mask;
	a = xa > lo ? xa - lo : 0;
	b = xb - lo < 8 ? xb - lo : 8;
	mask = (0xff >> a) & (0xff << (8 - b)) & 0xff;
	put_bits(layer, row, col, mask, full0 & mask, full1 & mask);
}

void
vid_fill(int xa, int xb, int ya, int yb, int layer, int idx)
{
	int row, c0, c1, cf0, cf1, full0, full1;
	if(xa < 0) xa = 0;
	if(ya < 0) ya = 0;
	if(xb > vid_w) xb = vid_w;
	if(yb > vid_h) yb = vid_h;
	if(xa >= xb || ya >= yb) return;
	if(ya < vid_ymin) vid_ymin = ya;
	if(yb - 1 > vid_ymax) vid_ymax = yb - 1;
	full0 = planes >= 2 ? (idx & 1 ? 0xff : 0) : (idx ? 0xff : 0);
	full1 = planes >= 2 && (idx & 2) ? 0xff : 0;
	c0 = xa >> 3;
	c1 = (xb - 1) >> 3;
	cf0 = (xa + 7) >> 3; /* colonnes entieres : [cf0, cf1) */
	cf1 = xb >> 3;
#ifdef VID_ASM
	/* rectangle aligne sur 16 pixels (ST, fond) : toutes les lignes en un seul appel */
	if(planes >= 2 && p1 == 2 && !layer && !(xa & 15) && !(xb & 15)) {
		long o = row_off[ya] + col_off[xa >> 3];
		vid_fill_pairs(lay[0] + o, lay[1] + o, scr + o, (xb - xa) >> 4, 1 << step_sh,
			(full0 * 0x101) & 0xffff, (full1 * 0x101) & 0xffff, yb - ya, line_b);
		return;
	}
#endif
	for(row = ya; row < yb; row++) {
		if(c0 < cf0) fill_edge(row, c0, xa, xb, layer, full0, full1);
		if(cf1 > cf0) fill_cols(row, cf0, cf1, layer, full0, full1);
		if(c1 >= cf1 && !(c1 == c0 && c0 < cf0)) fill_edge(row, c1, xa, xb, layer, full0, full1);
	}
}

/* Comme put_bits, pour un octet entierement dans l'ecran ; o : offset complet, bits deja masques */
static void
put_fast(int layer, long o, int mask, int b0, int b1)
{
	u8 *F = lay[1], *G = lay[0];
	int keep = mask ^ 0xff, f0, f1, m;
	if(planes < 2) {
		if(layer) F[o] = (F[o] & keep) | b0;
		else G[o] = (G[o] & keep) | b0;
		scr[o] = F[o] | G[o];
		return;
	}
	if(layer) {
		F[o] = f0 = (F[o] & keep) | b0;
		F[o + p1] = f1 = (F[o + p1] & keep) | b1;
	} else {
		G[o] = (G[o] & keep) | b0;
		G[o + p1] = (G[o + p1] & keep) | b1;
		f0 = F[o];
		f1 = F[o + p1];
	}
	m = ~(f0 | f1);
	scr[o] = f0 | (G[o] & m);
	scr[o + p1] = f1 | (G[o + p1] & m);
}

void
vid_tile(int x, int y, int addr, int ctrl)
{
	int j, c, v, idx, col0, s, src, ch1, ch2, m, b0, b1, mk0, mk1, mk2, mk3;
	int p00 = 0, p01 = 0, p02 = 0, p03 = 0, p10 = 0, p11 = 0, p12 = 0, p13 = 0; /* par couleur : bit du plan 0 et du plan 1 (0 ou 0xff) */
	int layer = (ctrl >> 6) & 1, blend = ctrl & 0xf;
	int flipx = ctrl & 0x10, flipy = ctrl & 0x20, twobpp = ctrl & 0x80;
	int opaque = mod5[blend];
	int fast;
	if(x < -8 || y < -8 || x > vid_w || y > vid_h) return;
	if(y < vid_ymin) vid_ymin = y < 0 ? 0 : y;
	if(y + 7 > vid_ymax) vid_ymax = y + 7 < vid_h ? y + 7 : vid_h - 1;
	fast = x >= 0 && y >= 0 && x + 8 <= vid_w && y + 8 <= vid_h; /* entierement visible : pas de bords a tester */
	col0 = ((x + 8) >> 3) - 1;
	s = (x + 8) & 7;
#ifdef VID_ASM
	/* cas courant (sprite 1 bit, fond, aligne, ST) : les 8 lignes par l'assembleur, avant tout calcul */
	if(fast && !s && !layer && !twobpp && !flipx && opaque && planes >= 2 && p1 == 2 && addr >= 0 && addr <= 0xfff8) {
		long o = row_off[y] + col_off[col0];
		const u8 *ab = tile_ab[blend];
		vid_tile_rows(lay[0] + o, lay[1] + o, scr + o, ram + (flipy ? addr + 7 : addr), flipy ? -1 : 1, line_b,
			ab[0], ab[1], ab[2], ab[3]);
		return;
	}
#endif
#ifdef VID_ASM
	if(fast && planes >= 2 && p1 == 2 && addr >= 0 && addr <= 0xfff0) { /* tous les autres cas visibles en entier */
		long o = row_off[y] + col_off[col0];
		struct tile_args ta;
		ta.target = (layer ? lay[1] : lay[0]) + o;
		ta.F = lay[1] + o;
		ta.G = lay[0] + o;
		ta.S = scr + o;
		ta.src = ram + (flipy ? addr + 7 : addr);
		ta.dir = flipy ? -1 : 1;
		ta.stride = line_b;
		ta.delta = s ? col_off[col0 + 1] - col_off[col0] : 0;
		ta.coef = tile_coef[layer][blend];
		ta.rev = rev;
		ta.flags = (twobpp ? 1 : 0) | (flipx ? 2 : 0) | (opaque ? 4 : 0);
		ta.shift = s;
		vid_tile_gen(&ta);
		return;
	}
#endif
	for(c = 0; c < 4; c++) {
		v = blend_lut[blend][layer][c];
		idx = layer ? v >> 2 : v;
		{
			int a0 = (planes >= 2 ? idx & 1 : idx) ? 0xff : 0;
			int a1 = planes >= 2 && (idx & 2) ? 0xff : 0;
			/* variables separees plutot qu'un tableau : un 68000 indexe mal */
			if(c == 0) { p00 = a0; p10 = a1; }
			else if(c == 1) { p01 = a0; p11 = a1; }
			else if(c == 2) { p02 = a0; p12 = a1; }
			else { p03 = a0; p13 = a1; }
		}
	}
	for(j = 0; j < 8; j++) {
		src = flipy ? addr + 7 - j : addr + j;
		ch1 = ram[src & 0xffff];
		ch2 = twobpp ? ram[(src + 8) & 0xffff] : 0;
		if(flipx) {
			ch1 = rev[ch1];
			ch2 = rev[ch2];
		}
		m = ch1 | ch2;
		mk0 = m ^ 0xff;
		if(opaque) m = 0xff; /* couleur 0 opaque : tout le tuile est dessine */
		if(twobpp) {
			mk1 = ch1 & (ch2 ^ 0xff);
			mk2 = ch2 & (ch1 ^ 0xff);
			mk3 = ch1 & ch2;
			b0 = (mk0 & p00) | (mk1 & p01) | (mk2 & p02) | (mk3 & p03);
			b1 = (mk0 & p10) | (mk1 & p11) | (mk2 & p12) | (mk3 & p13);
		} else {
			b0 = (mk0 & p00) | (ch1 & p01);
			b1 = (mk0 & p10) | (ch1 & p11);
		}
		if(fast) {
			long ro = row_off[y + j];
			if(!s) {
				put_fast(layer, ro + col_off[col0], m, b0 & m, b1 & m);
			} else {
				int m2 = (m << (8 - s)) & 0xff;
				put_fast(layer, ro + col_off[col0], m >> s, (b0 >> s) & (m >> s), (b1 >> s) & (m >> s));
				if(m2) put_fast(layer, ro + col_off[col0 + 1], m2, (b0 << (8 - s)) & m2, (b1 << (8 - s)) & m2);
			}
			continue;
		}
		if(!s) {
			put_bits(layer, y + j, col0, m, b0, b1);
			continue;
		}
		put_bits(layer, y + j, col0, m >> s, b0 >> s, b1 >> s);
		put_bits(layer, y + j, col0 + 1, (m << (8 - s)) & 0xff,
			(b0 << (8 - s)) & 0xff, (b1 << (8 - s)) & 0xff);
	}
}

static int
plane_bit(const u8 *mem, int o, int bit)
{
	int v = (mem[o] >> bit) & 1;
	if(planes >= 2) v += 2 * ((mem[o + p1] >> bit) & 1);
	return v;
}

int
vid_layers(int x, int y)
{
	int o = y * line_b + (((x >> 3) >> 1) << step_sh) + ((x >> 3) & 1);
	int bit = 7 - (x & 7);
	return plane_bit(lay[0], o, bit) | (plane_bit(lay[1], o, bit) << 2);
}

int
vid_screen(int x, int y)
{
	int o = y * line_b + (((x >> 3) >> 1) << step_sh) + ((x >> 3) & 1);
	return plane_bit(scr, o, 7 - (x & 7));
}
