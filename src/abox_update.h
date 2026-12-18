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

#ifdef __cplusplus
}
#endif

#endif
