# Using Archimedes' Box with front ends and launchers

Archimedes' Box works like any standalone emulator, so any launcher that can
run a program with a game file can use it:

```
ArchimedesBox.exe [options] "<path to game>"
```

It works the way RetroArch does for front ends: one program, the game's path
on the end, and options for the screen and fullscreen.

- **Any copy is recognised, whatever its file is called.** The game is
  identified by its checksum against the game database, exactly as in the
  library, so a renamed file, a zip, a No-Intro or TOSEC name or a disc 2
  all get the game's own setup: its machine, its controller layout, how it
  starts, its card, its copy-check warning. Discs the database doesn't know
  start with the standard setup.
- **The game starts straight away.** No setup screens appear. Magazine discs
  and collections open on the desktop with the disc's window, as in the
  library.
- **Games on several discs:** point the front end at disc 1 (the other discs
  are found by name: "Disk 2", "Disc 2 of 2", "Side B"), or at an **.m3u
  playlist** listing the discs, one per line, as RetroArch uses. Started from
  a later disc, the game starts from disc 1. The other discs are swapped in
  from the in-game menu.
- **Closing the game window quits the program**, so the launcher knows the game has ended.
- **Your original game files are never changed.** Each game runs from its own
  copy in `user\saves\`, where its saves are kept (see [USER-DATA.md](USER-DATA.md)).
- `Ctrl+End` opens the in-game menu (pausing the game and freeing the mouse); **Full screen** and **Quit game** are there.
- **Controller exit:** hold **Select + Start** for a second to quit back to
  the front end. The Guide/PS button opens the in-game menu (see
  [USING.md](USING.md#4-controllers)). Pads can be switched on after launch.
- **Games start by themselves** on the RISC OS 3 machines, with a short
  fast-forward past start-up (see [USING.md](USING.md)).
- **A bad dump** (damaged when it was copied) still plays, with a message as
  it starts, because a front end can't offer a better copy the way the
  library does.
- Supported files: `.adf` `.adl` `.apd` `.hfe` `.scp` `.fdi` `.jfd` `.ssd`
  `.dsd`, CD-ROM images (`.iso`), `.zip` files holding one of them (no
  extraction needed), application archives (Spark, ArcFS, RISC OS zip) and
  `.m3u` playlists.
- **Options are for that run only.** `--windowed`, `--shader` and the rest
  never change your own settings (`user\settings.cfg`); the library and
  games started without options keep using those.

| Option | Meaning |
|---|---|
| `--fullscreen` (or `-f`, `-fullscreen`, `--full-screen`, `-fs`, `--fullscreen=1`) | Start fullscreen, as RetroArch's `-f`. Recommended for Big Box and TV front ends. (Fullscreen is also the saved default.) |
| `--windowed` (or `-w`, `-window`, `--fullscreen=0`) | Start in a window. |
| `--bezel=on` / `--bezel=off` / `--bezel=<picture>` | A bezel round the game, or none; a picture's name picks one from the `bezels` folder (`--bezel="Acorn A3010"`). |
| `--screen=<shape>` | Fullscreen picture: `4:3` (default), `stretch`, `square` or `integer`. |
| `--shader=<name>` | Screen effect: a preset in the `shaders` folder by name (`--shader="Archimedes CRT"`), or `none`. |
| `--monitor=<n>` | Monitor for fullscreen: `1`, `2`, ... (`0` = automatic). |
| `--machine=<id>` (or `--profile=<id>`) | Machine to use instead of the game's own: `a3000`, `a3010`, `a5000`, `a5000-8mb`, `a3000-ro2`, `a310-arthur`. |
| `--card=<id>` | Expansion card to fit: `none`, `auto` (the game's own), or a card's name (`aka32`, `ultimatecdrom`...). |
| `--layouts=on` / `--layouts=off` | Controller layouts for the game. Off: play with keyboard and mouse; the controller is only the game's joystick. |
| `--autoboot` / `--no-autoboot` | Run the game, or stop at the RISC OS desktop. |
| `--fast-load` / `--no-fast-load` | Load from floppy at full speed, or at real speed. |
| `--boot-ff=<ms>` | How much start-up to fast-forward (default 15000; `0` turns it off). |
| `--no-jfd` | Ignore `.jfd` discs (their loader is preliminary). |
| `--list-profiles`, `--help` | Show the machines and options. |

An option Archimedes' Box doesn't know (a front end's own, say) is skipped
and noted in `user\logs`, so the game still starts. A mistyped machine,
card, shader or bezel name stops with a message saying what was wrong,
rather than starting the game with the wrong setup.

> Tip: install Archimedes' Box somewhere writable, such as
> `C:\Emulators\ArchimedesBox`, not `C:\Program Files`. It keeps its user
> data next to the program.

---

## LaunchBox and Big Box

1. **Tools → Manage → Emulators → Add.**
2. **Emulator name:** `Archimedes' Box`.
   **Application path:** browse to `ArchimedesBox.exe`.
