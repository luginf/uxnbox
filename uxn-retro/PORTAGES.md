# Portages d'uxn : notes de réflexion

Notes du 2026-12-07 sur d'autres machines que l'Atari ST. Tout est estimation tant qu'il n'y a pas
de mesure. Je n'ai pas cherché si un portage existe déjà pour ces machines.

## Organisation du code

```
core/    uxn.c dev.c vid.c file.c audio.c   portable, partagé par tous les portages en C
atari/   st.c                               frontend Atari ST (UXN.PRG)
amiga/   amiga.c                            frontend Amiga (UXN.AMI)
tests/   harness + comparaison à uxn11      tourne sur l'hôte, sans fenêtre ni son
```

Le rendu des sprites (`core/vid.c`) ne connaît que `struct vid_layout` : nombre de plans utilisés
(1 ou 2), taille maximale, octets par ligne, pas entre groupes de 16 pixels, décalage du plan 1.
`vid_layout_st()` décrit l'écran entrelacé de l'ST, `vid_layout_planar()` des plans séparés
(Amiga). `make host-test` compare les deux dispositions à la référence uxn11 (ST : 640x200,
320x200, mono ; plans séparés : 640x256, 320x256, 640x512 entrelacé). La taille de la mémoire
vidéo se règle à la compilation (`-DVID_BYTES`, `-DVID_MAXROWS`).

## Outils installés (hors dépôt)

Dans `/media/eric/sauvegardes/claude-tools/` :

- `m68k-amigaos-gcc/` : gcc 16.2.1 pour AmigaOS (bebbo), NDK, libnix. `make amiga` l'utilise.
- `amiberry-src/build/amiberry` : émulateur Amiga (Amiberry 7.1.1), pour tester.
- `amiga-roms/` : kick31.rom, kick35.rom.

## Atari ST : C contre assembleur 68000

Étude du 2026-12-08. Mesures sous Hatari 2.6 (ST 8 MHz, TOS 1.04, mode cycle exact), horloge
`_hz_200` de l'émulation. **Pas de matériel réel** : à confirmer sur un vrai ST. Hatari tournait en
`--fast-forward` ; la même mesure sans (STACK et SIEVE) donne les mêmes ticks à un près.

### Ce qui a été fait

- `atari/bench.c` : banc d'essai sans GEM (`make bench`). Évalue une ROM N fois, ou N images d'une ROM
  avec rendu en mémoire, affiche les ticks et une somme de contrôle de `ram`, des piles, de `dev` et
  de l'écran. Une pseudo-ROM `@vid` mesure remplissage et tuiles. Mode d'emploi dans `tests/bench/README.md`.
- `tests/bench/*.tal` : micro-bancs (pile, mémoire, appels, 16 bits), un crible d'Ératosthène, et
  `opctest` de uxn11 (test des opcodes).
- `core/uxn68k.S` : `uxn_eval` complet en assembleur 68000, **généré** par `tools/gen68k.py` (256 opcodes
  = 32 opérations x 8 modes). Piles en registres (indices d'octet qui bouclent comme en C), pc en
  pointeur, table de saut de 256 longs, accès mémoire à l'octet seulement (pas d'erreur d'adresse
  sur adresse impaire). `-DUXN_ASM` exclut `uxn_eval` de `core/uxn.c`.
- `core/vid68k.S` (`-DVID_ASM`) : remplissage du fond par paires de colonnes en écritures de 32 bits,
  et tuile 8x8 1 bit (fond, colonne alignée, couleur 0 opaque, ST) en 8 lignes déroulées. Les autres
  cas restent en C.
- **Blitter :** non utilisé. Le blitter n'existe pas sur l'ST de base (STE, Mega ST, TT, Falcon seulement) et la composition à trois couches
  (fond, premier plan, écran) ne s'exprime pas en une seule opération de blitter ; le gain reste à la main sur le 68000.
- `make asm` construit `UXN-ASM.PRG`. Le C reste la version par défaut (`UXN.PRG`).

### Résultats

Opérations uxn par seconde (entre parenthèses : cycles 68000 par opcode, sur 8 MHz).

| Banc | C `-O2` | C `-O3` | C, `sp` en locales | ASM |
|---|---|---|---|---|
| stack (pile 8 bits) | 36,8 k (217) | idem | 42,2 k (190) | **67,4 k (119)** |
| mem (LDA, STA, LDZ) | 26,0 k (307) | idem | 29,1 k (275) | **46,7 k (171)** |
| call (JSI, JSR2) | 30,7 k (260) | idem | 35,0 k (229) | **62,1 k (129)** |
| alu16 (opérations 16 bits) | 22,9 k (349) | idem | 24,8 k (322) | **46,8 k (171)** |
| sieve (crible, 436 k opcodes) | 24,2 k (331) | idem | 26,4 k (303) | **40,8 k (196)** |

