/* Frontend Amiga (OCS et au-dela, AmigaOS 2.0+) : ecran Intuition en 2 plans de bits,
   clavier et souris par IDCMP, joystick du port 2, audio sur les quatre canaux de Paula.
   Tout le reste (processeur, peripheriques, rendu des sprites) vient de core/.

   Usage : UXN.AMI [-h] [rom.rom [args]]
     -h   haute resolution (640x256) : les pixels sont alors deux fois plus hauts que larges
          (par defaut 320x256, pixels presque carres)
   Sans ROM, un selecteur de fichiers ASL s'ouvre et revient quand la ROM se termine. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/audio.h>
#include <devices/inputevent.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <graphics/displayinfo.h>
#include <graphics/gfxbase.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <intuition/intuition.h>
#include <libraries/asl.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/keymap.h>
#include <proto/asl.h>
#include <proto/timer.h>
#include "uxn.h"
#include "dev.h"
#include "vid.h"
#include "audio.h"

#define HW ((volatile struct Custom *)0xDFF000)
#define CIAA_PRA (*(volatile UBYTE *)0xBFE001)

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *KeymapBase, *AslBase;
struct Device *TimerBase;

static int hires;
static int scr_w, scr_h;
static UBYTE *chipmem; /* 2 * VID_BYTES octets : deux ecrans, chacun plan 0 puis plan 1 */
static UBYTE *cb[2];   /* les deux ecrans */
static struct BitMap bms[2];
static int front;      /* ecran affiche ; le noyau dessine dans l'autre */
static int need_sync;  /* l'ecran cache doit recevoir les lignes qui viennent d'etre dessinees */
static int pend_ymin, pend_ymax;
static struct Screen *screen;
static struct Window *win;
static UWORD *blank_ptr;
static int quit;
#ifdef FPS_REPORT
static ULONG fps_t0, fps_dt, fps_sf;
static int fps_n;
#endif

/* ---- Entrees : clavier, souris, joystick ---- */

#define MOD_LSHIFT 1
#define MOD_RSHIFT 2
#define MOD_CTRL 4
#define MOD_ALT 8
#define MOD_RAMIGA 16

static int mods;      /* qualificatifs tenus, suivis par les codes de touche */
static int kbd_pad;   /* fleches et Start tenus au clavier */
static int pad_sent;  /* etat envoye au controleur */
static int mx, my, mbuttons;

/* Fleches, Aide : boutons du controleur varvara (les masques sont ceux de Controller/button) */
static int
key_button(int code)
{
	switch(code) {
	case 0x4c: return 0x10; /* haut */
	case 0x4d: return 0x20; /* bas */
	case 0x4f: return 0x40; /* gauche */
	case 0x4e: return 0x80; /* droite */
	case 0x5f: return 0x08; /* Aide : Start */
	}
	return 0;
}

static int
mod_bit(int code)
{
	switch(code) {
	case 0x60: return MOD_LSHIFT;
	case 0x61: return MOD_RSHIFT;
	case 0x63: return MOD_CTRL;
	case 0x64: case 0x65: return MOD_ALT;
	case 0x67: return MOD_RAMIGA;
	}
	return 0;
}

/* Joystick du port 2 : directions par JOY1DAT, feu 1 par le CIA A, feu 2 par POTINP (actif a 0) */
static int
joy_pad(void)
{
	UWORD j = HW->joy1dat;
	int b = 0;
	if(j & 0x0200) b |= 0x40;
	if(j & 0x0002) b |= 0x80;
	if((j >> 9 ^ j >> 8) & 1) b |= 0x10;
	if((j >> 1 ^ j) & 1) b |= 0x20;
	if(!(CIAA_PRA & 0x80)) b |= 0x01;
	if(!(HW->potinp & 0x4000)) b |= 0x02;
	return b;
}

/* Control, Alt, Shift -> A, B, Select, comme sur l'Atari ST */
static int
mod_pad(void)
{
	int b = 0;
	if(mods & (MOD_LSHIFT | MOD_RSHIFT)) b |= 0x04;
	if(mods & MOD_CTRL) b |= 0x01;
	if(mods & MOD_ALT) b |= 0x02;
	return b;
}

