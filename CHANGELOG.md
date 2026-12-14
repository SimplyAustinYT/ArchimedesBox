# Changelog

All notable ArcPlay changes are listed here. Arculator's own history is in
`changes.txt` and the git log.

## [Unreleased] - 0.2.0-dev

### Added
- **Renamed to Archimedes' Box** (`ArchimedesBox.exe`), with a new icon (a
  14-piece square on a 12×12 grid, after Archimedes' Stomachion puzzle)
  embedded in the Windows program along with version information.
- **Game library** (the new start screen): add game folders, which are
  searched recursively and rescanned each time; search box; machine choice;
  fullscreen option; double-click or Enter to play; closing a game returns to
  the library with that game still selected.
- **Front-end support:** `--fullscreen`, `--profile=`, `--help`; direct
  launches quit when the game closes; works from any working folder.
  Setup guides for LaunchBox/Big Box, Playnite, ES-DE, RetroBat, Pegasus and
  Steam ROM Manager (`docs/FRONTENDS.md`), plus ES-DE and Pegasus templates
  (`frontends/`).
- **User data folder** `user\` holding saves, CMOS settings and the library
  (`docs/USER-DATA.md`), designed for the planned 3-place backups and player
  profiles.
- **Protected saves:** each game runs from its own copy in `user\saves\`,
  so original game files are never modified.

- **Games start by themselves** on RISC OS 3 machines: the CMOS is set to
  boot from HostFS (checksum recalculated, the player's own settings kept)
  and a generated `!Boot` runs the first `!` item on the floppy. Method from
  Archimedes Live and kieranhj/arculator-libretro.
- **Fast-forward past start-up** (`--boot-ff=<ms>`, default 15000), without
  sound or drawing; the title shows "Starting game...".
- `--no-autoboot` and a "Start games automatically" library option.
- **Zipped games:** `.zip` files holding a disc image play directly (the game
  is unzipped into its save folder once) and appear in the library.
- `--experimental-jfd` enables Arculator's preliminary JFD loader.
- HostFS for these launches is `user\hostfs\`.

- **Fast loading** (on by default): while the floppy drive is loading, the
  emulator runs flat out, so games load in seconds instead of at real floppy
  speed. Each spin-up can be sped up by at most 60 s of emulated time. Turn
  it off with the library's **Fast loading** box or `--no-fast-load`.
- **On-screen loading indicator**: while starting or fast-loading, the game
  window updates about 10 times a second and shows a "STARTING GAME..."
  progress bar or a "FAST LOADING..." animation, so it's clear it is working.
- **Scan progress**: if scanning your game folders takes more than a moment,
  a progress window shows the games found so far and the folder being
  searched, with a Cancel button.
- **ROM folder...** button in the library opens the right ROM folder; the
  library's status line says when a ROM is still needed.

### Changed
- No start-up popup about missing ROMs. The library shows the ROM status, and
  a game that can't start explains what it needs and offers to open the ROM
  folder.
- **Much faster library rescans**: results for zips are cached in
  `user\library-cache.txt` (keyed by file size and date), so unchanged zips
  are not opened again. On Windows the folder listing itself supplies file
  details, and each zip check reads only its last 4 KB in the normal case.
  The game list draws rows on demand, so large libraries appear instantly.
- Window titles and messages use the new name. Arculator's own dialogs are
  still available under "Advanced (Arculator)...".
- The Windows package is now `ArchimedesBox-windows-x64`.

- Save folder names keep brackets and other characters that are valid on
  Windows (e.g. "Zarch (1987)(Superior)").

### Fixed
- Windows package: `SDL3.dll` was missing, so the program stopped with
  "Failed loading SDL3 library" and error 0xc0000142. MSYS2's SDL2 is
  sdl2-compat, which loads SDL3 at run time where `ldd` can't see it. The
  package now bundles it and all nested DLL dependencies, and CI checks that
  the packaged program starts outside MSYS2.
- CMOS saving no longer crashes if its folder is read-only.

## 0.1.0-dev (as "ArcPlay")

### Added
- Quick launch: pass a disc image on the command line, or drop it onto the
  executable, to boot straight into it with the disc in drive 0. The config
  picker is skipped.
- Machine profiles: `a3000` (default), `a3010`, `a5000`, `a3000-ro2`,
  `a310-arthur`, selectable with `--profile=<id>`; `--list-profiles` and
  `--help`.
- Clear error messages for a missing ROM set (naming the folder to use),
  missing game files, unknown profiles and game paths that are too long.
- Closing a quick-launched game exits the program instead of returning to
  the config picker.
- Unit tests for the launcher layer (`make -C tests check`).
- GitHub Actions workflow: Linux build and tests, Windows (MSYS2) build
  packaged with its DLLs as the `ArcPlay-windows-x64` artifact.
- Project documentation: README, using, building, roadmap, architecture,
  research, contributing.

### Fixed
- `ide_hccs_a3k.c`: incomplete function prototypes that newer compilers
  (GCC 15, C23) reject, which broke the Windows build.
- wx dialogs (`wx-config.cc`, `wx-console.cc`, `wx-hd_conf.cc`,
  `wx-hd_new.cc`): explicit `wxString` to C string conversions, needed by
  wxWidgets builds that disable implicit conversion (such as MSYS2's).
- `configure.ac`: `SO_EXT` is now always defined (it was missing with
  `--disable-podules`) and passed as a compile-time define instead of a
  quoted compiler flag, which broke libtool's link step on Windows.
  Enabling podules also no longer discards the debug/optimisation flags.

### Changed
- Regenerated the autotools files (`configure`, `Makefile.in`) for the new
  source file.

### Based on
- Arculator v2.2 (upstream commit `03685ef`).
