# Changelog

All notable ArcPlay changes are listed here. Arculator's own history is in
`changes.txt` and the git log.

## [Unreleased] - 0.1.0-dev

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