3. **Default command-line parameters:** `--fullscreen`.
   Leave "Remove quotes", "Remove file extension and folder path" and "Use
   file name only" **unticked**. LaunchBox adds the quoted game path itself.
4. **Associated platforms:** add `Acorn Archimedes` and tick **Default emulator**.
5. Zipped games work as they are. Leave **Extract ROM archives before
   running** unticked, so the zip itself is passed in and its saves stay in
   one place.
6. **Import:** *Tools → Import → ROM Files*, choose your Archimedes games
   folder, platform **Acorn Archimedes**, emulator **Archimedes' Box**.
   LaunchBox can scrape box art and details during the import.

**Exiting games in Big Box:** closing the game window ends the game cleanly,
so Big Box's controller "exit game" combination works. Many Archimedes games
use the **Esc** key. If your emulator's AutoHotkey script closes the
emulator on Esc, consider removing that line so Esc reaches the game.

**A different machine for one game:** in the game's *Edit → Emulation*
settings, add a custom command line such as `--fullscreen --profile=a5000`.

*Planned:* a LaunchBox plugin that sets all this up in one click (see the roadmap).

## Playnite

1. **Library → Configure Emulators → Add** and choose **Custom**.
2. Name it `Archimedes' Box` and set **Installation folder** to the
   Archimedes' Box folder.
3. Add a **custom profile**:
   - **Executable:** `{EmulatorDir}\ArchimedesBox.exe`
   - **Arguments:** `--fullscreen "{ImagePath}"`
   - **Working directory:** `{EmulatorDir}`
   - **Supported file types:** `adf, adl, apd, hfe, scp, fdi, jfd, iso, zip, m3u`
   - **Platform:** Acorn Archimedes
4. Use **Add Game → Scan automatically**, point it at your games folder and
   pick this emulator profile.

## ES-DE (EmulationStation Desktop Edition)

Ready-made files are in [`frontends/es-de/`](../frontends/es-de/).

1. Copy `es_systems.xml` and `es_find_rules.xml` into `ES-DE\custom_systems\`.
   If you already have custom files there, merge the `<system>` and
   `<emulator>` blocks into them.
2. Edit the paths in `es_find_rules.xml` to where `ArchimedesBox.exe` is.
3. Put your games in `ROMs\archimedes\` and restart ES-DE.

**RetroBat** is built on EmulationStation too. Its config files differ from
ES-DE's, but the same command line works:
`"<path>\ArchimedesBox.exe" --fullscreen %ROM%`.

## Pegasus

Copy [`frontends/pegasus/metadata.pegasus.txt`](../frontends/pegasus/metadata.pegasus.txt)
into your Archimedes games folder, edit the program path, and add the folder
in Pegasus' settings.

## Steam (via Steam ROM Manager)

Add a parser:

- **Parser type:** Glob
- **Configuration title:** `Acorn Archimedes`
- **ROMs directory:** your games folder
- **Executable:** the full path to `ArchimedesBox.exe`
- **Command line arguments:** `--fullscreen "${filePath}"`
- **User's glob:** `${title}@(.adf|.ADF|.apd|.APD|.hfe|.HFE|.scp|.SCP|.zip|.ZIP)`

Then *Preview → Generate app list → Save to Steam*.

## Any other launcher

Point it at `ArchimedesBox.exe` with arguments `--fullscreen "<game path>"`.
If the launcher can't add quotes itself, add them around its game-path
placeholder, because many game names contain spaces.
