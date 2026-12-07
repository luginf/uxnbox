# tools : Uxn/Varvara dans lugforth (une copie)

Ces fichiers sont une **copie** de `examples/system/varvara/` du dépôt [lugforth](https://github.com/luginf/lugforth), prise à son commit `1c1062c` (2026-12-07). L'amont reste dans lugforth et c'est là qu'on modifie ; rien n'est édité ici de façon indépendante. Pour mettre à jour, recopier depuis l'amont.

Ils permettent à [lugforth](https://github.com/luginf/lugforth) d'exécuter des ROM Uxn et d'assembler de l'Uxntal, sans autre outil Uxn :

| fichier | rôle |
|---|---|
| `launch.fs` | lanceur avec options (fenêtre ou terminal, zoom, taille d'écran, souris, son) ; exécute une `.rom`, ou une source `.tal` assemblée en mémoire |
| `varvara.fs` | exécute une ROM dans une fenêtre SDL2, comme `uxnemu` |
| `uxntal.fs` | un assembleur Uxntal (dialecte Drifblim) : mêmes ROM que `uxnasm`, octet pour octet |

`launch.fs` et `varvara.fs` chargent d'autres fichiers du même dossier, copiés aussi pour que les trois ci-dessus fonctionnent ici : `uxn.fs` (le processeur Uxn, le périphérique System, la sortie Console), `file.fs` (les deux périphériques File), `screen.fs` (Screen, Controller, Mouse), `audio.fs` (Audio, quatre canaux mixés en logiciel), `uxncli.fs` (exécution dans le terminal, comme `uxncli`), `varvara_rpi.fs` (la même machine pour les cartes sans système, chargée seulement là où SDL2 manque), `boot.rom` et `boot.tal` (la ROM affichée quand on n'en donne pas).

L'amont contient aussi les tests (`uxn_tests.fs`, `uxntal_tests.fs`), d'autres ROM de test et un README plus long : voir lugforth.

Pour resynchroniser depuis l'amont (depuis la racine de ce dépôt, `V` étant `examples/system/varvara` dans une copie de lugforth) :

    cp $V/{varvara,uxntal,launch,uxn,file,screen,audio,uxncli,varvara_rpi}.fs $V/boot.rom $V/boot.tal tools/

## Utilisation

Depuis la racine de ce dépôt, avec `lugforth` installé :

    lugforth tools/launch.fs roms/breakout.rom       # fenêtre
    lugforth tools/launch.fs -c une.rom              # terminal
    lugforth tools/launch.fs uxntal/breakout.tal     # assemble en mémoire et lance
    lugforth tools/uxntal.fs uxntal/breakout.tal sortie.rom   # assemble seulement
    lugforth tools/launch.fs -h                      # toutes les options

`uxntal/breakout.tal` donne les mêmes 697 octets avec cet assembleur et avec `uxnasm` (vérifié).

## Licence

Apache License 2.0, Copyright 2026 Luginfo10, comme dans l'en-tête de chaque fichier.
