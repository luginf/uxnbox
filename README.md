# uxnbox

Small projects around the [Varvara/Uxn](https://wiki.xxiivv.com/site/uxntal.html) platform by Hundred Rabbits. Français : [README-fr.md](README-fr.md).

| Folder | Contents |
|---|---|
| [`xo/`](xo/) | Tic-tac-toe, 3×3 and 5×5, against the computer (Uxntal) |
| [`defender/`](defender/) | Side-scrolling shoot'em up (Uxntal) |
| [`uxn-retro/`](uxn-retro/) | Uxn/Varvara emulators (virtual machines) for 16-bit retro computers, in C, over one shared core: **uxntari, for the Atari ST** (`UXN.PRG` included), and an Amiga port (`UXN.AMI`). |
| [`uxntal/`](uxntal/) | Uxntal sources of small programs (`breakout.tal`, a minimal Breakout); the ROMs built from them are in [`roms/`](roms/) |
| [`tools/`](tools/) | a copy of the lugforth Uxn/Varvara emulator and Uxntal assembler (`launch.fs`, `varvara.fs`, `uxntal.fs`), see its README |
| [`uxntracker/`](uxntracker/) | 4-voice tracker (AY square + SID-style instruments), reads and writes the `.cct` format of ChooChooTracker (Uxntal) |

## Tools at the root

| File | Description |
|---|---|
| `uxn11` | Graphical VM (X11), built from [`~rabbits/uxn11`](https://git.sr.ht/~rabbits/uxn11) |
| `uxn2` | Graphical VM (SDL2), source in `src/uxn2.c` (fork of [`~rabbits/uxn2`](https://git.sr.ht/~rabbits/uxn2) with `-2x` / `-3x` zoom options) |
| `uxncli` | Headless VM (terminal), built from [`~rabbits/uxncli`](https://git.sr.ht/~rabbits/uxncli) |
| `drifblim.rom` | Assembler for uxn11 / uxn2 (input and output files) |
| `drifloon.rom` | Assembler for uxncli (stdin to stdout) |

Each project is built with its own `Makefile`, which uses these tools (`../uxncli`, `../drifloon.rom`).

## Run a ROM

```sh
./uxn11 rom.rom
./uxn2 -2x rom.rom    # zoom x2 (-3x for x3)
```

## Assemble a .tal file

```sh
./uxn11 drifblim.rom source.tal output.rom                  # with a display
cat source.tal | ./uxncli drifloon.rom > output.rom         # headless (do not use 2>&1)
```

## Rebuild the VMs

```sh
cc -DNDEBUG -O2 -g0 -s src/uxn11.c -lX11 -lutil -o uxn11                                   # libx11-dev
cc $(sdl2-config --cflags) -DNDEBUG -O2 -g0 -s src/uxn2.c -o uxn2 $(sdl2-config --libs)    # libsdl2-dev
cc -DNDEBUG -O3 -g0 -s src/uxncli.c -o uxncli
```
