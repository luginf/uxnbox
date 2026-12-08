/* uxn-retro : frontend PC DOS (DJGPP, mode protege 32 bits).
   Video : VGA mode 12h (640x480, 16 couleurs) ou 0Dh (320x200) avec l'option -l. Le noyau dessine dans
   un tampon en plans separes (vid_layout_planar) ; chaque image, les lignes modifiees sont copiees dans
   les plans 0 et 1 de la memoire VGA (les couleurs varvara sont les indices 0 a 3 de la palette).
   Entrees : clavier par un crochet sur IRQ1 (codes de touche, pour les relachements), caracteres par
   le tampon du BIOS, souris par INT 33h. Son : Sound Blaster 8 bits mono, DMA en boucle lu par scrutation
   (aucune IRQ), mixage des quatre voix par le frontend. Rythme : 60 images par seconde (uclock). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <unistd.h>
#include <dirent.h>
#include <dir.h>
#include <limits.h>
#include <sys/stat.h>
#include <strings.h>
#include <conio.h>
#include <pc.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <crt0.h>
#include <time.h>
#include <sys/farptr.h>
#include <sys/exceptn.h>
#include "uxn.h"
#include "dev.h"
#include "vid.h"
#include "audio.h"

/* verrouille toute la memoire : le crochet clavier s'execute pendant des appels DOS */
int _crt0_startup_flags = _CRT0_FLAG_LOCK_MEMORY;

static int lowres;       /* -l : mode 0Dh */
static int scr_w = 640, scr_h = 480; /* ecran physique */
static int zoom = 2;                  /* -z N : chaque pixel varvara fait N x N pixels */
static unsigned long ztab[256];                 /* octet de 8 pixels -> 8 * zoom bits */
static u8 vram[VID_BYTES];   /* image du noyau, plans separes */
static u8 shadow[VID_BYTES]; /* ce qui est deja dans la memoire VGA */
static struct vid_layout lay;
static int quit;
static int zoom_req; /* F2 : zoom suivant */
static int gfx_on;

/* ---- Clavier : IRQ1 ---- */

#define MOD_SHIFT 1
#define MOD_CTRL 2
#define MOD_ALT 4

static volatile unsigned char kq[64];
static volatile int kq_head, kq_tail;
static _go32_dpmi_seginfo kb_old, kb_new;
static int kb_hooked;
static int mods, kbd_pad, pad_sent;
static int ext, skip;
static int mbuttons, mx, my;

static void
kb_isr(void)
{
	unsigned char s = inportb(0x60);
	int n = (kq_head + 1) & 63;
	if(n != kq_tail) {
		kq[kq_head] = s;
		kq_head = n;
	}
}

static void
kb_hook(void)
{
	if(kb_hooked) return;
	_go32_dpmi_get_protected_mode_interrupt_vector(9, &kb_old);
	kb_new.pm_selector = _go32_my_cs();
	kb_new.pm_offset = (unsigned long)kb_isr;
	_go32_dpmi_chain_protected_mode_interrupt_vector(9, &kb_new);
	kb_hooked = 1;
}

static void
kb_unhook(void)
{
	if(!kb_hooked) return;
	_go32_dpmi_set_protected_mode_interrupt_vector(9, &kb_old);
	kb_hooked = 0;
}

/* Fleches (pave directionnel compris) -> boutons du controleur ; F1 : Start */
static int
scan_button(int code)
{
	switch(code) {
	case 0x48: return 0x10;
	case 0x50: return 0x20;
	case 0x4b: return 0x40;
	case 0x4d: return 0x80;
	case 0x3b: return 0x08;
	}
	return 0;
}

