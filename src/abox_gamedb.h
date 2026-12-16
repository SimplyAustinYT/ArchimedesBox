/*Archimedes' Box - game database (see abox_gamedb.c, docs/GAMEDB.md).
  Licensed under GPL v2.0, see COPYING.*/
#ifndef ABOX_GAMEDB_H
#define ABOX_GAMEDB_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>
#include "abox.h"

#define ABOX_DISC_MAX_NAMES 77

/*What we can tell about a game, independent of what its file is called.*/
typedef struct abox_disc_info_t
{
	uint32_t size;
	char crc32[9];       /*lower-case hex, of the disc image itself (unzipped)*/
	char sha1[41];
	char names[ABOX_DISC_MAX_NAMES][11]; /*root directory (ADF/ADL only)*/
	int name_count;      /*-1 if the disc's directory couldn't be read*/
	char title_key[128]; /*file name with tags removed, for title matching*/
	char file_name[256]; /*the image's own file name*/
} abox_disc_info_t;

typedef enum abox_match_t
{
	ABOX_MATCH_NONE = 0,
	ABOX_MATCH_CHOSEN,   /*the player said which game it is*/
	ABOX_MATCH_HASH,     /*exact disc image (SHA-1, or CRC32 + size)*/
	ABOX_MATCH_DISC,     /*the programs on the disc*/
	ABOX_MATCH_TITLE     /*the file name*/
} abox_match_t;

/*SHA-1 of a buffer, as 40 lower-case hex digits.*/
void abox_sha1_hex(const uint8_t *data, size_t size, char out[41]);
/*"Zarch (1987)(Superior)[cr]_Disc_1.adf" -> "zarch"*/
void abox_title_key(const char *name, char *out, size_t size);
/*The name a game's own controller layout is saved under: "db-<id>" for a
  game in the database, else "t-<title key>", so every copy of a game (and
  every disc of a set) shares one layout.*/
void abox_layout_key(int entry, const char *game_path, char *out, size_t size);

/*Fingerprints a game file: a disc image, or a zip holding one (unzipped
  into user/tmp for the purpose). Returns 0 on success.*/
int abox_disc_fingerprint(const char *game_path, abox_disc_info_t *info);
int abox_disc_fingerprint_data(const uint8_t *data, size_t size, const char *file_name, abox_disc_info_t *info);

/*Loads <program>/gamedb/archimedes-games.json plus any single-game files
  in the user/gamedb folder (the player's own entries). Returns the number
  of games.*/
int abox_gamedb_load_all(const char *program_dir);
int abox_gamedb_load_file(const char *path); /*adds one combined or single-game file*/
void abox_gamedb_free(void);
int abox_gamedb_count(void);
const char *abox_gamedb_id(int index);
const char *abox_gamedb_title(int index);
const char *abox_gamedb_notes(int index);   /*"" if none*/
const char *abox_gamedb_status(int index);
const char *abox_gamedb_boot_run(int index); /*"" if none*/
/*The entry's second-player buttons ("pad2"), keys only: 0 if it has them*/
int abox_gamedb_player2(int index, abox_player2_t *p2);
/*The entry's boot.commands joined with newlines into out ("" if none or
  too long)*/
int abox_gamedb_click_icon(int i);
int abox_gamedb_rma_kb(int i);
int abox_gamedb_sprite_kb(int i);
const char *abox_gamedb_card(int i);
void abox_gamedb_boot_commands(int index, char *out, size_t size);
int abox_gamedb_install(int index);  /*1 if the game is meant to be installed to a hard disc*/
const char *abox_gamedb_machine(int index);   /*suggested machine id ("a3010", "a5000"...) or ""*/
const char *abox_gamedb_fast_load(int index); /*suggested: "always", "startup", "off" or ""*/
int abox_gamedb_find(const char *id);       /*index or -1*/

/*Which game this is: the player's choice first, then the disc image's
  hash, then the programs on the disc, then the title. Returns the index or
  -1. how may be NULL.*/
int abox_gamedb_identify(const abox_disc_info_t *info, abox_match_t *how);
const char *abox_match_label(abox_match_t how);
/*Which game a file is from its name alone (title and aliases; a demo file
  goes with a demo entry; when several games share the name, the publisher
  in a TOSEC-style name picks one). Returns the index, or -1 with
  *ambiguous set when several games fit and only the disc can tell.*/
int abox_gamedb_identify_name(const char *file_name, int *ambiguous);
/*1 if a known disc image of this entry is marked as a demo*/
int abox_gamedb_dump_is_demo(int index, const char *sha1);

/*The database's controller layout for a game (on top of the defaults for
  its mode). Returns 0, or -1 if the entry has none.*/
int abox_gamedb_controls(int index, abox_controls_t *c);
/*Each key's (or mouse button's) job in the game, for the button guide*/
int abox_gamedb_jobs(int index, char keys[][24], char names[][48], int max);

/*The player's own answer to "which game is this?", by SHA-1, in
  user/gamedb-choices.cfg. id "" forgets it; "none" means "not in the
  database" (so title matching doesn't guess).*/
int abox_gamedb_choice_get(const char *sha1, char *id, size_t size);
int abox_gamedb_choice_set(const char *sha1, const char *id);

/*Sharing a layout. The payload contains ONLY the game's name (cleaned to
  letters, digits and simple punctuation), its database id when it has one,
  and the controller layout. Nothing about the player, their PC or their copy
  of the game is ever included.*/
void abox_layout_title(const char *in, char *out, size_t size);
char *abox_layout_payload(const char *title, const char *game_id, const abox_controls_t *c, int pretty);
void abox_layout_free(char *payload);
int abox_layout_save(const char *payload, const char *out_path);

#ifdef __cplusplus
}
#endif

#endif
