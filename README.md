<p align="center"><img src="assets/archimedesbox-256.png" width="128" alt="Archimedes' Box icon"></p>

# Archimedes' Box

**Drop in an Acorn Archimedes game and play it.**

Archimedes' Box is a game-first Acorn Archimedes emulator for Windows. Add
your ROMs once, point it at your games folder, and click a game to play. No
emulator knowledge or RISC OS setup needed. It also plugs straight into
LaunchBox/Big Box, Playnite, ES-DE, Pegasus and Steam.

The name comes from the *loculus Archimedius*, or "Archimedes' box": the
14-piece square puzzle better known as the Stomachion. The icon is a
14-piece square on the same 12×12 grid.

Emulation is provided by [Arculator](https://github.com/sarah-walker-pcem/arculator)
by Sarah Walker, the most accurate Archimedes emulator around. The auto-start
method follows [Archimedes Live](https://archi.medes.live) by Paul Stone and
[arculator-libretro](https://github.com/kieranhj/arculator-libretro).

> **Status:** early development (v0.2.0-dev). Working now: the game library,
> one-click play, games that start by themselves (RISC OS 3 machines),
> zipped games, front-end launching and protected saves. Needs testing with
> real ROMs and games. See the [roadmap](docs/ROADMAP.md).

## Quick start

1. Download the latest Windows build (see [docs/USING.md](docs/USING.md)) and
   unzip it somewhere writable, e.g. `C:\Emulators\ArchimedesBox`.
2. Put your RISC OS 3.11 ROM file(s) in `roms\riscos311\`.
   Archimedes' Box does **not** include ROMs; use ones you own.
3. Run `ArchimedesBox.exe`, click **Add folder...** and choose your games folder.
   Every game in it, subfolders included, appears in the list.
4. Double-click a game to play. Close its window to return to the library.

**From a launcher:** `ArchimedesBox.exe --fullscreen "C:\Games\Zarch.adf"`.
See [docs/FRONTENDS.md](docs/FRONTENDS.md) for step-by-step setups.

## Features

- **Game library:** add folders once; new games appear automatically; search as you type
- **One click to play,** windowed or fullscreen, on a choice of machines (A3000, A3010, A5000…)
- **Games start by themselves:** no RISC OS desktop or icon clicking, with a fast-forward past start-up
- **Zipped games** play directly
- **Games are recognised** (by disc fingerprint, the programs on the disc or
  the title) and get the right controller layout from an open game
  database ([docs/GAMEDB.md](docs/GAMEDB.md)), kept up to date with signed,
  reviewed releases. Nothing about you is ever sent ([docs/PRIVACY.md](docs/PRIVACY.md))
- **ROMs install themselves:** pick or drop your ROM (even still in its
  .zip/.7z/.rar) and it's identified and filed for you
- **Front-end friendly:** simple command line; quits when the game closes
- **Your files stay untouched:** each game runs from its own copy, so saves
  live in one backup-friendly `user\` folder ([details](docs/USER-DATA.md))
- **Planned:** controller
  setup, CRT shaders, a controller-only menu, a LaunchBox plugin, and backups to
  three places (local, cloud, your own folder)

## Documentation

| Document | What's in it |
|---|---|
| [docs/USING.md](docs/USING.md) | Installing, adding ROMs, the library, playing |
| [docs/FRONTENDS.md](docs/FRONTENDS.md) | LaunchBox/Big Box, Playnite, ES-DE, RetroBat, Pegasus, Steam |
| [docs/USER-DATA.md](docs/USER-DATA.md) | Saves, settings, backups |
| [docs/BUILDING.md](docs/BUILDING.md) | Building on Windows (MSYS2) and Linux |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Milestones and progress |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How it's put together |
| [docs/RESEARCH.md](docs/RESEARCH.md) | Research behind the design |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to work on the project |

## Licence and credits

Archimedes' Box is free software under the **GNU General Public License
v2.0**, the same licence as Arculator (see [COPYING](COPYING)).

- Emulator core: **Arculator** by Sarah Walker and contributors. Arculator's
  own documentation is kept unchanged in `readme.txt`, `Readme-LINUX.txt`,
  `Readme-NETWORKING.txt` and `changes.txt`.
- Arculator's maintainers do not accept AI-generated or AI-assisted code.
  Archimedes' Box is an independent fork developed with AI assistance, so
  **its changes must not be submitted upstream to Arculator**.
  See [CONTRIBUTING.md](CONTRIBUTING.md).
- Archives are read with **zlib** and **libarchive** (BSD licence); the game
  database with **cJSON** (MIT licence, `src/thirdparty/cjson`).
- The game database (`gamedb/`) is CC0, so other emulators can use it.
- The icon is original artwork made for this project (GPL v2, see `assets/`).
