# Roadmap

The aim: **pick a game, play it.** No emulator knowledge needed, usable
from any front end, and in the end fully usable with a controller.

Legend: ✅ done · 🔨 in progress · ⬜ not started

## Milestone 0: Foundation ✅

- ✅ Fork Arculator 2.2 with full history (GPL v2)
- ✅ Quick launch from the command line or by dropping a game onto the exe
- ✅ Machine profiles (A3000, A3010, A5000, A3000 with RISC OS 2, A310 with Arthur)
- ✅ Friendly errors (missing ROMs, files, over-long paths)
- ✅ Unit tests; CI builds for Linux and Windows with a downloadable Windows package
- ✅ Fixed upstream build problems with newer compilers and libraries (GCC 15/C23, MSYS2 wxWidgets, libtool)

## Milestone 0.2: Archimedes' Box core ✅

- ✅ Renamed to Archimedes' Box (`ArchimedesBox.exe`), with its own icon embedded in the exe
- ✅ Game library: add folders, recursive scan, automatic refresh, search, click to play, return to library
- ✅ Front-end support: `--fullscreen`, `--profile=`, quit on close, works from any working folder
- ✅ Front-end guides and templates: LaunchBox/Big Box, Playnite, ES-DE, RetroBat, Pegasus, Steam ROM Manager
- ✅ All user data in one `user\` folder: saves, CMOS settings, library
- ✅ Protected saves: games run from a per-game copy, originals never modified
- 🔨 Confirm on Windows with real ROMs and games (needs user testing)

## Milestone 1: Games start by themselves 🔨

- ✅ Machine boots from HostFS; a generated `!Boot` runs the first `!` item on
  the floppy (method from Archimedes Live and kieranhj/arculator-libretro)
- ✅ CMOS settings derived from the player's own and the RISC OS 3 checksum fixed
- ✅ Fast-forward past start-up (`--boot-ff`), silent and without drawing
- ✅ On/off: `--no-autoboot` and a library option; RISC OS 2/Arthur start normally
- ✅ Auto-start on RISC OS 2: it has no HostFS, so the start command is typed at the desktop's F12 command line (floppy ADFs; Arthur still starts normally)
- ✅ Zipped games (unzipped into the save folder once)
- ✅ JFD: Arculator's preliminary loader available behind `--experimental-jfd`
- 🔨 Confirm with real ROMs and games; tune the default fast-forward length
- ✅ Per-game start commands from the game database (`boot.run`, start-up commands, module and sprite area, fast-load mode)
- ✅ Discs with no `!` item, magazine discs and collections: the disc's window opens on the desktop
- ⬜ JFD through JASPP's ADFFS inside RISC OS, as Archimedes Live does (check ADFFS licence first)
- ✅ Multi-disc games found by their disc numbers and swapped from the in-game menu; two-drive games get disc 2 in drive 1
- ⬜ `.m3u` multi-disc playlists
- ✅ Spark/ArcFS/RISC OS zip archives unpacked to HostFS, keeping file types
- ✅ CD-ROM images (`.iso`, zipped too) played from a CD-ROM card's drive (needs the card's ROM, which holds CDFS)

## Milestone 2: Zero-effort setup 🔨

- ✅ ROM import: ROM files or .zip/.7z/.rar archives picked, dropped on the library
  or put in `roms\` are unpacked, identified from the ROM's version string and filed
- ⬜ ROM identification by checksum (to tell apart A500/variant ROM sets)
- 🔨 Which games need what: the library says **Needs ...** (ROM, !System, !PlayIt,
  !65Host, B-em, BBC ROMs, fonts, CD ROM) and how to add it; a full ROM status screen is still to come
- ✅ RISC OS parts dropped on the library are filed: !System, !Boot, !Fonts, !PlayIt,
  !65Host, B-em and BBC ROMs, a whole HardDisc4, or archives of them
- ✅ Free !System modules pre-installed (RISC OS Open's System resources, MemAlloc,
  RO31Compat, SharedUnixLibrary, DRenderer)
- ✅ Game recognition by checksum (TOSEC, No-Intro, MAME, Redump, the Archimedes Archive),
  by disc contents and by title: proper titles, the right machine, card and controls for each game, with user overrides
- ✅ Settings for each game remembered in the library (machine, card, copy, layout)
- ✅ Expansion-card ROMs recognised by name and filed in the card's folder

## Milestone 3: Controls 🔨

- ✅ SDL controller support (optional `user\gamecontrollerdb.txt`); pads can be switched on mid-game
- ✅ Emulated joystick interfaces chosen for each game (A3010 port, RTFM, GamesPad, Serial Port)
- ✅ Pad-to-key mapping for keyboard-only games; right stick as mouse
- ✅ Per-game layouts with an editor (Controls...) and an in-game menu
- ✅ Hotkeys: menu (Guide, Select+Y), on-screen keyboard (Select), fullscreen (Select+X), quit (hold Select+Start)
- ⬜ "Press a button, then press a key" mapping editor that works with the pad
- ⬜ Hotkeys for disc swap and fast-forward; save states if Arculator can support them
- 🔨 Game database with layouts for known games (format, matching and first sourced entries done;
  more entries from manuals and players' exports)
- ✅ TOSEC, No-Intro, MAME and Redump checksums imported; each copy judged (good, cracked, bad dump...)
- ⬜ "Game instructions" in the in-game menu: the disc's own readme

## Milestone 4: Looks 🔨

- ✅ librashader: RetroArch slang shaders, with Archimedes CRT presets
- ✅ Aspect modes: 4:3 (default), stretch, square pixels, integer; smoothing on/off
- ✅ Choice of monitor for fullscreen
- ⬜ Bezels, shader presets with previews

## Milestone 5: Controller-first front end 🔨

- ✅ The library, Options, Controls and every message work with a controller
- ✅ A library per machine (Archimedes, BBC Micro, Risc PC), switched with square buttons
- ✅ A RISC OS-style start-up box while a big library loads
- ⬜ Full-screen interface usable entirely with a controller
  (library grid with box art, settings, mapping, first-run wizard)
- ⬜ Box art and info from ScreenScraper or LaunchBox's games database

## Milestone 6: Launcher integrations ⬜

- ⬜ LaunchBox plugin: one-click setup (emulator, platform, import, controller exit)
- ⬜ Playnite emulator definition, so Playnite can auto-detect Archimedes' Box
- ⬜ Exportable ES-DE/RetroBat/Pegasus configs from the app

## Milestone 7: Backups and player profiles ⬜

- ⬜ Automatic local snapshots of `user\` (dated, keep the last N)
- ⬜ Optional cloud backup through rclone (Google Drive, OneDrive, Dropbox…)
- ⬜ Optional backup to a folder of the user's choice (second drive, NAS, USB)
- ⬜ Restore from any of the three places
- ⬜ Player profiles (`users\<name>\`), each with its own saves, settings and backups
- ⬜ Save states (check whether Arculator has any snapshot support first)

## Milestone 8: Release ⬜

- ⬜ Installer or portable zip, user guide, public repository

## Open questions

- Is Arculator "GPL v2 only" or "v2 or later"? This decides whether any GPL-3
  code could ever be reused. Until it's settled, treat it as v2-only.
- Which RISC OS ROM checksums to recognise: needs a verified list.
