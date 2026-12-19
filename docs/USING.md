# Using Archimedes' Box

This page covers what works in the **current** build. Planned features are in
[ROADMAP.md](ROADMAP.md).

## 0. Get Archimedes' Box

1. Download the latest build from the
   [releases page](https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest):
   **ArchimedesBox-windows-x64.zip** for Windows, or
   **ArchimedesBox-linux-x64.tar.gz** for Linux (it needs SDL2 and wxWidgets
   3.2, as on Ubuntu 24.04). That's the stable release; the
   [nightly build](https://github.com/SimplyAustinYT/ArchimedesBox/releases/tag/nightly)
   has the newest work, made every night.
2. Unzip it somewhere writable, e.g. `C:\Emulators\ArchimedesBox`.
   Avoid `C:\Program Files`, because your saves and settings are stored next
   to the program.
3. The program is `ArchimedesBox.exe` (`archimedesbox` on Linux).
   If Windows says "Windows protected your PC", click **More info**, then
   **Run anyway**: it does that for new programs without a paid publisher
   signature (see the README's section on it). You only need to do it once
   per version.

## 1. Add your ROMs (one-time)

Archimedes' Box needs the Archimedes operating system ROM, just like a real
machine. It does not ship with one: use ROM files you own.

**First start:** if no ROM is installed, a welcome message explains what to
look for. Drag the ROM file (or its zip, or all four chip files) onto that
message, or click **Choose ROM file...**. Then a second message asks for your
games folder the same way. Both can be skipped with **Later**.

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

Run `ArchimedesBox.exe`. The **Library** opens. It's drawn like a
RISC OS 3 window, in the RISC OS system font from your own ROM: drag the
title bar to move it, the close icon is top left, the toggle-size icon (top
right) or a double-click on the title fills the screen, and the icon at the
bottom right resizes it.

- **Show** (on the left, under the information icon): what kind of disc
  to list, with how many you have of each: **Games**, **Playable demos**,
  **Demos**, **Applications**, **Educational**, **Magazine discs** or **Other
  discs**, then (under a dotted line) **Favourites**, **Recently played**, **Not
  tested yet** (games nobody has tried) and **Bad dumps only**, plus
  **Unknown discs** (discs the database doesn't know yet). The
  kind comes from the game database. LT/RT on a controller go through them.
  The Archimedes logo above it shows what Archimedes' Box is and whose work it uses.
- **One line per game**, with its year and its **Status**: how it runs here,
  from testing. **Plays** (tested and playable), **Starts** (it starts by itself
  but hasn't been played yet, so it may well play fine), **Problems** (something stops it: its notes say
  what) or **Not tested**. A copy that can't work is shown first, in red:
  **Bad copy** (damaged when it was copied) or **Disc missing**.
- **Copy to play** (on the right) lists your copies of the chosen game, each
  checked by its checksum against the published lists (TOSEC, No-Intro,
  MAME, Redump): **Good** is a clean copy in a list; **Alternate**,
  **Cracked** or **Changed** are listed but altered; **Unlisted** means no
  list has it (common for freeware, and fine); **Bad dump** was damaged when
  it was copied.
  Each file is read once for this (a window shows progress the first time a
  big library is checked); the answers are kept in `user\library-ids.txt`.
  Files the database recognises are listed under that game, so different
  games that share a name get a line each, and copies with different file
  names come together. Games on more than one disc are listed once and
  start from disc 1 (by the disc numbers in the lists where they have
  them); the other discs are in the in-game menu. The other discs are found
  by name ("Disk 2", "(Disk 2 of 3)", a "Disk 2" folder beside it, JASPP's
  "F1032602"), or else by checksum in the same folder. A copy missing some
  of its set's discs is marked **DISC MISSING: you have 1 of 2** (or how
  many are missing), and Play asks before starting it.
  Add-on discs (extra tracks, missions, courses) in the same folder or a
  folder beside the game's are added to its disc menu as **Add-on: ...**.
  If a disc of a game isn't found at all (a game not in the database yet,
  or named some other way), **Find manually...** at the end of the disc menu
  lists every disc in the game's folder: pick one to put it in the drive.
- **The chosen game** (on the right): its picture, its name, then year,
  publisher, kind of disc and how long you've played it, and where its
  controller layout comes from (**Controls: own layout, from the manual**,
  **tested**, **from published sources**, or **the standard layout** when it
  hasn't been checked yet). A game with one copy says how good that copy is
  under its name; games whose copy check asks for something from the box say
  what.
- **Copy to play** (games with more than one copy): every copy you have,
  best first, each on two lines: its name (and how many discs), then how good
  a dump it is and which lists hold it. The best is picked for you; pick
  another and it's remembered.
  Playing a bad dump when you have a better copy asks first, with **Play the
  good copy** ready to press.
- **Magazine discs and collections** open on the desktop with the disc's
  window showing, so you choose what to run (**Open disc**), and the right
  side lists the **programs on the disc**: pick one and **Run** it straight
  away.
- **Favourites**: press **F** (or **X** on a controller) to mark the chosen
  game; it gets a star in the list and appears under **Favourites**.
- **Game settings...** (next to Play and Controls): the chosen game's
  **Machine** and expansion **Card**, saved for that game (see below).
- Under the list, a line explains the marks (good dump, alternate or
  cracked, bad dump, in no list). Along the bottom, a strip shows what the
  controller's buttons do (or the keyboard's, with no controller), and the
  bottom line says how many discs, folders and games you have.
- With no picture of a game yet, the picture box shows a start-up box like
  RISC OS 3's own, with the Archimedes' Box logo. A picture is taken by
  itself the first time you play.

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

**Application archives** also play: a Spark (`.spk`, `.arc`), ArcFS or
RISC OS `.zip` archive holding a game's application folder (such as
`!Flood`), which is how most freeware and public-domain games were shared.
The first time you play one, it is unpacked into the hard disc's `Games`
folder (`user\hostfs\Games\<name>`), keeping its RISC OS file types, and
started from there. A blank save disc goes in the floppy drive for games
that save to disc. Delete that folder to unpack the game afresh.
`.jfd` discs: see "Experimental: JFD" below.

