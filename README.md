<p align="center">
  <img src="assets/archimedesbox-256.png" width="160" alt="The Archimedes' Box logo: the Stomachion puzzle">
</p>

<h1 align="center">Archimedes' Box</h1>

<p align="center"><b>The Acorn Archimedes emulator that sets up the games for you.</b><br>
Add your ROM, point it at your games, pick one and play.</p>

<p align="center">
  <a href="https://archimedesbox.com/"><b>archimedesbox.com</b></a> ·
  free and open source (GPL v2) · Windows and Linux · alpha release 2
</p>

<p align="center">
  <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/ArchimedesBox-windows-x64.zip"><b>Download for Windows</b></a> ·
  <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/ArchimedesBox-linux-x64.tar.gz"><b>Download for Linux</b></a> ·
  <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest">Release notes</a> ·
  <a href="https://archimedesbox.com/"><b>Website: archimedesbox.com</b></a><br>
  <sub>These are the stable release (alpha release 2). The newest work is in the <a href="https://github.com/SimplyAustinYT/ArchimedesBox/releases/tag/nightly">nightly build</a>, made every night from main.<br>
  Windows may say "Windows protected your PC" the first time: click <b>More info → Run anyway</b> (<a href="#windows-says-windows-protected-your-pc">why</a>).</sub>
</p>

<p align="center">
  <a href="docs/USING.md">User guide</a> ·
  <a href="docs/FRONTENDS.md">Front ends</a> ·
  <a href="https://github.com/SimplyAustinYT/archimedes-gamedb">Game database</a> ·
  <a href="https://archimedesbox.com/games/">Compatibility list</a> ·
  <a href="https://archimedesbox.com/screenshots/">Screenshots and clips</a> ·
  <a href="CHANGELOG.md">What's new</a>
</p>

---

Archimedes' Box is an Acorn Archimedes emulator for Windows and Linux that
puts the games first. You don't need to know RISC OS, set up a machine or click
through a desktop: choose a game and it starts, with the right machine, the
right controls and your controller ready to go.

<p align="center">
  <img src="docs/images/library.png" width="860" alt="The library: kinds of disc on the left, your games in the middle, the chosen game's picture, details and copies on the right">
</p>

<p align="center">
  <img src="site/shots/etype-race-small.jpg" width="280" alt="E-Type racing, with the Acorn A3010 bezel">
  <img src="site/shots/zarch-small.jpg" width="280" alt="Zarch flying over its landscape, with the A3010 bezel">
  <img src="site/shots/speedball-arena-small.jpg" width="280" alt="Speedball 2 in its arena, with the A3010 bezel"><br>
  <sub>E-Type, Zarch and Speedball 2, started straight from the library and played fullscreen with the A3010 bezel.</sub>
</p>

<p align="center">
  <img src="docs/images/rewind.gif" width="480" alt="Rewind in action: E-Type crashes, the last seconds run backwards, and the race carries on from before the crash"><br>
  <sub>Crashed? Hold Select + LB to rewind the last 30 seconds. <a href="https://archimedesbox.com/screenshots/">More clips, with sound</a>.</sub>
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

<img src="docs/images/icons/harddisc.png" height="20" alt=""> **Save states.** Save the whole machine to one of four slots per
game from the in-game menu, and carry on from exactly there later, even
after closing the program and with the right disc put back in the drive.
Made a mistake? Hold Select + LB (or Ctrl+Home) to rewind the last 30
seconds.

<img src="docs/images/icons/floppy.png" height="20" alt=""> **Discs change themselves.** When a game asks for its next disc,
by name or by looking for a file that's only on it, that disc goes in for you.