L'assembleur est 1,7 à 2,0 fois plus rapide que le C actuel, et 1,55 à 1,9 fois plus rapide que le C
amélioré (compilation `-O3` : aucun gain, mêmes ticks ; `sp[]` gardé en variables locales dans
`uxn_eval` : 8 à 13 %, variante d'essai jetable qui n'est pas dans le dépôt mais gagnerait aussi
l'Amiga et le DOS).
`opctest` passe, et toutes les sommes de contrôle sont identiques entre les versions C et ASM.

**Casse-briques (`breakout.rom`), 30 images, 3150 opcodes par image :**

| Version | ms par image | images/s |
|---|---|---|
| C actuel | 337 | 3,0 |
| C sans rendu (interpréteur et périphériques seuls) | 125 | |
| ASM interpréteur seul | 289 | 3,5 |
| + remplissage du fond en ASM | 245 (mesuré avant la correction des sauts) | 4,1 |
| + tuile en ASM | 171 | 5,9 |
| + rectangles alignés en un appel, table de fusion, opcodes d'octet les plus fréquents à la main | **142** | **7,0** |

### Conclusions

1. **L'interpréteur n'est pas le principal coût du casse-briques : le rendu l'est** (63 % du temps de
   l'image en C, soit 212 ms : un remplissage plein écran 160x120 coûte 71 ms, une tuile alignée
   environ 1,6 ms). Porter `uxn_eval` seul fait passer l'image de 337 à 289 ms (1,17 fois).
   Pour un jeu, il faut porter les deux.
2. Un port de `vid_fill` et `vid_tile` coûte moins cher que l'interpréteur et rapporte plus. Il ne
   gagne pas seulement par l'assembleur : écritures 16 et 32 bits et suppression des tables
   (`col_off`) y comptent aussi, et pourraient en partie se faire en C.
3. Il reste de la marge, **non mesurée** : l'interpréteur généré est naïf (chaque opcode passe par des
   registres temporaires). En écrivant à la main les 15 opcodes les plus fréquents (LIT, DUP, ADD,
   JSI, JCI, STA, LDA, DEO...) avec des instructions mémoire-registre et des accès mot quand l'adresse
   est paire, 80 à 100 cycles par opcode semblent atteignables (aujourd'hui 118 à 192). Le préambule
   de `vid_tile` (table de fusion) est encore en C et pèse environ 0,8 ms par tuile.
4. Le même `uxn68k.S` sert l'Amiga (68000 aussi) : il compile avec `m68k-amigaos-gcc`
   (`-DUXN_ASM -DVID_ASM`, `vid68k.S` se désactive de lui-même car `p1 != 2`), **mais n'a pas été
   exécuté** sous Amiberry. Le DOS (x86) garde le C.

### Suite : Defender, tuile générale, opcodes 16 bits (2026-12-08, soir)

Demande : mesurer Defender (jeu réellement utilisé) et étudier le portage des tuiles non alignées et en 2 bits.
Defender n'utilise pas le chemin rapide de la première version (ses tuiles sont en 1 bit mais non opaques,
fusion 5) : seul l'interpréteur et le remplissage en profitaient.

- `vid_tile_gen` (`core/vid68k.S`) : une seule routine pour toutes les tuiles entièrement visibles (ST, basse
  et moyenne résolution) : 1 ou 2 bits, fond ou premier plan, toutes fusions, retournements, aligné ou non.
  Chaque plan de sortie est une fonction à 4 coefficients des deux bits du pixel (`K ^ (A&c0) ^ (B&c1) ^
  (C&c0&c1)`, table `tile_coef` calculée à `vid_init`), ce qui évite les tests par couleur. Toutes les
  combinaisons de `ctrl` (256) à des positions alignées ou non sont dans `@vid` : sommes identiques au C.
- Opcodes 16 bits en assembleur à la main (INC2, NIP2, DUP2, SWP2, OVR2, ROT2, ADD2, SUB2, AND2, ORA2, EOR2,
  EQU2, NEQ2, GTH2, LTH2, LDA2, STA2, JMP2, JCN2, STH2) avec accès mot quand l'indice de pile est pair (sinon
  repli sur le code général). `ram` et `stk` sont donc alignés sur une adresse paire. Defender : 24 % des
  opcodes sont LIT2, 17 % LIT, le reste surtout des opérations 16 bits.