## 3. Play

- **Double-click** a game (or select it and press **Return**, or click **Play**).
- **Shader** (library, or the in-game menu): screen effects in RetroArch's
  slang format. **Archimedes CRT** looks like an Acorn colour monitor of the
  time (scanlines and a light shadow mask; best fullscreen), **Archimedes CRT
  (curved)** adds a curved screen, **Simple CRT (fast)** suits slower PCs, and
  **CRT Beam** adds glow and the CRT beam simulator (made for 120Hz or faster
  screens). Shaders need OpenGL
  3.3 graphics; more presets can go in the `shaders` folder (see the
  `README.txt` there).
- **Machine** (in **Game settings...**): the A3000 suits most games. If one
  doesn't work, try the A5000 or another machine.
- **Play fullscreen** (on by default): start in fullscreen. **Full screen**
  in the in-game menu (`Ctrl+End`), or **Select + X** on a controller,
  switches back to a window.
- **Screen:** the shape of the fullscreen picture. **4:3** (the default) looks
  like a monitor of the time; **Stretch** fills the screen; **Square pixels**
  shows the pixels unstretched; **Sharp (integer)** scales by whole numbers for
  crisp pixels.
- **Monitor:** which monitor fullscreen games use (**Automatic** uses the one
  the window is on).
- **Controls...:** the controller layout for the selected game (see below).
- These choices are remembered (in `user\settings.cfg`).
- **Close the game window** to go back to the library. The game you played
  stays selected.

**Playing with keyboard and mouse:** click the game window to give the
game the mouse. `Ctrl+End` opens the in-game menu and pauses the game (the
Archimedes has no such key: its End is the Copy key). In the menu the
arrow keys choose and change, `Return` selects and `Esc` goes back; the
mouse works too: point at an item and click it, click either side of a
`< choice >` to go back or forward, and click outside the menu to go back
to the game, as on RISC OS. Closing the menu gives the game the mouse back.
If you don't play with a controller, untick **Controller layouts for each
game** in **Options...** (see below).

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
also speeds up whenever a floppy disc, hard disc image or CD is loading. A
small window at the bottom says which ("Loading from CD, sped up"). Games
run from a folder load at PC speed already. Sound is muted while it does this.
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

### What a game is on

Each game in the library has a little picture before its name saying what
it is kept on, worked out from the file itself (zips are looked inside):

- a floppy disc: disc images such as `.adf`, `.jfd` or `.apd`
- a CD: CD-ROM images (`.iso`, or `.cue` with its `.bin`)
- a hard disc: games the database says are installed onto the hard disc
  first (Dune II, Wolfenstein 3D...)