static void
scan_event(int s)
{
	int up, code, b, m = 0;
	if(skip) { skip--; return; }
	if(s == 0xe1) { skip = 2; return; } /* Pause : deux octets de plus, par deux fois */
	if(s == 0xe0) { ext = 1; return; }
	up = s & 0x80;
	code = s & 0x7f;
	/* codes de faux Maj qui accompagnent les fleches grises quand Verr. Num est actif */
	if(ext && (code == 0x2a || code == 0x36)) { ext = 0; return; }
	ext = 0;
	switch(code) {
	case 0x2a: case 0x36: m = MOD_SHIFT; break;
	case 0x1d: m = MOD_CTRL; break;
	case 0x38: m = MOD_ALT; break;
	}
	if(m) {
		if(up) mods &= ~m;
		else mods |= m;
		return;
	}
	if(code == 0x44 && !up) { quit = 1; return; } /* F10 : quitter la ROM */
	if(code == 0x3c && !up) { zoom_req = 1; return; } /* F2 : zoom 1, 2, 3 */
	b = scan_button(code);
	if(b) {
		if(up) kbd_pad &= ~b;
		else kbd_pad |= b;
	}
}

/* Control, Alt, Maj -> A, B, Select, comme sur l'Atari ST et l'Amiga */
static int
mod_pad(void)
{
	int b = 0;
	if(mods & MOD_SHIFT) b |= 0x04;
	if(mods & MOD_CTRL) b |= 0x01;
	if(mods & MOD_ALT) b |= 0x02;
	return b;
}

static void
sync_pad(void)
{
	int now = kbd_pad | mod_pad(), chg = now ^ pad_sent;
	if(chg & pad_sent) controller_up(chg & pad_sent);
	if(chg & now) controller_down(chg & now);
	pad_sent = now;
}

static void
poll_keys(void)
{
	while(kq_tail != kq_head) {
		int s = kq[kq_tail];
		kq_tail = (kq_tail + 1) & 63;
		scan_event(s);
	}
	/* vide le tampon du BIOS (sinon le haut-parleur bipe) et envoie les caracteres */
	while(kbhit()) {
		int c = getch();
		if(c == 0) { getch(); continue; }
		if(mods & (MOD_CTRL | MOD_ALT)) continue;
		controller_key(c & 0xff);
	}
}

/* ---- Souris : INT 33h ---- */

static int mouse_ok;

static void
mouse_init(void)
{
	__dpmi_regs r;
	memset(&r, 0, sizeof r);
	r.x.ax = 0;
	__dpmi_int(0x33, &r);
	mouse_ok = r.x.ax != 0;
	if(!mouse_ok) return;
	r.x.ax = 7; r.x.cx = 0; r.x.dx = 639;
	__dpmi_int(0x33, &r);
	r.x.ax = 8; r.x.cx = 0; r.x.dx = scr_h - 1;
	__dpmi_int(0x33, &r);
	r.x.ax = 4; r.x.cx = (lowres ? 320 : 640) / 2; r.x.dx = scr_h / 2; /* au centre */
	__dpmi_int(0x33, &r);
}

static void
poll_mouse(void)
{
	__dpmi_regs r;
	int x, y, b, nb = 0, chg, i;
	if(!mouse_ok) return;
	memset(&r, 0, sizeof r);
	r.x.ax = 3;
	__dpmi_int(0x33, &r);
	x = r.x.cx;
	y = r.x.dx;
	b = r.x.bx;
	if(lowres) x >>= 1; /* en 0Dh le pilote compte quand meme jusqu'a 639 */
	x /= zoom;
	y /= zoom;
	if(x >= vid_w) x = vid_w - 1;
	if(y >= vid_h) y = vid_h - 1;
	if(x < 0) x = 0;
	if(y < 0) y = 0;
	if(x != mx || y != my) {
		mx = x;
		my = y;
		mouse_pos(mx, my);
	}
	if(b & 1) nb |= 1;  /* gauche */
	if(b & 4) nb |= 2;  /* milieu */
	if(b & 2) nb |= 4;  /* droit */
	chg = nb ^ mbuttons;
	for(i = 1; i <= 4; i <<= 1) {
		if(chg & i & nb) mouse_down(i);
		if(chg & i & mbuttons) mouse_up(i);
	}
	mbuttons = nb;
}

/* ---- Video ---- */