Mesures sous Hatari (sommes de contrôle identiques entre C et ASM à chaque fois) :

| Charge | C | ASM | Gain |
|---|---|---|---|
| Defender, 60 images, partie scriptée (Start, tir, déplacements) | 336 ms/image | 138 ms/image (7,2 images/s) | 2,4 |
| Defender, écran-titre | 232 ms/image | 94 ms/image | 2,5 |
| Casse-briques | 337 ms/image | 134 ms/image (7,5 images/s) | 2,5 |
| Tuiles de `@vid` (87 tuiles, mélange aligné, décalé, retourné) | 2,8 ms/tuile | 1,6 ms/tuile | 1,8 |
| stack / mem / call / alu16 / crible (ticks, C contre ASM) | 456 / 409 / 493 / 841 / 3610 | 200 / 162 / 210 / 321 / 1477 | 2,3 à 2,6 |

Constat : la tuile générale est environ 1,8 fois plus rapide que le C (1,6 ms), pas 10 fois : chaque ligne fait
une vingtaine d'instructions de calcul des bits, puis deux octets chacun en lecture-modification-écriture sur
4 plans (cible et recomposition de l'écran), en adressage indexé. Sans l'interpréteur, Defender passe encore
environ 65 % de son temps dans l'interpréteur et les périphériques : le prochain gain vient de là (LIT2 et LIT
font 40 % des opcodes de Defender ; le dispatch coûte environ 48 cycles par opcode et ne se réduit presque pas),
ou d'une approche différente (précompilation des ROM en 68000).

### Limites de la version assembleur

- `pc` et les adresses de `LDR`/`STR` ne bouclent pas à 64 Ko (le C le fait) : un programme qui
  s'exécute en 0xffff, ou lit en travers de la fin de la RAM avec `LDR2`/`STR2`, se comporterait autrement.
  Les sauts de 16 bits (`JCI`, `JMI`, `JSI`) bouclent bien : une première version les traitait comme
  signés sur 16 bits, ce qui cassait les sauts de plus de 32 Ko ; `tests/bench/far.tal` les couvre.
- `make host-test` ne couvre pas le code 68000 (il tourne sur x86). La validation de l'ASM est
  celle de `tests/bench` sous Hatari : `opctest`, sommes de contrôle identiques entre C et ASM sur
  9 charges (dont le rendu en basse et moyenne résolution), et le vrai `UXN-ASM.PRG` lancé sous
  Hatari affiche correctement le casse-briques (basse résolution seulement).
- Les modifications `-DUXN_ASM` / `-DVID_ASM` sont sans effet sur les autres portages (C inchangé,
  `make host-test` passe).

## Amiga

Faisable, et plus simple que l'ST. Le 68000 est le même (7 MHz en PAL contre 8 MHz), donc si
l'ST tient la cadence l'A500 aussi, et l'A1200 (68020) aura de la marge.

| Point | ST | Amiga |
|---|---|---|
| Son | YM2149, carrés et bruit | Paula : 4 canaux 8 bits en DMA. Les échantillons Varvara se jouent tels quels, période = hauteur, volume 0-64 pour l'ADSR (mise à jour à chaque image). Voix 0 et 3 à gauche, 1 et 2 à droite. Échantillons en mémoire chip. |
| Clavier | pas de relâchement des touches | appui et relâchement, donc A + flèche propre |
| Souris, manette | souris IKBD, manette non lue | souris native, ports joystick (2 boutons) |
| Vidéo | 320x200 | 640x256 hires 2 plans, ou 640x512 entrelacé (scintille) |
| Couches | composition logicielle | double playfield matériel possible : fond et premier plan sans composition (couleur 0 transparente). Optimisation pour plus tard. |
| Copies, remplissages | CPU | blitter |

État : le frontend existe (`amiga/amiga.c`, `make amiga`), voir le README pour l'utilisation et ce
qui a été vérifié sous Amiberry (écran, souris, clavier, audio à 440 Hz). Choix et pièges :

- Écran Intuition en 2 plans (BitMap dont les plans pointent dans un seul bloc chip, plan 1 juste
  après le plan 0). Par défaut 320x256 : en 640x256 non entrelacé les pixels sont deux fois plus
  hauts que larges, donc les cercles deviennent des ellipses. Reste à faire : 640x512 entrelacé
  (pixels carrés, mais scintille) et le double playfield matériel.