- a folder: archives of applications rather than a disc, run from the
  emulated hard disc's folder (HostFS)

The picture follows the copy you pick in **Copy to play**, and the same
pictures show in the loading window while a game loads.

Next to it, a little controller shows how sure the game's controller layout
is: a **green tick** means its controls have been tested and confirmed on a
pad; **amber** means they were worked out from the manual or other published
sources but not tested yet; a **grey question mark** means the game still has
the standard layout and hasn't been checked.

### Bezels

A bezel is a picture round the game, such as the A3010's keyboard and case,
filling the screen with the game in its see-through middle. Turn it on in the
in-game menu (**Picture > Bezel**) or in the library's **Options** ("Show a
bezel round the game"), and choose which with **Bezel picture** / **Bezel**.

Your own bezels go in the `bezels` folder in the program folder: PNG pictures
with a see-through middle where the game should show (the usual size is
3840x2160, a 16:9 screen with a 4:3 hole). The game is stretched to fill the
hole. In full screen the bezel is shown only when the screen is the
picture's shape (a 16:9 bezel on a 16:9 screen); on a 4:3 or 16:10 monitor
it would be squashed or stretched, so the game is shown on its own instead.
In a window, the window is made the bezel's shape.

**Disc light:** on the A3010 bezel that comes with the program, the DISK
light glows amber while the disc drive runs, just as the real A3010's did
(it follows the same signal as the drive sound). Other bezels have no light
unless they come with a settings file: a `.cfg` with the PNG's name, such as
`Acorn A3010.cfg`, holding `disk_light = x y radius red green blue` in the
picture's own pixels.

## 4. Controllers

Any Xbox, PlayStation, Switch Pro, 8BitDo or similar pad works, wired or
wireless, and you can **switch it on at any time**, even mid-game: a message
at the top left says when it connects or disconnects.

**The whole program works with a controller.** In the library: the d-pad
or left stick chooses a game (LB/RB a page at a time), **A** plays it,
**right** goes to its settings (Version, Machine, Card, Play, Controls),
**B** comes back to the list, **Y** opens Controls, **X** marks a
favourite, **LT/RT** change what's shown and **Start** opens Options. In
Options, Controls and every message: up/down moves between the settings
and buttons, left/right changes a setting, **A** presses or ticks, **B**
closes (Cancel). The hints under the game list are for the controller when
one is connected, and for the keyboard when not.