static void
sync_pad(void)
{
	int now = kbd_pad | mod_pad() | joy_pad(), chg = now ^ pad_sent;
	if(chg & pad_sent) controller_up(chg & pad_sent);
	if(chg & now) controller_down(chg & now);
	pad_sent = now;
}

static void
key_event(int code, int qual, APTR addr)
{
	struct InputEvent ie;
	char buf[8];
	int up = code & 0x80, n, i, b;
	code &= 0x7f;
	if(code == 0x59) { /* F10 : quitter la ROM */
		if(!up) quit = 1;
		return;
	}
	if(mod_bit(code)) {
		if(up) mods &= ~mod_bit(code);
		else mods |= mod_bit(code);
		return;
	}
	if(code >= 0x68) return;
	b = key_button(code);
	if(b) {
		if(up) kbd_pad &= ~b;
		else kbd_pad |= b;
		return;
	}
	if(up || (mods & (MOD_CTRL | MOD_ALT))) return;
	ie.ie_NextEvent = NULL;
	ie.ie_Class = IECLASS_RAWKEY;
	ie.ie_SubClass = 0;
	ie.ie_Code = code;
	ie.ie_Qualifier = qual;
	ie.ie_EventAddress = addr;
	n = MapRawKey(&ie, buf, sizeof buf, NULL);
	if((mods & MOD_RAMIGA) && n == 1 && (buf[0] | 0x20) == 'q') {
		quit = 1; /* Amiga droite + Q : retour au selecteur */
		return;
	}
	if(mods & MOD_RAMIGA) return;
	for(i = 0; i < n; i++)
		if(buf[i]) controller_key((unsigned char)buf[i]);
}

static void
mouse_button_event(int code)
{
	int bit = 0, down = 0;
	switch(code) {
	case SELECTDOWN: bit = 1; down = 1; break;
	case SELECTUP: bit = 1; break;
	case MIDDLEDOWN: bit = 2; down = 1; break;
	case MIDDLEUP: bit = 2; break;
	case MENUDOWN: bit = 4; down = 1; break;
	case MENUUP: bit = 4; break;
	}
	if(!bit) return;
	if(down) {
		if(!(mbuttons & bit)) mouse_down(bit);
		mbuttons |= bit;
	} else {
		if(mbuttons & bit) mouse_up(bit);
		mbuttons &= ~bit;
	}
}