static void
bios_mode(int m)
{
	__dpmi_regs r;
	memset(&r, 0, sizeof r);
	r.x.ax = m;
	__dpmi_int(0x10, &r);
}

static void
apply_palette(void)
{
	int i, shift;
	if(!gfx_on) return;
	for(i = 0, shift = 4; i < 4; i++, shift ^= 4) {
		int r = (dev[0x8 + i / 2] >> shift) & 0xf;
		int g = (dev[0xa + i / 2] >> shift) & 0xf;
		int b = (dev[0xc + i / 2] >> shift) & 0xf;
		/* registre DAC i : 6 bits par composante (quartet -> r<<2 | r>>2) */
		outportb(0x3c8, i);
		outportb(0x3c9, (r << 2) | (r >> 2));
		outportb(0x3c9, (g << 2) | (g >> 2));
		outportb(0x3c9, (b << 2) | (b >> 2));
	}
}

static void
build_ztab(void)
{
	int b, i, j;
	for(b = 0; b < 256; b++) {
		unsigned long v = 0;
		for(i = 7; i >= 0; i--)
			for(j = 0; j < zoom; j++) v = v << 1 | ((b >> i) & 1);
		ztab[b] = v;
	}
}

/* Taille maximale de l'ecran Varvara pour le zoom courant (le tampon, lui, est dimensionne pour zoom 1) */
static void
apply_zoom_size(void)
{
	vid_maxw = (scr_w / zoom) & ~15;
	vid_maxh = scr_h / zoom;
	vid_resize(vid_w, vid_h);
}

/* F2 : zoom suivant en direct, comme F1 dans uxnemu */
static void
change_zoom(void)
{
	static u8 zero[640];
	int y, plb = scr_w >> 3;
	if(lowres) return; /* 320x200 : pas de place pour agrandir */
	zoom = zoom % 3 + 1;
	build_ztab(); /* la taille de l'ecran Varvara ne change pas : seule l'echelle d'affichage, sans perdre l'image */
	memset(shadow, 0, sizeof shadow);
	outportw(0x3c4, 0x0f02);
	for(y = 0; y < scr_h; y++) dosmemput(zero, plb, 0xa0000 + y * plb);
}

static void
gfx_open(void)
{
	bios_mode(lowres ? 0x0d : 0x12);
	gfx_on = 1;
	memset(vram, 0, sizeof vram);
	memset(shadow, 0, sizeof shadow);
}

static void
gfx_close(void)
{
	if(!gfx_on) return;
	gfx_on = 0;
	bios_mode(0x03);
}

/* Copie les lignes qui ont change : plan 0 puis plan 1, par le masque d'ecriture du sequenceur */
static void
blit(void)
{
	int p, y, k, lb = lay.line_b, plb = scr_w >> 3;
	int nb = lb < plb / zoom ? lb : plb / zoom, ny = vid_h < scr_h / zoom ? vid_h : scr_h / zoom;
	u8 row[80];
	for(p = 0; p < 2; p++) {
		int off = p ? lay.p1 : 0;
		outportw(0x3c4, 0x0002 | ((1 << p) << 8));
		for(y = 0; y < ny; y++) {
			int o = off + y * lb;
			if(memcmp(vram + o, shadow + o, nb)) {
				memcpy(shadow + o, vram + o, nb);
				if(zoom == 1) {
					dosmemput(vram + o, nb, 0xa0000 + y * plb);
					continue;
				}
				for(k = 0; k < nb; k++) {
					unsigned long v = ztab[vram[o + k]];
					int j;
					for(j = 0; j < zoom; j++) row[k * zoom + j] = v >> (8 * (zoom - 1 - j));
				}
				for(k = 0; k < zoom; k++)
					dosmemput(row, nb * zoom, 0xa0000 + (y * zoom + k) * plb);
			}
		}
	}
	outportw(0x3c4, 0x0f02);
}

/* ---- Son : Sound Blaster, DMA en boucle ---- */

