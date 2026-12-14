# Architecture

ArcPlay = **Arculator's emulator core** + **a game-first layer** on top.

## Principles

1. **Keep changes to Arculator code small and clearly marked.** New behaviour
   goes in new `arcplay*` files. Where an Arculator file has to change, the
   change is commented with `ArcPlay:` so it's easy to find and to merge
   future upstream fixes.
2. **Logic separate from the interface.** Anything that doesn't need
   wxWidgets or SDL (profiles, config writing, later ROM and game detection)
   lives in plain C in `src/arcplay*.c` and has unit tests in `tests/`.
3. **Never leave the player stuck.** Every failure explains what happened and
   what to do, in plain words.
4. **Stay GPL v2 compatible.** Only reuse code whose licence allows it (MIT,
   BSD, zlib, GPL v2). Other projects can be used as design references.

## Source layout

| Path | Owner | Purpose |
|---|---|---|
| `src/arcplay.h`, `src/arcplay.c` | ArcPlay | Machine profiles, game-file detection, quick-launch config writer |
| `src/wx-main.cc` | Arculator, changed | Command-line parsing; quick launch entry point |
| `src/wx-app.cc` | Arculator, changed | Closing a quick-launched game quits instead of showing the config picker |
| `tests/` | ArcPlay | Standalone unit tests (`make -C tests check`) |
| `src/arc.h` | Arculator | The `arc_*` boundary between emulator core and interface |
| `src/main.c` | Arculator | `arc_init()`: loads config, ROMs, discs, starts the machine |
| `src/config.c` | Arculator | INI-style config files (`configs/*.cfg`, `arc.cfg`) |
| `src/disc*.c` | Arculator | Disc image loaders (ADF, APD, HFE, SCP, FDI…) |
| `src/hostfs*.c` | Arculator | HostFS: a host folder visible inside RISC OS (used for auto-boot later) |
| `src/joystick.c` | Arculator | Emulated joystick interfaces (A3010, GamesPad, RTFM, Serial Port) |

## Quick-launch flow (Milestone 0)

```
arculator.exe "C:\Games\Zarch.adf"   (or file dropped onto the exe)
        │
        ▼
wx-main.cc main()
  ├─ parse --profile=, --help/--list-profiles
  ├─ arcplay_is_game_file()  → disc image extension?
  │     no  → treat as a saved Arculator config name (original behaviour)
  │     yes ↓
  ├─ rom_establish_availability()  → profile's ROM set present?
  │     no  → message: which folder to put the ROM in → exit
  ├─ arcplay_write_launch_config() → configs/ArcPlay Quick Launch.cfg
  │     (machine, CPU, MEMC, RAM, ROM set, FDC, joystick interface,
  │      disc_name_0 = game, support ROM enabled for HostFS)
  ├─ select that config; arcplay_quick_launch = 1
  ▼
wxEntry → App::OnInit → Frame::Start()
  └─ config already selected → arc_start_main_thread() (picker skipped)
        └─ arc_init() loads the config and inserts the disc
Window closed → OnStopEmulationEvent → arcplay_quick_launch → Quit
```

Profile values mirror the presets table in `wx-config.cc`, so a generated
config is identical to one made by hand in Arculator's dialog.

## Planned structure

- **Auto-boot (M1):** set the CMOS so RISC OS boots from HostFS, write a
  `!Boot` Obey file into HostFS that runs the disc's application, and
  fast-forward through startup.
- **Data (M2):** `data/roms.*` (known ROM checksums) and `data/games.*`
  (TOSEC checksum → profile, start command, controls), plus overrides in the
  user's folder.
- **Front end (M3–M5):** SDL3 input with SDL_GameControllerDB, Dear ImGui
  full-screen menu, librashader for display effects. The wx-based Arculator
  dialogs stay available as an "advanced" mode.
