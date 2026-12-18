# Privacy

Archimedes' Box doesn't collect anything about you. It has no accounts, no
analytics, no tracking and no install number.

It only goes online for four things, all optional:

**Game database updates** (on by default; `update_gamedb = 0` in
`user\settings.cfg` turns them off). Each time the program starts (not
again within five minutes) it fetches the database's 64-byte signature from
GitHub, and only when that has changed downloads the public database file.
A new database is used from the next start. Nothing is added to the request: no
version, no ID, no details of your PC or games. GitHub's servers see the
download as they would from any browser.

**Is there a newer build?** (on by default; `check_updates = 0` turns it
off). When the program starts on its own (not from a front end) it fetches
`build.txt`, a few bytes with the latest build's number, from the GitHub
release, and if that's newer than yours the library says so once. Nothing is
added to the request, nothing is downloaded or installed, and the program
never updates itself.

**Sharing a controller layout** (only when you choose to). What's sent is
only the game's name, its database id (if it has one) and which controller
buttons press which keys, shown to you in full before anything is sent.
Never: your name, location, PC details, file names, folder paths, disc
checksums, which copy of a game you have, or the program version. Both the
sharing service and the database's review reject anything with extra
fields. Shared layouts are published openly (public domain, CC0), as
controls settings only, provided as is and used at everyone's own risk.

The sharing service keeps nothing about senders. To stop abuse it keeps a
scrambled one-way count for an hour, which can't be turned back into your
address, and then deletes it. If you share through the GitHub form instead,
the post shows your GitHub name, as everything on GitHub does.

**How-it-ran reports** (off unless you tick "Ask how a game ran after
playing it" in Options). After three minutes of a game the database hasn't
seen played, it asks once how the game ran. If you answer, it sends the
game's name and database id, your answer (played well / had problems /
didn't start) and which emulated machine it ran on: nothing else, no file
names, checksums, PC details or free text. It goes through the sharing
service if one is set up, otherwise it opens the GitHub form for you to send.

Everything else (settings, saves, layouts, logs) stays in the program's
own folder.