static void
poll_events(void)
{
	struct IntuiMessage *msg;
	while((msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
		ULONG class = msg->Class;
		int code = msg->Code, qual = msg->Qualifier, x = msg->MouseX, y = msg->MouseY;
		APTR addr = msg->IAddress;
		ReplyMsg((struct Message *)msg);
		if(class == IDCMP_RAWKEY) key_event(code, qual, addr);
		else if(class == IDCMP_MOUSEBUTTONS) mouse_button_event(code);
		if(class == IDCMP_MOUSEMOVE || class == IDCMP_MOUSEBUTTONS) {
			if(x < 0) x = 0;
			if(y < 0) y = 0;
			if(x >= vid_w) x = vid_w - 1;
			if(y >= vid_h) y = vid_h - 1;
			if(x != mx || y != my) {
				mx = x;
				my = y;
				mouse_pos(mx, my);
			}
		}
	}
	if(SetSignal(0, 0) & SIGBREAKF_CTRL_C) quit = 1;
}

/* ---- Audio : Paula, quatre canaux ---- */

#define PAULA_MAX_RATE 24000 /* limite de lecture pour garder une marge sous la periode 124 */

static struct MsgPort *audio_port;
static struct IOAudio *audio_io;
static int audio_ok;
static ULONG paula_clock;
static UBYTE *sample_buf[AUDIO_VOICES];
static long sample_size[AUDIO_VOICES];
static UBYTE *silence;
static int cur_serial[AUDIO_VOICES], playing[AUDIO_VOICES];
static ULONG last_lo;
static ULONG eclock_freq;

static void
audio_open(void)
{
	static UBYTE chans[] = {15};
	if(!(audio_port = CreateMsgPort())) return;
	if(!(audio_io = (struct IOAudio *)CreateIORequest(audio_port, sizeof(struct IOAudio)))) return;
	audio_io->ioa_Request.io_Message.mn_Node.ln_Pri = 120;
	audio_io->ioa_Data = chans;
	audio_io->ioa_Length = sizeof chans;
	audio_io->ioa_AllocKey = 0;
	audio_io->ioa_Request.io_Flags = ADIOF_NOWAIT; /* ne pas attendre si les canaux sont pris */
	/* OpenDevice reserve les canaux demandes (ioa_Data) ; il echoue s'ils sont pris */
	if(OpenDevice((STRPTR)AUDIONAME, 0, (struct IORequest *)audio_io, 0)) {
		DeleteIORequest((struct IORequest *)audio_io);
		audio_io = NULL;
		return;
	}
	silence = AllocMem(2, MEMF_CHIP | MEMF_CLEAR);
	if(!silence) return;
	paula_clock = (GfxBase->DisplayFlags & PAL) ? 3546895UL : 3579545UL;
	HW->adkcon = 0x00ff; /* pas de modulation entre canaux */
	audio_ok = 1;
}

static void
channel_stop(int v)
{
	HW->dmacon = DMAF_AUD0 << v;
	HW->aud[v].ac_vol = 0;
	playing[v] = 0;
	if(sample_buf[v]) {
		FreeMem(sample_buf[v], sample_size[v]);
		sample_buf[v] = NULL;
	}
}

static void
audio_close(void)
{
	int v;
	if(audio_io) {
		for(v = 0; v < AUDIO_VOICES; v++) channel_stop(v);
		audio_io->ioa_Request.io_Command = ADCMD_FREE;
		DoIO((struct IORequest *)audio_io);
		CloseDevice((struct IORequest *)audio_io);
		DeleteIORequest((struct IORequest *)audio_io);
		audio_io = NULL;
	}
	if(audio_port) {
		DeleteMsgPort(audio_port);
		audio_port = NULL;
	}
	if(silence) {
		FreeMem(silence, 2);
		silence = NULL;
	}
	audio_ok = 0;
}

static void
wait_lines(int n)
{
	int last = HW->vhposr >> 8, c = 0;
	while(c < n) {
		int v = HW->vhposr >> 8;
		if(v != last) {
			last = v;
			c++;
		}
	}
}

/* Prepare l'echantillon en memoire chip a la bonne vitesse et lance le canal.
   Un cycle unique (note) est reechantillonne sur n points pour que Paula le lise a la
   bonne hauteur ; un echantillon trop rapide est decime par moyenne de k valeurs. */
static void
note_start(int v, int addr, long len, int repeat, long sps)
{
	long n, k = 1, i, j, rate;
	unsigned long period;
	channel_stop(v);
	if(len <= 0 || sps <= 0) return;
	if(len <= 0x100) {
		n = (len + 1) & ~1L;
		if(muldiv(sps, n, len) > PAULA_MAX_RATE) {
			n = (long)muldiv(PAULA_MAX_RATE, len, sps) & ~1L;
			if(n < 2) n = 2;
		}
		rate = (long)muldiv(sps, n, len);
		period = rate ? paula_clock / rate : 65535;
	} else {
		k = (sps + PAULA_MAX_RATE - 1) / PAULA_MAX_RATE;
		n = ((len + k - 1) / k + 1) & ~1L;
		period = muldiv(paula_clock, k, sps);
	}
	if(period < 124) period = 124;
	if(period > 65535) period = 65535;
	sample_size[v] = n;
	if(!(sample_buf[v] = AllocMem(n, MEMF_CHIP))) return;
	for(i = 0; i < n; i++) {
		long a, b, sum = 0, cnt;
		if(len <= 0x100) {
			/* moyenne des valeurs de la source couvertes par ce point */
			a = i * len / n;
			b = (i + 1) * len / n;
		} else {
			a = i * k;
			b = a + k;
		}
		if(b <= a) b = a + 1;
		if(b > len) b = len;
		if(a >= len) a = len - 1;
		for(j = a, cnt = 0; j < b; j++, cnt++) sum += ram[(addr + j) & 0xffff];
		if(!cnt) sum = ram[(addr + a) & 0xffff], cnt = 1;
		sample_buf[v][i] = (UBYTE)(sum / cnt) ^ 0x80; /* non signe -> signe */
	}
	HW->aud[v].ac_ptr = (UWORD *)sample_buf[v];
	HW->aud[v].ac_len = (UWORD)(n / 2);
	HW->aud[v].ac_per = (UWORD)period;
	HW->aud[v].ac_vol = 0;
	HW->dmacon = DMAF_SETCLR | DMAF_MASTER | (DMAF_AUD0 << v);
	if(!repeat) {
		/* Paula a pris l'adresse de depart : on la pointe sur le silence pour jouer une fois */
		wait_lines(6);
		HW->aud[v].ac_ptr = (UWORD *)silence;
		HW->aud[v].ac_len = 1;
	}
	playing[v] = 1;
}

/* Fait avancer les voix du temps ecoule et met a jour Paula */
static void
audio_tick(void)
{
	struct EClockVal ev;
	int v;
	ULONG dt;
	ReadEClock(&ev);
	dt = ev.ev_lo - last_lo; /* sur 32 bits : largement assez entre deux images */
	last_lo = ev.ev_lo;
	audio_update((long)muldiv(dt, AUDIO_RATE, eclock_freq));
	if(!audio_ok) return;
	for(v = 0; v < AUDIO_VOICES; v++) {
		int addr, repeat, lvol, rvol, vol;
		long len, sps;
		int ser = audio_serial(v);
		if(!audio_sample(v, &addr, &len, &repeat, &sps, &lvol, &rvol)) {
			if(playing[v]) channel_stop(v);
			cur_serial[v] = ser;
			continue;
		}
		if(ser != cur_serial[v] || !playing[v]) {
			cur_serial[v] = ser;
			note_start(v, addr, len, repeat, sps);
			if(!playing[v]) continue;
		}
		/* canaux 0 et 3 a gauche, 1 et 2 a droite ; 32 : deux voix par cote ne saturent pas */
		vol = (v == 0 || v == 3 ? lvol : rvol) * 32 / 255;
		HW->aud[v].ac_vol = (UWORD)vol;
	}
}

/* ---- Ecran ---- */

/* Chaque couleur varvara est un quartet de r, g et b : l'OCS en garde 4 bits, tels quels */
static void
apply_palette(void)
{
	int i, shift;
	if(!screen) return;
	for(i = 0, shift = 4; i < 4; i++, shift ^= 4) {
		int r = (dev[0x8 + i / 2] >> shift) & 0xf;
		int g = (dev[0xa + i / 2] >> shift) & 0xf;
		int b = (dev[0xc + i / 2] >> shift) & 0xf;
		SetRGB4(&screen->ViewPort, i, r, g, b);
	}
}

static int
screen_open(void)
{
	int plane_size, i;
	scr_w = hires ? 640 : 320;
	scr_h = GfxBase->NormalDisplayRows;
	if(scr_h > VID_MAXROWS) scr_h = VID_MAXROWS;
	plane_size = (scr_w >> 3) * scr_h;
	memset(chipmem, 0, 2 * VID_BYTES);
	for(i = 0; i < 2; i++) {
		InitBitMap(&bms[i], 2, scr_w, scr_h);
		bms[i].Planes[0] = cb[i];
		bms[i].Planes[1] = cb[i] + plane_size;
	}
	front = 0;
	need_sync = 0;
	screen = OpenScreenTags(NULL, SA_Width, scr_w, SA_Height, scr_h, SA_Depth, 2,
		SA_BitMap, (ULONG)&bms[0], SA_Type, CUSTOMSCREEN | CUSTOMBITMAP,
		SA_DisplayID, hires ? HIRES_KEY : LORES_KEY, SA_Quiet, TRUE, SA_ShowTitle, FALSE,
		SA_Draggable, FALSE, TAG_DONE);
	if(!screen) return 0;
	win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)screen, WA_Left, 0, WA_Top, 0,
		WA_Width, scr_w, WA_Height, scr_h, WA_Borderless, TRUE, WA_Backdrop, TRUE,
		WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_ReportMouse, TRUE, WA_SimpleRefresh, TRUE,
		WA_NoCareRefresh, TRUE,
		WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEMOVE | IDCMP_MOUSEBUTTONS, TAG_DONE);
	if(!win) {
		CloseScreen(screen);
		screen = NULL;
		return 0;
	}
	SetPointer(win, blank_ptr, 1, 1, 0, 0);
	return 1;
}

