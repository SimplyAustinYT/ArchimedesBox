# Roadmap

The aim: **pick a game, play it.** No emulator knowledge needed, and in the
end fully usable with a controller.

Legend: ✅ done · 🔨 in progress · ⬜ not started

## Milestone 0: Foundation ✅

- ✅ Fork Arculator 2.2 with full history (GPL v2)
- ✅ Verified Linux build
- ✅ Quick launch: a disc image on the command line or dropped onto the exe
  boots straight into the emulator with the disc in drive 0, skipping the
  config picker
- ✅ Built-in machine profiles (A3000, A3010, A5000, A3000 with RISC OS 2,
  A310 with Arthur) with `--profile=` and `--list-profiles`
- ✅ Friendly messages for missing ROMs, missing files and paths that are too long
- ✅ Closing a quick-launched game exits the program
- ✅ Unit tests for the launcher layer
- ✅ Project docs and CI workflow (Linux build and tests, Windows build)
- 🔨 First successful Windows CI build and downloadable `.exe`

## Milestone 1: Games start by themselves ⬜

- ⬜ Configure the emulated machine to boot from HostFS and write a `!Boot`
  Obey file that runs the game (the method Archimedes Live and the libretro
  ports use)
- ⬜ Fast-forward through the RISC OS startup so the player sees the game, not the desktop
- ⬜ Fall back gracefully for discs with no `!` application
- ⬜ Enable JFD discs: `disc_jfd.c` exists upstream but its loader entry is
  commented out in `disc.c`; find out why and fix it or work around it
- ⬜ Load games from `.zip` files

## Milestone 2: Zero-effort setup ⬜

- ⬜ ROM import: drop or choose any file or folder; ROMs are identified by
  checksum, renamed and filed in the right `roms/` folder
- ⬜ ROM status screen (what's installed, what's missing, which games need it)
- ⬜ Game recognition using TOSEC checksum lists
- ⬜ Game database: profile, start command and controls for each game, with
  user overrides
- ⬜ Settings stored in the user's folder (no admin rights or read-only problems)

## Milestone 3: Controls ⬜

- ⬜ SDL controller support with SDL_GameControllerDB, so most pads work instantly
- ⬜ Emulated joystick interfaces chosen for each game (A3010 port, RTFM,
  GamesPad, Serial Port), all already emulated by Arculator
- ⬜ Pad-to-key mapping for keyboard-only games, set for each game
- ⬜ Stick as mouse for desktop-style games
- ⬜ Visual "press a button, then press a key" mapping editor
- ⬜ Hotkeys (menu, save state, disc swap, fast-forward)

## Milestone 4: Looks ⬜

- ⬜ librashader integration: RetroArch "slang" shaders (CRT, Mega Bezel)
- ⬜ Integer scaling, aspect modes, bezels, shader presets with previews

## Milestone 5: Controller-first front end ⬜

- ⬜ Full-screen menu (Dear ImGui) usable entirely with a controller
- ⬜ Game grid with box art, first-run setup wizard, settings and mapping screens
- ⬜ Box art and info from ScreenScraper (coverage for this machine is thin)

## Milestone 6: Extras ⬜

- ⬜ Save states (check whether Arculator has any snapshot support first)
- ⬜ Multi-disc games and disc swapping from the pad
- ⬜ Optional LaunchBox integration
- ⬜ Public release: installer, user guide, contribution guide

## Open questions

- Is Arculator licensed "GPL v2 only" or "v2 or later"? This decides
  whether any GPL-3 code (e.g. from DuckStation) could ever be reused.
  Until it's settled, treat it as v2-only.
- Which RISC OS ROM checksums to recognise: needs a verified list.
