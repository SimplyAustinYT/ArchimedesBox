# Contributing to Archimedes' Box

## The basics

- Archimedes' Box is GPL v2 (see `COPYING`). Contributions are accepted under the same licence.
- Only bring in third-party code whose licence is GPL-v2 compatible (MIT,
  BSD, zlib, GPL v2, LGPL v2.1). Other projects can be used as references only.
- Don't commit ROMs, games or other copyrighted material.

## Relationship with Arculator

Archimedes' Box is a fork of [Arculator](https://github.com/sarah-walker-pcem/arculator).
Arculator's maintainers do not accept AI-generated or AI-assisted code.
Archimedes' Box is developed with AI assistance, so **never open pull requests against
upstream Arculator with Archimedes' Box changes**. Bug fixes we find in the core
should be reported upstream as issues, described in our own words, not
submitted as code.

Pulling in upstream fixes is welcome:

```sh
git remote add upstream https://github.com/sarah-walker-pcem/arculator.git
git fetch upstream
git merge upstream/master
```

## Code guidelines

- New features go in `src/abox*.c and wx-launch/wx-library` / `.h` where possible.
- Mark every change to an Arculator file with an `Archimedes' Box:` comment.
- Logic that doesn't need wx or SDL must be plain C with tests in `tests/`.
- Error messages are for players: say what happened and what to do next.
- Code must build with `-Wall -Werror` (the legacy MinGW makefile uses it).

## Keeping documentation current

Every change that affects users or design updates the docs **in the same commit**:

| If you change… | Update |
|---|---|
| Anything a player sees | `docs/USING.md`, `CHANGELOG.md` |
| Command line or launch behaviour | `docs/FRONTENDS.md` |
| Where user data is stored | `docs/USER-DATA.md` |
| Build steps or dependencies | `docs/BUILDING.md`, CI workflow |
| Structure or flow | `docs/ARCHITECTURE.md` |
| Milestone progress | `docs/ROADMAP.md` |
| A decision based on new findings | `docs/RESEARCH.md` |

## Before committing

```sh
make -C tests check
autoreconf -fi && ./configure --enable-release-build && make
```

## Game database

Adding or correcting games is the easiest way to help. The game database has
its own public repository, https://github.com/SimplyAustinYT/archimedes-gamedb;
see its CONTRIBUTING.md. Controller layouts can also be shared straight from
**Controls... > Share this layout...** (only the game and its controls are sent).