static void
screen_close(void)
{
	if(win) CloseWindow(win);
	if(screen) CloseScreen(screen);
	win = NULL;
	screen = NULL;
}

/* ---- Date et heure (DateStamp, heure locale) ---- */

static const int cum_days[2][13] = {
	{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365},
	{0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366}};

/* Appele par core/dev.c (UXN_OWN_DATETIME) : jours depuis le 1er janvier 1978 */
void
frontend_localtime(struct tm *tm)
{
	struct DateStamp ds;
	long days, y = 1978, yd, m, leap;
	DateStamp(&ds);
	days = ds.ds_Days;
	tm->tm_wday = (int)(days % 7); /* le 1er janvier 1978 etait un dimanche */
	for(;;) {
		leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		yd = leap ? 366 : 365;
		if(days < yd) break;
		days -= yd;
		y++;
	}
	for(m = 0; m < 11 && days >= cum_days[leap][m + 1]; m++) ;
	tm->tm_year = (int)(y - 1900);
	tm->tm_yday = (int)days;
	tm->tm_mon = (int)m;
	tm->tm_mday = (int)(days - cum_days[leap][m] + 1);
	tm->tm_hour = ds.ds_Minute / 60;
	tm->tm_min = ds.ds_Minute % 60;
	tm->tm_sec = ds.ds_Tick / 50;
	tm->tm_isdst = 0;
}

