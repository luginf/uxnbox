/* Rendu des sprites varvara dans une memoire video en plans de bits.
   Deux couches (fond et premier plan) au format de l'ecran, recomposees octet par octet :
   le premier plan est transparent pour la couleur 0. Le rendu est le meme pour toutes les
   machines, seule la disposition des plans change (struct vid_layout) :
   - Atari ST, plans entrelaces (vid_layout_st) : 4 = basse resolution (320x200, seuls les
     plans 0 et 1 servent), 2 = moyenne resolution (640x200), 1 = haute resolution
     (640x400, toute couleur non nulle est noire)
   - plans separes, le plan 1 apres le plan 0 (vid_layout_planar) : Amiga */
#ifndef VID_H
#define VID_H

#include "uxn.h"

/* Taille de la memoire video et nombre de lignes maximum : a ajuster a la machine (-D) */
#ifndef VID_BYTES
#define VID_BYTES 32000
#endif
#ifndef VID_MAXROWS
#define VID_MAXROWS 400
#endif

struct vid_layout {
	int planes;   /* plans utilises : 1 (monochrome) ou 2 (4 couleurs) */
	int maxw, maxh;
	int line_b;   /* octets par ligne dans un plan */
	int step_sh;  /* log2 des octets entre deux groupes de 16 pixels d'un plan */
	int p1;       /* decalage en octets du mot du plan 1 par rapport au plan 0 */
};

void vid_layout_st(struct vid_layout *l, int nplanes);
void vid_layout_planar(struct vid_layout *l, int w, int h, int nplanes);

extern int vid_w, vid_h;       /* taille logique, au plus celle de l'ecran */
extern int vid_maxw, vid_maxh;

void vid_init(u8 *scr, const struct vid_layout *l); /* scr : VID_BYTES octets */
/* Double tampon : le frontend dessine dans un tampon cache puis l'affiche. vid_set_screen change
   le tampon ou le noyau ecrit ; vid_ymin et vid_ymax donnent les lignes touchees depuis le dernier
   vid_dirty_clear (vid_ymax < 0 : rien dessine), pour ne recopier que celles-la. */
extern int vid_ymin, vid_ymax;
void vid_set_screen(u8 *scr);
void vid_dirty_clear(void);
void vid_resize(int w, int h);
void vid_clear(void);
void vid_fill(int xa, int xb, int ya, int yb, int layer, int idx);
void vid_tile(int x, int y, int addr, int ctrl);
int vid_layers(int x, int y); /* fond | premier plan << 2 (pour les tests) */
int vid_screen(int x, int y); /* couleur affichee (pour les tests) */

#endif
