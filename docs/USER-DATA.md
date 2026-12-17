# User data, saves and backups

Everything that belongs to *you* (game saves, settings, your library) lives
in **one folder**, `user\`, next to `ArchimedesBox.exe`. Back up that folder
and you have everything. The program, ROMs and your games stay separate.

## What's in `user\`

| Path | What it holds |
|---|---|
| `user\saves\<Game>-<code>\` | Your copy of each game you've played. Games save onto their disc, so **your saved games are here.** `source.txt` records which original file it came from. |
| `user\cmos\` | The emulated machines' battery-backed settings (one file per machine profile). `*-autoboot.*` files are rebuilt from these at each launch with "boot from HostFS" switched on. |
| `user\hostfs\` | The emulated machine's HostFS drive. Holds the generated `!Boot` that starts games, and anything a game or you save there. `Games\` holds games installed to the hard disc: multi-disc games copied there, and application archives unpacked there (with their high scores and settings, so back it up). |
| `user\configs\` | Settings generated for the last game launch. Rebuilt every launch; nothing to back up. |
| `user\library.cfg` | The game folders shown in the library. |
| `user\logs\` | `archimedesbox.log`, a short record of what the program did (always kept; send it with a problem report), plus the emulator's debug log and crash dump when there are any. Safe to delete. |
| `user\settings.cfg` | Library choices: machine, fullscreen, screen shape, monitor, smoothing, auto-start, fast loading, database updates, sharing. |
| `user\controls\` | Controller layouts: `default.cfg` for every game, and `<game>-<CRC>.cfg` for games with their own. Back these up. |
| `user\gamedb-choices.cfg` | Which game each disc is, where you chose it in Controls. |
| `user\gamedb\` | Your own game database entries (optional). |
| `user\gamedb-cache\` | Downloaded, signature-checked game database updates (and the previous copy). |
| `user\shared-layouts\` | Layouts you saved from the Share window (game name and controls only). |
| `user\library-cache.txt` | What's in each zip and archive: a disc image, a game's application folder, or neither (so rescans are quick). Safe to delete; it's rebuilt on the next scan. No need to back it up. |
| `user\library-ids.txt` | Which game each file is, for files whose name alone didn't say (read from the disc once, kept with the file's size and date). Safe to delete; rebuilt on the next scan. No need to back it up. |

## Why games run from a copy

Archimedes games save by writing to their floppy disc. Running them straight
from your collection would change your original files, which can break
front-end matching, checksums and sharing. So, on first launch, Archimedes'
Box copies the game into `user\saves\<Game>-<code>\` and always runs that
copy:

- Your original game files are never modified.
- Saves are kept in `user\saves\`, separate from the collection.
- The `<code>` is a checksum of the original file, so two different versions
  of the same game don't share saves.
- **To reset a game** (start fresh with no saves), delete its folder in
  `user\saves\`.
- A zipped game is unzipped into its save folder on first launch, and that
  unzipped copy is used from then on.

## Backing up today

Copy the whole `user\` folder somewhere safe, for example to a USB drive and
to a cloud-synced folder (OneDrive, Google Drive, Dropbox). To restore, put
it back next to `ArchimedesBox.exe`.

## Planned: built-in "3 places" backups

The data layout above was chosen so backups can be added without
restructuring anything. The plan (see Milestone 7 in the [roadmap](ROADMAP.md)):

1. **Local snapshot:** a dated, zipped copy of `user\` kept next to the
   program, made automatically when you quit (keeping the last few).
2. **Cloud (optional):** upload snapshots to a cloud account using
   [rclone](https://rclone.org/), a free, open-source tool (MIT licence) that
   supports Google Drive, OneDrive, Dropbox, iCloud Drive and dozens more.
   You sign in through rclone's own login. Archimedes' Box never stores your
   cloud password.
3. **Your own location (optional):** copy snapshots to any folder you choose:
   a second drive, a NAS or a USB stick.

None of these will be required. Restoring will be a menu option that lists
the snapshots from each place.

## Planned: player profiles

So several people can share one installation, `user\` will become one
profile among several (`users\<name>\`), each with its own saves and
settings, and each backed up the same way. Until then everything is in
`user\`.

## Portable

Archimedes' Box is fully portable: everything it writes goes in `user\`
(and `roms\` when it installs a ROM) next to the program. Nothing goes in
AppData, the registry, Documents, or the folder a front end starts it from.
Copy the whole folder to another PC, a USB stick or a NAS and it carries on
with your saves, settings and controls. Keep it somewhere you can write to
(not `C:\Program Files`).

The only things outside the folder are Windows' own, not ours: the
graphics driver's shader cache, and the file dialog remembering the last
folder you browsed to.

## The log

`user/logs/archimedesbox.log` keeps a short record of what Archimedes' Box
did: each start, the game and how it was recognised, the machine, card and
layout used, every message it showed you, and any error or wxWidgets check
that tripped. It never holds the emulator's own trace, so it stays small
(past 512KB the old one becomes `archimedesbox.old.log`). If something goes
wrong, that file is the one to send with your report. It stays on your PC:
nothing is ever sent anywhere.
