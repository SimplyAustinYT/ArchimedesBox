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
| Cyborg (AMCOG) | its CD opens in the Risc PC's CD drive (3.71, 4.02), holding only a zip of the game; its ReadMe says RISC OS 4 or 5 |
| Wizard's Apprentice | its CD image isn't an .iso |
| Eternal Destiny | disc 1 in drive 0: its install wizard ("drag the icon... 70Mbytes") on 4.02 |
| Quake Resurrection | its hard disc installer disc opens in drive 0 (!QuakeInst) on 4.02 |

Blank cells weren't tested on that ROM. Mouse clicks were only tested in
windowed mode, where RPCEmu's pointer follows the PC's; full-screen, RPCEmu
captures the mouse, and games that read it themselves (Abuse, Ankh) follow
it there.