#define RING 2048          /* octets du tampon DMA, une puissance de 2 */
#define LEAD 1024          /* echantillons gardes d'avance sur la lecture */
#define SB_TC (256 - 1000000 / 22050)   /* constante de temps du DSP */
#define SB_RATE (1000000 / (256 - SB_TC)) /* cadence reelle de la carte : 21739 Hz */

static int sb_base, sb_irq, sb_dma, sb_ok;
static int dos_sel, dos_seg;
static unsigned long ring_addr;  /* adresse lineaire du tampon, sans franchir 64 Ko */
static int wpos;                 /* prochain echantillon a ecrire */
static int pic_mask_saved;
static int cur_serial[AUDIO_VOICES];
static long vpos[AUDIO_VOICES];  /* position dans l'echantillon, en 1/65536 */
static int vdone[AUDIO_VOICES];

static int
dsp_reset(void)
{
	int i;
	outportb(sb_base + 6, 1);
	delay(1);
	outportb(sb_base + 6, 0);
	for(i = 0; i < 1000; i++) {
		delay(1);
		if(inportb(sb_base + 0xe) & 0x80)
			if(inportb(sb_base + 0xa) == 0xaa) return 1;
	}
	return 0;
}

static void
dsp_write(int v)
{
	int i;
	for(i = 0; i < 100000 && (inportb(sb_base + 0xc) & 0x80); i++) ;
	outportb(sb_base + 0xc, v);
}

static void
sb_parse(void)
{
	const char *e = getenv("BLASTER"), *p;
	sb_base = 0x220;
	sb_irq = 7;
	sb_dma = 1;
	if(!e) return;
	for(p = e; *p; p++) {
		char c = toupper((unsigned char)*p);
		if(c == 'A') sb_base = (int)strtol(p + 1, NULL, 16);
		else if(c == 'I') sb_irq = atoi(p + 1);
		else if(c == 'D') sb_dma = atoi(p + 1);
	}
}

static void
sb_open(void)
{
	static const int page[4] = {0x87, 0x83, 0x81, 0x82};
	unsigned long lin;
	int v;
	sb_ok = 0;
	for(v = 0; v < AUDIO_VOICES; v++) { cur_serial[v] = 0; vdone[v] = 1; }
	sb_parse();
	if(sb_dma < 0 || sb_dma > 3 || sb_irq > 7 || !dsp_reset()) return;
	/* tampon en memoire DOS, assez grand pour en trouver un morceau qui ne franchit pas 64 Ko */
	dos_seg = __dpmi_allocate_dos_memory((RING * 2 + 15) / 16, &dos_sel);
	if(dos_seg == -1) return;
	lin = (unsigned long)dos_seg * 16;
	if((lin & 0xffff) + RING > 0x10000) lin = (lin + 0xffff) & ~0xffffUL;
	ring_addr = lin;
	{
		unsigned char fill[RING];
		memset(fill, 128, sizeof fill);
		dosmemput(fill, RING, ring_addr);
	}
	/* le masque du PIC cache l'IRQ de la carte : on lit la fin de bloc nous-memes */
	pic_mask_saved = inportb(0x21);
	outportb(0x21, pic_mask_saved | (1 << sb_irq));
	outportb(0x0a, 4 | sb_dma);
	outportb(0x0c, 0);
	outportb(0x0b, 0x58 | sb_dma);              /* lecture, auto-init, monocoup */
	outportb(sb_dma * 2, ring_addr & 0xff);
	outportb(sb_dma * 2, (ring_addr >> 8) & 0xff);
	outportb(page[sb_dma], (ring_addr >> 16) & 0xff);
	outportb(sb_dma * 2 + 1, (RING - 1) & 0xff);
	outportb(sb_dma * 2 + 1, ((RING - 1) >> 8) & 0xff);
	outportb(0x0a, sb_dma);
	dsp_write(0xd1);                            /* haut-parleur */
	dsp_write(0x40);                            /* constante de temps */
	dsp_write(SB_TC);
	dsp_write(0x48);                            /* taille de bloc */
	dsp_write((RING - 1) & 0xff);
	dsp_write((RING - 1) >> 8);
	dsp_write(0x1c);                            /* 8 bits, auto-init */
	wpos = LEAD;
	sb_ok = 1;
}