- `localtime` de libnix ouvre `locale.library` avant `main` et fait échouer le programme sans elle
  (absente d'AmigaOS 2.0, et de l'image de test sans Workbench). L'heure vient donc de `DateStamp`
  (`-DUXN_OWN_DATETIME`, `frontend_localtime`).
- La libgcc de cette chaîne n'a pas `__muldi3` ni `__divdi3` : `muldiv()` (core/audio.c) fait
  a * b / c sur 64 bits avec des entiers de 32 bits, testée contre l'hôte (`tests/muldiv_test.c`).
- `audio.device` : `OpenDevice` réserve les canaux ; `ADCMD_ALLOCATE` en plus bloquait le
  démarrage. Il faut `ADIOF_NOWAIT`.
- Reste à faire : manette et ASL à essayer, NTSC, matériel réel, mesure de vitesse sur un 68000 à 7 MHz.

## Super Nintendo (SNES)

Faisable sur le papier, plus dur que l'Amiga. Les 128 Ko de WRAM suffisent largement :

| Poste | Taille |
|---|---|
| RAM uxn | 64 Ko (un banc entier, accès en adressage long) |
| Piles, variables | environ 1 Ko |
| Copie des tuiles de deux couches 256x224 (896 tuiles x 16 octets x 2) | environ 28 Ko |
| Reste | environ 35 Ko (banques d'expansion impossibles) |

**Ce qui s'y prête bien**

- Le mode 0 donne quatre fonds de 2 bits par pixel, couleur 0 transparente. Deux fonds = les
  deux couches Varvara, sans framebuffer ni composition : fond = BG2, premier plan = BG1. La
  table des tuiles est fixe (la tuile n à la case n), on ne modifie que les données des tuiles.
- La manette (flèches, A, B, Start, Select) correspond exactement au contrôleur Varvara, mieux
  que sur l'ST. Souris SNES possible.
- La VRAM tient : 2 x 14 Ko de tuiles + 2 x 2 Ko de tables, sur 64 Ko.

**Ce qui coûte cher**

- **Mise à jour de la VRAM** : uniquement par DMA pendant le blanking vertical, quelques Ko par
  image. Il faut garder la copie des tuiles en WRAM et ne transférer que les tuiles modifiées
  (suivi des tuiles sales). Un écran entièrement redessiné prend plusieurs images.
- **Pas de langage haut niveau correct** : les compilateurs C pour 65816 sont faibles
  (PVSnesLib) et llvm-mos ne cible pas le 65816. Il faut réécrire le cœur en assembleur
  (ca65 ou WLA-DX), environ 1500 lignes, avec la table des opcodes générée par script. Presque
  aucun code partagé avec `core/` ; seuls les tests de comparaison à uxn11 se réutilisent
  (via un émulateur scriptable comme Mesen2).
- **Vitesse** : 65816 à 3,58 MHz au mieux. Estimation non mesurée : 50 à 80 cycles par opcode
  en assembleur soigné, soit 45 000 à 70 000 opcodes par seconde, du même ordre que l'ST en C.
  Les ROM légères (jeux simples, tracker) passeraient, pas les lourdes. La puce SA-1 (10,7 MHz)
  triplerait cela mais n'existe que dans quelques cartouches et émulateurs.
- **Audio** : le SPC700 a sa propre RAM de 64 Ko et lit du BRR (ADPCM 4 bits), pas du PCM 8 bits.
  Il faut un petit pilote SPC700, convertir en BRR les échantillons (les notes de 256 octets
  sont courtes) et les envoyer par les 4 ports d'échange. 8 voix matérielles pour 4 voix
  Varvara, ADSR matériel.
- **Pas de système de fichiers, de clavier, ni d'horloge** : périphérique `file` absent ou
  réduit à la SRAM de la cartouche, pas de `Controller/key`. Les ROM uxn seraient embarquées
  dans la ROM de la cartouche, avec un menu de sélection.
- **Taille d'écran** : 256x224 (239 en overscan) en pas de 8 pixels. Les ROM qui supposent
  512x320 ne conviennent pas ; celles qui fixent leur propre taille (ST, DS) conviennent.

Verdict : réalisable, mais c'est un projet à part entière (nouvelle base de code en assembleur),
pas un frontend de plus. À envisager après l'Amiga et seulement pour le plaisir de la machine.

## DOS (VGA)

Le dossier `/tmp/uxn/uxn-vga` (copie du dépôt Uxn-VGA, derniers commits du 2022-01-03, 818 lignes)
est un portage pour Turbo C en mode réel. Il est trop ancien pour servir de base :

- Il suit l'ancienne API : objets `Device` et `uxn_port()`, pile de 256 octets par structure,
  table de fusion des sprites d'avant la spécification actuelle. Le coeur d'aujourd'hui
  (`core/uxn.c`, 16 ports par périphérique dans une page de 256 octets) est différent.
- Il dessine directement dans l'écran VGA : une seule couche, pas de premier plan transparent,
  mode 13h (320x200, 256 couleurs) seulement.
- Pas d'audio, pas de fichiers, pas de clavier ni de manette, souris par l'interruption 33h
  (le seul morceau réutilisable : `MOUSE.C` et `set_color`/`set_mode`).
- Turbo C en mode réel : `int` fait 16 bits, 64 Ko de segment, alors que `core/` suppose des
  `int` de 32 bits.

Meilleure voie : un nouveau frontend `dos/dos.c` sur le même `core/`, compilé avec DJGPP
(mode protégé 32 bits, `dirent` et `stat` disponibles, 386 minimum). Le point clé : les modes
VGA planaires 0Dh (320x200, 16 couleurs, 8000 octets par plan) et 12h (640x480, 38400 octets
par plan) sont exactement la disposition en plans séparés de `vid_layout_planar()`. On rend dans
deux tampons en RAM (plans 0 et 1, taille de plan = `p1`) et on les copie vers 0xA0000 avec le
masque d'écriture des plans (ports 3C4h/3C5h, registre 2) une fois par image. Pas besoin de
mode chunky ni de réécrire le rendu. Palette : ports 3C8h/3C9h (6 bits par canal). Entrées :
souris INT 33h, clavier IRQ 1 (appui et relâchement). Audio : Sound Blaster en DMA avec un
petit mélangeur logiciel à 4 voix (le coeur ne mélange rien : il faudrait rejouer les échantillons
avec `audio_sample()`), AdLib ou haut-parleur PC en repli. Test sans écran : DOSBox ou DOSBox-X.

**Fait** (2026-12-07) : `dos/dos.c`, compilé avec le DJGPP déjà présent dans `/opt/djgpp-x/djgpp`
(GCC 12.2.0, cible i586, `-march=i386`). Mode 12h par défaut, 0Dh avec `-l`. Copie des lignes
modifiées vers les plans 0 et 1. Clavier : crochet chaîné sur IRQ 1 (codes de touche, préfixes E0 et
E1, faux Maj ignorés), tampon du BIOS vidé à chaque image. Souris INT 33h. Son : Sound Blaster en
DMA auto-init de 2048 octets, position lue sur le compteur du DMA (aucune IRQ, masquée au PIC),
mixage de `audio_sample()`. Cadence 60 Hz par `uclock`. Vérifié sous DOSBox (voir README) ; pas sur
vraie machine. À faire : stéréo (SB Pro), AdLib.
Les géométries 640x480 et 320x200 sont dans `tests/run.sh`.

## Autres machines

Uxn demande environ 64 Ko pour la VM, deux piles, un écran de 2 bits par pixel et au moins
quelques MHz.

| Machine | Avis |
|---|---|
| Archimedes, RISC OS (ARM) | très bon : processeur plus rapide que le 68000, pixels chunky, son 8 bits échantillonné, pas de problème de plans |
| MS-DOS (VGA mode 13h) | le plus facile (DJGPP ou OpenWatcom), utile pour tester |
| Atari Falcon, TT | le code ST marche presque tel quel ; son DMA 16 bits (Falcon) |
| Sharp X68000 | 68000 à 10 MHz, YM2151 et ADPCM : bon pour le même code 68k |
| Macintosh 68k classique | mono 1 bit (tramage) ou Mac couleur, chaîne Retro68 |
| Game Boy Advance | possible en mode bitmap, 256 Ko d'EWRAM, son limité |
| Mega Drive | non : 64 Ko de RAM au total |
| C64, Atari 8 bits | non : trop lents et trop à l'étroit |

## Nom et visibilité

Le dossier s'appelait `uxntari` ; il s'appelle maintenant `uxn-retro` parce qu'il contient un cœur commun. Le nom `uxntari` reste
celui du portage Atari (`UXN.PRG`). Pour la recherche sur GitHub : la recherche de dépôts regarde
le nom, la description et les topics du dépôt (ici `luginf/uxnbox`), pas le README d'un sous-dossier.
Proposition : description du dépôt mentionnant « Uxn/Varvara emulator for Atari ST », topics
`uxn`, `varvara`, `atari-st`, `emulator`, `uxntal`, ou un dépôt séparé `uxntari`.
