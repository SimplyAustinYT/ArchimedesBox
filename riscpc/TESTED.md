# Risc PC games tested (prototype)

Each game started from Archimedes' Box (Play on its file), which put it on
the Risc PC's hard disc and started RPCEmu (ARM710 Risc PC, 32MB, RISC OS
3.50). December 2026, on Linux.

## Play

| Game | What was seen |
|---|---|
| Blurp | title, then the first level after 1 (352x240 at 100 Hz) |
| Repton 1 ProAction | title, then the first level after Space |
| Repton 2 ProAction | its 512x512 title, then the first level |
| Sim City 2000 (Risc PC version) | menu, Start New City, the map with the new-city dialogue |
| Trapper | title, then the game |
| Tremor 2 | its notice (C to continue), the menu, then the four-player game |

## Start

| Game | What was seen |
|---|---|
| Heretic, Hexen | the configuration window; Play starts their demos and main menus |
| FQuake demo | the 3D demo running |
| Bubble Impact | shareware screen, menu, then "Please enter your name" |
| Abuse | the story, then the main menu (the menu's mouse clicks didn't register in the test) |
| Ankh demo | its opening text |
| ArcQuake, FreeCell, Game On, Castle Harenae | an icon on the icon bar (desktop programs, not clicked in the test) |
| TEK 1608 | its installer ("drag the icon to the directory...") |

## Problems

| Game | What was seen |
|---|---|
| 13s, KHangman, Kim, KQuiz, Kevmon | "You need RISC OS 3.6 or better": need a RISC OS 3.60 or later ROM |
| Bounder | "Internal error: abort on data transfer at &0381AA10" |
| Heroes of Might and Magic 2 | "Unable to initialize Video Driver" |
| Emotions demo | a black screen after it starts |
| Voyager | "Unknown OS_ReadSysInfo call" |
| Cyborg (AMCOG) | a CD: needs RISC OS 3.60 or later (no CD filing system in 3.50's ROM); its ReadMe says RISC OS 4 or 5 |
| Wizard's Apprentice | its CD image isn't an .iso |
| Eternal Destiny, Quake Resurrection | floppy discs: not supported yet |
