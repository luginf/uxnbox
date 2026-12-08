/* Banc d'essai du coeur uxn sur Atari ST (sans ecran ni GEM).
   Usage : BENCH.PRG rom reps [frames]
   - frames = 0 : evalue reps fois le vecteur $100 de la ROM (micro-bench de l'interpreteur)
   - frames > 0 : demarre la ROM, puis appelle frames fois screen_frame() avec un tampon video
                  en memoire (interpreteur + peripheriques + rendu, sans l'affichage)
   Affiche les ticks de l'horloge 200 Hz et une somme de controle de l'etat final, ajoutees a
   RESULT.TXT. Deux builds doivent donner la meme somme. */
#include <mint/osbind.h>
#include <stdio.h>
#include <stdlib.h>
#include "uxn.h"
#include "dev.h"
#include "vid.h"

static long hz200_now;

static long
read_hz200(void)
{
	hz200_now = *(volatile long *)0x4ba;
	return 0;
}

static long
now(void)
{
	Supexec(read_hz200);
	return hz200_now;
}

static char outbuf[4096];
static int outn;

static void
cap(u8 c)
{
	if(outn < (int)sizeof(outbuf) - 1) outbuf[outn++] = c;
}

static unsigned long
sum(const u8 *p, long n, unsigned long h)
{
	while(n--) h = h * 31 + *p++;
	return h;
}

/* Pseudo-ROM "@vid" : reps pleins ecrans 160x120 (remplissage couche fond) puis reps * 87 tuiles
   1 bit par pixel (alignees, decalees, retournees) et 2 bits par pixel */
static int
run_vid(const char *name, long reps)
{
	long t0, t1, t2, t3, i, k;
	unsigned long h;
	struct vid_layout lay;
	void *raw = (void *)Malloc(32256L);
	u8 *scr = (u8 *)(((long)raw + 255) & ~255L);
	FILE *f;
	uxn_reset(0);
	for(i = 0; i < 32; i++) ram[0x2000 + i] = (u8)(0x3c ^ (i * 37));
	vid_layout_st(&lay, name[4] == 'm' ? 2 : 4);
	vid_init(scr, &lay);
	vid_resize(160, 120);
	t0 = now();
	for(i = 0; i < reps; i++) vid_fill(0, 160, 0, 120, 0, 1 + (i & 1));
	t1 = now();
	for(i = 0; i < reps; i++)
		for(k = 0; k < 87; k++) vid_tile((int)((k * 13) % 150), (int)((k * 7) % 110), 0x2000, 0x01 + ((int)k & 3) * 0x10 * ((int)k & 1));
	t2 = now();
	for(i = 0; i < reps; i++)
		for(k = 0; k < 87; k++) vid_tile((int)((k * 11) % 150), (int)((k * 5) % 110), 0x2000, 0x81 | (((int)k & 1) << 6));
	t3 = now();
	/* couverture : toutes les fusions, retournement vertical, colonnes alignees, remplissages de bords variables */
	for(k = 0; k < 64; k++) vid_tile((int)((k % 18) * 8), (int)((k / 18) * 8 + 4), 0x2000 + (int)(k & 1), (int)(k & 15) | (((int)k & 16) << 1) | (((int)k >> 5) << 6));
	for(k = 0; k < 24; k++) vid_fill((int)(k * 3), (int)(k * 3 + 17 + k), (int)(k * 2), (int)(k * 2 + 9), (int)(k & 1), (int)(k & 3));
	for(k = 0; k < 64; k++) vid_tile((int)((k % 18) * 8), (int)((k / 18) * 8 + 40), 0x2000, (int)(k & 15) | (((int)k >> 4) << 4));
	/* toutes les combinaisons de ctrl (couche, fusion, retournements, 2 bits), positions alignees ou non */
	for(k = 0; k < 256; k++) vid_tile((int)((k * 5) % 150), (int)((k * 3) % 108), 0x2000 + (int)(k & 3), (int)k);
	for(k = 0; k < 256; k++) vid_tile((int)((k % 19) * 8), (int)((k * 7) % 108), 0x2004, (int)k);
	h = sum(scr, 32000L, 17);
	printf("%s reps=%ld fill=%ld tile1bpp=%ld tile2bpp=%ld sum=%08lx\n", name, reps, t1 - t0, t2 - t1, t3 - t2, h);
	f = fopen("RESULT.TXT", "a");
	if(f) {
		fprintf(f, "%s reps=%ld fill=%ld tile1bpp=%ld tile2bpp=%ld sum=%08lx\n", name, reps, t1 - t0, t2 - t1, t3 - t2, h);
		fclose(f);
	}
	return 0;
}

static int
run(const char *rom, long reps, long frames)
{
	if(rom[0] == '@') return run_vid(rom, reps);
	long t0, t1, i;
	unsigned long h;
	u8 *scr = NULL;
	FILE *f;
	outn = 0;
	uxn_reset(0);
	on_stdout = cap;
	on_stderr = cap;
	if(!dev_load(rom)) {
		puts("rom ?");
		return 1;
	}
	{
		struct vid_layout lay;
		void *raw = (void *)Malloc(32256L);
		vid_layout_st(&lay, 4);
		scr = (u8 *)(((long)raw + 255) & ~255L);
		vid_init(scr, &lay);
	}
	dev_boot(0);
	t0 = now();
	if(frames == 0) {
		for(i = 0; i < reps; i++) uxn_eval(0x100);
	} else {
		uxn_eval(0x100);
		for(i = 0; i < frames; i++) {
			if(reps) { /* reps > 0 : une partie scriptee (Start, puis tir et deplacements) */
				if(i == 5) controller_down(0x08);
				if(i == 6) controller_up(0x08);
				if(i == 12) controller_down(0x01);
				if(i % 16 == 8) controller_down(0x10);
				if(i % 16 == 0) controller_up(0x10);
			}
			screen_frame();
		}
	}
	t1 = now();
	h = sum(ram, 65536L, 17);
	h = sum(&stk[0][0], 512, h);
	h = sum(sp, 2, h);
	h = sum(dev, 256, h);
	if(frames) h = sum(scr, 32000L, h);
	outbuf[outn] = 0;
	printf("%s reps=%ld frames=%ld ticks=%ld sum=%08lx\n", rom, reps, frames, t1 - t0, h);
	f = fopen("RESULT.TXT", "a");
	if(f) {
		fprintf(f, "%s reps=%ld frames=%ld ticks=%ld sum=%08lx\n", rom, reps, frames, t1 - t0, h);
		if(outn) fprintf(f, "--- console ---\n%s\n", outbuf);
		fclose(f);
	}
	return 0;
}

/* Sans argument : lit JOBS.TXT, une ligne "rom reps frames" par essai */
int
main(int argc, char **argv)
{
	if(argc >= 3) return run(argv[1], atol(argv[2]), argc > 3 ? atol(argv[3]) : 0);
	{
		FILE *j = fopen("JOBS.TXT", "r");
		char rom[64];
		long r, fr;
		if(!j) {
			puts("usage: BENCH rom reps [frames]  ou JOBS.TXT");
			return 1;
		}
		while(fscanf(j, "%63s %ld %ld", rom, &r, &fr) == 3) run(rom, r, fr);
		fclose(j);
		j = fopen("RESULT.TXT", "a");
		if(j) {
			fputs("DONE\n", j);
			fclose(j);
		}
	}
	return 0;
}