/* ---- Execution d'une ROM ---- */

static void
out_stdout(u8 c)
{
	fputc(c, stdout);
}

static void
out_stderr(u8 c)
{
	fputc(c, stderr);
}

/* Affiche l'ecran qui vient d'etre dessine (si quelque chose l'a ete) et fait dessiner dans l'autre */
static void
present(void)
{
	int back = front ^ 1;
	if(vid_ymax < 0 || !screen) return;
	pend_ymin = vid_ymin;
	pend_ymax = vid_ymax;
	vid_dirty_clear();
	screen->ViewPort.RasInfo->BitMap = &bms[back];
	ScrollVPort(&screen->ViewPort);
	front = back;
	vid_set_screen(cb[front ^ 1]);
	need_sync = 1;
}

/* Une fois le changement visible : l'ecran cache recoit les lignes de l'image precedente */
static void
sync_back(void)
{
	int lb = scr_w >> 3, plane = lb * scr_h, y0 = pend_ymin, y1 = pend_ymax, p;
	if(!need_sync) return;
	need_sync = 0;
	if(y1 >= scr_h) y1 = scr_h - 1;
	if(y0 > y1) return;
	for(p = 0; p < 2; p++)
		CopyMem(cb[front] + p * plane + y0 * lb, cb[front ^ 1] + p * plane + y0 * lb, (y1 - y0 + 1) * lb);
}

static int
run_rom(const char *rom, int argc, char **argv)
{
	struct vid_layout lay;
	struct EClockVal ev;
	int i, v;
	quit = 0;
	mods = kbd_pad = pad_sent = mbuttons = 0;
	for(v = 0; v < AUDIO_VOICES; v++) cur_serial[v] = playing[v] = 0;
	uxn_reset(0);
	on_stdout = out_stdout;
	on_stderr = out_stderr;
	on_palette = apply_palette;
	if(!dev_load(rom)) return 0;
	if(!screen_open()) {
		printf("Could not open the screen\n");
		return 0;
	}
	vid_layout_planar(&lay, scr_w, scr_h, 2);
	vid_init(cb[1], &lay); /* le noyau dessine dans l'ecran cache */
	dev_boot(argc > 0);
	apply_palette();
	mx = vid_w / 2;
	my = vid_h / 2;
	ReadEClock(&ev);
	last_lo = ev.ev_lo;
	uxn_eval(0x100);
	for(i = 0; i < argc; i++)
		console_send_arg(argv[i], i == argc - 1);
	present();
#ifdef FPS_REPORT
	{ struct EClockVal e0; ReadEClock(&e0); fps_t0 = e0.ev_lo; fps_n = 0; }
#endif
	while(!dev_halted() && !quit) {
		WaitTOF();
		sync_back();
		poll_events();
		sync_pad();
#ifdef FPS_REPORT
		{ struct EClockVal a, b; ReadEClock(&a); screen_frame(); ReadEClock(&b); fps_sf += b.ev_lo - a.ev_lo; }
#else
		screen_frame();
#endif
		audio_tick();
		present();
#ifdef FPS_REPORT
		fps_n++;
#endif
	}
#ifdef FPS_REPORT
	{ struct EClockVal e1; ReadEClock(&e1); fps_dt = e1.ev_lo - fps_t0; }
#endif
	for(v = 0; v < AUDIO_VOICES; v++)
		if(audio_ok) channel_stop(v);
	screen_close();
#ifdef FPS_REPORT
	printf("frames %d in %lu ms, screen_frame %lu ms\n", fps_n, (unsigned long)muldiv(fps_dt, 1000, eclock_freq), (unsigned long)muldiv(fps_sf, 1000, eclock_freq));
#endif
	dev_shutdown();
	if(dev[0xf] & 0x7f) printf("Halted with code %02d\n", dev[0xf] & 0x7f);
	return 1;
}

