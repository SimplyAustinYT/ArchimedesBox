# Privacy

Archimedes' Box doesn't collect anything about you. It has no accounts, no
analytics, no tracking and no install number.

It only goes online for two things, both optional:

**Game database updates** (on by default; `update_gamedb = 0` in
`user\settings.cfg` turns them off). At most once a day it downloads the
public database file from GitHub. Nothing is added to the request: no
version, no ID, no details of your PC or games. GitHub's servers see the
download as they would from any browser.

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

Everything else (settings, saves, layouts, logs) stays in the program's
own folder.
