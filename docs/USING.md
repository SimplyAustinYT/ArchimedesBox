# Using Archimedes' Box

This page covers what works in the **current** build. Planned features are in
[ROADMAP.md](ROADMAP.md).

## 0. Get Archimedes' Box

Until the first public release, Windows builds come from the project's
automatic builds:

1. Open the repository's **Actions** tab and click the latest successful **Build** run.
2. Under **Artifacts**, download **ArchimedesBox-windows-x64** and unzip it
   somewhere writable, e.g. `C:\Emulators\ArchimedesBox`.
   Avoid `C:\Program Files`, because your saves and settings are stored next
   to the program.
3. The program is `ArchimedesBox.exe`.

## 1. Add your ROMs (one-time)

Archimedes' Box needs the Archimedes operating system ROM, just like a real
machine. It does not ship with one: use ROM files you own.

**Easiest:** in the Game Library click **Add ROM...** and pick your ROM:
the ROM file(s), or the `.zip`, `.7z` or `.rar` they came in. You can also
drag it onto the library window, or just drop it into the `roms` folder next
to the program. Archimedes' Box unpacks it, works out which RISC OS version
it is from the ROM itself, and files it in the right place. Text files in
the archive are ignored, and an archive found in the `roms` folder is moved
to `roms\_imported\` afterwards.

If you'd rather do it by hand, the unpacked ROM file(s) go in the folder for
that version:

| Folder | Operating system | Used by machines |
|---|---|---|
| `roms\riscos311\` | RISC OS 3.11 | A3000 (default), A3010, A5000 |
| `roms\riscos200\` | RISC OS 2.00 | A3000 with RISC OS 2 |
| `roms\arthur120\` | Arthur 1.20 | Archimedes 310 |

The files can have any name. If a ROM is split into several files (e.g.
`IC24.ROM` to `IC27.ROM`), they're loaded in alphabetical order. Files that
aren't a working ROM are not loaded, so you get a clear message rather than
a black screen. The library's status line says if the selected machine's ROM
is missing, and **ROM folder** opens the folder.

## 2. Build your library

Run `ArchimedesBox.exe`. The **Game Library** opens.

- **Add folder...**: pick a folder that holds Archimedes games. All
  subfolders are searched too. Add as many folders as you like.
- Every time the library opens it rescans your folders, so **new games appear
  automatically**. **Refresh** rescans without reopening.
- The first scan of a big folder (especially one full of zips, or on a
  network drive) can take a while; a progress window shows how many games
  have been found and lets you cancel. Later scans are quick, because what's
  in each zip is remembered in `user\library-cache.txt` until the zip
  changes.
- Type in the **search box** to filter the list.
- **Remove folder...** takes a folder out of the library. The games themselves
  are not deleted.

**Supported game files:** `.adf`, `.adl`, `.apd`, `.hfe`, `.scp`, `.fdi`
(plus BBC-style `.ssd`/`.dsd`), and **`.zip` files** holding one of these.
A zip is unzipped into the game's save folder the first time you play it; if
it holds several discs, the one whose name sorts first ("Disc 1") is used.
`.jfd` discs: see "Experimental: JFD" below.

## 3. Play

- **Double-click** a game (or select it and press **Enter**, or click **Play**).
- **Machine:** the A3000 suits most games. If one doesn't work, try the A5000
  or another machine.
- **Play fullscreen:** start in fullscreen. `Ctrl+End` leaves fullscreen and
  releases the mouse.
- **Close the game window** to go back to the library. The game you played
  stays selected.

**Starting the game:** with **Start games automatically** ticked (the
default), the game runs by itself: RISC OS starts, then runs the game
on the disc. Archimedes' Box reads the disc's directory and runs its
own `!Boot` if it has one, otherwise its application (the `!` folder, never
a readme or `!System`), otherwise its first program file. Some games are
desktop programs: they put an icon on the icon bar at the bottom right,
and you click it to play (Chess 3D works this way). While it starts,
the emulator fast-forwards for a moment so you don't sit through the
start-up. A **STARTING GAME...** bar at the bottom of the screen shows the
progress.

**Fast loading:** with **Fast loading** ticked (the default), the emulator
also speeds up whenever the floppy drive is loading, shown by **FAST
LOADING...** at the bottom of the screen. Sound is muted while it does this.
If a game misbehaves (for example it plays music from disc), untick **Fast
loading** or use `--no-fast-load`.

- This works on the RISC OS 3 machines (A3000, A3010, A5000). The RISC OS 2
  and Arthur machines start at the desktop.
- If a game doesn't start by itself (for example a disc with several
  programs, or one that isn't a `!` application), untick **Start games
  automatically**, then open the floppy icon at the bottom left of the
  desktop and double-click what you want.
- If you still see the start-up, or the fast-forward skips past something
  you wanted to see, change its length with `--boot-ff` (see below).

## 4. Your saves

Each game runs from its own copy in `user\saves\`, so your original files are
never changed and your saved games are kept together for easy backup. To
start a game afresh, delete its folder in `user\saves\`. See
[USER-DATA.md](USER-DATA.md) for details and backup tips.

## Command line and front ends

```
ArchimedesBox.exe                          open the game library
ArchimedesBox.exe "C:\Games\Zarch.adf"      play a game directly
ArchimedesBox.exe --fullscreen --profile=a5000 "C:\Games\Zarch.adf"
ArchimedesBox.exe --no-autoboot "C:\Games\Zarch.adf"   start at the desktop
ArchimedesBox.exe --boot-ff=8000 "C:\Games\Zarch.adf"   fast-forward 8 s (0 = off)
ArchimedesBox.exe --no-fast-load "C:\Games\Zarch.adf"  load at real floppy speed
ArchimedesBox.exe --list-profiles
```

A game started this way quits back to the launcher when you close it. Setups
for LaunchBox/Big Box, Playnite, ES-DE, RetroBat, Pegasus and Steam are in
[FRONTENDS.md](FRONTENDS.md).

## Advanced: Arculator mode

**Advanced (Arculator)...** in the library opens Arculator's original
configuration picker, for building custom machines (hard discs, expansion
cards and so on). Saved configurations can also be started by name:
`ArchimedesBox.exe "My A3000"`.

## Experimental: JFD discs

Many games preserved by the JASPP project come as `.jfd` files. Arculator
contains a JFD loader that its author marked as preliminary and switched
off. Archimedes' Box can switch it on if you ask:

```
ArchimedesBox.exe --experimental-jfd "C:\Games\Game.jfd"
```

It hasn't been tested yet, so it may not work. A more reliable route, which
runs JFDs through JASPP's own ADFFS tool inside RISC OS as Archimedes Live
does, is on the roadmap.

## Limits

- Keep game paths under 230 characters.
- Install somewhere writable (not Program Files).