<img src="docs/images/icons/app.png" height="34" alt=""> **Sorts out what a game needs.** A game that says it needs more
memory or another screen mode starts again on a bigger machine by itself.
Modules from RISC OS's `!System` come with it (RISC OS Open's free System
resources, Archimedes' Box's own MemAlloc and RO31Compat, and the
SharedUnixLibrary and DRenderer modules that games ported from Linux load), so
games that need them just start. Anything else a game needs shows in the
library as **Needs ...** (Needs ROM, Needs !System, Needs !PlayIt, Needs
!65Host, Needs fonts, Needs CD ROM), and the game's details say exactly what's
missing. Drop it on the library and it's put in the right place: a `!System`,
a `!Boot`, a `!Fonts` (Stargate needs the Sassoon font from RISC OS's
HardDisc4), `!PlayIt` or an archive of its modules (the RISC OS 4 CD's
`PLYIT154`), Acorn's BBC Micro emulator `!65Host`, a whole HardDisc4 (folder or
zip), or a zip of any of them. The game then goes back to showing how it ran
when tested. BBC Micro discs (`.ssd`, `.dsd`) start through `!65Host`, or, with B-em
(the BBC Micro emulator, github.com/stardot/b-em) dropped on the library and
your BBC ROMs added, BBC discs and tapes (`.uef`) play in B-em, with the BBC's
own hardware emulated. Anything
that could stop you playing (a code from the manual, a Risc PC-only game) is in
red.

<img src="docs/images/icons/harddisc.png" height="34" alt=""> **A library per machine.** Square buttons at the top of the library switch between Archimedes, BBC Micro and Risc PC games, so each machine's games stay in their own list.

<img src="docs/images/icons/directory.png" height="34" alt=""> **The game's own instructions,** read from its disc, in the
in-game menu, and suggested controls from the keys a game actually checks.

<img src="docs/images/icons/configure.png" height="34" alt=""> **Always up to date.** The game database is checked each time the
program starts and updated in the background, signed so only genuine
updates are used. When a newer build of the program itself is out, the
library says so once, with a link to download it.

<img src="docs/images/icons/acorn.png" height="40" alt=""> **Looks like a real Archimedes.** The library and menus are drawn like
RISC OS 3 windows, in its own font from your ROM. Fullscreen comes in 4:3,
and there are CRT shaders if you'd like the look of a monitor from the time.

<img src="docs/images/icons/floppy.png" height="20" alt=""> **Whole disc sets, and add-ons.** Games on several discs are kept
together and the complete set is offered first. A copy with a disc missing is
marked ("Disc missing", or how many), add-on discs such as Stunt Racer 2000's
Extra Tracks sit in the game's disc menu, and **Find manually...** in the
in-game menu lists the game's folder so you can insert any disc yourself.

<img src="docs/images/icons/acorn.png" height="40" alt=""> **Bezels that come alive.** Three bezels come with it, the Acorn A3010,
the BBC Micro and the Acorn Risc PC, with working lights: the disc light flickers as the game loads, and you hear the
floppy drive seek and spin, recorded from a real machine. Drop any 16:9 PNG
with a see-through middle into the `bezels` folder and turn it on in the
in-game menu or Options: the game fills the hole and the picture is
stretched round it to fill your screen.

<img src="docs/images/icons/harddisc.png" height="20" alt=""> **Never touches your files.** Each game runs from its own copy, and its
saves sit in one `user` folder next to the program, easy to back up.

<img src="docs/images/icons/directory.png" height="34" alt=""> **CD-ROM games too.** Raw `.cue`/`.bin` dumps and `.iso` images play
from an emulated CD-ROM card, on an A5000 with the slots a real CD drive
needed. Drop your CD card's ROM on the library and it's checked (bad dumps
are caught and explained) and installed for you.

<img src="docs/images/icons/directory.png" height="34" alt=""> **Takes what you have:** `.adf`, `.apd`, `.hfe`, `.scp`, `.jfd` and
other disc images, zips, CD-ROMs (`.cue`/`.bin` and `.iso`), the archives most
freeware came in (Spark, ArcFS), magazine cover discs, games on several discs,
and games that install to a hard disc.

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
3. **Add anything else you have** (optional): drop a `!Boot` or HardDisc4,
   `!PlayIt`, `!65Host` or a `!Fonts` on the library, and games that need them
   stop saying **Needs ...**.
4. **Add your games.** Click **Add folder...** and pick your games folder.
   Everything inside it, subfolders included, appears in the library.
5. **Play.** Double-click a game, or press **A** on your controller.
   **Ctrl+End** (or the Guide button) opens the menu while you play.

From a front end, it's just:

```
ArchimedesBox.exe --fullscreen "C:\Games\Archimedes\Zarch.adf"
```

