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
/*works: "plays", "starts", "problems", or "" when not tested here*/
const char *abox_gamedb_works(int index);
const char *abox_gamedb_boot_run(int index); /*"" if none*/
/*The program that identifies the game on its disc ("!Cycloids"), when the
  entry lists exactly one; "" otherwise*/
const char *abox_gamedb_disc_app(int index);
/*The entry's second-player buttons ("pad2"), keys only: 0 if it has them*/
int abox_gamedb_player2(int index, abox_player2_t *p2);
/*The entry's boot.commands joined with newlines into out ("" if none or
  too long)*/
int abox_gamedb_click_icon(int i);
/*"boot": {"load_modules": [...]}, comma separated into out ("" if none or
  a name isn't a plain module name)*/
void abox_gamedb_load_modules(int i, char *out, size_t size);
int abox_gamedb_jfd_startup(int i);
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
/*The checksum of the disc being started, for start-ups meant for some copies only*/
void abox_gamedb_set_boot_disc(const char *sha1);
const char *abox_match_label(abox_match_t how);
/*Which game a file is from its name alone (title and aliases; a demo file
  goes with a demo entry; when several games share the name, the publisher
  in a TOSEC-style name picks one). Returns the index, or -1 with
  *ambiguous set when several games fit and only the disc can tell.*/
int abox_gamedb_identify_name(const char *file_name, int *ambiguous);
/*1 if a known disc image of this entry is marked as a demo*/
int abox_gamedb_dump_is_demo(int index, const char *sha1);

/*What kind of disc an entry is: "game", "game-demo", "demo", "application",
  "utility", "educational", "magazine", "collection", "operating-system",
  "data", "blank" or "unknown" ("game" when the entry doesn't say)*/
const char *abox_gamedb_category(int index);
int abox_gamedb_year(int index);
/*The original's copy check: "manual", "code-wheel", "colour-codes" or ""*/
const char *abox_gamedb_protection(int index);
const char *abox_gamedb_cpu(int index); /*"risc-pc", "strongarm" or ""*/
const char *abox_gamedb_riscos_max(int index); /*"3.71": newest RISC OS it runs on, "" if any*/
int abox_gamedb_fonts(int index, char out[][40], int max); /*requires.fonts*/
/*requires.system_modules: modules the game loads from the RISC OS System
  resources (!System), such as "ABCLib" or "Toolbox.Toolbox", that RISC OS
  3.11's ROM doesn't have. Returns how many were copied to out.*/
int abox_gamedb_system_modules(int index, char out[][40], int max);
/*requires.programs: ids of other programs in the database the game needs
  running beside it (Minerva's card and casino games need its Banker)*/
int abox_gamedb_required_programs(int index, char out[][64], int max);
int abox_gamedb_screen_mode(int index); /*requires.screen_mode, -1 if none*/
const char *abox_gamedb_monitor(int index); /*requires.monitor ("vga"), "" if none*/
/*boot.keys: keys typed for the player once the game has started, for
  loaders and prompts that wait for one before the game itself ({"after":
  seconds, "type": text, with "\r" for Return}). Returns the delay in ms
  (0 if none) and the text in out.*/
int abox_gamedb_boot_keys(int index, char *out, size_t size);
/*What a copy check asks for, in words ("a word from the manual"), or NULL*/
const char *abox_protection_words(const char *protection);              /*0 if not known*/
const char *abox_gamedb_publisher(int index); /*"" if not known*/
/*1 if the entry has this tag ("compilation", "cd-rom", "public-domain"...)*/
int abox_gamedb_has_tag(int index, const char *tag);

