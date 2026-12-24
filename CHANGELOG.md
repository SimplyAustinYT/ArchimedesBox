# Changelog

All notable Archimedes' Box changes are listed here (it was called ArcPlay until 0.2). Arculator's own history is in
`changes.txt` and the git log.

## [Unreleased]

### Risc PC games (prototype, on the riscpc-prototype branch)

- RISC OS Select ROMs work on the Risc PC (4.39 plays the same games as 4.02, and Wari, Chicken and Munchy too). The newest RISC OS 4 ROM is used by default: Select 6.16 refuses older programs ("obsolete executable file format"), so it's only used when it's the only Risc PC ROM or a game asks for it. A fresh CMOS each start stops Select warning that the system wasn't shut down.
- !PlayIt, when the player has added it to the Archimedes' hard disc, is copied to the Risc PC and booted before the game.

- Programs with names longer than RISC OS 3.1's ten letters (!StuntDriver) are found when the game goes to the Risc PC: Stunt Drivers plays instead of starting its library file.
- Zipped !System folders on a game's CD (AMCOG's audio-modules, RDSP's zip) are unpacked and merged into the Risc PC's !System: Legends of Magic finds TimPlayer and starts.
- Games made for the Risc PC (requires.cpu "risc-pc" in the game database) now play on RPCEmu, a Risc PC emulator (GPL 2), when it's in the program's `riscpc` folder and a Risc PC ROM (RISC OS 3.50 or later) is in `roms/riscpc`. Archimedes' Box puts the game on the Risc PC's hard disc, starts RISC OS with the System resources and its own screen modes, and runs the game. Without them it still says the game needs a Risc PC. Blurp, Repton 1 and 2 ProAction, Trapper, Tremor 2 and the Sim City 2000 Risc PC version play this way; Heretic, Hexen and the FQuake demo run their demos; Bubble Impact gets to its game; Abuse and the Ankh demo start. See `riscpc/README.md`, and `riscpc/TESTED.md` for each game tried.
- On RISC OS 3.50 the Risc PC loads the Toolbox modules from !System, as RISC OS 3.60 has them in its ROM: Abuse looked for them in a folder no one set up.
- The Risc PC sets up `Boot$Dir` and `Choices$Write` as a Risc PC's own !Boot does, for programs that keep their settings there: Bubble Impact stopped with "File name '.choices.BubImpact' not recognised".
- The Risc PC also loads BootCommands (IfThere and the like, which a Risc PC's !Boot loads; the Emotions demo used it) and sets `Wimp$Scrap` as !Scrap does (Tremor 2 stopped with "needs a !Scrap directory (and file)" and now plays).
- A program named by the database's `boot.run` is found one folder down too: Repton 2 ProAction now plays, as does Repton 1 ProAction, now marked as needing a Risc PC.
- Games of more than one floppy can change discs on the Risc PC: hold Select and press RB for the next disc or LB for the one before (RPCEmu's title shows the disc for a few seconds). Holding Select and Start for a second leaves the Risc PC, copying the save disc back as before.
- Controllers work on the Risc PC: while it runs, Archimedes' Box plays the game's controller layout (from the game database or your own) as key presses and mouse moves for RPCEmu, which has no controller support of its own. Repton 1 ProAction starts with Start and digs left with the stick.
- The Risc PC starts full-screen when Archimedes' Box would (Ctrl-End leaves full-screen, as in RPCEmu).
- With several Risc PC ROMs in `roms/riscpc`, the newest is used, or for a game the database marks with `requires.riscos_max` the newest up to that version (the Ankh demo plays on RISC OS 3.71 but finds too little video memory on 4.02). Your RISC OS 3.71 and 4.02 ROMs open up more: 13s, Kim, KHangman, KQuiz and Kevmon start (3.60 or later), Heroes of Might and Magic 2 reaches its menu and Voyager starts (4.02).
- A Risc PC game on a floppy (.adf) goes in the Risc PC's drive 0 (its save copy, which gets back what the game writes when the Risc PC closes): Quake Resurrection's installer disc opens, and Eternal Destiny's install wizard starts.
- A Risc PC CD that only holds the game as a zip (AMCOG's) has the zip's program put on the Risc PC's hard disc, and any !System folders that come with it (AMPlayer, RDSP) merged into the Risc PC's !System, as the CD's ReadMe has the player do: Cyborg, Star Mine and Escape from the Arcade now play.
- A Risc PC game on CD plays from the Risc PC's own CD-ROM drive (an .iso image), on RISC OS 3.60 or later: 3.50's ROM has no CD filing system, and Archimedes' Box says so.

### More games start

- RO31Compat (Archimedes' Box's own module for RISC OS 3.1) now also answers
  RISC OS 3.5's Wimp_ReadSysInfo 8 (the desktop font: the system font, 0),
  which stopped Desdemona with "Bad parameter passed to Wimp in R0".
- A CD dump's .bin started on its own (a front end that lists the .bin)
  plays through the .cue beside it, instead of "not a game file".
- Games ported with UnixLib that bring their own "etc" folder (termcap)
  have UnixLib pointed at it (UnixFS$/etc), as their ReadMe asks: NetHack
  gets past "Unknown terminal type: acorn12".
- A !PlayIt made from PlayIt's modules now has PlayIt:Ensure, which later
  games run to load PlayIt ("File 'PlayIt:Ensure' not found": Desdemona,
  Islands). One made by an earlier version gets it when a game starts.

### Fixes

- A start-up the game database gives for one copy of a game is now used
  only for that copy (the database's new boot.dumps): Talisman's good copy
  and its .jfd start again, after the alternate copy's fix had stopped them.

### A BBC Micro bezel

- A new bezel, "BBC Micro": the BBC Micro's keyboard either side of the
  game, with its three red lights at full brightness: POWER (always on),
  DISK (lit while the disk drive runs) and CAPS (lit while Caps Lock is on,
  following the Caps Lock key).
- With bezels on, BBC Micro games played through !65Host are framed by it
  (and Risc PC games by the Risc PC one), whatever bezel is chosen for
  Archimedes games.
- Bezels can now have a Caps Lock light and a power light's glow, as well
  as the disc light.

### Risc PC games in the Risc PC bezel

- With bezels on, Risc PC games (played on RPCEmu) are framed in full
  screen by the "Acorn Risc PC" bezel, with its DISK light lit while the
  Risc PC's hard disc, HostFS, CD-ROM or floppy is busy.

### A Risc PC bezel

- A new bezel, "Acorn Risc PC": the Risc PC's case either side of the game,
  with its lights as on the real machine: POWER green and always on, DISK
  amber, lit at full brightness while the drive runs.
- Bezels can have a picture of their light lit ("<name>.disk.png", placed
  with disk_light_image in the bezel's .cfg), faded in while the drive
  runs, as the Risc PC one does.

### A start-up box

- While Archimedes' Box starts and reads a big library, a box like the one
  RISC OS 3 shows as it starts: the logo, the name, the year and version,
  and "Initialising . . .", until the library is on screen. Games started
  from a front end don't show it.

### One library per machine

- Square buttons at the top left of the library, pixelated like the rest of
  the program: the Archimedes logo, the BBC's owl and the Risc PC's RISC OS
  cog, each with its name under it as on the machine. Each lists only that machine's games (the game
  database says which machine a game is for: BBC discs and tapes and games
  run through !65Host are the BBC's, games that need a Risc PC are the Risc
  PC's), so the libraries stay tidy. Right-click the Archimedes logo for
  About.

### BBC Micro ROMs for B-em

- Drop the BBC Micro's ROM files (os12.rom, basic2.rom, dfs09.rom and the
  others B-em knows), or a folder or zip of them, onto the library and
  they go into B-em's roms folder. Until they're there, BBC games say
  "Needs BBC ROM", with the files named in their details.

### "Needs ..." in the library

- A game that would run but is missing something it needs now says so in
  the library's Status column, instead of its tested status: Needs ROM,
  Needs !System, Needs !PlayIt, Needs !65Host, Needs B-em, Needs fonts,
  Needs CD ROM, or Risc PC only. Its details say exactly what's missing and
  how to add it (drop it on the library). Once it's added, the game goes
  back to Plays, Starts or whatever testing found.

### Drop RISC OS parts on the library

- Drop a !System, a !Boot, a !Fonts, !PlayIt, !65Host, B-em, a whole
  HardDisc4 (folder or zip), or an archive of any of them onto the library,
  and Archimedes' Box puts each part where games find it, as it does for
  ROMs, then says what it installed. Game discs dropped are still added as
  games, and the !System folders that come with games aren't taken from
  them.
- Fonts that aren't in the ROM (Sassoon, NewHall, Selwyn, Sidney from
  HardDisc4) go in user/hostfs/!Fonts and are added to RISC OS's fonts
  when a game starts: Stargate needs Sassoon.

### SDL games' libraries included

- The program folder now brings SharedUnixLibrary (BSD) and DRenderer
  (GPL v2.0), the two !System modules games ported from Linux load, so
  those games no longer need you to find them. Their licences are in the
  zip in the system folder.

### RISC OS System resources included
- Archimedes' Box now comes with RISC OS Open's free "System resources" (the !System modules for RISC OS 3.1 to 4, Apache 2.0 licence), in a new `system` folder. It's installed into `user/hostfs/!System` the first time the program starts, so games that need ABCLib, CLib, FilterMgr, DrawFile, the Toolbox and other newer modules start without asking for a !System. A !System you add yourself is still merged over it.
- MemAlloc comes with it too: Archimedes' Box's own version of the small module many games of the time load from their !Run files for *ScreenSize, *SpriteSize, *RMASize and the like, written from scratch from the commands' documented behaviour (no Acorn code). Battle, Brix2, Navigator, Shove, WhichWay and Arkanoid now start without asking for it. When a game asks for an area to shrink further than it can (*RMASize 0 while modules are in it), MemAlloc now shrinks it as far as it can and carries on, unless the game said what to do instead: YAIG stopped with "Unable to move memory" and now plays.
- RO31Compat comes with it too, for programs made for RISC OS 3.5 that need little or nothing from it: it answers the OS_ScreenMode call on RISC OS 3.1, so programs built with later libraries no longer stop with "SWI &65 not known" (Pssst now starts), and desktop programs that ask for the newer window manager no longer stop with "Bad version number passed to Wimp_Initialise". Also written from scratch, from the documented behaviour, and loaded only on RISC OS 3.1.
- Programs that keep their settings where RISC OS 3.5 and later keep them (`Choices$Write`, `Choices:`) now find that place on RISC OS 3.1 too: Archimedes' Box points it at a Choices folder in your user folder, as the start-up of later machines did. Scavenger stopped with "Bad file name '.ymbj'" and now starts.
- When a game needs a module neither of these has (WindOpen or DRenderer, for example), the box that asks for it now says to look in a !System from a hard disc of the time, or with the program the module came from, rather than pointing at the RISC OS Open download Archimedes' Box already has.

### PlayIt from its modules
- PlayIt as some discs have it, an archive of its modules and drivers with no `!PlayIt` application (the RISC OS 4 CD's `PLYIT154`), can now be dropped on the box that asks for !PlayIt. Archimedes' Box makes the `!PlayIt` a hard disc of the time had from it (the module, its drivers and a `!Boot` that sets `PlayIt$Path`), so games that ask for `<PlayIt$Path>Standard` find it: MastMind now starts. An archive holding the `!PlayIt` application itself can be dropped too.

### BBC Micro games in B-em
- With B-em, the BBC Micro emulator (github.com/stardot/b-em), unzipped into `user/bbc/b-em`, BBC Micro discs (`.ssd`, `.dsd`) play in it instead of !65Host: it emulates the BBC's own hardware, so games that drive the BBC's video and timer chips directly run. The disc boots by itself, full screen. BBC tapes (`.uef`, `.csw`) play in it too; without it they say where to get it.

### BBC Micro games through !65Host
- BBC Micro games that run through Acorn's BBC Micro emulator `!65Host` (it came with RISC OS 3 on Applications Disc 2) now start once you've added it: drop `!65Host`, the folder that holds it, or that Applications disc's `.adf` on the box that asks for it, and Archimedes' Box keeps it next to `!System` and has the desktop see it before the game starts. BBCGames' Duck now plays (it stopped with "!65host cannot be found"). A game that says it can't find !65Host gets the same box when it ends, and the game database can say a game needs it (`requires.resources`: `"!65Host"`).
- BBC Micro disc images (`.ssd`, and side 0 of a `.dsd`) now start too. RISC OS can't read a BBC Micro's DFS disc, and !65Host reads its files from the floppy in drive 0, so the game's copy in its save folder is an ADFS floppy holding the BBC disc's files (its DFS folders as folders, with their BBC load and run addresses) and a `!PlayBBC` program that starts !65Host on it with the disc's own boot option, as SHIFT-BREAK did. Nevryon's BBC Micro disc now boots by itself to its title and instruction pages. !65Host only emulates the BBC Micro's operating system, not its hardware, so games that program the BBC's video or timer chips directly stop when they reach them (Nevryon's levels don't start); BASIC games and programs that keep to the operating system run.

### Game files with ? < > in their names
- A game whose program folder has a "." in its name on the PC (unpacked from an archive made on a PC, where "!High.Low" stands for RISC OS's `!High/Low`) now starts: Archimedes' Box asked for `!High`, and HighLow stopped with "Directory 'HostFS:$.Games.HighLowdes.!High' not found".
- A file whose RISC OS name has a `?`, `<` or `>` in it is now unpacked under the name HostFS gives it on the PC (`ready#` for `ready?`), so the game finds it again. It used to be written with an underscore, and Rock Hard Fluffy Thing stopped with "File 'RHFTSounds:ready?' not found". A game already installed keeps its old copy until it's installed again.
- Opening a file on the hard disc with a request RISC OS 3.1 sometimes passes that HostFS didn't know now opens it, instead of leaving the game with "Handle is either illegal or has been closed" (Rock Hard Fluffy Thing's level list). Rock Hard Fluffy Thing now plays.
- A game that is a program on its own in an archive (a BASIC game with no application folder round it) now starts with its own folder as the current folder, as its player would have set it, so it finds the files it opens by name. Bob and Trev: Resurrection stopped with "Handle is either illegal or has been closed at 2210" and now plays.
- A game one folder down in its archive is now found when that folder's name is longer than ten letters ("SuperFoulEgg.!SuperFE"): Super Foul Egg started at an empty desktop and now plays.
- A program that only has the icons RISC OS 3.5 and later use (`!Sprites22`) gets a copy under the old name (`!Sprites`) when it's unpacked, so its start-up no longer stops on RISC OS 3.1 with "File '...!Sprites' not found". Dungeon (Zork) now plays.

### Railway simulations without WindOpen
- The game database can now name a program inside a game's application to start (`!penzance.!Run2`), and it runs with the application as the current folder, as the game's own `!Run` would have set it. Dee-Kay Systems' railway simulations (Penzance Traffic Control, Paddington Control, Cornish Riviera and the others) use this to start full screen, as on a BBC Micro, instead of asking for the WindOpen module of the time that opened them in a desktop window.

### Free games on the website
- archimedesbox.com has a new Free games page: 42 freeware and public-domain Archimedes games whose own documentation allows them to be shared, to download one by one or as a single 6 MB pack. Each is the original archive, unaltered, with the author's own words quoted and every game's terms gathered in one file. The program itself is unchanged.

### More of the library recognised by name
- A file named in the TOSEC style, with a bare version after the title ("Ankh 1.0 (1998)(Artex Software)", "Aztecs 1.00"), a disc image packed in an archive ("….iso.zip", "….bincue.zip"), or a JASPP disc with its product code on the end ("Sensible Soccer (1993) (Renegade) F1032601"), is now recognised from its name. A title that ends in a number after a dash ("Archive - Volume 1 - 21") keeps it. Games and discs the database didn't know when the library last looked at them are looked up again by name, so CD images too big to read are filed under their game. In one large test library of 2,270 files, about 800 more are now recognised from their names alone (before their discs are read), and every file already recognised by name kept its game.

### Game files with accented names on Linux
- Started with no language set (an empty LANG, as some front ends, services and scripts do), Archimedes' Box couldn't find a game file whose name has an accent or other non-English letter, such as "QuAda 1.00ß.zip", and said "Can't find the game file". It now reads file names as UTF-8 in that case, as Linux names them. Windows wasn't affected.

### Genres
- The game database now says what kind of game each one is (platform, shoot 'em up, puzzle, racing, sports, board game and so on), for about 740 games and demos so far. The compatibility list on the website can be filtered by genre.

### Games that write to free space on a .jfd disc
- .jfd disc images leave out the parts of the disc that held nothing, even though the real disc was fully formatted. A game that keeps something in its disc's free space couldn't read or write it there. On a plain disc with no copy protection in its layout, those parts now read as blank and can be written, as on the real disc. Blaston (which keeps the machine's settings on its disc) and Hoverbod (whose set-up saves the old settings before it starts) now reach their title screens. 15 other games on .jfd discs were checked and still start as before.

### Clearer "Starts"
- In the library, the game's details and on the website, "Starts" now says it hasn't been played yet: the game reaches its title screen by itself, and may well play fine, but nobody has played it here yet.

## [0.2.0-alpha.2] - 2026-12-19

Alpha release 2: fixes found by testing games that had never been started
before, and the groundwork for signed Windows releases.

### Games start on the machine they need
- A game whose database entry says how much memory it needs, but not which machine, now starts on one with enough: over 2MB picks the A5000 and over 4MB the 8MB A5000, as the database format always said. Pandora's Box used to start on the 2MB A3010, say it needed 780K and start again; now it goes straight to its title screen.

### Signed Windows releases (once approved)
- Stable releases can now be code-signed through SignPath Foundation's free open-source programme, so Windows stops warning about an unknown publisher. The build signs `ArchimedesBox.exe` and the expansion-card DLLs after each release is approved by hand; nightly builds stay unsigned. It switches on when the project is accepted (see `CODE_SIGNING_POLICY.md`); until then releases go out unsigned as before.

### Multi-disc games start on disc 1
- A game with two or more discs no longer gets the wrong disc put in when RISC OS itself looks for a file through one of its own paths (such as `WindowManager:Sprites`). Pandora's Box started with disc 2 in the drive and stopped at an empty desktop.

### The Archimedes copy before a Risc PC version
- When you have both, the library plays a game's Archimedes copy rather than its Risc PC version (No-Intro's "RPC Version" of Lemmings, Oh No! More Lemmings and Populous), which can't run on the Archimedes machines.

### RISC OS 2 games on .jfd discs start
- On the RISC OS 2 machine, a game whose disc is a .jfd image wasn't started, leaving you at the desktop. Its catalogue is now read the same way as on RISC OS 3, so its !Boot or program is run for you. Fine Racer, which needs RISC OS 2, now starts and plays.

## [0.2.0-alpha.1] - 2026-12-18

Alpha release 1, the first stable release.

### Stable releases and nightly builds
- Releases now come in two kinds. **Stable releases** are made from a version tag (the first is Alpha release 1, v0.2.0-alpha.1) and are what the website offers. **Nightly builds** are made every night from the newest work, whenever it has changed, and published as the "nightly" pre-release. Working on the next version never changes the stable download.
- Each build checks for newer builds of its own kind: a stable build tells you about the next stable release, and a nightly build about the next nightly.
- The game database is separate from both: it updates itself whenever it changes, whichever build you use.

### --no-fast-load works again
- Starting a game with `--no-fast-load` (or `--fast-load`) from the command line or a front end was overridden by the game's own fast-loading choice. The command line now wins for that run, so you can watch and hear a game load at real speed.

### Games that need a write-protected disc
- Some games check that their disc is write-protected, as it was in the box: Ibix the Viking stopped at "This disk MUST be write-protected". Games marked so in the database now get their discs write-protected (their save disc stays writable), and the A3010 and A5000's disc controller reports it the way the real one did.

### Games that check whether they're on a hard disc
- Asked to describe the HostFS disc (where games unpacked onto the hard disc live), ADFS used to ask for a disc called "HostFS" again and again. The Last Offence demo does this to see whether it runs from a floppy or a hard disc. Archimedes' Box now answers the way a real hard disc install would, so the demo starts.

### Cut-off ArcFS archives still unpack
- An ArcFS archive whose last file was cut off (the James Pond 2 demo's copy is missing the end of its ReadMe) used to fail as "Damaged" and leave an empty game folder. Now the cut-off file is skipped and everything else is unpacked, so the demo starts.

### A RAM disc for games that use one
- A game unpacked onto the hard disc that keeps files on the RAM disc (RAM::RamDisc0), which its player would have configured, now gets a 192K RAM disc, as games on floppies that use one already did.

### Sprite area for games that use the short commands
- A game that loads its sprites with "*SLO." or grabs them with "*SG." (the short forms of SLoad and SGet) wasn't given a system sprite area, which RISC OS 3 leaves empty. Wally Varley's Patience stopped with "No memory in system sprite area at line 4370"; it now starts.

### The right program when several start like the game
- When a game's folder holds several programs whose names start like the game's, Archimedes' Box now starts the one that shares the most of the game's name. Deskopoly (MonopolyDA) opened its map folder !MonoMaps instead of !Monopoly, and the Paradox demo could start its !ParaScrap helper instead of !ParaDemo.

### More room for games on the 2MB machines
- With RISC OS Open's !System added, its newer shared C library was loaded before every game, taking about 175K. On the 2MB A3010 that left too little for some older games ("Application needs at least 680K", Diggers; 800K, Ground Hog). It's now loaded only on the 4MB machines (its small CallASWI module still on all of them: Mice needs it); a program that needs the newer library ("Unknown library chunk") is started again on the A5000, where it is.

### Games copied from several discs find their other discs
- A game copied from several floppies onto the hard disc keeps each disc in its own folder, and finds the others through settings their programs make when the Filer first sees them. Archimedes' Box now lets the Filer see the programs in the game's other folders before the game starts, as opening those folders did on a real machine. Birds of War, which waited for "Please insert disc 'BOWSound'", now reaches its flight roster.

### Doom Trilogy no longer starts a Doom editor
- Many archive folders keep a game's source code, editors, patches and tools beside it, and those files were known as the game, so Play could pick one of them: Doom Trilogy started the Alienate conversion, which comes first alphabetically. The game database now marks such files as extras, and Archimedes' Box puts them last when it picks which copy to play. A file not in the database whose name says it's source code or an editor is put last too.

### The game, not the tool beside it
- When an archive keeps its programs one folder down, Archimedes' Box now starts the one named like the game, as it already did at the top level. Burn 'Out comes with a Speed Control tool beside it, and that tool opened instead of the game; now the game starts.

### Folders that differ only in letter case (Linux)
- A zip made on RISC OS can name one folder in two ways ("alphabet" and "alphAbet": RISC OS doesn't mind case). On Linux they were unpacked as two folders and the game found only half its files (Hive: "Couldn't find resource"). They're now unpacked into the one folder, as Windows always did.

### VGA modes for the games that need them
- A game whose database entry says `requires.monitor: "vga"` now gets a multisync monitor configured (MonitorType 1, not auto), so RISC OS lets it use modes 25-28. Chris Hall's Fruit Machine, which said "Modes 21, 27 and 28 are not available", now runs.

### "*CH." in unpacked games
- RISC OS 2 games that abbreviate ChannelVoice as "*CH." got RISC OS 3's ChangeDynamicArea instead ("Bad parameters"). Archimedes' Box already fixed this for disc images; games unpacked from archives onto the hard disc now get the same fix (BoxIt now starts).

### Sprite area big enough for the game's sprites
- Games run from the hard disc that load sprites with *SLOAD were always given a 96K system sprite area, which also undid a bigger area asked for by the game database. It's now sized to fit the sprite file the game names in its *SLOAD (or the database's size, if bigger), at most half the machine's memory: Phineas, which loads 366K of sprites, used to stop with "Not enough memory in sprite area" and now starts, on the A3010 too.

### The screen mode a desktop game needs
- A game whose database entry gives `requires.screen_mode` now has the desktop changed to that mode (`WimpMode`) before it starts, as its player would have done. Risk, which says "cannot display in modes with less than 256 colours" in the usual mode, now opens its map in mode 15.

### Programs a game needs beside it
- Some games start another program that had to be on the same hard disc: Minerva's Bandit, Blackjack and Backgammon run its Banker (and Backgammon its Dice), and otherwise stop with "This program requires the Banker application". The game database's new `requires.programs` names them; Archimedes' Box finds them in your library, unpacks them into their own folders the first time and lets the Filer see them before the game starts, so the game finds them as it would have. If one isn't in your library, the start-up message says which to add.

### IfThere for RISC OS 3.1
- Many games' !Run files use IfThere ("IfThere <file> Then <command> Else <command>"), which came with RISC OS 3.5's !Boot, so on RISC OS 3.1 they stopped with "File 'IfThere' not found". Archimedes' Box now has its own small IfThere (a 452-byte ARM utility, source in abox.c) in HostFS:$.Library, at the end of Run$Path so a real one in your !Boot still comes first. Tested with existing and missing files and folders, path variables, "Then Else" and either case.

### Games with the same name no longer share a folder
- A game that runs from the hard disc gets a folder named from its first ten letters, so Darren Salt's and M Edwards' Manic Miner both used ManicMiner, and the second ran the first one's program (it said "Failed to load the music"). Each copy now has a folder of its own (ManicMiner, ManicMine2...), remembered in user/installs.txt. Folders from before are kept for the game that's in them, so saved games stay where they are.

### Told when a newer build is out
- Each build now carries build.txt (its build number), and the latest release has the same file. At start-up the program fetches just that tiny file (nothing identifying is sent, nothing is downloaded or changed) and, if a newer build is out, the library says so once, with a button for its download page. `check_updates = 0` in settings.cfg turns it off; it's never shown over a game or when a front end starts one.

### Rewind
- Hold Select + LB on the controller (or Ctrl+Home on the keyboard) to run the game backwards, up to the last 30 seconds, about six seconds for each second held, as RetroArch's rewind does. Let go and play carries on from there.
- A snapshot of the whole machine is kept in memory each second, using the save-state code (now able to save into memory as well as to a file). Seconds when the disc drive is running or the game has a file open are skipped, and none are kept until 10 s after the start-up fast-forward and loading are over (rewinding into RISC OS starting up left the desktop without the game). Up to about 130 MB of memory; `rewind = 0` in settings.cfg turns it off.
- Reset and loading a save state clear what can be rewound.

### Bezel and popups
- The A3010 bezel's DISK light now glows amber while the disc drive runs, as the real machine's did, scaled with the bezel and fading on and off like an LED. Other bezels are unchanged; a bezel can add its own light with a small .cfg file (see bezels/README.txt).
- In full screen a bezel is only shown on a screen of its own shape (16:9 for the A3010 one), so it is never squashed on a 4:3 or 16:10 monitor.
- The "Starting game" / "Fast loading" popup is now a small RISC OS window: the game's name in a cream title band, a sunk green progress bar, a drop shadow, and a little RISC OS style picture of the drive being read (floppy disc, hard disc or CD).
- Fast loading now also covers hard disc images and CD-ROMs (it follows their reads, as it follows the floppy motor), and the popup says which drive it is loading from: floppy disc, hard disc or CD. Games run from a folder already load at PC speed.
- The library shows a little RISC OS style picture before each game's name, and before each copy in "Copy to play", saying what it is kept on: floppy disc, CD-ROM, hard disc (games the database says are installed onto it, such as Dune II) or a folder (archives of applications, run from HostFS). It is worked out from the file itself, looking inside zips, and follows the copy you pick.
- The library has an "Unknown discs" list on the left, counting the discs the database doesn't know yet; they no longer pile into Games.
- Scrolling the library is smooth again: what each game is on (floppy, CD, hard disc, folder) is worked out once during the scan and kept in the scan cache, instead of opening each zip as its row came into view.
- A zipped RISC OS "System resources" (RISC OS Open's universal !System) in a games folder is installed automatically, with its RISC OS file types, and its SysPaths sets System: up for each machine, so games needing ABCLib, CLib, FilterMgr or the Toolbox start. It can also be dropped onto the "needs a module" message.
- Games can have modules from the player's !System loaded before they start (database field boot.load_modules), as a real machine's !Boot would: Tank Duel, written for RISC OS 3.5's newer BASIC, now plays on RISC OS 3.11 with RISC OS Open's universal !System.
- With the universal !System installed, the newer shared C library (and CallASWI) is loaded at start-up on RISC OS 3.11 machines, as the pack's own !Run does: programs built with it (BHP Brutal Horse Power, Gareth Moore's Connect 4) no longer stop with "Unknown library chunk".
- Games that play their sounds through !PlayIt (Mastermind, Desdemona, Islands) now say so, before they start and when they stop with "File 'Standard' not found", and the same drop box adds !PlayIt (the folder, a !Boot holding it, or the folder that holds it). Once added, it is booted at start-up as a machine of the time would, so the game finds its sound driver. The database's new requires.resources field lists such games.
- Closing is visible and certain: if stopping a game takes more than a moment, a small "Closing Archimedes' Box" window stays up until it has finished saving, and the program is always gone within seconds of closing (it no longer lingers in Task Manager with no window: the C library's and DLLs' own clean-up, where it could hang, is skipped once everything is saved).
- Crash reports: if the program crashes, a report (what it was running, where it crashed, the end of the log; on Windows also a .dmp file) is saved in user/logs, and the next start says so plainly, with a button to open the logs folder.
- Freeze watchdog: if a game freezes the emulator for 15 seconds (its window then can't even be closed), a message offers to close the program cleanly instead of needing Task Manager. The next start says the game stopped responding.
- Safe start: if the program crashes as a game starts two times in a row, it offers to start once without the shader, bezel and fullscreen (the settings most likely to upset a graphics driver), leaving the saved settings as they are.
- A boot test for developers (tests/boottest.py): starts a list of known-good games on a virtual screen and fails any that crash, freeze, show an error, look different from last time or don't close cleanly.
- The controller picture in the menus is now a square NES-style pad (the round one looked odd at small sizes).
- The library shows how sure each game's controls are, with a small pad beside the name: green tick for tested and confirmed, amber for worked out from the manual or published sources, grey question mark for not checked yet. It comes straight from the database, so scrolling stays smooth.
- Front ends: full screen and window are accepted however a front end writes them (-fullscreen, --full-screen, -fs, --fullscreen=1, -window...), a new --bezel=on|off|<picture> option, and an option the program doesn't know is skipped and logged instead of stopping the launch with "Unknown option".
- CRT shaders no longer show faint vertical stripes: with a shader on, the picture is a whole number of screen pixels per game pixel across (narrowed slightly, centred), so the shadow mask no longer beats against the game's pixel columns.
- Library labels make more sense: the main column is now Status, how the game runs from testing (Plays, Starts, Problems, Not tested), with a bad copy or missing disc shown first in red. Whether a file matches a published checksum list ("Good", "Unlisted") moved to Copy to play. "Not in any list" on the left became "Not tested yet".
- Games only lists games the database knows. A disc it doesn't recognise goes where its folder or name says (Magazine discs for "Magazine Discs" or "Acorn User Cover CD", Educational, Other discs for ROM and OS images), or to Unknown discs; never to Games.
- ArcFS archives packed with the "crunched" method (Slides, and other freeware of the time) unpack again: their last block has padding after the final code, which used to make the whole archive fail and leave an empty desktop.
- Games installed on the hard disc whose !Boot names a file the copy hasn't got (an icon sprite file) no longer stop at an error box before starting: that !Boot is skipped and the game is run, as a real Filer would let you (The Great Giana Sisters).
- Long messages at the top of the screen now wrap onto more lines instead of running off the edge.

### Save states
- The in-game menu has "Save state" and "Load state", with four slots per
  game (Left/Right picks the slot; Load shows when each was saved). They're
  kept in user/states.
- Everything in the machine is saved and put back: the processor and its
  registers, memory and its page tables, MEMC, IOC and its timers, VIDC,
  sound, the keyboard controller, CMOS and its clock, the disc controller
  and the disc in the drive, and every timer in firing order.
- It waits for a quiet moment: not while the disc drive is running or the
  game has a file open (it says to try again), and not yet with an
  expansion card fitted.
- A state belongs to the program version and machine it was made with, and
  is refused rather than half-loaded otherwise. Tested on Son of Gyrinus
  (A3010) and E-Type II (A5000, saved mid-race and loaded twice).

### Database updates every launch
- The game database is now checked for updates each time Archimedes' Box
  starts (not again within five minutes), on a background thread, so
  start-up isn't slowed. Only the 64-byte signature is fetched unless it has
  changed; then the new signed database is downloaded and used from the
  next start. Before, it checked at most once a day.

### Opt-in "how did it run?" reports
- New Options tick box, off by default: "Ask how a game ran after playing
  it". With it on, after three minutes of a game the database hasn't seen
  played, the library asks once: played well, had problems, or didn't start.
- The answer sends only the game, the answer and the emulated machine: to
  the sharing service (new /v1/reports route, which refuses anything else)
  or, without one, on a GitHub form. The reports go into the database's
  `works` field after review. See docs/PRIVACY.md.

### Suggested controls from the keys a game checks
- While a game runs, Archimedes' Box counts the keys it checks (OS_Byte
  129, how most games read their controls). When you stop, the ones it
  kept checking are saved for that game (user/games/<game>-keys.txt).
- The Controls window then shows "Keys it checked when you last played:
  Z, X, Return..." with a "Suggest a layout" button. It puts pairs such as
  Left/Right, Z/X, O/P or Q/A on the d-pad and the other keys on A, B, X, Y
  and the shoulders. You try it, then save it if it plays well.
- Suggestions only ever go into your own layout, never into the shared
  game database: the database keeps only controls that have been checked.

### The game's own instructions in the in-game menu
- New "Instructions" item in the in-game menu when the game's disc has its
  own help: the application's !Help, Help or ReadMe (then the disc's), shown
  16 lines at a time with "More" and "Earlier". It's read from the disc as it
  starts, for text files only (not programs or pictures).
- Found on 130 of 377 disc images in the test set.

### Compatibility at a glance
- The library shows how each game ran when it was tested, under its
  controls line:
  - "● Works: played and checked here" or "● Starts: reaches its title screen";
  - "✕ Known problem when tested", or "✕ Needs a Risc PC";
  - "◐ Needs !System modules: ..." when your !System is missing something it uses;
  - "? Not tested here yet" otherwise.
- The 8MB A5000 is mentioned for the games that need it.
- Anything that could stop you playing is in the desktop's red: a copy
  check ("✕ Needs a word from its manual to start"), a known problem, a
  Risc PC game or a bad dump.
- It comes from the game database's new `works` field (plays / starts /
  problems), filled in for 543 games from their test notes.

### Start-up keys from the game database
- A game whose loader waits for a key before the game itself starts can
  have it typed for you: the database's new `boot.keys` ({"after": seconds,
  "type": text}) is typed that long after the game starts. It's only for
  loaders and prompts: a game's own "press Space to start" is left to you.

### Matching the signed-off design
- Checked the library, Options and in-game menu against the approved design.
  The disc page of the in-game menu is now "Disc drive", listing
  "Disc 2 · name" with "in drive" beside the disc that's in, as designed.
- In-game menu pages (Controls, Picture, Disc drive, Instructions...) open
  beside the menu they came from, as RISC OS submenus do, when the screen
  has room (fullscreen on a widescreen monitor); in a small window they
  open in its place as before.
- Options has a "Window frame and title bar" tick box (the borderless
  setting), as well as the in-game menu item.
- The first-run message now says discs change by themselves when a game
  asks for the next one.

### Faster shader changes
- Stepping through shaders in the in-game menu now just shows their names;
  the one you stop on loads 0.6 s later. Before, every shader passed on the
  way was built in turn (each CRT preset takes a few seconds), so getting
  from CRT Beam back to None took ages.

### RISC OS System resources, only when a game needs them
- Some games load modules from the !System folder every Archimedes had on
  disc (ABCLib, a newer C library, the Toolbox...), and RISC OS 3.11's ROM
  doesn't have them. When you start one of those games and your !System
  hasn't got what it needs, a message says what's missing, where to get it
  (your Archimedes' own !System, or RISC OS Open's free System resources),
  and lets you drag the !System folder onto it to install it. Nothing is
  asked for up front, and games that don't need it never mention it.
- Games are found three ways:
  - the game database (new `requires.system_modules` field, 28 games so far);
  - a check of the game's !Run before it starts, which finds "RMEnsure X 1.23
    RMLoad System:Modules.X" lines and compares them with the modules and
    versions in your ROM and on the game's own disc;
  - while playing, a "File 'System:Modules...' not found" error, which is
    explained when you leave the game.
- The !System goes in user/hostfs/!System, which the games see as System:.
  Dropping a !Boot, or the folder that holds !System, also works.

### Bigger machine when a game asks for one
- When a game says it needs more memory or a screen mode the machine hasn't
  got ("Application needs at least 1500K to start up", "Not enough memory",
  "No room", "Bad screen mode"), it starts again by itself on the A5000.
  From the A5000 with 4MB it goes to the 8MB A5000 for memory, and a game
  that asks for more than the 4MB machine can give ("at least 6000K") goes
  straight to the 8MB one.
- The new machine is saved for that game, and its controls stay the same.
- This only happens in a game's first five minutes, once per start, and not
  when you chose the machine yourself.
- Tested with Blurp on the A3010: "needs at least 1500K" restarts it on the
  A5000 within seconds.
- Test hook: ABOX_LOG_ERRSWI lists the errors a game looks up and reports.

### Credits
- The About box (the information icon in the library) has a Credits page
  listing everyone whose work Archimedes' Box uses: emulation, the RISC OS
  look, shaders, libraries and the game database's sources. It opens with
  who made Archimedes' Box (Simply Austin), and its YouTube button opens the
  channel.

### Discs change themselves
- When a game wants its other disc, Archimedes' Box puts it in for you, two ways:
  - **Asked for by name:** RISC OS asks for a disc by its name ("Please insert disc
    Fred_08", an OS_UpCall from FileCore). If one of the game's discs has
    that name, it goes in. If none does, a message names the disc it wants.
  - **A file on another disc:** the game loads or looks up a file that isn't on the
    disc in the drive but is on another of its discs. Tested with Son of Gyrinus:
    at its "insert disc two" screen, pressing Space now carries straight on.
- Only the game's own discs are swapped; the save disc never is. You can still
  change discs by hand in the in-game menu.
- Test hooks: ABOX_LOG_FILES lists the files a game asks for, ABOX_LOG_SWI
  the SWIs it calls after its first level loads.

### Borderless window
- New in-game menu option on the Picture page: "Window frame: On/Off". Off
  shows the game in a plain window with no border, title bar or menu (for a
  clean window beside other programs or for capturing). It's saved in
  settings.cfg as `borderless` and comes back after leaving fullscreen.
- Games whose file names have accented letters ("François", "1.00ß") now start when a front end launches them; before, the name was read wrongly and Archimedes' Box said it couldn't find the game file.
- When a game's folder holds the game beside its editor or designer (!Bounder and !BounderEd, !BarMaze and !BM_Design), the game is started now, not whichever came first.
- Game archives with the game one folder down ("Tiles.!Tiles", or a "Floppy" and a "HardDisc" copy side by side) are now recognised and started; with both copies, the hard disc one runs. The Olympics and Solitaire (Ian Macfarlane) now start.
- The RISC OS 2 A3000 now starts games by itself. RISC OS 2 can't run a start-up file (it has no HostFS), so once the desktop is up Archimedes' Box types the start command at the F12 command line, as a player would ("Run adfs::0.$.!Game"). X-Run, which only works on RISC OS 2, now starts and plays.
- Games that ask for their second disc by path (Son of Gyrinus loads "adfs:$.!Gyrn2Mapz") now find it after the swap. Archimedes' Box no longer sets the floppy as the current directory before starting a game from the desktop, which tied "$" to the first disc's name, so RISC OS kept looking for disc 1 and never read disc 2. Now drive 0 is the default with no directory set, as when you double-click a game in the Filer.
- Test hooks for working out why a game is stuck: ABOX_LOG_CLI lists every * command the game runs, ABOX_LOG_PC samples where the emulated processor is, ABOX_DUMP_APP=<s> saves application memory to user/logs/app.bin (to read code that is compressed on the disc), and ABOX_LOG_DISC now also shows the drive motor and disc-change line.
- Games that close the desktop to take over the machine (Zelanites) now start: Archimedes' Box's own start-up helper leaves when the desktop asks every program to quit, instead of keeping the desktop open.
- "install": "discs" now also unpacks an ArcFS or Spark archive found on the disc into the game's hard disc folder, so a game packed in one (Zelanites on Play It Again Sam 3) runs from there.
- Old ADFS L-format JFD discs (256-byte sectors) are now read the way RISC OS uses them, side 0's tracks first and then side 1's. Files past the first few tracks couldn't be found before ("FileCore in use"). Minotaur now starts and plays.
- JFD start-up files that type into the Supervisor prompt (GOS) now have every typed line read there, as ADFFS did.
- JFD discs: reading a sector that isn't on the track now ends with "not found" after five turns of the disc, as on a real drive, instead of waiting for ever (Formula 2000 now reaches its desktop icon).
- JFD start-up files: a disc named the way ADFFS names it ("ADFS::FlyingH1.$") is now drive 0 instead of "Disc not found", and ADFFS's StoreCSD/RestoreCSD are left out (Formula 2000 gets further).
- JFD start-up files that test ADFFS's own settings (such as "IF ADFFS$LCDGM="Y" THEN ...") no longer stop with "Unknown operand": without ADFFS those settings aren't there, so the test is false (Lotus Turbo Challenge 2).
- Back from a game, the library opens much faster: it no longer asks the disc (or network share) for every file's date again, and the game database is looked up through an index instead of being read through for every file. With 2,226 files on a network share this took 16-21 seconds each time.
- A memory helper on a game's disc (Scrabble's !GrabMem) is no longer taken for the game: its message box stopped Scrabble from starting.
- The "*CH." fix for RISC OS 2 games is now only used for discs that contain "*CH.": set for every game, it stopped Super Snail with an address exception.
- JFD start-up files: RMAFree now grows the module area, and when ADFFS's music player isn't installed the music commands are left out instead of stopping the start-up. Quest for Gold gets past its intro.
- JFD start-up files that ask ADFFS for a sprite area (SpriteFree) now get one. Orion starts.
- JFD start-up files that type into the computer with function keys (Minotaur, Cops) now have their keys typed from a file instead: long key strings no longer get cut off at RISC OS's 255-character command line, and a typed command that starts BASIC is run directly so the rest isn't lost.
- RISC OS 2 games that set their sound with "*CH." (short for ChannelVoice) work again: RISC OS 3 took it for ChangeDynamicArea and stopped with "Bad parameters". Confusion now plays.
- A game database start (boot.run) can name a program inside an archive file in the disc's root.
- ABOX_LOG_DISC now logs every floppy sector read, whatever the disc format (for finding what a game waits for).
- Games that grab sprites from the screen with *SGET or make a sprite area with *SNEW now get a system sprite area too (3D Bat'n'Ball no longer stops with "No memory in system sprite area").
- Games whose start-up asks for more screen memory with Setspace ("-screen 320") get it, and a game's database start-up lines may now set its WimpSlot. Talisman's alternate copy, whose own start-up names a missing file, now plays.
- HFE and other floppy formats Archimedes' Box can't read the catalogue of now start with the floppy as the current directory, as Shift-Break does. UIM, which starts its program by its short name, now boots.
- Games that check the screen memory before they start get more of it, as you'd drag it up in the Task Manager: Alone in the Dark and AIWID now start instead of saying they need more screen memory.
- Archives (zip, Spark, ArcFS) holding a program on its own, with no !App folder round it (an absolute file, BASIC program or Obey file), now play: the program is run straight from the game's hard disc folder (1K Death Valley).
- Game database: about 150 more games booted and checked in the emulator, controls written for about 80 from their own help files and screens, and machine fixes (Swarm, Mirror Image, Silver Ball and Scrabble on the 4MB A5000; JFD start-up files on for the games that need them).
- Games that *SLOAD their pictures into the system sprite area (Archienoid, Archanoid and many public-domain games) get one, instead of stopping with "No memory in system sprite area".
- Games packed with Computer Concepts' CFS (Moria and many public-domain discs) get a small RAM disc for CFS's scratch files, instead of stopping with "Cfs has no temp directory".
- Starting a game and going back to the library no longer flashes the Windows Start menu or opens the window behind everything: the game window and the library take the foreground when they open.
- CRT Beam has its intentional interlace flicker back (switching it off left faint light stripes on bright screens).
- In-game disc menu: "Find manually..." lists the disc images in the folder the game was started from (the one in the drive marked), a screenful at a time, for a disc the library couldn't match (a game missing from the database, or named some other way). The one picked goes in the drive, as a protected copy, and stays in the disc list to swap back to.
- The game database can turn on a JFD's own start-up file for a game ("boot": {"jfd_startup": true}), for games it's checked to help.
- Memory: every game started from the library and quit left 35-40 MB behind (Arculator never freed the machine's memory and made a new 32 MB screen buffer each time), so a long session got slower. Now about 3 MB, checked over five games in a row.
- The library no longer stops responding while a controller's up or down is held: the game's details (picture, copies) wait until the list stops moving, instead of loading for every row passed.
- Changing the shader, smoothing or vsync in the in-game menu no longer makes a new renderer, which blanked the screen for several seconds in fullscreen (and hid the menu): OpenGL is used from the start where shaders can run, and smoothing and vsync change on the renderer as it is.
- CRT Beam: its interlace effect (on for pictures taller than 375 lines, as Archimedes ones are line-doubled) is off, so it no longer flickers every frame.
- A complete multi-disc set is offered before a one-file version of the same game (Son of Gyrinus), and the last-played copy no longer overrides that. The disc finder by checksum also looks inside zipped discs.
- The log says how long the library took to scan and group, and how long a game took to stop.
- Bezels: a picture round the game, filling the screen, with the game in its see-through middle. Turn it on and pick one in the in-game menu (Picture > Bezel, Bezel picture) or in the library's Options. Pictures are PNGs in the new `bezels` folder (any size, stretched to fit; the game is stretched to fill the middle). In a window the window becomes 16:9 while a bezel is on. Comes with an Acorn A3010 bezel. Arculator has nothing like it; Archimedes' Box draws it with its own small PNG reader.
- JFD discs (JASPP's copies of protected originals) start the way JASPP made them start: each JFD carries its own start-up file for ADFFS, with any patches its protection needs, and it is now used, translated for the Archimedes (ADFFS's IF lines decided, its own commands left out, the disc's own modules where ADFFS swapped in its copies). Rockfall ("Please ensure that the original disc is in drive 0"), Tactic and Cartoon Line (stopped at a `*` prompt) now start. Discs whose file needs ADFFS itself (Bubble Fair) start as before.
- Add-on discs (Stunt Racer 2000 Extra Tracks, Chocks Away Extra Missions, E-Type Extra 100 Miles, MicroDrive 3D Extra Courses) go with their game: one found in the game's folder or a folder beside it ("Stunt Racer 2000 - Extra Tracks") is put in the in-game disc menu as "Add-on: Extra Tracks", ready to swap in when the game asks for it, and isn't listed as a game of its own. The game database marks them with `addon_of`.
- The test controller's `name~ms` now holds buttons and triggers too, not only stick pushes.
- Multi-disc games from JASPP ("Sensible Soccer (1993) (Renegade) F1032601.jfd", "...F1032602.jfd") only got disc 1: the F-number's last two digits are the disc, and weren't read as one. They are now, and the library lists the set once with both discs.
- When the names don't show which files are the other discs, the game database finds them by checksum in the same folder (any naming, renamed copies too).
- A copy that's part of a set whose other discs you don't have is marked in the library like a bad dump: "DISC MISSING: you have 1 of 2" (or "2 DISCS MISSING"), sorted after complete copies, and Play says so first ("THIS COPY HAS A DISC MISSING.") with Play the complete copy, Play this one or Cancel. The database's sets now carry disc numbers for discs named _1/_2, A/B or Disc1/Disc2 (magazine cover discs and others), so these are counted too.
- Adding a games folder now also installs the ROMs in it: RISC OS and Arthur ROMs you don't have yet, and a CD-ROM card's ROM if no working one is installed, recognised by what's in them whatever they're called (ROM311, aka35_scsi_cdfs.bin...), with one message saying what was added. Before, ROMs were only installed with Add ROM... or by dropping them on the window, so a whole collection folder with its ROMS folder added none.
- A RISC OS ROM's version is read from its kernel: RISC OS 3.50 (a Risc PC ROM, which mentions 3.10) was taken for RISC OS 3.10. ROMs for the Risc PC aren't installed.
- CD-ROM card ROMs are checked by what's in them on every way in (Add ROM..., the roms folder, dropping, games folders): a file merely called AKA32.ROM was installed by name, bad dump or not.
- Software the game database marks as needing a Risc PC (13 titles, such as Wizard Apprentice) now says so before it starts ("THIS NEEDS A RISC PC, SO IT WON'T RUN HERE"), with Try anyway or Cancel, instead of failing with no explanation.
- A CD-ROM holding one game starts that game by itself, as a floppy does (clicking its icon-bar icon when it waits there), when the game database names its program; collections and magazine CDs still open on the desktop to choose from. Tested with the Simon the Sorcerer CD.
- Checking a big collection the first time ("Checking your discs") is quicker and never looks stuck: files are read on background threads, several at once, while the window keeps answering and its bar moves with every file; zipped discs are checked in memory instead of being unzipped to a temporary file (on Windows each new file was also checked by the virus scanner); and what's found is saved every few seconds, so closing part-way no longer throws the work away (before, nothing was kept until the very end, so an interrupted check started from scratch every time). The saved list can't be left half-written either. Same results as before, checked file by file on 408 discs.
- A log is always kept now, in `user/logs/archimedesbox.log`: each start, what was played and how it was recognised, the machine, card and layout, every message shown, errors and wxWidgets checks. Before, a log was only written by debug builds, so there was nothing to send with a problem report.
- The wxWidgets alert "Exit() on not running loop" (seen in earlier builds too): a window could be closed while another window's loop was running (a message opened on top of it, or a file being dropped). Every window is now closed through one place that knows which windows are open on top of each other and each one's own loop, and waits until the window is on top before closing it.
- The test scripts' virtual controller can push the left stick (lsleft, lsright, lsup, lsdown) and hold a stick push for a set time (lsdown~120), and it reports a button name it doesn't have instead of silently pressing nothing.
- CD-ROM games work: raw CD dumps (a `.cue` with its `.bin`, how most CD dumps come) play as well as `.iso` images, and the library lists each CD once (by its `.cue`). Tested with the Logic Mania CD on both the Acorn and HCCS cards: the CD's window opens and Gloop runs from it.
- CDs play on an A5000 by default: the A3010 (the usual machine) has no full-size expansion slot for a CD-ROM card.
- CD-ROM card ROMs are checked, not just found by name: a bad dump (half of it missing: every other part repeats) or one without the CD filing system isn't used. Any good Acorn CDFS ROM in `podules/aka31` is used whatever it's called (the AKA35's `aka35_scsi_cdfs.bin` works). Dropping a CD card ROM on the library (or Add ROM...) recognises it by its contents and installs it; a bad one is refused with the reason.
- A message explains what's needed when a CD game is added or played without a working CD-ROM card ROM: which ROMs work, where they go, what was wrong with the one found, and a button to open the folder.
- Oak's SCSI card is no longer offered for CDs: its ROM has no CD filing system.
- A CD-ROM card made the whole emulator crash if the PC had no sound device it could open; it now runs without CD sound.
- A CD-ROM card chosen for a game (in Game settings, by the database or `--card=`) was dropped as the game started, so the CD drive wasn't there.
- A floppy whose !Boot was written only for Arthur (it just says "intended for Arthur OS users only" on later RISC OS) starts its application instead (Mad Professor Mariarti stopped at that message).
- Test scripts can count how often a game reads the emulated joystick ports (ABOX_LOG_JOY), to check a joystick layout is one the game uses.
- Windows' title bars are taller, so the title isn't squashed, and the toggle-size icon is drawn.
- The test scripts' virtual controller also drives games started straight from the command line.
- Every build that passes its tests is published as the latest release, for Windows (.zip) and Linux (.tar.gz), with direct download links in the README.
- JFD discs' catalogues are read before they start (their sectors laid out as a plain ADFS disc), so they start like any other disc: the game's own program, or the disc's !Boot as Shift-Break would. Cascade opened its ReadMe, and Fireball II, Caverns and others relied on guesses.
- JFD discs can be written to, as the original floppies could: writes are kept while the game runs (the .jfd itself never changes). Games that stopped at "Unprotect the disc and push a key" (Eterna's Ballarena and Tactic) now get past it, though those two then need JASPP's ADFFS, which Archimedes' Box doesn't have, so they still don't play.
- The last Windows-style boxes in the library are RISC OS windows now: "Looking for games" and "Checking your discs" (with a green bar and Cancel), the Add folder notes, and the fullscreen tip.
- Front ends: a game started by a front end gets the same setup as from the library, whatever its file is called (it's recognised by checksum): magazine discs and collections now open on the desktop with the disc's window, as in the library, and a bad dump says so as it starts. `.m3u` playlists of a game's discs (as RetroArch uses) start from their first disc with the others ready to swap in. New options, RetroArch-style: `--shader=<name|none>`, `--machine=<id>` (same as `--profile`), `--card=<id|none|auto>`, `--layouts=on|off`, `--autoboot`, `--fast-load`. Options given on the command line are for that run only: they no longer end up in your saved settings when something is changed in the in-game menu.
- A game started by a front end saved its library picture under its file's name, so the library (which lists known games by the database's name) didn't show it.
- "Disc 1 of 3" as a multi-disc game started counted the blank save disc as a game disc.
- The library's Find box is drawn like a RISC OS writable icon: the system font for what you type and for its hint ("Name, publisher or year"), a sunk white field and RISC OS's red caret, instead of Windows' own text box and font. Backspace, Delete, the arrow keys, Home and End, Ctrl+V to paste and Ctrl+U to clear (as on RISC OS) all work.
- The information icon above the Show list is now the Archimedes logo, bigger (48 pixels), pixelated in the desktop icons' style and lined up with "Show". It still opens About Archimedes' Box.
- The library, Options and the in-game menu now match the design that was signed off: cream title bars with the close icon on the left; the Show list drawn flat with a dotted line before Favourites (the extra "Everything" row is gone); "Elite · 3 copies" and "Zool · 2 copies, 2 discs" in the list, with a line under it explaining the marks; the chosen game's name in bold, then year, publisher, kind and play time, and where its controller layout comes from; **Copy to play** as two-line choices with round buttons (the copy, then how good a dump it is and which lists hold it), and for a single copy that line under the name; a strip along the bottom showing what the controller's (or keyboard's) buttons do; the disc and game count beside the bottom buttons; the default button outlined in black; no icons on buttons. Favourites are toggled with F (X on a controller) instead of a tick box.
- New **Game settings...** window (next to Play and Controls) for the chosen game's Machine and expansion Card, which used to sit on the library's right side; the in-game menu no longer has the card (it only changed at the next start).
- In-game menu: the game's name as its title in a cream band; **Disc 1 of 2 in the drive**, **Controls: own layout (manual)** and **Picture: 4:3, Archimedes CRT** say what's set; Fast loading's value sits on the right; **Back to the library** when the game came from the library; the help strip at the bottom is separated by a line.
- Options: a strip at the bottom says how to use it with a controller (or the keyboard); its labels no longer get cut short ("Window size:").
- 31 more games have controls from their own instructions on the disc (BHP, Botkiller 2, Bug Hunter, Cascade, Caverns, The Cobalt Seed, Crisis, Orion, Quark, White Magic and others).
- The game database now recognises everything on the Archimedes Archive (arcarc.nl), not just its games: about 4,870 files checked, 5,030 checksums, 2,500 new entries (applications, educational titles, fonts, clip art, demos, desktop themes), so the library can name and sort far more of what people have. 3,752 entries in all.
- An error in a game's own !Boot no longer stops it from starting: the alternate Talisman copy's !Boot names a file the disc lacks; RISC OS still shows the error, as it would on a real Archimedes, and the game starts once it's closed.
- A floppy holding nothing but a Spark or ArcFS archive (the way much freeware was passed on) is played like any application archive: unpacked onto the hard disc and opened. Gags stopped with "No run action specified for this file type".
- Discs with a "Broken directory" (a folder whose start and end don't match, as a write that stopped half way leaves it) are mended in the game's protected copy, never the original: No-Intro's Xenon 2 demo stopped at "Broken directory" and now asks joystick or keyboard as it should. Checked that 18 other discs are left exactly as they are.
- Starting a later disc of a set (Ixion's disc 2, from a front end that lists every disc) starts the game from disc 1, with the other discs in the in-game menu: the game used to say "Please run Ixion from disc 1".
- A game that is an ordinary folder on its disc no longer has the disc's SparkFS or ArcFS started first: an unregistered SparkFS stops with "Press a key to continue", and Guile's 1600K disc never got past it. Games packed inside an archive still get it.
- Starting a game from the command line or a front end that can't be played (a missing file, missing ROMs, a CD without a CD-ROM card, a mistyped option) now explains why: the message came before the window system started, so on Linux nothing appeared and the program just ended.
- CD-ROM images (.iso) play, from a CD-ROM card's drive: Arculator's cards could only use a real CD drive on your PC. They need a CD-ROM card's ROM (Acorn SCSI, Oak SCSI or HCCS Ultimate CD-ROM), because that's where an Archimedes' CD filing system lived; without one, Play says which files to add. The machine is set up for one CD-ROM drive and the CD's window opens on the desktop. Zipped CD images (as the Archimedes Archive shares them) are unzipped the first time. CDs bigger than 64 MB are recognised by checksum too (checked piece by piece rather than read whole).
- The Oak SCSI card counted as installed without its ROM, then failed to start; it now needs `OAK 91 SCSI 1V16 - 128.BIN` like the card itself does.
- Expansion cards by their real names: the Acorn SCSI choice was the AKA31 but looked for the AKA32's ROM (the AKA31 loads `scsirom`, the AKA32 `aka32.rom`; both are in `podules/aka31`), so it's now two choices, AKA31 and AKA32; and the Design IT E200 couldn't be fitted at all (the card is called `e200`, its folder `designit_e200`).
- A card's ROM added with **Add ROM...** or put in the `roms` folder (`aka32.rom`, `ultimatecdrom.rom`, `lark.rom`...) is recognised by its name and filed in that card's folder.
- Discs whose catalogue can't be read before they start (.jfd, .hfe and the like) run the game's own program when the database names it, not the first one on the disc: Cycloids' JFD copy started its key changer and showed a black screen.
- Games whose original asks for something from the box (a word from the manual, a code wheel, colour codes: Zool, Elite, Dune II, Flashback and 8 more) say so as they start and in the library, so the question isn't taken for a hang. Cracked copies don't.
- Controls: Starch's pick-up and drop key is Space and P/O pause and carry on (Start and B on the pad); Talisman's fourth key is Space, not / or Return. Found by logging the keys each game reads, a new developer option (`ABOX_LOG_KEYS=1`, see docs/GAMEDB.md).
- New game library: a **Show** list on the left (Games, Playable demos, Demos, Applications, Educational, Magazine discs, Other discs, Everything, Favourites, Recently played, Not in any list, Bad dumps only, each with a count); the game list has Year and **Your copy** columns (Good, Alternate, Cracked, Demo, Unlisted, Unknown, Bad dump), judged by each file's checksum against TOSEC, No-Intro, MAME and Redump; **Copy to play** lists every copy, best first, and says which lists hold it.
- Playing a bad dump when you have a better copy asks first, with "Play the good copy" ready.
- Magazine discs and collections open on the desktop with the disc's window open; the library lists the programs on the disc to run one straight away.
- Games on more than one disc are listed once by the database's disc numbers too, not only the file names.
- No picture yet: a start-up box like RISC OS 3's, with the new logo. An information icon above the Show list opens About Archimedes' Box.
- In-game menu: **About this copy** shows what the lists say about the copy being played. Dimmed menu lines were drawn dark red instead of grey.
- The whole program works with a controller: the library (A plays, right goes to the game's settings and B back, LT/RT change what's shown), Options, Controls and every message (up/down move, left/right change, A presses, B closes). The hints under the game list follow whether a controller is connected.
- New **Controller layouts** switch for all games (Options and the in-game menu's Controls, on by default): turned off, the controller no longer presses keys or moves the mouse in games; it and any joystick are only the game's joystick, for people playing with keyboard and mouse.
- The in-game menu works with keyboard and mouse: `Ctrl+End` opens it (it used to only leave fullscreen), arrow keys, Return and Esc, or point and click; a click outside closes it, as on RISC OS. Its help line follows what you used.
- New icon: Archimedes' Stomachion with its real historical pieces, turned on its side, with no background. It's also on the game window now (it had Windows' blank icon).
- Games packed as application archives now play: Spark (.spk, .arc), ArcFS and RISC OS zip archives (the way most freeware and public-domain games are shared, including most of the Archimedes Archive). The first time you play one it is unpacked into the hard disc's Games folder, keeping its RISC OS file types, and started from there with a blank save disc in the drive. Checked with Code Breaker (Spark), Flood (ArcFS) and Game On (an old "implode" zip).
- Desktop games that wait on the icon bar are clicked reliably again: the helper that clicks them could have its memory overwritten by a Wimp message when the game started (seen as an address exception), so it gave up. Code Breaker and the Wavelength demo now start straight into the game.
- Game database: the No-Intro Wavelength demo disc is now on the demo's entry, so it starts the demo game inside its ArcFS archive rather than opening its folder, with the full game's controls.
- Controls: nothing that leaves a game is on a controller button. The built-in Point and click layout's Start is now Return (it was Escape), Escape is no longer one of the quick choices for a button, and the game database refuses Break, F12 and any Escape that quits.
- Game database: controller layouts for Starch (keys found by running the game), Car Wars, Core Wars and Magnetoids (from the help files on their discs) and Talisman (partly checked in game); Star Fighter 3000 gets the A5000 (it needs 1344K free); 12 games that were missing added; a duplicate Last Days of Doom entry merged.
- Game library: games are now grouped by the game the database recognises, not just by the file's title. Different games that share a name get a line each (with their full database name), and differently named copies of one game come together under its Version list. Ambiguous names are settled by the publisher in the file name, then by the disc itself.
- Game library: the copy picked for you is the best one: clean dumps first, then alternates ([a]), fixes and cracks; demos and bad dumps last.
- Demos are recognised as demos: a demo file goes with the game's demo entry when there is one (the Wavelength demo no longer gets the full game's two-disc set).
- The game database now covers everything in the published Archimedes lists, not just games: 1,252 entries (games, demos, applications, utilities, educational titles, magazine cover discs, system and data discs), each with a category, and about 1,830 checksums. Each checksum says which lists hold it (TOSEC, No-Intro, MAME, Redump), their names for it and its dump flags (good, bad, alternate, cracked...). Names follow LaunchBox, then No-Intro, TOSEC and MAME.
- 1600K (F format) floppies are now read properly, so Archimedes' Box finds the game on them and starts it (Cycloids, Guile's 1600K disc and the Alone in the Dark demo were started as their first application before).
- The disc's own name helps pick the game when a disc holds several applications (Cycloids no longer opens its key changer !CycKeys).
- Start-up lines from the game database are only used if every program they name is on your copy of the disc: copies differ, and a missing one stopped with an error box (Guile's 1600K disc has SparkFS where the original has !Cfs).
- Starting games from the desktop: when a disc holds several applications, the game is chosen over helpers such as a debugger, help or installer (Corewars no longer opens !CoreDebug).
- Games packed in an ArcFS or SparkFS archive: the unpacker is now started first, and the game database can name a program inside the archive (the Wavelength demo).
- The automatic icon-bar click ignores disc and filing-system icons on the left of the bar (it could pick ArcFS) and no longer stops with "address exception" when a game's icon has its name stored in the game's own memory.
- The game database can set the current folder before starting a game (`Dir`), which skips Poizone's "All data will be lost" warning and goes straight to the game.
- Game database: 38 more games have controller layouts taken from their original manuals (69 in all), from the Archimedes Archive's manuals and the manuals in JASPP's game archives. New or corrected: Elite, Black Angel, Interdictor 2, Karma, Flight Sim Toolkit, WolfPack, Wolfenstein 3D, Stunt Racer 2000, Chocks Away Compendium, Drifter, Chequered Flag, Fine Racer, Empire Soccer '94, F.R.E.D., Enter The Realm, Carnage Inc., Sylvia Layne, Grievous Bodily 'ARM, Ibix the Viking, Hoverbod and more. Keys that leave the game (Escape, F12) stay off the pad.
- The game list now has 855 games: the whole Archimedes Archive list is in, so almost any disc you add is recognised by name.
- Games that read two drives at once (Xenon 2, the Magnetic Scrolls Collection) get the next disc of their set in drive 1 automatically.
- The game list now has 515 games, cross-checked against MAME's Archimedes list and the LaunchBox Games Database: RISC OS, memory, copy-protection and Risc PC-only notes, LaunchBox titles and ids, and more machines picked automatically (Tower of Babel needs 4MB, so it gets the A5000).
- The standard keyboard layout now uses the most common Archimedes direction keys: d-pad up ', down /, left Z, right X. The bumpers are now P (pause) and M. Games with their own layout, and layouts you saved yourself, are unchanged.
- The quick key choices in the in-game menu now include ', /, P and M.
- The library can be used with a controller: the d-pad or stick chooses a game, A plays, Y opens Controls, X marks a favourite, Start opens Options, LB/RB jump a page.
- Controller guidance under the game list, with controller and keyboard icons drawn in the RISC OS style.
- The standard machine is now the A3010 (ARM250, RISC OS 3.11, joystick ports): games the database has no machine for use it. A machine chosen for a game, or the database's, still comes first.
- The game database can open a folder on the disc at start-up, for games started by hand from their folder.
- The Windows key no longer acts as the RISC OS Menu button on Windows (it opened the Pinboard menu whenever a screenshot was taken with Win+Shift+S).
- Icon-bar games: the automatic click now waits up to five minutes for slow floppy loads and no longer slows the loading.
- Steering games (E-Type and others played with a steering left stick): the right stick now moves the pointer the ordinary way.
- Window title bars are RISC OS grey, and Options has a Window size choice (1-4 screen pixels per RISC OS pixel) to match the emulated desktop on big screens.
- Programs that check for a !System folder ("System resources not found") now find a stand-in one: RISC OS 3.11 has what it held in ROM.
- A game's database entry can reserve system sprite area too ("No memory in system sprite area", Deeva).
- The library also treats "Chess 3D" and "Chess 3D v1.33" as one game: a version number at the end of a name no longer makes a separate entry.
- JASPP .jfd discs (copy-protected originals) are now accepted as standard. Arculator's JFD support is still incomplete, so some may not run; other disc types are unaffected. --no-jfd turns it off.
- Expansion cards: each game can have one of Arculator's expansion cards fitted (Card in the library, Expansion card in the in-game menu). The game database can choose one; Aleph One PC Software gets the Aleph One PC card. Cards that need their own ROM say so.
- A game's database entry can reserve module memory before it starts, fixing "Not enough memory in module area" (Chocks Away).
- The right stick can now have its own four keys (for a camera or views) in games that don't use it as the mouse.
- The library treats titles that differ only in punctuation ("Chocks Away - Extra Missions" and "Chocks Away Extra Missions") as one game with two versions.
- New machine: an A5000 with 8MB, for games that need more memory than 4MB leaves free (such as Chequered Past).
- Games packed with CFS (Moria, Guile) no longer stop with "Cfs has no temp directory": every desktop start now has a scratch folder.
- Games that only put an icon on the icon bar (Gorm, Ixion, Car Wars, Wavelength) now start by themselves: Archimedes' Box clicks the new icon for you. A game's database entry can turn this off.
- Before starting a game, every application on its disc is booted the way the desktop does when a disc is opened (!System, !Scrap, a game's second part), so games needing "System resources" find them.
- Games on new-format discs whose names use accented letters (such as Elite's "!élite") now start instead of giving "File not found".
- Game files named "Last Ninja, The" style are now recognised the same as "The Last Ninja".
- Library pictures: instead of one fixed moment, frames are checked every 3 seconds from 10 s to 2 minutes in and the most interesting one is kept; black loading screens and the plain desktop are skipped.
- Fixed: games copied from their discs to the hard disc (Alone in the Dark demo) failed because the blank save disc was treated as one of the game's discs, and the drag-to-install view opened instead. A failed copy now runs the game from its disc.
- Fixed: an installed game could be started as RISC OS's own !System or !Scrap folder; only folders with a !Run file count, and the game database's program comes first.
- Library redesigned: the right side shows only the chosen game (picture at the top, then its name, play time, Favourite, Version, Machine, Play and Controls). Settings for every game moved to a new Options window (picture, starting games, RISC OS ROMs, Arculator settings). Icons drawn at whole-pixel sizes and centred; no picture yet shows a framed placeholder.
- Library pictures: a snapshot of each game 20 seconds in the first time it's played, shown in the library. Picture > Take library picture in the in-game menu replaces it.
- Library: favourites (marked *), play time and last played for each game, and a Show list for All games / Favourites / Recently played.
- Library: bad dumps ([b] in the name) are marked, a good copy is picked first, and playing a bad one asks first.
- Two players on keyboard games: when the game database gives player 2's keys (pad2), the second controller plays player 2 (Blitz, Tron). Keypad keys in the Controls window.
- Smoother play on Windows: 1 ms timer precision while a game runs, and emulation steps timed with the precise clock (no more 16 ms bursts).
- Picture > No tearing (vsync): optional, off by default.
- The real RISC OS 3.11 icon bar acorn beside every window title, and a large one in the library. RISC OS 3.11 desktop icons on the main buttons (folders, ROMs, !Configure) and in messages (the error and help icons, as RISC OS boxes have).
- The Controls and Share windows, and the remaining pop-up messages, now use the RISC OS look. Key choices are grouped in submenus (Letters, Numbers, Function keys, Mouse, Joystick...).
- In-game menu reorganised: Resume, Disc, Keyboard, then Controls and Picture submenus (with RISC OS submenu arrows and dotted separators), Fast loading, Reset and Quit. The button guide is inside Controls.
- Faster in-game menu drawing: letters come from a font texture (one draw each) instead of one rectangle per dot.
- Games that wait for a click on their icon bar icon (Oddball) can start straight away: the game database can give the start-up lines the icon would run. Only safe lines are accepted (setting the game's own variables, running things on the floppy); anything else is ignored.

### A proper Archimedes CRT look, and a tidier first start

- New shader presets: "Archimedes CRT" (an Acorn colour monitor of the time: clear scanlines and a light shadow mask, from guest.r's crt-guest-advanced), "Archimedes CRT (curved)" and "Simple CRT (fast)" (crt-geom, for slower PCs). The PS2 CRT preset stays.
- The RISC OS-style windows use RISC OS's own system font (from RISC OS Open's Apache-licensed sources) until a ROM is added, so the first windows no longer look different.
- Dropping a ROM or a games folder on the library while a first-start guide is open closes the guide and moves on; drops on the guide's text work too.
- Shaders now work on Windows: the game window is made OpenGL-capable before SDL takes it over (before, SDL fell back to Direct3D and said "Shaders need the OpenGL renderer").
- Games are started the way the desktop Filer starts them: the application is "booted" first (its !Boot runs, setting up paths such as Flashback:), then run. Flashback and its demo said "Filing system or path Flashback: not present" because !Boot never ran.
- Brighter "Archimedes CRT" presets; "PS2 CRT" is now called "CRT Beam" (a saved choice carries over).
- Games split over several discs that join up on a hard disc ("install": "discs", such as the Alone in the Dark demo) are copied there automatically the first time, then run from the hard disc.
- New games: Blitz!, Moon Quake, Aliped, Blue Thunder, 2067 BC; researched from manuals: Aggressor, Saloon Cars Deluxe, Birds of War, Tron, ShPlouc.

### The right machine and joystick for each game

- Each game now starts on the right machine and joystick setting: 264 games in the database, 235 of them new from the Archimedes game catalogue (marked unverified: the machine and joystick come from JASPP, mouse layouts are guessed from the kind of game).
- Joystick games that support the RTFM interface run on the standard A3000; games that only read the A3010's ports run on the A3010; 3D flight games and games that need 4MB run on the A5000.
- Database entries can carry just settings: they keep the standard layout.
- New researched layouts: Gods, Flashback, Chopper Force, Lotus Turbo Challenge 2, Saloon Cars, Pandora's Box, Simon the Sorcerer, Dune II, Cyber Chess, Spy Snatcher; Alien Invasion from a player's report.
- The library no longer draws its title bar and buttons twice when maximised on Windows.
- Shaders get the game's real number of lines: 256-line modes were handed over doubled, so CRT shaders such as the PS2 CRT preset took them for high-resolution pictures and turned their scanlines off.
- 3D Tanks runs on the A310 (tested); the Krisalis JoyMod games are confirmed to work with the RTFM joystick (James Pond).

### Shaders, a RISC OS library, simpler game list
- Shaders: RetroArch slang presets (.slangp) run through librashader on
  OpenGL. Comes with "PS2 CRT" (crt-guest-advanced-hd with glow, bloom,
  afterglow and colour LUTs, then the CRT beam simulator). Pick one in the
  library or the in-game menu; add more to the shaders folder. If a shader
  can't run, the picture carries on plain and a message says why.
- The library is drawn as a RISC OS 3 window: cream title bar with back,
  close and toggle-size icons, adjust-size icon, bevelled buttons, pop-up
  menu fields, option icons, green selection, and the system font read from
  your own ROM. It opens much larger, with the chosen game, its version and
  machine on the right next to Play, and the picture and start-up settings
  under them. The library and message windows use the program's icon.
- One line per game: copies and versions of a game are grouped under its
  name, with a Version list when there's more than one. Later discs of a
  multi-disc set aren't listed; games start from disc 1.
- First start: with no ROM installed, a message explains what a RISC OS ROM
  is and what to look for, and accepts the file dragged onto it. Then the same
  for the games folder.
- Game database: Speedball 2, Paradroid 2000 (both player-tested), Chuck
  Rock (from its Archimedes manual), Lemmings 2: The Tribes, Battle Chess.
  Pac-Mania's tested keys (P/L for up/down); Populous's buttons from its
  manual; no game puts Escape on a button where it quits or restarts.

### Fixes from testing
- Start+Select (and quitting from the menu) now leaves fullscreen and hands
  the mouse back before closing. The mouse is also released whenever the
  game window is minimised, hidden or loses focus, and a fullscreen game no
  longer minimises itself when another window takes focus.
- Auto-start now starts a disc the way a real Archimedes does: if the disc
  has a boot option and a !Boot, it does what Shift-Break does (the floppy
  is the current directory), which fixes games like E-Type. Otherwise it
  finds the application, looking inside folders and past launchers that
  only open a folder (Xenon 2 demo), or runs an Arthur-era program from the
  command line. Reads L, D and E format floppies.
- The game database's start-up choice is only used if it's on the disc.
- Coming back from a game no longer rescans every folder; scans happen at
  start-up, when folders change, and on Refresh.
- Overlapping library folders (a folder and folders inside it) no longer
  list games twice; adding a folder already covered says so.
- Controller layouts belong to the game, not the file: every copy and every
  disc of a game share one layout (older per-file layouts are moved over).
- In-game menu reorganised and restyled like a RISC OS window (title bar
  with window icons and an acorn): "Controls" picks the layout (made for
  this game / standard / your own), "Show what the buttons do" lists every
  button with the game's own name for it, and the technical options moved
  to "Controller settings...".
- Multi-disc games: the other discs are found by name (Disk 1 of 2, Disc 2,
  Side B; zipped or not), side by side or each in its own folder (as TOSEC
  and No-Intro sets are often unpacked), and can be swapped from the menu
  or picked from a list.
- Change buttons in the game: "Buttons: see and change" lists every
  button; Left/Right picks from common choices (keys, mouse buttons,
  joystick), A opens the on-screen keyboard to pick any key. Changes become
  your own layout for that game.
- Much smoother mouse from the stick: a round 20% dead zone, a gentler
  curve and a lower, wider speed range (5 is now about a third as fast).
  New "steering" style for games flown or driven with the mouse (Zarch,
  Lander, E-Type): the stick's position is the mouse's position and it
  springs back to the middle, like the original mouse held still.
- Machine for each game: the library's Machine list is now saved per game,
  with "Automatic" as the default. Automatic uses the game database's
  choice, or the A3010 for games played with its joystick port (the only
  machine that has one), else the A3000. LaunchBox launches follow it too.
  Fixes joystick games like SWIV doing nothing on the A3000.
- Game settings file (user/games/<game>.cfg) now holds every per-game
  choice (fast loading, machine) without one overwriting another.
- Game database: SWIV, Pac-Mania, Populous, SimCity, Oh No! More Lemmings.
- Hard disc installs: every game has its own folder on the emulated hard
  disc (HostFS, in user/hostfs/Games). Games that install themselves
  (Wolfenstein 3D) open that folder next to the installer the first time,
  so installing is one drag; after that the installed copy starts directly.
- Game database: Terramex, The Last Ninja, Powerband, Air Supremacy,
  Spheres of Chaos.
- Save disc: every game has a blank disc (in its user/saves folder) to put
  in the drive from the menu when a game asks for a save disk; the game
  formats it if it needs to (Cannon Fodder).
- Fast loading per game, in the in-game menu: Always, Start-up only (past
  RISC OS starting, then real speed, so loading music and animations play
  as written) or Off. The library tick box is the default.
- Ready-made layouts in the Controls menu item: Point and click (left stick
  points, A/B left/right button, Y both) and Mouse steering. New action
  "Mouse Select+Adjust" (both buttons).
- Game database: Cannon Fodder (point and click, start-up-only fast
  loading); templates for both kinds of game.
- Game database: Xenon 2: Megablast, Lemmings, Wolfenstein 3D; E-Type gear
  keys; steering for Zarch, Lander and E-Type.
- Database layouts are complete: buttons an entry doesn't list do nothing,
  so games never get stray keys (Star Fighter 3000's X sent Ctrl).

### Game database updates and layout sharing
- The game database now lives in its own public repository
  (SimplyAustinYT/archimedes-gamedb). Builds include its latest signed release.
- Archimedes' Box fetches newer releases by itself, at most once a day, and
  only uses one whose signature matches the built-in key and that is newer
  than the copy it has. The previous copy is kept. `update_gamedb = 0` turns
  it off.
- **Share this layout...** in Controls replaces "Export for sharing". It
  shows exactly what's sent (only the game's name, its database id and the
  buttons), needs you to agree that it's controls settings only and used at
  your own risk, then sends it for review or opens the GitHub form.
- Optional "share automatically when I save" (off by default).
- Removed: exported layouts no longer include disc checksums or file names.
- New docs/PRIVACY.md.

### Added
- **Game database** (`gamedb/`, CC0, documented in `docs/GAMEDB.md`): games
  are recognised by the player's own choice, then the disc image's SHA-1 or
  CRC32 + size (of the image inside a zip, not the zip), then the programs
  on the disc, then the title with TOSEC/GoodTools tags removed. A
  recognised game gets its controller layout and auto-start command from the
  database; a message says how its controls were chosen. First entries,
  each sourced: Star Fighter 3000 (manual), E-Type, Lander, Zarch
  (unverified), Chess 3D (tested).
- Controls window: shows which game a disc was recognised as and lets the
  player correct it (remembered per disc), use the database layout, or
  **Export for sharing...** an entry for the database.
- Layouts can choose which stick moves the mouse (`mouse_stick`), also in
  the in-game menu, and use Acorn key names (Shift, Ctrl, Copy, Break...).
- (Since moved to the archimedes-gamedb repository.) `tools/build_gamedb.py` checked entries and built the combined file; CI
  checks it.
- **Controllers**: Xbox, PlayStation, Switch and similar pads, found every
  half second, so a wireless pad can be switched on mid-game (a message says
  when one connects or disconnects). By default the pad presses keys
  (d-pad/left stick = cursor keys, A = Space, B = Return...), as the
  joystick interfaces of the time did; the right stick moves the mouse and
  the triggers/R3 are its buttons. Games that read a joystick directly can
  use an emulated RTFM, Serial Port/Vertical Twist, A3010 or GamesPad
  interface. A second pad is joystick 2.
- **Hotkeys**: Guide/PS button (or Select + Y) opens the in-game menu,
  Select opens the on-screen keyboard, Select + X switches fullscreen, and
  holding Select + Start for a second quits, with a progress bar.
- **In-game menu** (pauses the game): screen shape, fullscreen, monitor,
  smoothing, pad mode, mouse speed, fast loading, on-screen keyboard, reset,
  quit. Changes are saved at once.
- **On-screen keyboard** for the pad, with latching Shift and Ctrl.
- **Per-game controller layouts** (`user\controls\`), edited with the
  library's new **Controls...** button or by hand.
- **Fullscreen picture shapes**: 4:3 (new default), stretch, square pixels
  and sharp whole-number scaling; optional smoothing.
- **Monitor choice** for fullscreen (library, in-game menu, `--monitor=`).
- New options `--windowed`, `--screen=` and `--monitor=`.
- The menus, keyboard and messages are drawn in RISC OS desktop colours and
  the RISC OS system font, read from the player's own ROM (nothing of
  Acorn's is shipped); a look-alike made from DejaVu Sans Mono is the
  fallback.
- Controller tests using SDL virtual pads run in CI (`make -C tests pad`).
- **Automatic ROM installation**: ROMs still inside a `.zip`, `.7z` or `.rar`
  (or loose chip files such as `IC24.ROM`...`IC27.ROM`) are unpacked,
  identified from the version string in the ROM, and filed in the right
  `roms\<version>\` folder. It happens at start-up and before each launch
  for anything put in the `roms` folder (including an archive left inside
  `roms\riscos311\`), and with the library's new **Add ROM...** button or
  by dragging files onto the library. Used archives move to
  `roms\_imported\`. Uses libarchive (BSD licence).
- **Drag and drop on the library**: drop ROMs to install them, or game
  folders/games to add them to the library.
- **Smarter auto-start**: Archimedes' Box reads the floppy's root directory
  (ADFS L, D and E formats) and runs the disc's `!Boot`, else its
  application, else its first program, instead of the first `!` item (which
  on some discs is a readme, so Edit opened instead of the game).
- **Renamed to Archimedes' Box** (`ArchimedesBox.exe`), with a new icon (a
  14-piece square on a 12×12 grid, after Archimedes' Stomachion puzzle)
  embedded in the Windows program along with version information.
- **Game library** (the new start screen): add game folders, which are
  searched recursively and rescanned each time; search box; machine choice;
  fullscreen option; double-click or Enter to play; closing a game returns to
  the library with that game still selected.
- **Front-end support:** `--fullscreen`, `--profile=`, `--help`; direct
  launches quit when the game closes; works from any working folder.
  Setup guides for LaunchBox/Big Box, Playnite, ES-DE, RetroBat, Pegasus and
  Steam ROM Manager (`docs/FRONTENDS.md`), plus ES-DE and Pegasus templates
  (`frontends/`).
- **User data folder** `user\` holding saves, CMOS settings and the library
  (`docs/USER-DATA.md`), designed for the planned 3-place backups and player
  profiles.
- **Protected saves:** each game runs from its own copy in `user\saves\`,
  so original game files are never modified.

- **Games start by themselves** on RISC OS 3 machines: the CMOS is set to
  boot from HostFS (checksum recalculated, the player's own settings kept)
  and a generated `!Boot` runs the first `!` item on the floppy. Method from
  Archimedes Live and kieranhj/arculator-libretro.
- **Fast-forward past start-up** (`--boot-ff=<ms>`, default 15000), without
  sound or drawing; the title shows "Starting game...".
- `--no-autoboot` and a "Start games automatically" library option.
- **Zipped games:** `.zip` files holding a disc image play directly (the game
  is unzipped into its save folder once) and appear in the library.
- `--experimental-jfd` enables Arculator's preliminary JFD loader.
- HostFS for these launches is `user\hostfs\`.

- **Fast loading** (on by default): while the floppy drive is loading, the
  emulator runs flat out, so games load in seconds instead of at real floppy
  speed. Each spin-up can be sped up by at most 60 s of emulated time. Turn
  it off with the library's **Fast loading** box or `--no-fast-load`.
- **On-screen loading indicator**: while starting or fast-loading, the game
  window updates about 10 times a second and shows a "STARTING GAME..."
  progress bar or a "FAST LOADING..." animation, so it's clear it is working.
- **Scan progress**: if scanning your game folders takes more than a moment,
  a progress window shows the games found so far and the folder being
  searched, with a Cancel button.
- **ROM folder...** button in the library opens the right ROM folder; the
  library's status line says when a ROM is still needed.

### Changed
- **Fully portable**: the emulator log (`arclog.txt`) and crash dump
  (`modules.dmp`) now go to `user\logs\` instead of the folder the program
  was started from (a front end's folder, for example), and the user folder
  is set up before anything else runs. Checked by starting it from another
  folder with an empty home folder: nothing is written outside the program
  folder.
- Fullscreen is now the default, and the library's choices are remembered
  between runs in `user\settings.cfg`.
- No start-up popup about missing ROMs. The library shows the ROM status, and
  a game that can't start explains what it needs and offers to open the ROM
  folder.
- **Much faster library rescans**: results for zips are cached in
  `user\library-cache.txt` (keyed by file size and date), so unchanged zips
  are not opened again. On Windows the folder listing itself supplies file
  details, and each zip check reads only its last 4 KB in the normal case.
  The game list draws rows on demand, so large libraries appear instantly.
- Window titles and messages use the new name. Arculator's own dialogs are
  still available under "Advanced (Arculator)...".
- The Windows package is now `ArchimedesBox-windows-x64`.

- Save folder names keep brackets and other characters that are valid on
  Windows (e.g. "Zarch (1987)(Superior)").

### Fixed
- Overlays no longer leave a coloured area at the side of a fullscreen
  picture (Arculator clears with the last draw colour).
- **Black screen when the ROM was still in its archive**: Arculator loaded
  every file in the ROM folder as ROM data, including a `.7z`. The ROM
  loader now skips archives, text files, `Thumbs.db`, `desktop.ini` and
  hidden files, and refuses data that doesn't start like an ARM ROM, so a
  bad ROM gives a clear message instead of a black screen.
- Windows package: `SDL3.dll` was missing, so the program stopped with
  "Failed loading SDL3 library" and error 0xc0000142. MSYS2's SDL2 is
  sdl2-compat, which loads SDL3 at run time where `ldd` can't see it. The
  package now bundles it and all nested DLL dependencies, and CI checks that
  the packaged program starts outside MSYS2.
- CMOS saving no longer crashes if its folder is read-only.

## 0.1.0-dev (as "ArcPlay")

### Added
- Quick launch: pass a disc image on the command line, or drop it onto the
  executable, to boot straight into it with the disc in drive 0. The config
  picker is skipped.
- Machine profiles: `a3000` (default), `a3010`, `a5000`, `a3000-ro2`,
  `a310-arthur`, selectable with `--profile=<id>`; `--list-profiles` and
  `--help`.
- Clear error messages for a missing ROM set (naming the folder to use),
  missing game files, unknown profiles and game paths that are too long.
- Closing a quick-launched game exits the program instead of returning to
  the config picker.
- Unit tests for the launcher layer (`make -C tests check`).
- GitHub Actions workflow: Linux build and tests, Windows (MSYS2) build
  packaged with its DLLs as the `ArcPlay-windows-x64` artifact.
- Project documentation: README, using, building, roadmap, architecture,
  research, contributing.

### Fixed
- `ide_hccs_a3k.c`: incomplete function prototypes that newer compilers
  (GCC 15, C23) reject, which broke the Windows build.
- wx dialogs (`wx-config.cc`, `wx-console.cc`, `wx-hd_conf.cc`,
  `wx-hd_new.cc`): explicit `wxString` to C string conversions, needed by
  wxWidgets builds that disable implicit conversion (such as MSYS2's).
- `configure.ac`: `SO_EXT` is now always defined (it was missing with
  `--disable-podules`) and passed as a compile-time define instead of a
  quoted compiler flag, which broke libtool's link step on Windows.
  Enabling podules also no longer discards the debug/optimisation flags.

### Changed
- Regenerated the autotools files (`configure`, `Makefile.in`) for the new
  source file.

### Based on
- Arculator v2.2 (upstream commit `03685ef`).
