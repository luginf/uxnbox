# uxn-retro: Uxn / Varvara emulators for the Atari ST, the Amiga and PC DOS

**uxn-retro is a set of emulators (virtual machines) for the [Uxn / Varvara](https://wiki.xxiivv.com/site/uxntal.html) platform that run natively on 16-bit retro computers**, over one shared C core:

- **uxntari, for the Atari ST** (and STe, TT, Falcon in compatible modes): `UXN.PRG`, built with `m68k-atari-mint-gcc`. Run Uxntal ROMs (`.rom`) on real Atari hardware or in an emulator such as Hatari.
- **UXN.AMI, for the Amiga** (OCS or later, AmigaOS 2.0 or later): built with `m68k-amigaos-gcc`.
- **UXN.EXE, for PC DOS** (386 or later, VGA): built with DJGPP, see the DOS section.

Both follow the current Uxn/Varvara specification (same behaviour as the uxn11 reference emulator).

Keywords: uxn, varvara, uxntal, emulator, virtual machine, Atari ST, uxntari, Amiga, 68000, TOS, EmuTOS, Hatari, Amiberry.

The machine-independent part (CPU, devices, sprite renderer) lives in `core/`. Each machine only has a small frontend: `atari/`, `amiga/` and `dos/`.

![Noodle running under uxntari, in Hatari](screenshot.png)

## Build

    make               # builds UXN.PRG (Atari ST)
    make amiga         # builds UXN.AMI (Amiga, needs m68k-amigaos-gcc, see AMIGA_BIN in the Makefile)
    make dos           # builds UXN.EXE (PC DOS, needs the DJGPP cross compiler, see DJGPP_BIN in the Makefile)
    make host-test     # core, devices and video against uxn11, on the host
    make audio-test    # audio against the old uxn reference code

`host-test` needs `gcc`, `python3`, `git` and `uxnasm`, and clones uxn11 for the official test roms and as reference. `audio-test` clones the old uxn repository.

## Usage (uxntari, Atari ST)

Copy `UXN.PRG` and some `.rom` files to the same directory (or floppy). Without argument, `UXN` lists the `*.rom` files of the current directory. Pick one with Up/Down and Return, or click it.

- `[ Low ]` / `[ Medium ]` buttons, or F3 / F4: low resolution (320x200, the default) or medium resolution (640x200). F1 and F2 are left to the ROMs.
- When the ROM ends, or Undo or F10 is pressed, you are back in the list. Undo or `[ Quit ]` returns to the desktop and restores the original resolution and palette.
- `UXN rom [args]` runs one ROM directly. Arguments are sent to the console device.
- High resolution (640x400 mono) is supported.

## Supported

| Device     | State |
|------------|-------|
| core       | complete, passes the official opctest |
| system     | colors, halt, debug, expansion (fill/copy, 16 banks of 64K allocated on demand, loaded from the end of the ROM) |
| console    | output, error, debug, arguments |
| screen     | pixel, fill, 1bpp and 2bpp sprites, layers, auto, resize (up to the hardware size) |
| controller | arrows, Home and Control/Alt/Shift (A, B, Select), typed keys |
| mouse      | fed by the IKBD |
| file       | complete except removal of directories |
| datetime   | complete |
| audio      | four voices on the YM2149 (see below) |

## Gamepad emulation (Atari ST)

The ST has no gamepad and a joystick has one button, so the Varvara controller is emulated by the keyboard. The mapping lives in the controller device, so it applies to every ROM, whatever it is: any ROM that reads `Controller/button` gets it, with nothing to configure per ROM. (The joystick ports are not read.)

| Varvara button | ST key |
|---|---|
| Up, Down, Left, Right | arrow keys |
| A | Control |
| B | Alt |
| Select | Shift (left or right) |
| Start | Home |

Other keys are sent as typed characters (`Controller/key`). Control, Alt and Shift are polled every frame, so chords such as A + arrow work. TOS reports Control + left / right as their own scan codes (0x73 / 0x74), and Shift + arrow with an ASCII digit; both are mapped back to the plain arrows. The ST keyboard does not report key releases for the arrows: see Limits.

## Amiga

`UXN.AMI` runs the same ROMs on an Amiga (OCS or later, AmigaOS 2.0 or later; built for a plain 68000). It is a second frontend over the shared `core/`: same CPU, devices and sprite renderer, checked against uxn11 by the host tests (separate-plane layout at 640x256, 320x256 and 640x512).

    UXN.AMI [-h] [rom.rom [args]]

`make amiga-run ROM=noodle.rom [HIRES=1]` starts it in Amiberry with a Kickstart-only machine (it prepares a scratch folder in `/tmp/claude`; paths of Amiberry and the Kickstart are variables of `amiga/run.sh`). In Amiberry, F12 opens its menu and releases the mouse.

Without a ROM, a file requester opens (or, if `asl.library` is missing, a numbered text menu of the `.rom` files of the current drawer) (`#?.rom`) and comes back after each ROM; Cancel quits. `-h` selects the 640x256 high-resolution screen; the default is 320x256 (near-square pixels; in 640x256 pixels are twice as tall as wide). Both are non-interlaced, 4 colors, with the Varvara palette set in 12-bit OCS colors.

| Varvara | Amiga |
|---|---|
| Up, Down, Left, Right | cursor keys, or joystick in port 2 |
| A, B | Control, Alt (either), or joystick fire 1, fire 2 |
| Select | Shift (either) |
| Start | Help |
| Mouse | the Amiga mouse (right button = Varvara right button) |
| typed keys | through the current keymap, so AZERTY and others work |
| quit the ROM | F10 or Right Amiga + Q, or Ctrl-C in the shell |
| Audio | Paula, 4 channels: voices 0 and 3 left, 1 and 2 right |

Sound: Varvara samples are played by Paula DMA. A single-cycle note is resampled so that Paula plays it at the right pitch; a sample faster than 24 kHz is decimated (average of k values). One-shot samples play once (the loop is pointed at silence). Envelope and volume are updated every frame (50 or 60 Hz), so very short attacks are stepped. Voices are panned hard by channel, as on any Amiga, so a voice does not follow its left/right volume nibbles.

Checked in Amiberry (68000, OCS, Kickstart 3.1, no Workbench, with both 2 MB chip RAM and a stock A500 map of 512K chip + 512K slow) with the screen demo, Noodle, a mouse and keyboard test ROM, and a recorded audio test (a 440 Hz note came out at 440 Hz with the expected envelope and duration). The calendar code behind the datetime device was compared with Python's `datetime` on 40000 days. Not checked: real hardware, Kickstart 2.0, NTSC, AGA/RTG, joystick; the ASL requester was checked only with the `asl.library` of a Workbench 2.1 disk on Kickstart 3.1 (it lists the ROMs and starts the chosen one), the 640x256 mode on screen, and speed: on an emulated 7 MHz 68000 Noodle takes tens of seconds to fill its canvas, so heavy ROMs will be slow.

## PC DOS

`UXN.EXE` (DJGPP, 32-bit protected mode) runs from a DOS prompt or DOSBox; a DJGPP program needs a DPMI host, so keep `CWSDPMI.EXE` next to it (the disk image has it). `UXN [-l] [-z 1|2|3] [rom.rom [args]]`: without a ROM, a text menu lists the `.ROM` files of the folder (Up/Down, Return, Esc; Z cycles the zoom).

- Video: VGA mode 12h, 640x480 (default), or 0Dh, 320x200 with `-l`. Each Varvara pixel is drawn as 2x2 screen pixels by default (`-z 1` for none, `-z 3` for 3x3; `-l` alone means `-z 1`), so the Varvara screen is 320x240 at the default zoom and a ROM cannot make it larger; use `-z 1` for big ROM screens. F2 changes the zoom (1, 2, 3) while a ROM runs, like F1 in uxnemu (F1 stays Start); the Varvara screen size is fixed at start (set by the starting zoom), so F2 only rescales the display and the picture is kept (cropped at top left when the zoom grows). F2 was checked in DOSBox (3, 1, 2). Zoom 2 was checked in DOSBox (picture and mouse position); 1 was checked before, 3 not. Varvara colours are the first 4 palette entries; the core draws into RAM planes and only the changed lines are copied to the VGA planes 0 and 1 each frame. 60 frames per second (timed with `uclock`).
- Keyboard: arrows, Ctrl = A, Alt = B, Shift = Select, F1 = Start, F10 = quit the ROM. Characters come from the BIOS buffer (so your DOS keyboard layout applies). Mouse: INT 33h driver, left, middle and right buttons.
- Sound: Sound Blaster (8-bit mono, 21.7 kHz, `BLASTER` variable, default A220 D1), the four voices mixed by the frontend from the note data; no IRQ is used, the DMA position is polled.
- Checked in DOSBox (SB16, under Xvfb): the text menu (Return runs the chosen ROM), `XO.ROM` and `BREAKOUT.ROM` in 640x480, `XO.ROM` with `-l` in 320x200, palette, keyboard (arrows, Ctrl, F10 back to the prompt), mouse pointer and click, and sound (a tone came out of the Sound Blaster at about 250 Hz before I corrected the DSP rate to its real 21739 Hz; the pitch was not measured again afterwards). The host test suite covers the 640x480 and 320x200 plane layouts against uxn11. Not checked: real hardware, a real 386, other sound cards, running under a Windows DOS box.

## Disk images

`make disks` (needs `mtools` and `python3`; it builds `UXN.PRG`, `UXN.AMI` and `UXN.EXE` first, and takes `CWSDPMI.EXE` from `CWSDPMI_DIR`) builds three floppy images in `dist/`, ready to attach to a release:

- `UXN-ST.st`: 720 KB Atari ST disk. No autoboot: double-click `UXN-ASM.PRG` (68000 assembly interpreter and renderer, about twice as fast) or `UXN.PRG` (C version) from the desktop to get the ROM selector (the example ROMs are in the `ROMS` folder: open it with Return, go back with Backspace). Checked in Hatari with TOS 1.04 for the C version (selector and `XO.ROM`); `UXN-ASM.PRG` checked with `breakout.rom`.
- `UXN-AMIGA.adf`: bootable 880 KB OFS disk (Kickstart 2.0 or later, no Workbench needed). Its `S/Startup-sequence` starts `UXN.AMI`, which (without `asl.library`, so without a Workbench) shows a text menu of the drawers and `.rom` files (the examples are in the `ROMS` drawer; `0` goes to the parent drawer): type a number and Return; F10 or Right Amiga + Q returns to the menu. Checked in Amiberry (Kickstart 3.1): it boots to the menu, opens `ROMS` and runs `DEFENDER.ROM`. The ADF is written by `tools/mkadf.py`, a small dependency-free OFS writer; its contents were read back with `unadf` and the boot block checksum matches the one of a real Workbench disk.

- `UXN-DOS.img`: 1.44 MB FAT12 disk, not bootable: start a DOS (or `imgmount a UXN-DOS.img -t floppy` in DOSBox) and run `UXN`. It holds `UXN.EXE`, `CWSDPMI.EXE` (unmodified, with its documentation, as its licence requires) and the ROMs in a `ROMS` folder (the menu lists folders as `[name]`: Return opens, Backspace goes up). Checked in DOSBox: the menu opens `ROMS` and runs `CCCC.ROM` from the mounted image.

All three contain the program, the licence files and four ROMs from this repository (`xo`, `xo5`, `defender` and `breakout`), plus a short readme.

## Speed

The core is portable C, not assembly, so heavy ROMs are slow on a stock 7 MHz 68000. Measured in Amiberry (A500: 68000, OCS, 512 KB chip + 512 KB slow RAM, Kickstart 3.1): `XO.ROM` and `XO5.ROM` are fine (about 100 Uxn instructions per frame), but `BREAKOUT.ROM` clears the screen and redraws 80 bricks every frame (about 3150 instructions and 87 sprites per frame) and ran at 1.7 frames per second before the changes below, 2.5 after. `DEFENDER.ROM` is of the same weight (about 1950 instructions, full-screen clear). Changes: faster whole-byte paths for fills and sprites in `core/vid.c`, and double buffering on the ST and the Amiga: the ROM draws into a hidden screen and the display is switched only when a frame is complete, so you no longer see the screen cleared and redrawn piece by piece (only lines changed by the last frame are copied back). A faster CPU (68020 or better, or an accelerated ST) helps a lot, an assembly interpreter would be the real fix. Not measured on a real machine, and not measured on the ST (checked in Hatari only for correctness). The DOS frontend is not affected: it copies only the changed lines of one frame to the VGA.

## Limits (Atari ST)

- The ST keyboard does not report key releases: an arrow is considered released a few frames after its last repeat.
- Expansion banks use ST memory (64K each, only when used). The console cannot start child processes.
- The ST has no sample playback. A note (sample of 256 bytes or less) is played as a square wave on the YM2149 at the right pitch, a longer sample (drums, voice) as a burst of noise with the right volume envelope. Voice 4 only sounds when voice 3 is idle. The timbre is an approximation.
- The key click and bell are turned off while UXN runs and restored on exit.
- Checked only in Hatari (TOS 1.04, GEMDOS hard drive; earlier an old EmuTOS floppy image): palette, sprites, selector, mouse, sound. After the move to `core/` and the English labels, the selector and the `[ Low ]` and `[ Medium ]` buttons were checked again with real clicks; the `[ Quit ]` click was not exercised (its columns match the on-screen text). Not checked: real hardware, STE/TT/Falcon, speed.

## Files

- `core/`: machine-independent code, shared by all ports. `uxn.c`: the core. `dev.c`: system, console, controller, mouse, datetime. `vid.c`: screen device and bitplane renderer (the plane layout is a parameter: interleaved for the ST, separate planes for the Amiga). `file.c`: file device. `audio.c`: audio model.
- `atari/st.c`: the ST frontend (video mode, palette, keyboard, IKBD mouse, YM2149, ROM selector, frame loop).
- `amiga/amiga.c`: the Amiga frontend (Intuition screen, keyboard, mouse, joystick, Paula audio, ASL file requester).
- `dos/dos.c`: the DOS frontend (VGA planes, IRQ1 keyboard, INT 33h mouse, Sound Blaster mixer, ROM menu).
- `tests/`: host test suite, including a check of the separate-plane renderer against uxn11.
- `PORTAGES.md`: notes (in French) on other targets: Amiga, SNES and others.

## License

BSD 2-Clause, see `LICENSE`. The parts derived from uxn/uxn11 stay under their MIT license, see `NOTICE`.

## Credits

- Based on the idea of **STuxn** by bartitsu59 (https://framagit.org/Bartitsu59/stuxn): a uxn implementation for the Atari ST that writes sprites straight into the bitplanes. This C code is a new implementation of that design, not a copy of its Pascal code.
- uxn and varvara are by Devine Lu Linvega and Hundred Rabbits. `uxn.c` follows the style of uxn11 and `audio.c` the audio code of the old uxn repository (MIT license, see `NOTICE`). The tests use uxn11 as reference.