/* ---- Selecteur de fichiers et demarrage ---- */

static int
open_libs(void)
{
	if(!(IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37))) return 0;
	if(!(GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37))) return 0;
	if(!(KeymapBase = OpenLibrary("keymap.library", 37))) return 0;
	AslBase = OpenLibrary("asl.library", 37); /* facultatif : sans lui il faut donner la ROM */
	return 1;
}

static void
close_libs(void)
{
	if(AslBase) CloseLibrary(AslBase);
	if(KeymapBase) CloseLibrary(KeymapBase);
	if(GfxBase) CloseLibrary((struct Library *)GfxBase);
	if(IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
}

/* ---- Menu texte : liste les tiroirs et les .rom du tiroir courant, on tape un numero ---- */

#define MENU_MAX 64
static char menu_names[MENU_MAX][32];
static char menu_isdir[MENU_MAX];

static int
menu_scan(void)
{
	BPTR lock = Lock((STRPTR) "", ACCESS_READ);
	struct FileInfoBlock *fib;
	int n = 0, i, j;
	if(!lock) return 0;
	fib = AllocDosObject(DOS_FIB, NULL);
	if(fib && Examine(lock, fib)) { /* un seul passage : chaque Examine relit le dossier, lent sur disquette */
		while(n < MENU_MAX && ExNext(lock, fib)) {
			int l = strlen((const char *)fib->fib_FileName);
			const char *e = (const char *)fib->fib_FileName + l - 4;
			if(l >= 32) continue;
			if(fib->fib_DirEntryType > 0 && strcmp((const char *)fib->fib_FileName, "S") && strcmp((const char *)fib->fib_FileName, "s")) {
				strcpy(menu_names[n], (const char *)fib->fib_FileName);
				menu_isdir[n++] = 1;
			} else if(fib->fib_DirEntryType < 0 && l > 4 && (e[0] == '.') && (e[1] | 32) == 'r' && (e[2] | 32) == 'o' && (e[3] | 32) == 'm') {
				strcpy(menu_names[n], (const char *)fib->fib_FileName);
				menu_isdir[n++] = 0;
			}
		}
	}
	for(i = 1; i < n; i++) { /* tiroirs d'abord (insertion stable) */
		char nm[32], d = menu_isdir[i];
		strcpy(nm, menu_names[i]);
		for(j = i; j > 0 && menu_isdir[j - 1] < d; j--) {
			strcpy(menu_names[j], menu_names[j - 1]);
			menu_isdir[j] = menu_isdir[j - 1];
		}
		strcpy(menu_names[j], nm);
		menu_isdir[j] = d;
	}
	if(fib) FreeDosObject(DOS_FIB, fib);
	UnLock(lock);
	return n;
}

static void
text_menu(void)
{
	char line[16];
	int n, i, k;
	BPTR start = CurrentDir(0), cur;
	CurrentDir(start); /* on ne change de tiroir que par CurrentDir : on le remet en sortant */
	cur = start;
	for(;;) {
		int depth_up = 0;
		puts("\nReading...");
		n = menu_scan();
		puts("\nUXN - choose a ROM   (name/ = drawer)");
		for(i = 0; i < n; i += 2) {
			printf(" %2d %-16s%s", i + 1, menu_names[i], menu_isdir[i] ? "/" : " ");
			if(i + 1 < n) printf("  %2d %s%s", i + 2, menu_names[i + 1], menu_isdir[i + 1] ? "/" : "");
			printf("\n");
		}
		if(!n) puts(" (no ROM here)");
		{
			BPTR par = ParentDir(cur);
			if(par) {
				UnLock(par);
				depth_up = 1;
			}
		}
		printf("\nNumber + Return to run/open%s, Return alone to quit: ", depth_up ? ", 0 = parent drawer" : "");
		fflush(stdout);
		if(!fgets(line, sizeof line, stdin)) break;
		k = atoi(line);
		if(k == 0 && line[0] == '0' && depth_up) {
			BPTR par = ParentDir(cur);
			if(par) {
				CurrentDir(par);
				if(cur != start) UnLock(cur);
				cur = par;
			}
			continue;
		}
		if(k < 1 || k > n) {
			if(line[0] == '\n' || line[0] == 0 || line[0] == 'q') break;
			continue;
		}
		if(menu_isdir[k - 1]) {
			BPTR sub = Lock((STRPTR)menu_names[k - 1], ACCESS_READ);
			if(sub) {
				CurrentDir(sub);
				if(cur != start) UnLock(cur);
				cur = sub;
			}
			continue;
		}
		if(!run_rom(menu_names[k - 1], 0, NULL)) printf("Could not load %s\n", menu_names[k - 1]);
	}
	CurrentDir(start);
	if(cur != start) UnLock(cur);
}

int
main(int argc, char **argv)
{
	static struct timerequest timer_io;
	struct EClockVal ev;
	int ret = 0, direct;
	char path[256];
	struct FileRequester *fr = NULL;
	if(argc > 1 && !strcmp(argv[1], "-h")) {
		hires = 1;
		argc--;
		argv++;
	}
	direct = argc > 1;
	if(!open_libs()) {
		puts("UXN needs AmigaOS 2.0 or later");
		close_libs();
		return 20;
	}
	if(OpenDevice((STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)&timer_io, 0)) {
		puts("Could not open timer.device");
		close_libs();
		return 20;
	}
	TimerBase = timer_io.tr_node.io_Device;
	eclock_freq = ReadEClock(&ev);
	chipmem = AllocMem(2 * VID_BYTES, MEMF_CHIP | MEMF_CLEAR);
	cb[0] = chipmem;
	cb[1] = chipmem + VID_BYTES;
	blank_ptr = AllocMem(12, MEMF_CHIP | MEMF_CLEAR);
	if(!chipmem || !blank_ptr) {
		puts("Out of chip memory");
		ret = 20;
	} else {
		audio_open();
		if(direct) {
			if(!run_rom(argv[1], argc - 2, argv + 2)) {
				printf("Could not load %s\n", argv[1]);
				ret = 10;
			}
		} else {
			/* sans asl.library (disquette sans Workbench) : menu texte dans la console */
			if(!AslBase) text_menu();
			/* selecteur de fichiers : revient apres chaque ROM, Annuler quitte */
			else fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (ULONG) "UXN - choose a ROM",
				ASLFR_InitialPattern, (ULONG) "#?.rom", ASLFR_DoPatterns, TRUE, TAG_DONE);
			while(fr && AslRequest(fr, NULL)) {
				strncpy(path, (const char *)fr->fr_Drawer, sizeof path - 1);
				path[sizeof path - 1] = 0;
				AddPart((STRPTR)path, fr->fr_File, sizeof path);
				if(!run_rom(path, 0, NULL)) printf("Could not load %s\n", path);
			}
		}
	}
	if(fr) FreeAslRequest(fr);
	audio_close();
	if(blank_ptr) FreeMem(blank_ptr, 12);
	if(chipmem) FreeMem(chipmem, 2 * VID_BYTES);
	CloseDevice((struct IORequest *)&timer_io);
	close_libs();
	return ret;
}