[docs/FRONTENDS.md](docs/FRONTENDS.md) has step-by-step setups for each launcher.

### Windows says "Windows protected your PC"

That blue box is Windows SmartScreen. It appears for programs that haven't
been downloaded by many people yet, or that don't carry a paid publisher
signature. It doesn't mean anything was found wrong. Click **More info**,
then **Run anyway**. You only need to do this once per version.

Archimedes' Box is built in the open: every Windows download is made by
GitHub Actions from the source code in this repository, never on anyone's own
PC. The downloads aren't code-signed yet. Once stable releases are signed,
the warning should stop (nightly builds stay unsigned). See the
[code signing policy](#code-signing-policy).

## Saving your games

Archimedes games saved the way they did in 1992: onto a disc. Archimedes' Box
keeps that, and makes it safe:

- **On the game's own disc.** The first time you play, the game is copied to
  `user\saves\<game>\` and that copy is what runs, so a game that saves to
  its disc (high scores, saved positions, options) keeps them there. Your
  original file is never changed, and two versions of a game never share saves.
- **On a save disc.** Games that ask for a separate save disc, and every CD-ROM
  game, get a blank one, ready to put in the drive from the in-game menu
  (**Ctrl+End** or the Guide button). It's kept with the game's saves.
- **On the hard disc.** Games installed to the emulated hard disc (HostFS),
  and applications unpacked from Spark or ArcFS archives, save in
  `user\hostfs\` just as they would on a real machine's hard drive.
- **The machine's own settings** (its battery-backed CMOS memory) are kept per
  machine in `user\cmos\`.

To start a game afresh, delete its folder in `user\saves\`. To back up
everything, copy the `user` folder. [Your saves and settings](docs/USER-DATA.md)
has the details.

## Fully portable

Everything lives in the program's own folder, and nothing is written anywhere
else on your PC: no registry entries, no AppData, no installer. ROMs go in
`roms\` and `podules\`, and your saves, settings, controller layouts,
library and log go in `user\`. Copy the folder to a USB stick or another PC
and it carries on exactly where you left off. Your game collection stays
wherever you keep it; Archimedes' Box only reads it.

## CD-ROMs

An Archimedes read CDs through a drive on an expansion card, and the CD
filing system lived in that card's ROM, so CD games need one of these:

| Card | ROM |
|---|---|
| Acorn SCSI card with CDFS (AKA32 or AKA35) | 64KB, e.g. `aka35_scsi_cdfs.bin` |
| HCCS Ultimate CD-ROM | 128KB, `ultimatecdrom.rom` |

Drag the ROM onto the library (or use **Add ROM...**): it's recognised by
what's inside it, checked, and put in the right place. If a game needs a CD
ROM you don't have yet, a message says so up front and tells you what to get.
The CD's window opens on the desktop so you can start what you like from it,
with a controller layout that works the desktop pointer and the games.

## If something goes wrong

`user\logs\archimedesbox.log` records what happened: which game, how it was
recognised, the machine and controls used, and any error. Attach it to an
[issue](https://github.com/SimplyAustinYT/ArchimedesBox/issues) and we can
see exactly what went on. It never leaves your PC unless you send it.

If the program crashes, it saves a crash report next to it
(`crash-<date>.txt`) and tells you about it the next time it starts. If a
game freezes, a message after 15 seconds offers to close the program
cleanly. And if it keeps crashing as a game starts, it offers to start once
without the shader, bezel and fullscreen, so a graphics setting can't lock
you out.

## The game database

The games are described in an open database,
[archimedes-gamedb](https://github.com/SimplyAustinYT/archimedes-gamedb): about
4,000 entries covering the Archimedes Archive, magazine cover discs and the
published lists, with
the checksums used to recognise each disc, each game's controls and how it
starts. It's updated several times a day, as games are tested and fixed, and
each update reaches players the next time they start Archimedes' Box. You can
follow along on the live [compatibility list](https://archimedesbox.com/games/). It's public domain (CC0), so any emulator or website can use it, and
updates arrive as signed releases. Nothing about you is ever sent
([privacy](docs/PRIVACY.md)).

## Status

**Alpha release 2** ([what's new](CHANGELOG.md)). The library, one-click
play, controllers, save states and rewind, shaders and bezels, CD-ROMs
(including `.cue`/`.bin` dumps) and front-end launching all work, on Windows
and Linux, with real ROMs.

Games are being tested every day, and the
[compatibility list](https://archimedesbox.com/games/) shows the latest: which
games play, which start, which have a known problem, and whose controller
layout has been checked. There's plenty still to come: see the
[roadmap](docs/ROADMAP.md).

**Two kinds of download.** The **stable release** (the download buttons
above) changes only when a new version is ready. The
[**nightly build**](https://github.com/SimplyAustinYT/ArchimedesBox/releases/tag/nightly)
is made every night from the newest work, for anyone who wants fixes as soon
as they're made. Either one tells you when a newer build of its kind is out.
The game database updates itself whichever you use. Found a game that doesn't start, or controls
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
the same licence as Arculator (see [COPYING](COPYING)). It stands on the
shoulders of some brilliant work:

**Archimedes' Box** is made by **Simply Austin**: [youtube.com/@SimplyAustins](https://www.youtube.com/@SimplyAustins?sub_confirmation=1)

**Emulation**
- [Arculator](https://github.com/sarah-walker-pcem/arculator) by **Sarah Walker**
  and contributors: the Archimedes emulation at the heart of it all, including
  the expansion cards. Its own documentation is kept unchanged in
  `readme.txt`, `Readme-LINUX.txt`, `Readme-NETWORKING.txt` and `changes.txt`.
- Starting games by themselves follows [Archimedes Live](https://archi.medes.live)
  by **Paul Stone** and [arculator-libretro](https://github.com/kieranhj/arculator-libretro)
  by **Kieran Connell**.
- Copy protection and disc research from [ADFFS and JASPP](https://jaspp.org.uk/) by **Jon Abbott**.

**The RISC OS look**
- The system font and desktop icons come from RISC OS, released under the
  Apache 2.0 licence by [RISC OS Open](https://www.riscosopen.org/) and
  RISC OS Developments. The font is read from your own ROM when it's there.

**Shaders**
- [crt-guest-advanced](https://github.com/libretro/slang-shaders) by **guest(r)** (GPL),
  crt-geom by **cgwg, Themaister and DOLLS** (GPL), and the CRT beam simulator by
  **Mark Rejhon** ([Blur Busters](https://blurbusters.com/)) and **Timothy Lottes** (MIT),
  from libretro's [slang-shaders](https://github.com/libretro/slang-shaders).
- Run by [librashader](https://github.com/SnowflakePowered/librashader) by
  **SnowflakePowered** (MPL 2.0). See `shaders/README.txt`.

**Libraries**
- [SDL2](https://www.libsdl.org/) (zlib licence) and [wxWidgets](https://www.wxwidgets.org/) (wxWindows licence)
- [zlib](https://zlib.net/) by **Jean-loup Gailly and Mark Adler**, [libarchive](https://libarchive.org/) (BSD)
- [cJSON](https://github.com/DaveGamble/cJSON) by **Dave Gamble** (MIT)
- [Monocypher](https://monocypher.org/) by **Loup Vaillant** (CC0/BSD), which checks the signatures on database updates

**The game database draws on**
- [The Archimedes Archive](https://arcarc.nl/) for the software itself and its details
- [TOSEC](https://www.tosecdev.org/), [No-Intro](https://no-intro.org/), [Redump](http://redump.org/) and [MAME](https://www.mamedev.org/) for checksums and dump quality
- [JASPP](https://jaspp.org.uk/), the Archimedes Software Preservation Project, for which joystick interfaces each game reads
- The games' own manuals and instructions, for their controls

**Logo:** original artwork made for this project (GPL v2, see `assets/`), after
the Stomachion, the puzzle known as Archimedes' box. The game database is
public domain (CC0).

Arculator's maintainers don't accept AI-generated or AI-assisted code.
Archimedes' Box is an independent fork developed with AI assistance, so its
changes must not be sent upstream to Arculator. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Code signing policy

The downloads aren't code-signed yet. When they are, only the Windows
stable releases will be signed; who builds, reviews and approves them, and what
the program sends online, are in [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md).

