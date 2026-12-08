# Bancs d'essai du coeur uxn sur Atari ST

Mesure la vitesse de l'interpréteur et du rendu sous Hatari (ou sur un ST réel). Résultats et analyse :
section « Atari ST : C contre assembleur 68000 » de `PORTAGES.md`.

```sh
make bench            # BENCH.PRG (C) et BENCH-ASM.PRG (assembleur 68000)
```

`opctest.rom` s'assemble depuis `etc/opctest.tal` de uxn11 (non copié ici). Les `.rom` s'assemblent avec
`uxnasm x.tal x.rom`, `far.tal` doit donner 11 22 aa bb en page zéro.

Copier le `.PRG` et les `.rom` dans un dossier (noms en majuscules, 8.3), y écrire `JOBS.TXT` :

```
STACK.ROM 2 0
BREAK.ROM 0 30
@vid 10 0
```

Une ligne par essai : ROM, répétitions, images. Images = 0 : évalue `répétitions` fois le vecteur $100 ;
sinon appelle `screen_frame()` `images` fois avec un rendu en mémoire. `@vid` est une pseudo-ROM
(remplissages et tuiles). Pas de commentaires dans le fichier.

Lancer `BENCH.PRG` (sans argument : lit `JOBS.TXT`) ; le résultat s'ajoute à `RESULT.TXT` : ticks à 200 Hz et
somme de contrôle de l'état final. **Deux builds doivent donner la même somme.**
Hatari : `hatari --machine st --tos <tos104> --harddrive <dossier> --auto 'C:\BENCH.PRG'`.

Nombre d'opcodes par ROM (mesuré sur l'hôte avec un compteur) : stack 41987, mem 26627, call 37891,
alu16 48131 (par évaluation), sieve 435943, breakout 3149 par image.
`@vidm` : comme `@vid` en moyenne résolution.
