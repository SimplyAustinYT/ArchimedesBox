# Risc PC games tested (prototype)

Each game started from Archimedes' Box (Play on its file), which put it on
the Risc PC's hard disc and started RPCEmu (32MB). December 2026, on Linux,
with three of the player's ROMs: RISC OS 3.50 (ARM710 Risc PC), 3.71 and
4.02 (StrongARM Risc PC).

## Play

| Game | 3.50 | 3.71 | 4.02 |
|---|---|---|---|
| Blurp | plays | plays | plays |
| Repton 1 ProAction | plays | plays | plays (also with a controller: Start, and the stick digs) |
| Repton 2 ProAction | plays | plays | plays |
| Sim City 2000 (Risc PC version) | a new city | a new city | "abort on data transfer" starting a city: `riscos_max` 3.71 |
| Trapper | plays | plays | plays |
| Tremor 2 | plays (four-player game) | its notice and menu | |
| Wizard's Apprentice demo | | the first level | |

## AMCOG's CDs (RISC OS 4.02)

Their CDs hold only a zip of the game, with AMPlayer's and RDSP's !System
folders: Archimedes' Box unpacks the zip on the Risc PC's hard disc and
merges those into its !System.

| Game | What was seen |
|---|---|
| Cyborg | its menu, then the first room (Start) |
| Star Mine | its menu, then the game (the cockpit view) |
| Escape from the Arcade | its title, then "Choose Carol or Colin" |
| Protector | its controls and high score screens ("Click Mouse to Start") |
| Stunt Drivers | plays: instructions, then the race in 16 million colours |
| Legends of Magic | its story scroll ("Please Click to Start your Quest...") |
| Iron Dignity Demo | its textured 3D flythrough in 16 million colours (RISC OS 4.02) |
| A-maze-ing | nothing appears: it asks for a 1280x720 256-colour mode with triple buffering, more than the Risc PC's 2MB of video memory |
| Wari | "The gadget flags have reserved bits set": it wants RISC OS Select's TextGadgets 0.49 |

## Start

| Game | 3.50 | 3.71 | 4.02 |
|---|---|---|---|
| Heretic, Hexen | their demos and menus (Play in the configuration window) | the configuration window | the configuration window |
| FQuake demo | the 3D demo | the 3D demo | |
| Bubble Impact | "Please enter your name" | the same | the same |
| Abuse | its main menu | its main menu | its main menu |
| Ankh demo | its opening text | the first room: `riscos_max` 3.71 | "not enough VRAM (it needs 1MB)" |
| Ankh | | | its menu (Start a new game, Load a saved game) |
| Heroes of Might and Magic 2 | "Unable to initialize Video Driver" | the same | its main menu |
| 13s, Kim, KHangman, KQuiz, Kevmon | "You need RISC OS 3.6 or better" | on the icon bar | on the icon bar |
| Voyager | "Unknown OS_ReadSysInfo call" | the same | on the icon bar |
| Emotions demo | a black screen | its title, then "Handle is either illegal or has been closed" | |
| ArcQuake, FreeCell, Game On, Castle Harenae | on the icon bar (desktop programs) | | |
| TEK 1608 | its installer ("drag the icon to the directory...") | | |

## Problems

| Game | What was seen |
|---|---|
| Bounder | "Internal error: abort on data transfer at &0381AA10" on every ROM |
| Wizard's Apprentice | its CD image isn't an .iso |
| Eternal Destiny | disc 1 in drive 0: its install wizard ("drag the icon... 70Mbytes") on 4.02 |
| Quake Resurrection | its hard disc installer disc opens in drive 0 (!QuakeInst) on 4.02 |

Blank cells weren't tested on that ROM. Mouse clicks were only tested in
windowed mode, where RPCEmu's pointer follows the PC's; full-screen, RPCEmu
captures the mouse, and games that read it themselves (Abuse, Ankh) follow
it there.

## Archimedes problem games tried on the Risc PC (RISC OS 4.02)

Games that stop on the Archimedes, tried on the Risc PC to see if that's
what they need (`ABOX_TEST_RISCPC`):

