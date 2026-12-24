# Risc PC games (prototype)

Archimedes' Box emulates the Archimedes (A310 to A5000). About 40 games in
the game database were made for the Risc PC that came after it (its screen
modes, its VIDC20 or its StrongARM), so they can't run on those machines.
This folder lets Archimedes' Box play them on **RPCEmu**, a Risc PC emulator
(GPL 2), started as a separate program with the game already on its hard
disc.

## What's here

| | |
|---|---|
| `rpcemu/` | RPCEmu 0.9.5's source (from rpcemu-dev), with the changes in `archimedes-box-changes.diff` |
| `archimedes-box-changes.diff` | Lets Archimedes' Box give RPCEmu its folders: `ABOX_RPC_DATA` (settings, CMOS), `ABOX_RPC_ROMS`, `ABOX_RPC_PODULEROMS`, `ABOX_RPC_HOSTFS`; `ABOX_RPC_FULLSCREEN` starts it full-screen (Ctrl-End leaves); `ABOX_RPC_BEZEL` draws a bezel round the game in full screen (Archimedes' Box's "Acorn Risc PC", when bezels are on), with its DISK light lit while the hard disc, HostFS, CD-ROM or floppy is busy. Also lowers the CMake version it asks for (3.31 to 3.20) |
| `Modes` | The screen modes the Risc PC offers: our own monitor file, written by `tools/riscpc/make_modes.py` (VGA and VESA timings, each size at 50 to 100 Hz, as games such as Blurp ask for a mode at a set frame rate) |
| `cmos.ram` | A Risc PC CMOS set to boot from HostFS (RPCEmu's own, with HostFS as the boot filing system and boot on) |

## In a release

The program folder gets:

```
riscpc/rpcemu(.exe)      RPCEmu's recompiler build
riscpc/poduleroms/       hostfs,ffa  hostfsfiler,ffa  SyncClock,ffa (from rpcemu/riscos-progs/HostFS and SyncClock)
riscpc/Modes
riscpc/cmos.ram
roms/riscpc/             the player's own Risc PC ROM (RISC OS 3.50 or later)
```

No Risc PC ROM comes with it: as with the Archimedes ROMs, the player adds
their own. RISC OS 3.50 and 3.60 run on the ARM710 Risc PC; 3.70 and later on
the StrongARM one. With several ROMs in `roms/riscpc/`, the newest RISC OS 4 one
is used (RISC OS Select 5, 6.16, refuses older programs, so it's only used
when it's the only ROM there or the game asks for it), unless the game database gives the game a newest version that works
(`requires.riscos_max`, such as 3.71 for SimCity 2000). Tested: 3.50, 3.60,
3.70, 3.71, 4.02, and RISC OS Select 4.39 and 6.16 (whose 6MB ROMs RPCEmu also
boots; see TESTED.md).

## How a game starts (src/abox_riscpc.c)

1. The game is unpacked to `user/hostfs/Games/<folder>` as for any archive.
2. It's copied to `user/riscpc/hostfs/Games/<folder>` (the first time only,
   so saves stay), with `!System` from the Archimedes' hard disc and `Modes`.
   Any `!System` the game brings is merged into the Risc PC's, zipped ones
   too (AMCOG's CDs carry AMPlayer, RDSP and TimPlayer this way): those are
   unpacked once to `user/riscpc/unpack/`. A CD that holds only a zip (AMCOG's)
   is unpacked to the hard disc instead of going in the CD drive.
3. `!Boot` loads the System resources and the modes and starts the desktop
   with `Start`, which shows each of the game's programs (and those one
   folder down) to the Filer and runs
   the game (`boot.run` from the database when the program isn't the
   folder's first, as for Repton 1 ProAction's `!RPcRepton`).
   On RISC OS 3.50, `!Boot` also loads the Toolbox modules from `!System`,
   which RISC OS 3.60 has in its ROM (PRM 5a): programs made for 3.60 may
   not load them, or look for them in a folder no one set up (Abuse's
   `<Auto$Dir>`). Programs that check for the 3.60 window manager ("You need
   RISC OS 3.6 or better") need a 3.60 or later ROM: !System's newer window
   manager stops RISC OS 3.50's desktop.
4. RPCEmu starts with its folders under `user/riscpc/`. Started from a front
   end, Archimedes' Box waits for it and closes with it.

## Building RPCEmu (Linux)

```
apt-get install qt6-base-dev qt6-multimedia-dev cmake
cmake -S riscpc/rpcemu/src -B build-rpcemu -DCMAKE_BUILD_TYPE=Release
cmake --build build-rpcemu -j2
cp build-rpcemu/rpcemu-recompiler <program folder>/riscpc/rpcemu
```

## Changing discs

A game's discs go in drive 0 one after another. With a controller, hold
Select and press RB for the next disc or LB for the one before; RPCEmu's
window title says which disc is in for a few seconds. Holding Select and
Start for a second closes the Risc PC (as Ctrl-End's full-screen exit,
the game's save disc is copied back). Archimedes' Box asks RPCEmu through
a small file, `riscpc/request.txt` in your user folder, which RPCEmu's
window checks four times a second (`ABOX_RPC_REQUEST` names it).

## Not done yet

- Games that come as an archive of their program go on the Risc PC's hard
  disc; a CD, as an .iso, goes in its CD-ROM drive, which needs RISC OS
  3.60 or later as 3.50's ROM has no CD filing system.
- Discs of a set do change, but only from the controller (Select+RB next
  disc, Select+LB the one before, hold Select+Start for a second to leave)
  or RPCEmu's Disc menu: there's no in-game menu to pick one.
- The in-game menu, overlays and the picture settings: RPCEmu has its own
  window. (Controllers work: `src/abox_riscpc_pad.c` plays the game's
  layout as PC key presses and mouse moves, through XTest on Linux and
  SendInput on Windows; joystick actions do nothing, as the Risc PC has no
  joystick.)
- On Windows, RPCEmu builds only as its interpreter (its recompiler is for
  64-bit Linux and macOS, and 32-bit Windows), so games run slower there.
