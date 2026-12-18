/*Archimedes' Box - signed game database updates

  The database is downloaded from the public archimedes-gamedb releases as a
  plain file request (nothing identifying is sent). A download is only used
  if its Ed25519 signature matches a key built into the program and its
  release number is newer than what we already have. The previous copy is
  kept, and the database shipped with the program is always the fallback.*/
#ifndef ABOX_UPDATE_H
#define ABOX_UPDATE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ABOX_GAMEDB_URL "https://github.com/SimplyAustinYT/archimedes-gamedb/releases/latest/download/archimedes-games.json"
#define ABOX_GAMEDB_MAX_SIZE (4 * 1024 * 1024)

/*0 if sig is a valid signature of data by a trusted key*/
int abox_gamedb_verify(const uint8_t *data, size_t size, const uint8_t *sig, size_t sig_size);
/*The "release" number of a database file in memory (0 if none or not a database)*/
long abox_gamedb_release_of(const uint8_t *data, size_t size);
/*Picks the database file to load: a verified downloaded copy newer than the
  shipped one, else the shipped one. Writes its path and returns its release.*/
long abox_gamedb_pick(const char *program_dir, char *path, size_t size);
/*Checks for a newer database (each launch, not again within five minutes
  unless force; only the 64-byte signature unless it has changed). Returns 1 if
  a newer verified copy was saved (used from the next load), 0 if nothing new,
  -1 on failure. Safe to call from a background thread.*/
int abox_gamedb_update(const char *program_dir, int force);
/*Same, but with the download done by the given function (for tests)*/
typedef int (*abox_fetch_fn)(const char *url, uint8_t **data, size_t *size, size_t max);
int abox_gamedb_update_with(const char *program_dir, int force, abox_fetch_fn fetch);

/*Program updates: each build carries build.txt ("<build number> <commit>",
  written by the build) and the latest release has the same file. Returns
  the newer build's number if the latest release is newer than this one and
  the player hasn't already been told about it, else 0 (also for a build
  made at home, which has no build.txt). Only that small file is fetched;
  nothing is downloaded or changed. Safe from a background thread.*/
/*Stable releases (version tags) are GitHub's "latest" release; nightly builds
  are a pre-release tagged "nightly". A build checks for newer builds of its
  own kind: its build.txt says "nightly" on the nightly builds.*/
#define ABOX_PROGRAM_BUILD_URL "https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest/download/build.txt"
#define ABOX_PROGRAM_PAGE_URL "https://github.com/SimplyAustinYT/ArchimedesBox/releases/latest"
#define ABOX_NIGHTLY_BUILD_URL "https://github.com/SimplyAustinYT/ArchimedesBox/releases/download/nightly/build.txt"
#define ABOX_NIGHTLY_PAGE_URL "https://github.com/SimplyAustinYT/ArchimedesBox/releases/tag/nightly"
long abox_program_update_check(const char *program_dir);
/*Set by the start-up check when there is a newer build to tell the player about*/
extern volatile long abox_program_update_found;
long abox_program_update_check_with(const char *program_dir, abox_fetch_fn fetch);
/*Don't mention this build again*/
void abox_program_update_seen(long build);
/*This program's build number (0 if built at home)*/
long abox_program_build(const char *program_dir);
int abox_program_nightly(const char *program_dir); /*1 if this is a nightly build (its build.txt says so)*/
const char *abox_program_page_url(const char *program_dir); /*where to download a newer build of this kind*/

#ifdef __cplusplus
}
#endif

#endif
