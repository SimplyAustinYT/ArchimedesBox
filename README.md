<p align="center">
  <img src="assets/archimedesbox-256.png" width="160" alt="The Archimedes' Box logo: the Stomachion puzzle">
</p>

<h1 align="center">Archimedes' Box</h1>

<p align="center"><b>Acorn Archimedes games, ready to play.</b><br>
Add your ROM, point it at your games, pick one and play.</p>

<p align="center">
  <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/ArchimedesBox-windows-x64.zip"><b>Download for Windows</b></a> ·
  <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/ArchimedesBox-linux-x64.tar.gz"><b>Download for Linux</b></a> ·
  <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest">Release notes</a>
</p>

<p align="center">
  <a href="docs/USING.md">User guide</a> ·
  <a href="docs/FRONTENDS.md">Front ends</a> ·
  <a href="https://github.com/SimplyAustinYT/archimedes-gamedb">Game database</a> ·
  <a href="CHANGELOG.md">What's new</a>
</p>

---

Archimedes' Box is an Acorn Archimedes emulator for Windows that puts the
games first. You don't need to know RISC OS, set up a machine or click
through a desktop: choose a game and it starts, with the right machine, the
right controls and your controller ready to go.

<p align="center">
  <img src="docs/images/library.png" width="860" alt="The library: kinds of disc on the left, your games in the middle, the chosen game's picture, details and copies on the right">
</p>

## What it does

<img src="docs/images/icons/app.png" height="34" alt=""> **Plays your games straight away.** Games start by themselves, past
the RISC OS desktop and its loading, on the machine each game needs.

<img src="docs/images/icons/floppy.png" height="20" alt=""> **Knows what you've got.** Every disc is checked by its checksum against
the published lists (TOSEC, No-Intro, MAME and Redump), so a renamed file,
a zip or a disc 2 is still recognised. The library tells you whether each
copy is a good dump, a cracked one or a bad one, and picks the best copy for you.

<img src="docs/images/icons/pad.png" height="34" alt=""> **Controller layouts for each game,** worked out from the games' own
manuals and instructions, so the buttons do what the game expects. You can
change any of them, or turn layouts off and play with keyboard and mouse.

<img src="docs/images/icons/acorn.png" height="40" alt=""> **Looks like a real Archimedes.** The library and menus are drawn like
RISC OS 3 windows, in its own font from your ROM. Fullscreen comes in 4:3,
and there are CRT shaders if you'd like the look of a monitor from the time.

<img src="docs/images/icons/harddisc.png" height="20" alt=""> **Never touches your files.** Each game runs from its own copy, and its
saves sit in one `user` folder next to the program, easy to back up.

<img src="docs/images/icons/directory.png" height="34" alt=""> **Takes what you have:** `.adf`, `.apd`, `.hfe`, `.scp`, `.jfd` and
other disc images, zips, CD-ROMs (`.iso`), the archives most freeware came in
(Spark, ArcFS), games on several discs, and games that install to a hard disc.

<img src="docs/images/icons/configure.png" height="34" alt=""> **Front-end friendly.** LaunchBox and Big Box, Playnite, ES-DE, Pegasus,
Steam and any other launcher can all start games directly, with RetroArch-style options
(`--fullscreen`, `--shader`, `.m3u` playlists). Every game gets the same
setup it would get from the library.

## Getting started

1. **Download** [Archimedes' Box for Windows](https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/ArchimedesBox-windows-x64.zip)
   (or [for Linux](https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/ArchimedesBox-linux-x64.tar.gz))
   and unzip it somewhere you can write to, such as `C:\Emulators\ArchimedesBox`.
2. **Add your RISC OS ROM.** Archimedes' Box doesn't include one, so use a ROM
   you own. Click **Options... → Add ROM...** or drop the file (even still in
   its `.zip`) onto the window, and it's identified and filed for you.
3. **Add your games.** Click **Add folder...** and pick your games folder.
   Everything inside it, subfolders included, appears in the library.
4. **Play.** Double-click a game, or press **A** on your controller.
   **Ctrl+End** (or the Guide button) opens the menu while you play.

From a front end, it's just:

```
ArchimedesBox.exe --fullscreen "C:\Games\Archimedes\Zarch.adf"
```

[docs/FRONTENDS.md](docs/FRONTENDS.md) has step-by-step setups for each launcher.

## The game database

The games are described in an open database,
[archimedes-gamedb](https://github.com/SimplyAustinYT/archimedes-gamedb): about
3,800 entries covering the Archimedes Archive and the published lists, with
the checksums used to recognise each disc, each game's controls and how it
starts. It's public domain (CC0), so any emulator or website can use it, and
updates arrive as signed releases. Nothing about you is ever sent
([privacy](docs/PRIVACY.md)).

## Status

Early development (0.2.0-dev). The library, one-click play, controllers,
shaders, CD-ROMs and front-end launching all work. It's tested on Windows
with real ROMs, and there's plenty still to come: see the
[roadmap](docs/ROADMAP.md). Found a game that doesn't start, or controls
that feel wrong? Please [open an issue](https://github.com/SimplyAustinYT/archimedesbox/issues).

## Documentation

| Guide | What's in it |
|---|---|
| [Using Archimedes' Box](docs/USING.md) | Installing, ROMs, the library, playing, controllers, the in-game menu |
| [Front ends](docs/FRONTENDS.md) | LaunchBox and Big Box, Playnite, ES-DE, Pegasus, Steam; command-line options |
| [Your saves and settings](docs/USER-DATA.md) | Where everything is kept, and backing it up |
| [The game database](docs/GAMEDB.md) | How games are recognised and how layouts are chosen |
| [Building](docs/BUILDING.md) | Building on Windows (MSYS2) and Linux |
| [Roadmap](docs/ROADMAP.md) | What's done and what's next |
| [Architecture](docs/ARCHITECTURE.md) · [Research](docs/RESEARCH.md) | How it's put together, and why |

## The name

The logo is the **Stomachion**, a 14-piece square puzzle the Romans called
*loculus Archimedius*, "Archimedes' box". The pieces are drawn from the
historical puzzle, turned on its side.

## Credits and licence

Archimedes' Box is free software under the **GNU General Public License v2.0**,
the same licence as Arculator (see [COPYING](COPYING)).

- **Emulation:** [Arculator](https://github.com/sarah-walker-pcem/arculator) by
  Sarah Walker and contributors. Its own documentation is kept unchanged in
  `readme.txt`, `Readme-LINUX.txt`, `Readme-NETWORKING.txt` and `changes.txt`.
- **Starting games by themselves** follows [Archimedes Live](https://archi.medes.live)
  by Paul Stone and [arculator-libretro](https://github.com/kieranhj/arculator-libretro).
- **RISC OS look:** the system font and desktop icons come from RISC OS
  (Apache 2.0, RISC OS Developments); the font is read from your own ROM when
  it's there.
- **Shaders:** guest(r)'s CRT shaders (GPL), the CRT beam simulator (MIT) and
  [librashader](https://github.com/SnowflakePowered/librashader) (MPL 2.0).
  See `shaders/README.txt`.
- **Libraries:** zlib, libarchive (BSD), cJSON (MIT), Monocypher (CC0/BSD), SDL2 and wxWidgets.
- **Game database:** public domain (CC0).
- **Logo:** original artwork made for this project (GPL v2, see `assets/`).

Arculator's maintainers don't accept AI-generated or AI-assisted code.
Archimedes' Box is an independent fork developed with AI assistance, so its
changes must not be sent upstream to Arculator. See [CONTRIBUTING.md](CONTRIBUTING.md).
