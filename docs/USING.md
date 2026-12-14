# Using ArcPlay

This page describes what works in the **current** build. Planned features are
in [ROADMAP.md](ROADMAP.md).

## 0. Get ArcPlay

Until the first public release, Windows builds come from the project's
automatic builds:

1. Open the repository's **Actions** tab and click the latest successful
   **Build** run.
2. Under **Artifacts**, download **ArcPlay-windows-x64** and unzip it
   anywhere (e.g. `C:\ArcPlay`). Avoid `C:\Program Files`, because ArcPlay
   saves settings next to the program.
3. The program is `arculator.exe` (it will be renamed `ArcPlay.exe` later).

## 1. Add your ROMs (one-time)

ArcPlay needs the Archimedes operating system ROM, just like a real machine.
It does not ship with one: use ROM files you own.

Put the ROM file(s) in the folder for that version, next to the program:

| Folder | Operating system | Used by profiles |
|---|---|---|
| `roms/riscos311/` | RISC OS 3.11 | `a3000` (default), `a3010`, `a5000` |
| `roms/riscos200/` | RISC OS 2.00 | `a3000-ro2` |
| `roms/arthur120/` | Arthur 1.20 | `a310-arthur` |

The files can have any name. If a ROM is split into several files, they are
loaded in alphabetical order.

If a ROM is missing, ArcPlay tells you which folder it expects it in.
(Planned: drop any ROM file onto ArcPlay and it's identified and filed
automatically.)

## 2. Play a game

Either:

- **Drag and drop** the game's disc image onto `arculator.exe`, or
- run it from a command prompt:

  ```
  arculator "C:\Games\Archimedes\Zarch.adf"
  ```

The machine starts with the game in floppy drive 0. Close the window to quit;
you go straight back to Windows rather than to a settings screen.

**Supported disc images:** `.adf`, `.adl`, `.apd`, `.hfe`, `.scp`, `.fdi`,
`.ssd`, `.dsd`.
`.jfd` files are not supported yet (see the roadmap).

**Starting the game:** at this stage RISC OS boots normally, and the game only
starts on its own if the disc auto-boots. Otherwise open the floppy icon at
the bottom left of the desktop and double-click the game. Starting games
automatically is the next milestone.

**Path length:** keep game paths under 230 characters (for example
`C:\Games\Archimedes\...`). Longer paths are refused with an explanation.

## 3. Choose a machine (optional)

Most games run on the default A3000 profile. If one doesn't, try another:

```
arculator --profile=a5000 "C:\Games\Archimedes\Game.adf"
arculator --list-profiles
```

| Profile | Machine |
|---|---|
| `a3000` | A3000: ARM2, 2 MB, RISC OS 3.11 (default) |
| `a3010` | A3010: ARM250, 2 MB, RISC OS 3.11, built-in joystick port |
| `a5000` | A5000: ARM3 at 25 MHz, 4 MB, RISC OS 3.11 |
| `a3000-ro2` | A3000: ARM2, 1 MB, RISC OS 2 (for older games) |
| `a310-arthur` | Archimedes 310: ARM2, 1 MB, Arthur 1.20 |

(Planned: ArcPlay recognises each game and picks the right profile for you.)

## Classic Arculator mode

Running the program with no arguments opens Arculator's own configuration
picker, exactly as before. Saved configurations still work by name:
`arculator "My A3000"`.

## Files ArcPlay creates

- `configs/ArcPlay Quick Launch.cfg`: the machine settings for the last quick
  launch. Rewritten every time you launch a game; you don't need to edit it.
- `cmos/ArcPlay Quick Launch.*.cmos.bin`: the emulated machine's saved CMOS
  settings.