static void
sb_close(void)
{
	if(!sb_ok) return;
	sb_ok = 0;
	dsp_write(0xd0);
	dsp_write(0xd3);
	outportb(0x0a, 4 | sb_dma);
	dsp_reset();
	outportb(0x21, pic_mask_saved);
	__dpmi_free_dos_memory(dos_sel);
}

/* position de lecture : le DMA compte a rebours */
static int
dma_play_pos(void)
{
	int lo, hi, rem;
	outportb(0x0c, 0);
	lo = inportb(sb_dma * 2 + 1);
	hi = inportb(sb_dma * 2 + 1);
	rem = lo | (hi << 8);
	return (RING - 1 - rem) & (RING - 1);
}

static void
mix_into(unsigned char *out, int n)
{
	static int acc[RING];
	int v, i;
	memset(acc, 0, n * sizeof(int));
	for(v = 0; v < AUDIO_VOICES; v++) {
		int addr, repeat, lvol, rvol, vol;
		long len, sps, step;
		int ser = audio_serial(v);
		if(!audio_sample(v, &addr, &len, &repeat, &sps, &lvol, &rvol)) {
			cur_serial[v] = ser;
			vdone[v] = 1;
			continue;
		}
		if(ser != cur_serial[v]) {
			cur_serial[v] = ser;
			vpos[v] = 0;
			vdone[v] = 0;
		}
		if(vdone[v] || len <= 0) continue;
		vol = (lvol + rvol) / 2;
		step = (long)muldiv((unsigned long)sps, 65536, SB_RATE);
		for(i = 0; i < n; i++) {
			long idx = vpos[v] >> 16;
			if(idx >= len) {
				if(!repeat) { vdone[v] = 1; break; }
				vpos[v] -= len << 16;
				idx = vpos[v] >> 16;
				if(idx >= len) { vdone[v] = 1; break; }
			}
			acc[i] += ((int)ram[(addr + idx) & 0xffff] - 128) * vol / 255;
			vpos[v] += step;
		}
	}
	for(i = 0; i < n; i++) {
		int s = 128 + acc[i] / 2; /* quatre voix de pleine amplitude saturent, deux non */
		out[i] = s < 0 ? 0 : s > 255 ? 255 : s;
	}
}

static void
sb_tick(void)
{
	int ppos, ahead, need, n;
	unsigned char buf[RING];
	if(!sb_ok) return;
	inportb(sb_base + 0xe); /* acquitte la fin de bloc de la carte */
	ppos = dma_play_pos();
	ahead = (wpos - ppos) & (RING - 1);
	if(ahead > RING * 3 / 4) { /* en retard : la lecture a depasse l'ecriture */
		wpos = (ppos + LEAD) & (RING - 1);
		ahead = LEAD;
	}
	need = LEAD - ahead;
	if(need <= 0) return;
	mix_into(buf, need);
	n = RING - wpos;
	if(n > need) n = need;
	dosmemput(buf, n, ring_addr + wpos);
	if(need > n) dosmemput(buf + n, need - n, ring_addr);
	wpos = (wpos + need) & (RING - 1);
}

/* ---- Execution d'une ROM ---- */

static void
out_stdout(u8 c)
{
	if(!isatty(1)) fputc(c, stdout); /* en mode graphique, du texte salirait l'ecran */
}

static void
out_stderr(u8 c)
{
	if(!isatty(2)) fputc(c, stderr);
}

static void
cleanup(void)
{
	kb_unhook();
	sb_close();
	gfx_close();
}

static void
on_signal(int sig)
{
	cleanup();
	_exit(1);
	(void)sig;
}