/*A known disc image: which published lists hold it and how they describe it*/
enum
{
	ABOX_LIST_TOSEC = 1, ABOX_LIST_NOINTRO = 2, ABOX_LIST_MAME = 4, ABOX_LIST_REDUMP = 8
};
enum
{
	ABOX_DUMP_GOOD = 1 << 0, ABOX_DUMP_VERIFIED = 1 << 1, ABOX_DUMP_BAD = 1 << 2, ABOX_DUMP_ALTERNATE = 1 << 3,
	ABOX_DUMP_CRACKED = 1 << 4, ABOX_DUMP_HACKED = 1 << 5, ABOX_DUMP_TRAINED = 1 << 6, ABOX_DUMP_FIXED = 1 << 7,
	ABOX_DUMP_MODIFIED = 1 << 8, ABOX_DUMP_PIRATED = 1 << 9, ABOX_DUMP_OVERDUMP = 1 << 10, ABOX_DUMP_UNDERDUMP = 1 << 11,
	ABOX_DUMP_VIRUS = 1 << 12, ABOX_DUMP_DEMO = 1 << 13, ABOX_DUMP_PREVIEW = 1 << 14, ABOX_DUMP_BETA = 1 << 15,
	ABOX_DUMP_PROTOTYPE = 1 << 16, ABOX_DUMP_PUBLIC_DOMAIN = 1 << 17, ABOX_DUMP_FREEWARE = 1 << 18,
	ABOX_DUMP_UNLICENSED = 1 << 19, ABOX_DUMP_UNLISTED = 1 << 20, ABOX_DUMP_MAINTAINER = 1 << 21,
	ABOX_DUMP_EXTRA = 1 << 22 /*not the game itself: its source code, an editor or a tool filed with it*/
};
typedef struct abox_dump_info_t
{
	int lists;       /*ABOX_LIST_* bits*/
	int flags;       /*ABOX_DUMP_* bits*/
	int disc;        /*disc number in its set, 0 if not given*/
	char name[160];  /*the dump's own name in the database*/
} abox_dump_info_t;
/*Looks up a disc image (by SHA-1) among an entry's known dumps, or among
  every entry's when index is -1. Returns the entry index (0 or more) and
  fills info, or -1 if the image isn't known.*/
int abox_gamedb_dump_info(int index, const char *sha1, abox_dump_info_t *info);
/*The other discs of a set, found by the database rather than by name:
  disc images in the same folder as game_path (sized like one of the
  entry's other discs, then checked by checksum). Fills paths in disc
  order with current set to game_path's place, and returns how many
  (1 when nothing more is found or the entry has one disc).*/
int abox_gamedb_disc_set(const char *game_path, char paths[][ABOX_PATH_MAX], int max, int *current);
/*How many discs the set a dump belongs to has: the highest disc number
  among the entry's dumps (0 if the dump isn't numbered as a disc)*/
int abox_gamedb_set_size(int index, const char *sha1);
/*The game an add-on disc (extra tracks, missions...) is for: its id, or ""*/
const char *abox_gamedb_addon_of(int index);
/*Add-on discs for the game at game_path (database entry index) that are
  near it: in its folder, or in a folder beside it whose name starts like
  the game's ("Stunt Racer 2000 - Extra Tracks" beside "Stunt Racer 2000").
  Found by checksum. Fills paths (one per add-on) and returns how many.*/
int abox_gamedb_addon_discs(int index, const char *game_path, char paths[][ABOX_PATH_MAX], int max);
/*The name a published list ("TOSEC", "No-Intro", "MAME", "Redump") gives
  this disc image; "" if it isn't in that list*/
const char *abox_gamedb_dump_listed_as(int index, const char *sha1, const char *list);
/*How good a copy is to play, best first: 0 a good dump in a published list,
  then alternates and fixes, then changed copies, copies in no list, demos,
  and bad dumps last. unknown is a copy the database has no checksum for.*/
int abox_dump_rank(const abox_dump_info_t *info, int unknown);
/*The one-word verdict on a copy for the library: "Good", "Verified",
  "Alternate", "Cracked", "Changed", "Unlisted", "Demo", "Bad dump" or
  "Unknown"*/
const char *abox_dump_verdict(const abox_dump_info_t *info, int unknown);
/*"TOSEC, No-Intro, MAME": the lists holding it ("" for none)*/
void abox_dump_lists_text(int lists, char *out, size_t size);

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