**Controller layouts** (on by default, **Options...** or the in-game
menu's **Controls**, for all games): the pad presses each game's keys and
moves its mouse by the layout made for that game, as below. Turned off,
the pad and joysticks are only the game's joystick (for games that have a
joystick interface, through Arculator's own joystick support), and you
play with keyboard and mouse. The library and in-game menu still work
with a controller either way. Most Archimedes games
were played with the keyboard, so by default the pad presses keys:

| Pad | Archimedes |
|---|---|
| D-pad / left stick | Cursor keys |
| A / Cross | Space |
| B / Circle | Return |
| X / Square | Ctrl |
| Y / Triangle | Shift |
| LB / L1, RB / R1 | Z, X |
| Start / Options | Return |
| Right stick | Mouse |
| RT / R2, R3, LT / L2 | Mouse buttons Select, Menu, Adjust |

**Always available:**

| Pad | Does |
|---|---|
| Guide / PS / Home button | In-game menu (pauses the game) |
| Select + Y | In-game menu (for pads without a Guide button) |
| Select (tap) | On-screen keyboard |
| Select + X | Fullscreen on/off |
| Hold Select + LB | Rewind (Ctrl+Home on the keyboard) |
| Hold Select + Start for 1 second | Quit the game |

**In-game menu** (Guide button), like a RISC OS menu: what you need while
playing first, then the settings in two submenus (marked with an arrow),
then reset and quit.

- **Resume.**
- **Disc 1 of 2 in the drive:** for games on more than one disc. Left/Right
  swaps straight away, A opens the list of discs to pick from. Discs of a game are
  found by name (same name, another disc number: "Disk 1 of 2", "Disc 2",
  "Side B"), zipped or not, in the same folder or each in its own folder
  next to the others. The list also has a blank **Save disc** for every
  game: put it in when a game asks for a save disk (let the game format it
  if it asks). It's kept in the game's `user\saves` folder.
- **On-screen keyboard.**
- **Controls >**
  - **Controller layouts:** on or off for every game (see above).
  - **Layout:** which layout the pad uses: *Made for this game* (from the
    game database), *Standard*, *Point and click* (left stick moves the
    pointer, A/B are the left/right buttons, Y both: Cannon Fodder style),
    *Mouse steering* (left stick steers and springs back: E-Type style), or
    *Your own*. Archimedes' Box picks the best one automatically; you only
    need this to change your mind.
  - **Buttons: see and change:** every button and what it does in this game
    (with the game's own name for it when the database knows it, such as
    "Thrust (Space)"). Choose a button, then Left/Right for common choices
    (Space, Return, Escape, Ctrl, the mouse buttons, joystick...) or A to
    pick any key from the on-screen keyboard. Changes become your own layout
    for that game.
  - **Controller acts as**, **Stick that moves the mouse**, **Stick works
    as** (**Pointer**, or **Steering** for games flown or driven with the
    mouse: the stick's position is the mouse's, and it springs back to the
    middle) and **Mouse speed** (for steering, how far the stick reaches).
    Changing them makes your own layout for this game.
- **Picture >** fullscreen, screen shape, shader, smoothing, **No tearing (vsync)** (stops the picture tearing in scrolling games; off by default as it can add a little delay), monitor.
- **Fast loading** for this game: *Always*, *Start-up only* (skips RISC OS
  starting, then runs at real speed so loading music and animations play
  normally) or *Off*. Remembered per game.
- **About this copy:** what the published lists say about the copy you're playing: whether it's a good dump, which lists hold it and their names for it, its disc number and its checksum.
- **Reset the machine**, **Back to the library** (**Quit game** when the
  game was started by a front end or the command line).

The menu's title is the game's name; the strip at the bottom says what the
buttons do. **Controls** shows which layout is in use ("own layout
(manual)"), **Picture** the screen shape and shader. The expansion card is
chosen in the library's **Game settings...**, because it only changes when
the game next starts.

In the library (the right side is only about the chosen game: its picture, play time, layout, Copy to play, and Play, Controls and Game settings; settings for every game are under **Options...**: picture, starting games, controller, RISC OS ROMs and Arculator's own settings):

- **Machine for this game** (Game settings): leave it on **Automatic** unless a game
  misbehaves. Automatic picks the A3010 for joystick-port games such as
  SWIV (only the A3010 has joystick ports), the game database's choice when
  it has one, and the A3000 otherwise. A choice you make is remembered for
  that game only.
- **Games that install to a hard disc** (Wolfenstein 3D): the first time,
  the installer and the game's own hard disc folder open side by side: drag
  the game's icon into the folder once. From then on the game starts from
  the hard disc. Installed games live in `user\hostfs\Games`.

Up/Down chooses, Left/Right changes, A selects, B goes back or closes.

**On-screen keyboard:** move with the d-pad, **A** presses the key (held as
long as you hold A), **X** and **Y** latch Shift and Ctrl, **LB** is
Backspace, **RB** is Space, **B** closes it. The game keeps running, and the
right stick still moves the mouse.

**Games with joystick support:** a few games read a joystick directly. On the
real machines that needed an add-on interface, so pick the one the game
supports under **Controls > Controller acts as** in the in-game menu (or **Controls...** in the
library): RTFM, The Serial Port / Vertical Twist, the A3010's own ports
(A3010 machine only), or GamesPad. The pad then works as that joystick, and
a second pad is joystick 2.

**Recognised games:** Archimedes' Box recognises known games (whatever the
file is called) and sets up their controls from its game database; a
message at the top left says so when the game starts. If a game isn't
recognised, or is recognised wrongly, choose it under **Game** in
**Controls...**. See [GAMEDB.md](GAMEDB.md) to add games.

**Your own layout:** **Controls...** in the library lets you set every
button for the selected game (**Save for this game**) or for all games
(**Save as default**). Layouts are text files in `user\controls\` that you
can also edit by hand. A layout belongs to the game, not one file: every copy
and every disc of a game share it. Your own layout for a game wins over the
database's. **Share this layout...** sends it (only the game's name and the
buttons) for review, so it can be added for everyone. Unusual pads can be added by putting a
`gamecontrollerdb.txt` (from the SDL_GameControllerDB project) in `user\`.

Steam Deck or Steam Controller: Steam's gamepad template gives the right
trackpad as the right stick, which moves the mouse.

The menus and keyboard use the RISC OS desktop's colours and the system font
from your own ROM, so they look like the machine's own.

## 5. Your saves

Each game runs from its own copy in `user\saves\`, so your original files are
never changed and your saved games are kept together for easy backup. To
start a game afresh, delete its folder in `user\saves\`. See
[USER-DATA.md](USER-DATA.md) for details and backup tips.

### Save states

Open the in-game menu (Guide button or Ctrl+End). **Save state** saves the
whole machine to the slot shown (Left/Right picks slot 1 to 4); **Load
state** puts it back, and shows when that slot was saved. Each game has its
own four slots, kept in `user\states\`, and they still work after you close
the program: the disc that was in the drive goes back in too.

- If the disc drive is running, or the game has a file open, it says so:
  try again a moment later.
- A state works with the program version and machine it was made with. After
  updating Archimedes' Box, or changing a game's machine, old states are
  refused (with a message) rather than loaded wrongly.
- Not yet with an expansion card fitted (CD-ROM games).

### Rewind

Made a mistake? Hold **Select + LB** on the controller (or **Ctrl+Home** on
the keyboard) and the game runs backwards, about six seconds for every
second you hold it, up to the last 30 seconds. Let go and play carries on
from there.

- It keeps a snapshot of the machine each second, in memory (up to about
  130 MB). Turn it off with `rewind = 0` in `user\settings.cfg` if memory
  is short.
- What the game saved to its disc stays saved: rewinding doesn't undo it.
- It starts keeping snapshots once the game has finished starting (10
  seconds after the start-up fast-forward and loading are over), so it
  never rewinds into RISC OS starting up.
- No snapshot is taken while the disc drive is running, so a game that is
  loading can't be rewound into the middle of the load.

### Instructions

When a game's disc has its own help (`!Help`, `ReadMe` and so on), the
in-game menu has **Instructions**: read it a page at a time with More and
Earlier.

## Command line and front ends

```
ArchimedesBox.exe                          open the game library
ArchimedesBox.exe "C:\Games\Zarch.adf"      play a game directly
ArchimedesBox.exe --fullscreen --profile=a5000 "C:\Games\Zarch.adf"
ArchimedesBox.exe --windowed "C:\Games\Zarch.adf"       play in a window
ArchimedesBox.exe --screen=integer --monitor=2 "C:\Games\Zarch.adf"
ArchimedesBox.exe --no-autoboot "C:\Games\Zarch.adf"   start at the desktop
ArchimedesBox.exe --boot-ff=8000 "C:\Games\Zarch.adf"   fast-forward 8 s (0 = off)
ArchimedesBox.exe --no-fast-load "C:\Games\Zarch.adf"  load at real floppy speed
ArchimedesBox.exe --list-profiles
```

Without `--fullscreen`/`--windowed`, `--screen` or `--monitor`, the choices
saved in the library are used. A game started this way quits back to the
launcher when you close it (or hold Select + Start). Setups
for LaunchBox/Big Box, Playnite, ES-DE, RetroBat, Pegasus and Steam are in
[FRONTENDS.md](FRONTENDS.md).

## Advanced: Arculator mode

**Advanced (Arculator)...** in the library opens Arculator's original
configuration picker, for building custom machines (hard discs, expansion
cards and so on). Saved configurations can also be started by name:
`ArchimedesBox.exe "My A3000"`.

## CD-ROMs

CD-ROM games play from a CD image: an `.iso`, or a raw dump as a `.cue`
with its `.bin` (the way most CD dumps come; the `.cue` is what the library
lists). They need a CD-ROM expansion card's ROM. On a real Archimedes the CD
filing system (CDFS) came in the ROM of the card the CD-ROM drive was
plugged into, so Archimedes' Box needs one of these:

| Card | ROM file | Goes in |
| --- | --- | --- |
| Acorn SCSI card with CDFS (AKA32 or AKA35) | 64KB, often `aka32.rom` or `aka35_scsi_cdfs.bin` | `podules/aka31` |
| HCCS Ultimate CD-ROM | 128KB, `ultimatecdrom.rom` | `podules/ultimatecdrom` |

The easiest way: drag the ROM file onto the library window, or use **Add
ROM...**. If it's in the folder of games you add (a collection with its
ROMS folder, say), it's found and installed when you add the folder, along
with any RISC OS ROMs there that you don't have yet. It's recognised by what's inside it, whatever it's called, checked
and put in the right place. For the Acorn card any good CDFS ROM in
`podules/aka31` is used, whatever its name.

The ROM is checked, not just its name: a **bad dump** (one where every other
2KB part repeats the one before, so half the chip was lost when it was read)
or a ROM without CDFS isn't used, and you're told which file and why. If you
add games that include a CD and no working CD ROM is there yet, or press Play
on one, a message says what's needed and offers to open the folder.

Oak's 16 bit SCSI card can't be used for CDs: its ROM has no CDFS (it was
loaded from disc on the real machine).

With a ROM in place, Play puts the CD in the card's drive on an **A5000**
(four full-size expansion slots and RISC OS 3; the A3010 has only a
mini-podule slot, too small for these cards) unless you chose a machine for
the game, sets the machine up for one CD-ROM drive and opens the CD's window
on the desktop, where you start what you want from it. The floppy drive
starts empty, with a blank save disc ready in the in-game menu. A zipped CD
image (the way the Archimedes Archive shares them) is unzipped once, the
first time you play it. Only a CD's data track is used: CD audio tracks
aren't played.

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

## When a game asks for a module

**Nothing to do, usually.** Archimedes' Box comes with RISC OS Open's free
"System resources" (the universal `!System`, released under the Apache 2.0
licence) in its `system` folder, and installs it into `user/hostfs/!System`
the first time it starts (and again when an update brings a newer copy).
Games needing ABCLib, CLib, FilterMgr, DrawFile or the Toolbox just start.
It also adds its own MemAlloc (the `*ScreenSize`, `*SpriteSize`, `*RMASize`
commands many games call from their `!Run` files), written for Archimedes'
Box from the commands' documented behaviour.

**To use a newer or different copy:** get RISC OS Open's "System resources"
zip and put it, as it is, in one of your games folders.
The library finds it on its next scan, installs it into
`user/hostfs/!System` and says so; it isn't listed as a game. Every game then
starts with `System:` pointing at the modules that suit its machine's RISC OS
(the pack's own SysPaths sets this up, as a real machine's start-up did), so
games needing ABCLib, CLib, FilterMgr, DrawFile or the Toolbox find them. A
newer copy of the zip is installed again automatically. You can also drop the
zip onto the message a game shows when it needs a module. A few modules
(DRenderer or AMPlayer, for example) are in neither: they came with other
programs of the time, or in a `!System` from a hard disc of the time, so add
those as below.

Archimedes' Box spots most of these before the game starts (from the game
database and the game's own `!Run`) and shows a message naming the module:
drag your `!System` folder (or a `!Boot`, or the folder that holds `!System`)
onto that message and it is copied into place. The rest of this section is
the same thing by hand.

Some public-domain games expect shared modules that lived in a real
machine's `!System` folder, and stop with a message such as
`File 'System:Modules.DRenderer' not found`. Archimedes' Box gives every game
an empty `!System` in `user/hostfs/!System`: put the module the message names
into `user/hostfs/!System/Modules` (most public-domain discs that use one
carry a copy, for example inside the game's own folder) and start the game
again. Games that bring their own `!System` on the disc use that instead.

Games written with Acorn's Toolbox (Syndicate's later release, BHP Brutal
Horse Power and others) stop with `File 'System:Modules.Toolbox.Toolbox' not
found`. They need the whole Toolbox set from RISC OS Open's free "System
resources" archive (it is made for RISC OS 3.1 machines too): put that zip
in a games folder as above, and the Toolbox comes with it.

## Memory a game asks for

A real machine's memory areas were set by its owner; the emulated one starts
with RISC OS's defaults. Archimedes' Box reads each game's own start-up files
and sets up what they ask for, so most games just start:

- **Screen memory**: games that check it ("needs at least 160K screen
  memory") or set it with Setspace (`-screen 320`) get it grown before they
  start.
- **Sprite area**: games that load sprites with `*SLOAD`, grab them with
  `*SGET` or make an area with `*SNEW` get a system sprite area.
- **RAM disc**: games that unpack into `%RAM:` get a small RAM disc.
- **Bigger machines**: the game database moves games that need more than
  2MB ("Application needs at least 1464K to start up") to the 4MB A5000.