static int
run_rom(const char *rom, int argc, char **argv)
{
	int i;
	uclock_t next, now;
	quit = 0;
	mods = kbd_pad = pad_sent = mbuttons = ext = skip = 0;
	kq_head = kq_tail = 0;
	uxn_reset(0);
	on_stdout = out_stdout;
	on_stderr = out_stderr;
	on_palette = apply_palette;
	if(!dev_load(rom)) return 0;
	vid_layout_planar(&lay, scr_w, scr_h, 2); /* tampon pour zoom 1 : le zoom peut changer en cours de route */
	gfx_open();
	vid_init(vram, &lay);
	apply_zoom_size();
	vid_resize(vid_maxw, vid_maxh);
	zoom_req = 0;
	kb_hook();
	mouse_init();
	sb_open();
	dev_boot(argc > 0);
	apply_palette();
	mx = vid_w / 2;
	my = vid_h / 2;
	uxn_eval(0x100);
	for(i = 0; i < argc; i++)
		console_send_arg(argv[i], i == argc - 1);
	next = uclock();
	while(!dev_halted() && !quit) {
		uclock_t t0;
		do {
			now = uclock();
			if(now < next) __dpmi_yield();
		} while(now < next);
		t0 = now - (next - UCLOCKS_PER_SEC / 60);
		next += UCLOCKS_PER_SEC / 60;
		if(now > next + UCLOCKS_PER_SEC / 10) next = now; /* tres en retard : on repart */
		poll_keys();
		if(zoom_req) {
			zoom_req = 0;
			change_zoom();
		}
		poll_mouse();
		sync_pad();
		screen_frame();
		audio_update((long)muldiv((unsigned long)t0, AUDIO_RATE, UCLOCKS_PER_SEC));
		sb_tick();
		blit();
	}
	kb_unhook();
	sb_close();
	gfx_close();
	dev_shutdown();
	while(kbhit()) getch();
	if(dev[0xf] & 0x7f) printf("Halted with code %02d\n", dev[0xf] & 0x7f);
	return 1;
}

/* ---- Selecteur de ROM (mode texte) et demarrage ---- */

#define MAX_ROMS 128
#define LIST_ROWS 19
static char roms[MAX_ROMS][16];
static char rom_isdir[MAX_ROMS];
static int list_sel, list_top;

static int
at_root(void)
{
	char cwd[PATH_MAX];
	return !getcwd(cwd, sizeof cwd) || strlen(cwd) <= 3;
}

/* Dossiers d'abord ("..", sauf a la racine, en tete), puis les .ROM, chacun par ordre alphabetique */
static int
scan_roms(void)
{
	struct ffblk ff;
	int n = 0, i, j, first, done;
	if(!at_root()) {
		strcpy(roms[0], "..");
		rom_isdir[n++] = 1;
	}
	first = n;
	/* un seul passage : findfirst donne l'attribut sans stat() par fichier (tres lent sur disquette) */
	for(done = findfirst("*.*", &ff, FA_DIREC); !done && n < MAX_ROMS; done = findnext(&ff)) {
		size_t l = strlen(ff.ff_name);
		if(ff.ff_name[0] == '.' || l >= sizeof roms[0]) continue;
		if(ff.ff_attrib & FA_DIREC) {
			strcpy(roms[n], ff.ff_name);
			rom_isdir[n++] = 1;
		} else if(l > 4 && !strcasecmp(ff.ff_name + l - 4, ".rom")) {
			strcpy(roms[n], ff.ff_name);
			rom_isdir[n++] = 0;
		}
	}
	for(i = first + 1; i < n; i++) { /* tri par insertion */
		char nm[16], dir = rom_isdir[i];
		strcpy(nm, roms[i]);
		for(j = i; j > first && (rom_isdir[j - 1] < dir || (rom_isdir[j - 1] == dir && strcasecmp(roms[j - 1], nm) > 0)); j--) {
			strcpy(roms[j], roms[j - 1]);
			rom_isdir[j] = rom_isdir[j - 1];
		}
		strcpy(roms[j], nm);
		rom_isdir[j] = dir;
	}
	return n;
}

static void
draw_entry(int i, int sel, int top)
{
	char buf[20];
	sprintf(buf, rom_isdir[i] ? "[%s]" : "%s", roms[i]);
	gotoxy(1, 3 + i - top);
	if(i == sel) textattr(0x70);
	cprintf(" %-16s", buf);
	textattr(0x07);
}

