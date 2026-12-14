# Architecture

Archimedes' Box = **Arculator's emulator core** + **a game-first layer** on top.

## Principles

1. **Keep changes to Arculator code small and clearly marked.** New
   behaviour goes in new `abox*` / `wx-launch` / `wx-library` files. Where an
   Arculator file has to change, the change carries an `Archimedes' Box:` (or
   older `ArcPlay:`) comment so upstream fixes can still be merged.
2. **Logic separate from the interface.** Anything that doesn't need
   wxWidgets or SDL (profiles, file detection, user data, saves, library
   scanning, config writing) is plain C in `src/abox.c`, unit-tested in `tests/`.
   A future SDL/ImGui front end can reuse it unchanged.
3. **User data in one place.** Everything personal lives under `user\`, so
   backups, restores and player profiles never need a restructure.
4. **Never modify the player's files.** Games run from a per-game copy.
5. **Never leave the player stuck.** Every failure says what happened and what to do.
6. **Stay GPL v2 compatible.** Reuse only MIT, BSD, zlib or GPL v2 code; other
   projects are design references only.

## Source layout

| Path | Owner | Purpose |
|---|---|---|
| `src/abox.h`, `src/abox.c` | Archimedes' Box | Profiles, file helpers, program folder, user-data folder, protected save copies, library, launch-config writer, auto-boot (CMOS + `!Boot`), fast-forward counter |
| `src/abox_zip.c` | Archimedes' Box | Minimal zlib zip reader for zipped games |
| `src/wx-launch.*` | Archimedes' Box | `AboxPrepareLaunch()`: ROM check → save copy → config → select. Used by the command line and the library |
| `src/wx-library.*` | Archimedes' Box | Game Library window |
| `src/wx-main.cc` | Arculator, changed | Command-line options; user-data setup; direct launch |
| `src/wx-app.cc` | Arculator, changed | Library as start screen; fullscreen start; what happens when a game stops |
| `src/cmos.c` | Arculator, changed | CMOS for Archimedes' Box launches stored in `user/cmos/<profile>[-autoboot].*` |
| `src/hostfs.c` | Arculator, changed | HostFS root is `user/hostfs` for Archimedes' Box launches |
| `src/main.c` | Arculator, changed | `arc_run` counts down the fast-forward |
| `src/video_sdl2.c`, `src/sound_sdl2.c` | Arculator, changed | No frames or sound while fast-forwarding |
| `src/disc.c` | Arculator, changed | JFD loader entry enabled (reached only with `--experimental-jfd`) |
| `src/wx-sdl2.c`, `wx-win32.c`, `video_sdl2.c`, `wx-mainwindow.cc` | Arculator, changed | Window title |
| `src/archimedesbox.rc`, `.ico` | Archimedes' Box | Windows icon and version info |
| `assets/` | Archimedes' Box | Icon source (SVG) and PNGs |
| `frontends/` | Archimedes' Box | Config templates for ES-DE and Pegasus |
| `tests/` | Archimedes' Box | Standalone unit tests |
| everything else in `src/` | Arculator | The emulator: CPU, memory, video, sound, discs, HostFS, joysticks, podules |

## Launch flows

```
Front end / command line                    Game Library (no arguments)
ArchimedesBox.exe [--fullscreen]            ArchimedesBox.exe
   [--profile=id] "game.adf"                   │
        │                                      ▼
        │                              wx-app Frame::Start → ShowStartScreen
        │                              → ShowGameLibrary (scan user folders)
        │                                      │ double-click
        ▼                                      ▼
            AboxPrepareLaunch(game, profile, mode)
              1. game file exists?
              2. profile's ROM set installed? (else: which folder to use)
              3. abox_prepare_save_disc → user/saves/<Title>-<CRC32>/<file>
                 (copied, or unzipped, on first launch; original never touched)
              4. abox_write_launch_config → user/configs/game-launch.cfg
              5. select config; remember profile + mode
              6. auto-boot (RISC OS 3 + enabled): abox_prepare_autoboot →
                 user/cmos/<profile>-autoboot.<set>.cmos.bin (FileSystem=HostFS,
                 Boot on, checksum fixed) + user/hostfs/!Boot,feb
                 "desktop filer_run adfs::0.$.!*"
                          │
                          ▼
        Frame::RunEmulator → abox_turbo_ms = boot-ff (if auto-boot)
                           → arc_start_main_thread (+ fullscreen if asked)
              main loop runs without waiting while abox_turbo_ms > 0;
              arc_run counts it down 10 ms per slice; video/sound skipped
              arc_init loads config, inserts the save copy in drive 0,
              loads CMOS from user/cmos/<profile>.<cmos>.cmos.bin
                          │  game window closed
                          ▼
        OnStopEmulationEvent:
          DIRECT  → quit (front ends see the game end)
          LIBRARY → back to the library (last game selected)
          NONE    → Arculator's classic config picker
```

## User data (`user\`)

See [USER-DATA.md](USER-DATA.md). Paths come from
`abox_init_user_dir(program folder)` and `abox_user_path("rel/path")`, so
moving user data elsewhere (player profiles, a custom location) only needs
those two functions changing.

## Planned structure

- **Data (M2):** `data/roms.*` (known ROM checksums), `data/games.*` (TOSEC
  checksum → title, profile, start command, controls), user overrides in
  `user\games\`.
- **Front end (M3–M5):** SDL3 input with SDL_GameControllerDB, a Dear ImGui
  full-screen interface and librashader effects. The wx library and
  Arculator dialogs stay available as the desktop/advanced mode.
- **Backups (M7):** a snapshot module that zips `user\` and hands copies to
  a local folder, rclone (cloud) and a user-chosen folder.
