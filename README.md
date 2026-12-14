# ArcPlay

**Drop in an Acorn Archimedes game and play it.**

ArcPlay is a game-first Acorn Archimedes emulator for Windows. The goal is that
you never have to learn the Archimedes or set up an emulated machine: add your
ROM files once, then open a game file and it plays. In the end the whole thing
should be usable from the sofa with just a controller.

ArcPlay is built on [Arculator](https://github.com/sarah-walker-pcem/arculator)
by Sarah Walker, the most accurate Archimedes emulator around. Arculator does
the emulation; ArcPlay makes it easy to use.

> **Status:** early development (v0.1.0-dev). The first foundation is in place:
> drop a disc image onto the program and it boots straight into it, with no
> config screens. See [the roadmap](docs/ROADMAP.md) for what's next.

## Quick start (current build)

1. Put your RISC OS 3.11 ROM file(s) in `roms/riscos311/`.
   ArcPlay does **not** include ROMs; use ones you own.
2. Drag a game's disc image (`.adf`, `.apd`, `.hfe`, `.scp`…) onto
   `arculator.exe`, or run `arculator "C:\Games\Zarch.adf"`.
3. The game's disc is in drive 0 when the machine starts. Close the window to quit.

Want a different machine? `arculator --profile=a5000 game.adf`.
Run `arculator --list-profiles` to see them all. Full details are in
[docs/USING.md](docs/USING.md).

## Planned features

- One-click setup: drop in ROMs and they're recognised by checksum and put in the right place
- Games start by themselves: no RISC OS desktop, no double-clicking icons
- Correct machine, memory and controls picked automatically for each game
- Controller support out of the box, with easy remapping
- CRT shaders, bezels and modern display options
- A full-screen menu you can use entirely with a controller

## Documentation

| Document | What's in it |
|---|---|
| [docs/USING.md](docs/USING.md) | How to install ROMs and play games |
| [docs/BUILDING.md](docs/BUILDING.md) | Building on Windows (MSYS2) and Linux |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Milestones and progress |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How ArcPlay sits on top of Arculator |
| [docs/RESEARCH.md](docs/RESEARCH.md) | Research behind the design decisions |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to work on the project |

## Licence and credits

ArcPlay is free software under the **GNU General Public License v2.0**, the
same licence as Arculator (see [COPYING](COPYING)).

- Emulator core: **Arculator** by Sarah Walker and contributors.
  Arculator's own documentation is kept unchanged in `readme.txt`,
  `Readme-LINUX.txt`, `Readme-NETWORKING.txt` and `changes.txt`.
- Arculator's maintainers do not accept AI-generated or AI-assisted code.
  ArcPlay is an independent fork and is developed with AI assistance, so
  **ArcPlay changes must not be submitted upstream to Arculator**.
  See [CONTRIBUTING.md](CONTRIBUTING.md).