| Game | On the Risc PC |
|---|---|
| Descent 2 | its Select Pilot screen and "Enter your pilot name" (needs 16MB) |
| Digger | plays |
| SuperSnake | its registration dialogue ("Register later" runs the demo) |
| Decrypt | on the icon bar, with BASIC from !System loaded first (`boot.load_modules`) |
| Baka Chal, MrMatt | on the icon bar |
| Chicken, Premier Manager | "Application may have gone wrong" |
| GNU Go | "No writable memory at this address" |
| Invaders (T Swanborough), Munchy, Stargate | need AMPlayer, which isn't in !System |
| Jump'n'Bump, LBreakout2, Snake 2 | need DRenderer, SharedULib or JoyRun, not in !System |
| OpenTTD | "requires at least version 1.07 of the SharedUnixLibrary module" |
| SPatience | "The Filer must have seen !StrongHelp" |
| Wari | "The gadget flags have reserved bits set (gadget type 0x4018)" |
| Fan Patience | needs !WBModules |
| Doom Trilogy | "Filing system or path KiwiLib: not present" |
| Crafty | "Not enough memory" |

## RISC OS Select 4.39 (December 2026)

The same 51 games run again with RISC OS Select 4.39's ROM (`ROM439`) as the
newest in `roms/riscpc/`. Select boots to the desktop on RPCEmu; a fresh CMOS
each start keeps it from warning that the system wasn't shut down.

| Game | On Select 4.39 |
|---|---|
| Wari | opens (its ROM has TextGadgets 0.85; on 4.02, "The gadget flags have reserved bits set") |
| Chicken | plays (on 3.50 and 4.02, "abort on data transfer") |
| Magic Mushrooms | no "TimPlayer doesn't seem to be installed" warning |
| Ankh | stays at the start-up banner: its `FontLibrary` command doesn't return. The game database caps it at 4.02 (`requires.riscos_max`), where it reaches its menu |
| the other 47 | as on 4.02 |

## RISC OS Select 6.16 (December 2026)

RISC OS Select 6.16 (`ROM616`) also boots on RPCEmu, but of the 47 games run
on it, these stop with "This application uses an obsolete executable file
format which is no longer supported by RISC OS" (or another error) where
4.39 runs them: Blurp, Trapper, Heretic, Hexen, Bubble Impact, Cyborg,
Protector, Descent 2, Voyager, the Wizard's Apprentice demo, the FQuake demo,
Castle Harenae, Chicken, SuperSnake and Magic Mushrooms. Ankh, capped at
4.02, still reaches its menu. So Archimedes' Box uses the newest RISC OS 4
ROM by default, and 6.16 only when it's the only Risc PC ROM there or a game
asks for it (`requires.riscos_max` 6.16).

## Archimedes problem games that work on the Risc PC (Select 4.39)

