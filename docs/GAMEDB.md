# The Archimedes game database

`gamedb/archimedes-games.json` describes Acorn Archimedes games: how to
recognise a disc, the game's original controls, a suggested game-controller
layout and how to start it. Archimedes' Box uses it to set up controls and
auto-start automatically, but it is plain JSON under **CC0** (public domain)
so any emulator, front end or website can use it.

Archimedes games have no standard controls. Each chose its own keys
(Star Fighter 3000 dives with `'` and climbs with `/`), many use the mouse
(E-Type steers with it), and a few read a joystick. Genre presets can't cover
that, so every entry is checked against the game's manual, its readme or
actual play, and says so (`status` and `sources`).

## Files

| File | What it is |
|---|---|
| `gamedb/games/<id>.json` | One game per file: this is what you edit or add. |
| `gamedb/archimedes-games.json` | All games combined: what programs read. Built by `python3 tools/build_gamedb.py`, which also checks every entry. CI fails if it is out of date. |
| `user\gamedb\*.json` | A player's own entries (same format as `gamedb/games`); they add to, or replace, the shipped ones. |
| `user\gamedb-choices.cfg` | The player's answers to "which game is this?", by SHA-1. |
| `user\gamedb-export\` | Entries made with **Export for sharing...** in the Controls window. |

## Recognising a game

Players' files come from TOSEC sets, other archives, their own dumps, and
are often renamed or zipped, so a game is recognised in this order:

1. **The player's choice.** In **Controls...** the player can say which game
   a disc is (or that it isn't in the database). Stored by the disc's SHA-1.
2. **The exact disc image:** SHA-1, or CRC32 plus size, of the image itself.
   For a zip it is the image *inside* the zip, so the zip's name and
   compression don't matter. Any set's dumps can be listed (TOSEC, a
   preservation group, a player's own).
3. **The programs on the disc:** the names in the floppy's root directory,
   such as `!Chess3D`. This recognises renamed files, other dumps of the same
   release and most cracked copies. All names listed in `disc_apps` must be
   on the disc. (Read from `.adf`/`.adl` images.)
4. **The title from the file name**, ignoring case, spaces and punctuation,
   with TOSEC/GoodTools tags removed: `StarFighter_3000_(1994)(FEDNET)[cr].adf`
   matches *Star Fighter 3000*. `aliases` add other names.

If nothing matches, the standard layout is used and the player is told the
game isn't in the database yet.

Redump only covers optical discs, so it has no Archimedes floppies; TOSEC
is the main naming scheme for them, but entries don't depend on any one.

## An entry

```json
{
  "id": "star-fighter-3000",
  "title": "Star Fighter 3000",
  "aliases": ["StarFighter 3000"],
  "year": 1994,
  "publisher": "FEDNET",
  "input": { "keyboard": true, "mouse": true, "joystick": [] },
  "controls": [
    { "action": "Dive", "key": "'", "mouse": "Move up" },
    { "action": "Thrust", "key": "Space", "mouse": "Select" }
  ],
  "pad": {
    "mode": "keys",
    "dpup": "'", "dpdown": "/", "a": "Space", "b": "Return",
    "mouse_stick": "right", "righttrigger": "Mouse Select"
  },
  "boot": { "run": "!SF3000" },
  "match": {
    "disc_apps": ["!SF3000"],
    "dumps": [ { "name": "...", "format": "adf", "size": 819200,
                 "crc32": "1234abcd", "sha1": "...", "source": "TOSEC" } ]
  },
  "notes": "Shown to the player.",
  "sources": [ { "what": "Official manual", "url": "https://..." } ],
  "status": "from-manual"
}
```

| Field | Meaning |
|---|---|
| `id` | Lower-case words joined by hyphens; also the file name. |
| `title`, `aliases` | Names used for matching and display. |
| `input` | What the original game supports. `joystick` lists interfaces: `a3010`, `rtfm`, `serial_port`, `gamespad`, `acorn` (the RISC OS Joystick module). |
| `controls` | The game's own controls, for people: `action`, and `key` and/or `mouse` (and `joystick`). |
| `pad` | The suggested controller layout (below). |
| `boot.run` | What auto-start runs from the floppy's root directory (optional; otherwise the disc's `!Boot` or first application is used). |
| `match.disc_apps` | Names that must be in the disc's root directory. |
| `match.dumps` | Known disc images. Hashes are of the image itself, lower-case hex. |
| `notes` | Tips shown to the player. |
| `sources` | Where the information came from. At least one is required. |
| `status` | `tested` (played with this layout), `from-manual`, `from-reference` (a review, wiki or the game's code), or `unverified`. |

### The `pad` layout

Buttons use the names from SDL_GameControllerDB, which most emulators
understand: `a` `b` `x` `y` (the bottom, right, left and top face buttons),
`start`, `leftshoulder`, `rightshoulder`, `lefttrigger`, `righttrigger`,
`leftstick`, `rightstick` (stick clicks), `dpup` `dpdown` `dpleft` `dpright`.
The other stick works like the d-pad. `back` (Select) and `guide` are left
for the emulator: on-screen keyboard, menu and quit.

| Setting | Values |
|---|---|
| `mode` | `keys` (the pad presses keys), or an emulated joystick interface: `rtfm`, `serial_port`, `a3010` (A3010 machine), `gamespad` |
| `mouse_stick` | `right` (default), `left` or `none`: the stick that moves the mouse |
| `mouse_speed` | 1-10 |
| a button | a key name, a mouse button, a joystick action, or `none` |

**Key names** are as printed on the Archimedes keyboard: `A`-`Z`, `0`-`9`,
`'` `/` `;` `,` `.` `-` `=` `[` `]` `\` `` ` `` `#`, `Space`, `Return`,
`Escape`, `Tab`, `Backspace`, `Delete`, `Insert`, `Home`, `Copy`, `PageUp`,
`PageDown`, `Up`, `Down`, `Left`, `Right`, `Shift`, `Ctrl`, `Alt`,
`Right Shift`, `Right Ctrl`, `Right Alt`, `CapsLock`, `Break`, `Print`,
`F1`-`F12`. (RISC OS's low-level key numbers for these are listed at
https://riscosopen.org/wiki/documentation/show/Low-Level%20Internal%20Key%20Numbers.)

**Mouse buttons:** `Mouse Select` (left), `Mouse Menu` (middle),
`Mouse Adjust` (right).

**Joystick actions** (in a joystick `mode`): `Joy Up`, `Joy Down`,
`Joy Left`, `Joy Right`, `Joy Fire 1` ... `Joy Fire 8` (GamesPad has 8
buttons; most interfaces 1 or 2). Archimedes joysticks were digital.

## Adding or fixing a game

1. In Archimedes' Box, set the layout in **Controls...** and play-test it.
2. Click **Export for sharing...**: this writes an entry with your disc's
   hashes, its programs and your layout to `user\gamedb-export\`.
3. Fill in `controls`, `notes` and `sources` (the manual, the disc's readme,
   or "tested"), and correct the `title` if needed.
4. Put it in `gamedb/games/`, run `python3 tools/build_gamedb.py`, and open a
   pull request, or attach it to an issue.

Please only add information you have checked, and say where it came from:
the Archimedes version of a game often differs from the BBC Micro, Amiga or
PC versions (E-Type uses the mouse on the Archimedes but keys on the BBC).

## Licence

The database (everything in `gamedb/`) is dedicated to the public domain
under CC0 1.0, so other projects can use it freely. Credit is welcome but
not required.
