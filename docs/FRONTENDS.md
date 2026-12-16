# Using Archimedes' Box with front ends and launchers

Archimedes' Box works like any standalone emulator, so any launcher that can
run a program with a game file can use it:

```
ArchimedesBox.exe [--fullscreen] [--profile=<id>] "<path to game>"
```

- **The game starts straight away.** No setup screens appear.
- **Closing the game window quits the program**, so the launcher knows the game has ended.
- **Your original game files are never changed.** Each game runs from its own
  copy in `user\saves\`, where its saves are kept (see [USER-DATA.md](USER-DATA.md)).
- `Ctrl+End` opens the in-game menu (pausing the game and freeing the mouse); **Full screen** and **Quit game** are there.
- **Controller exit:** hold **Select + Start** for a second to quit back to
  the front end. The Guide/PS button opens the in-game menu (see
  [USING.md](USING.md#4-controllers)). Pads can be switched on after launch.
- **Games start by themselves** on the RISC OS 3 machines, with a short
  fast-forward past start-up (see [USING.md](USING.md)).
- Supported files: `.adf` `.adl` `.apd` `.hfe` `.scp` `.fdi`, and `.zip`
  files holding one of them, so no extraction is needed.

| Option | Meaning |
|---|---|
| `--fullscreen` (or `-f`) | Start fullscreen. Recommended for Big Box and TV front ends. (Fullscreen is also the saved default.) |
| `--windowed` (or `-w`) | Start in a window. |
| `--screen=<shape>` | Fullscreen picture: `4:3` (default), `stretch`, `square` or `integer`. |
| `--monitor=<n>` | Monitor for fullscreen: `1`, `2`, ... (`0` = automatic). |
| `--no-fast-load` | Load from floppy at real speed. |
| `--profile=<id>` | Machine to use: `a3000` (default), `a3010`, `a5000`, `a3000-ro2`, `a310-arthur`. |
| `--no-autoboot` | Start at the RISC OS desktop instead of running the game. |
| `--boot-ff=<ms>` | How much start-up to fast-forward (default 15000; `0` turns it off). |
| `--experimental-jfd` | Also accept `.jfd` discs (preliminary loader, untested). |
| `--list-profiles`, `--help` | Show the profiles and options. |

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
   - **Supported file types:** `adf, adl, apd, hfe, scp, fdi, zip`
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