| Game | On the Risc PC |
|---|---|
| Munchy | plays (with AMPlayer in !System, as AMCOG's CDs bring it); "Not enough memory in module area" on the A5000 |
| Vingt et Un | plays (deals and bets); "Invalid sprite mode" on the Archimedes |
| GNU Chess 4 | plays in its task window (moves typed in lower case); silent on the Archimedes |
| Stargate | gets past AMPlayer, then needs the Sassoon fonts |

## Desktop games opened from the icon bar (Select 4.39)

Clicking the icon each one puts on the icon bar opens its window: 13s, Castle
Harenae, FreeCell, Invaders (T Swanborough), Kevmon, KHangman, Kim, KQuiz,
Magic Mushrooms, Decrypt and Tiles (which on the Archimedes meets its
first-start error). The Dune II demo stops with "File name '.!Run' not
recognised" (its `<DuneIntro$Dir>` is never set).

## Unix Porting Project games (2004 CD, Select 4.39)

The SDL games from the Unix Porting Project CD (`downloads/games`), with
SharedUnixLibrary 1.16 and DigitalRenderer 0.56 in !System. None of them start
on the Archimedes (they ask for 3MB to 16MB of free memory, or a 16-bit
screen mode).

| Result | Games |
|---|---|
| plays | Defendguin, Glutton, MunchMan, Pipe Night Dreams, Rock Dodger, SDLRoids, Tutris, Tux of Math Command |
| reaches its title, menu or board | Atakks, Balloon Chase, Blackbox, BumpRace, Circus Linux!, Gamma Patrol (preview), Gem Drop X, Heroes, IceBreaker, Komi, LBreakout, Naster, Penguin Command, Rocks'n'Diamonds, SDL Bomber, SuperTux 0.1.2, xrick, xu4 (Ultima IV) |
| doesn't start | Aleph One (needs the Marathon files), Dumbbell (white screen), Tower Toppler (black screen) |

## Krisalis' Risc PC patches (The Krisalis Games CD)

The CD's per-game `PATCH` files are ArcFS archives holding Krisalis' updated
!App (Risc PC and StrongARM code, often a desktop version), meant to be copied
over a hard disc install of the original floppy game. Tried by extracting the
floppy's files, copying the patch over them and running the !App (Select 4.39):

| Game | Result |
|---|---|
| Lemmings | the desktop version ("Lemm1 Title" window) runs |
| Oh No! More Lemmings | the desktop version runs (title window) |
| Populous | plays (title and map) |
| SimCity | asks to change to mode 12 (its own question) |
| Omar Sharif's Bridge | reaches its deal and players dialogue |
| Lemmings 2 | shows the Krisalis and DMA Design logos |
| Alone in the Dark | puts its icon on the icon bar |
| Pipe Mania | plays (high scores, the board, Game Over) since 24 Dec. Its download holds both `PipeMania,ffc` (the floppy's loader) and `PipeMania,ff8` (the game), one name to RISC OS; the loader ran and quit. Archimedes' Box now copies only the larger of two such twins |
| Hero Quest | "Internal error: undefined instruction at &0001381C" |

Multi-disc games, installed as each README says (every disc's files merged into
the !App, then the CD's patch copied over), tried in December 2026 through
Archimedes' Box (Select, StrongARM) and RPCEmu with RISC OS 3.50:

| Game | Result |
|---|---|
| Heimdall | plays its intro and reaches its title screen (all five discs' folders 0 to 4 inside !Heimdall) |
| Battle Chess | fixed 24 Dec: shows its title picture. It was "SWI &3C0000 not known": its C library builds each SWI on the stack and runs it, and RPCEmu's recompiler kept running the first one it had compiled there (see below) |
| Lotus Turbo Challenge 2 | 3.50: "Unknown OS_ScreenMode reason code"; Select: a black screen (DISK2 inside !Lotus) |
| Chuck Rock | the disc images don't give MemMod or JSTest (they sit on its protected tracks), so it can't be installed from them |

Quest for Gold (run `!!GOLD!!`, disc 1's app; `!Gold` is disc 2's) plays its
intro and credits.

### The recompiler fix (24 December 2026)

RPCEmu's recompiler threw away compiled code only when a page first entered its
fast write cache, so code written to a page that was already cached and then run
again (the stack, in Battle Chess's C library) ran the old, stale version. Now a
page is dropped from the write cache whenever code on it is compiled, so the next
write to it clears that code. The old build shows Battle Chess's title as noise;
the new one draws it. The change is in `archimedes-box-changes.diff`
(codegen-amd64.c, codegen-x86.c).

Hero Quest's download holds two sets of files whose names differ only in
capitals (`!RUN` and `!run`, `KRISALISGM` and `KrisalisGM`...): one name each
to RISC OS, so the two versions mix. With only the older set (its `!RUN` says
"protection removed Feb. 93") it reaches "Please insert your original Hero Quest
disc", the key-disc check. That check reads the floppy's protected tracks,
which an ADF doesn't keep, so on the Risc PC it would need the JFD turned into
an HFE image (RPCEmu reads HFE). The JFD plays on the Archimedes side. Lotus Turbo Challenge 2 (Select) reaches its "insert your
original Lotus disc 1" check. The disc changing that Archimedes' Box now
does on the Risc PC (Select+RB, Select+LB) covers games played from their
floppies instead.

## Stargate with the Sassoon fonts (December 2026)

Stargate (T Swanborough, 2022) stopped with "Sassoon.Primary font not
found". With HardDisc4's !Fonts dropped on the library (copied to the Risc
PC and added to Font$Path) and AMPlayer in !System, it loads onto the icon
bar and its title window opens.
