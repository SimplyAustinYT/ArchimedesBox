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

Put the ROM file(s) in the folder for that version, next to the program:

| Folder | Operating system | Used by machines |
|---|---|---|
| `roms\riscos311\` | RISC OS 3.11 | A3000 (default), A3010, A5000 |
| `roms\riscos200\` | RISC OS 2.00 | A3000 with RISC OS 2 |
| `roms\arthur120\` | Arthur 1.20 | Archimedes 310 |

The files can have any name. If a ROM is split into several files, they're
loaded in alphabetical order. If a game needs a ROM you haven't added, you're
told which folder it goes in. (Planned: drop any ROM file in and it's
identified and filed automatically.)

## 2. Build your library

Run `ArchimedesBox.exe`. The **Game Library** opens.

- **Add folder...**: pick a folder that holds Archimedes games. All
  subfolders are searched too. Add as many folders as you like.
- Every time the library opens it rescans your folders, so **new games appear
  automatically**. **Refresh** rescans without reopening.
- Type in the **search box** to filter the list.
- **Remove folder...** takes a folder out of the library. The games themselves
  are not deleted.

**Supported game files:** `.adf`, `.adl`, `.apd`, `.hfe`, `.scp`, `.fdi`
(plus BBC-style `.ssd`/`.dsd`). `.jfd` and zipped games are planned.

## 3. Play

- **Double-click** a game (or select it and press **Enter**, or click **Play**).
- **Machine:** the A3000 suits most games. If one doesn't work, try the A5000
  or another machine.
- **Play fullscreen:** start in fullscreen. `Ctrl+End` leaves fullscreen and
  releases the mouse.
- **Close the game window** to go back to the library. The game you played
  stays selected.

**Starting the game:** at this stage RISC OS starts first. The game starts by
itself only if its disc auto-boots; otherwise open the floppy icon at the
bottom left of the desktop and double-click the game. Starting every game
automatically is the next milestone.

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

## Limits

- Keep game paths under 230 characters.
- Install somewhere writable (not Program Files).
