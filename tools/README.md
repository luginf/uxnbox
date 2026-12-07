# tools: Uxn/Varvara in lugforth (a copy)

These files are a **copy** of `examples/system/varvara/` from the [lugforth](https://github.com/luginf/lugforth) repository, taken from its commit `1c1062c` (2026-12-07). The upstream stays in lugforth and is where changes are made; nothing here is edited independently. Copy again from upstream to update.

They let [lugforth](https://github.com/luginf/lugforth) run Uxn ROMs and assemble Uxntal, without any other Uxn tool:

| file | what it is |
|---|---|
| `launch.fs` | launcher with options (window or terminal, zoom, screen size, mouse, sound); runs a `.rom`, or a `.tal` source assembled in memory |
| `varvara.fs` | runs a ROM in an SDL2 window, like `uxnemu` |
| `uxntal.fs` | an Uxntal assembler (Drifblim dialect): gives the same ROMs as `uxnasm`, byte for byte |

`launch.fs` and `varvara.fs` load other files of the same folder, which are copied too so that the three above work here:

| file | what it is |
|---|---|
| `uxn.fs` | the Uxn CPU, System device, Console output |
| `file.fs` | the two File devices |
| `screen.fs` | Screen, Controller and Mouse devices |
| `audio.fs` | Audio devices (four channels mixed in software) |
| `uxncli.fs` | runs a ROM in the terminal, like `uxncli` |
| `varvara_rpi.fs` | the same machine for the bare-metal boards (only loaded where there is no SDL2) |
| `boot.rom`, `boot.tal` | the ROM shown when no ROM is given |

The upstream also has tests (`uxn_tests.fs`, `uxntal_tests.fs`), more test ROMs and a longer README: see lugforth.

To re-sync from upstream (from the root of this repository, `V` being `examples/system/varvara` in a lugforth checkout):

    cp $V/{varvara,uxntal,launch,uxn,file,screen,audio,uxncli,varvara_rpi}.fs $V/boot.rom $V/boot.tal tools/

## Use

From the root of this repository, with `lugforth` installed:

    lugforth tools/launch.fs roms/breakout.rom       # window
    lugforth tools/launch.fs -c some.rom             # terminal
    lugforth tools/launch.fs uxntal/breakout.tal     # assemble in memory and run
    lugforth tools/uxntal.fs uxntal/breakout.tal out.rom   # only assemble
    lugforth tools/launch.fs -h                      # all options

`uxntal/breakout.tal` assembles to the same 697 bytes with this assembler and with `uxnasm` (checked).

## Licence

Apache License 2.0, Copyright 2026 Luginfo10, as in the header of each file.
