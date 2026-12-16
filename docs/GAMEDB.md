# The game database

Archimedes' Box recognises games and sets up their controls and start-up from
the **Archimedes game database**, which lives in its own public repository:
https://github.com/SimplyAustinYT/archimedes-gamedb (format, contributing,
review process, signing key).

**Controls settings only, provided as is without warranty; use at your own risk.**

## How the database gets to you

- Every build includes the latest signed release (`gamedb/archimedes-games.json`).
- Once a day at most, Archimedes' Box downloads the latest release in the
  background. It's an ordinary download of a public file: nothing about you,
  your PC or your games is sent.
- A download is only used if its Ed25519 signature matches the key built into
  the program **and** it's newer than the copy you have. Changes only get
  published after review, so nobody can push a change straight to players.
- The previous copy is kept (`user\gamedb-cache\previous.json`), and the copy
  shipped with the program is always there as a fallback.
- Your own layouts always win over the database's.
- To turn updates off: `update_gamedb = 0` in `user\settings.cfg`.

## How games are recognised (all on your PC)

1. Your own choice in **Controls...** (stored in `user\gamedb-choices.cfg`).
2. The disc image's checksum (for a zip, the image inside it; for an
   application archive, the archive file itself).
3. The programs on the disc, or in the archive (names like `!Chess3D`).
4. The file name, with tags like `(1992)` and `[cr]` and a version on the
   end (`v1.33`) ignored. A demo goes with the game's demo entry if there is
   one. When several games share the name, the publisher in a TOSEC-style
   name (`(1990)(Alpha Soft)`) picks one; if it can't, the disc itself
   decides (checksum, then the programs on it) and the name is not used.

The checksums come from MAME's, No-Intro's, TOSEC's (2025 release) and
Redump's lists of Archimedes disc images and CD-ROMs, and from the
Archimedes Archive on arcarc.nl, which publishes no checksums: they were
worked out from every file in its games, applications, educational, fonts,
clip art, sillies, demos, themes and Acorn sources sections (about 4,920
files, the CD images over 100 MB included: for a zipped CD, both the zip and
the image inside it). That's about 6,430 images and archives.
The database covers everything in those lists, not only games (3,782
entries: games, playable demos, demos, applications, utilities, educational
titles, magazine cover discs, collections, system discs and data discs), and
says which each one is. Every checksum also records which published lists
hold it, the name each gives it, and what is known about the dump (good,
bad, alternate, cracked, hacked and so on), so a copy can be labelled from
its contents alone. Names follow LaunchBox where it lists the title, then
No-Intro, TOSEC and MAME.

None of this is ever sent anywhere.

## Your own entries

Put entries (same format as the database's `games/` folder) in
`user\gamedb\`. They add to, or replace, the downloaded ones.

## Finding a game's keys

When no manual or readme says which keys a game uses, start Archimedes' Box
with the environment variable `ABOX_LOG_KEYS=1` set and play for a while.
Every few seconds it writes the keys the game is checking (through
`OS_Byte 129`, the usual way) to `user\logs\keys-read.txt`, for example
`Keys read: K(-71)=228 L(-87)=228 Space(-99)=1503`. Do it on the title,
in play and while paused: each lists only what the game reads there. Games
that read the keyboard hardware themselves don't show up. Starch's pick-up
and pause keys and Talisman's fourth key were found this way.

## Sharing a layout

See [PRIVACY.md](PRIVACY.md). In **Controls...** for a game, choose
**Share this layout...**. The window shows exactly what will be sent:

```json
{
  "format": "archimedes-layout",
  "version": 1,
  "title": "Star Fighter 3000",
  "game_id": "star-fighter-3000",
  "pad": { "mode": "keys", "dpup": "'", "dpdown": "/", "a": "Space" }
}
```

That's all: the game's name, its database id if it has one, and the buttons.
You must tick that you understand it's controls settings only, shared
publicly and used at everyone's own risk. Then **Share** sends it for review
(or, until the sharing service is running, opens the GitHub form with it
filled in). **Save to a file...** keeps a copy in `user\shared-layouts\`.

"Share automatically whenever I save a game's layout" is off unless you
turn it on in that window, and sends the same thing.