/* Renvoie l'indice choisi, -1 pour quitter, -2 pour le dossier parent (Backspace) */
static int
choose_rom(int n)
{
	int i, c, nv, redraw = 1;
#define sel list_sel
#define top list_top
	if(sel >= n) sel = top = 0;
	for(;;) {
		nv = n - top < LIST_ROWS ? n - top : LIST_ROWS;
		if(redraw) {
			clrscr();
			cprintf("UXN - choose a ROM\r\n");
			for(i = top; i < top + nv; i++) draw_entry(i, sel, top);
			gotoxy(1, 23); /* 3 lignes : 23 a 25, sans retour final (l ecran ne defile pas) */
			cprintf("Up/Down: choose  Return: run or open [folder]\r\nBackspace: parent folder  Esc: quit\r\nZ: zoom x%d%s  (F2 in a ROM)", zoom, lowres ? " (low-res: fixed)" : "");
			redraw = 0;
		}
		c = getch();
		if(c == 0) {
			int old = sel, oldtop = top;
			c = getch();
			if(c == 0x48 && sel > 0) sel--;
			else if(c == 0x50 && sel < n - 1) sel++;
			if(sel < top) top = sel;
			if(sel >= top + LIST_ROWS) top = sel - LIST_ROWS + 1;
			if(top != oldtop) redraw = 1; /* defilement : on redessine tout */
			else if(old != sel) { /* sinon deux lignes, sans effacer l'ecran */
				draw_entry(old, sel, top);
				draw_entry(sel, sel, top);
			}
		} else if(c == 13) return sel;
		else if(c == 8 && !at_root()) return -2;
		else if((c == 'z' || c == 'Z') && !lowres) {
			zoom = zoom % 3 + 1;
			build_ztab();
			redraw = 1;
		} else if(c == 27) return -1;
	}
}
#undef sel
#undef top

int
main(int argc, char **argv)
{
	int n, i;
	int zset = 0;
	while(argc > 1 && argv[1][0] == '-') {
		if(!strcmp(argv[1], "-l")) {
			lowres = 1;
			scr_w = 320;
			scr_h = 200;
		} else if(!strcmp(argv[1], "-z") && argc > 2) {
			zoom = atoi(argv[2]);
			zset = 1;
			argc--;
			argv++;
		} else {
			puts("usage: UXN [-l] [-z 1|2|3] [rom.rom [args]]");
			return 5;
		}
		argc--;
		argv++;
	}
	if(zoom < 1 || zoom > 3) zoom = 2;
	if(lowres && !zset) zoom = 1;
	build_ztab();
	atexit(cleanup);
	signal(SIGINT, on_signal); /* Ctrl+C est le bouton A + C : ne pas quitter avec le crochet en place */
	signal(SIGTERM, on_signal);
	__djgpp_set_ctrl_c(0);
	setcbrk(0);
	if(argc > 1) {
		if(!run_rom(argv[1], argc - 2, argv + 2)) {
			printf("Could not load %s\n", argv[1]);
			return 10;
		}
		return 0;
	}
	n = scan_roms();
	if(!n) {
		puts("usage: UXN [-l] [-z N] rom.rom [args]   (or put .ROM files in this folder)");
		return 5;
	}
	for(;;) {
		i = choose_rom(n);
		if(i == -1) break;
		if(i == -2) i = 0; /* Backspace : le premier element est ".." hors racine */
		if(rom_isdir[i]) {
			clrscr();
			cprintf("Reading folder...");
			chdir(roms[i]);
			n = scan_roms();
			while(kbhit()) getch(); /* touches tapees pendant la lecture : ignorees */
			list_sel = (!at_root() && n > 1) ? 1 : 0; /* pas sur ".." : un Return de trop ne remonte pas */
			list_top = 0;
			continue;
		}
		clrscr();
		if(!run_rom(roms[i], 0, NULL)) printf("Could not load %s\n", roms[i]);
	}
	clrscr();
	return 0;
}
