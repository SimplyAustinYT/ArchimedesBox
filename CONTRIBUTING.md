# Contributing to ArcPlay

## The basics

- ArcPlay is GPL v2 (see `COPYING`). Contributions are accepted under the same licence.
- Only bring in third-party code whose licence is GPL-v2 compatible (MIT,
  BSD, zlib, GPL v2, LGPL v2.1). Other projects can be used as references only.
- Don't commit ROMs, games or other copyrighted material.

## Relationship with Arculator

ArcPlay is a fork of [Arculator](https://github.com/sarah-walker-pcem/arculator).
Arculator's maintainers do not accept AI-generated or AI-assisted code.
ArcPlay is developed with AI assistance, so **never open pull requests against
upstream Arculator with ArcPlay changes**. Bug fixes we find in the core
should be reported upstream as issues, described in our own words, not
submitted as code.

Pulling in upstream fixes is welcome:

```sh
git remote add upstream https://github.com/sarah-walker-pcem/arculator.git
git fetch upstream
git merge upstream/master
```

## Code guidelines

- New features go in `src/arcplay*.c` / `.h` where possible.
- Mark every change to an Arculator file with an `ArcPlay:` comment.
- Logic that doesn't need wx or SDL must be plain C with tests in `tests/`.
- Error messages are for players: say what happened and what to do next.
- Code must build with `-Wall -Werror` (the legacy MinGW makefile uses it).

## Keeping documentation current

Every change that affects users or design updates the docs **in the same commit**:

| If you change… | Update |
|---|---|
| Anything a player sees | `docs/USING.md`, `CHANGELOG.md` |
| Build steps or dependencies | `docs/BUILDING.md`, CI workflow |
| Structure or flow | `docs/ARCHITECTURE.md` |
| Milestone progress | `docs/ROADMAP.md` |
| A decision based on new findings | `docs/RESEARCH.md` |

## Before committing

```sh
make -C tests check
autoreconf -fi && ./configure --enable-release-build && make
```
