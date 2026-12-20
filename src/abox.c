/*Archimedes' Box - game-first front end for the Arculator emulator core
  Licensed under GPL v2.0, see COPYING.*/

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <io.h>
#define abox_getcwd _getcwd
#define abox_mkdir_one(p) _mkdir(p)
#else
#define abox_mkdir_one(p) mkdir(p, 0755)
#include <unistd.h>
#define abox_getcwd getcwd
#endif
#include "abox.h"
#include "abox_archive.h"

abox_launch_mode_t abox_launch_mode = ABOX_LAUNCH_NONE;
int abox_start_fullscreen = 0;
const abox_profile_t *abox_active_profile = NULL;
int abox_autoboot = 1;
int abox_autoboot_active = 0;
int abox_boot_ff_ms = ABOX_DEFAULT_BOOT_FF_MS;
volatile int abox_turbo_ms = 0;
/*JASPP .jfd discs (copy-protected originals): on as standard. Arculator's
  JFD loader is incomplete, but it is only used for .jfd files, so other
  discs are unaffected; --no-jfd turns it off.*/
int abox_experimental_jfd = 1;

/* ------------------------------------------------------- expansion cards */

/*Arculator's expansion cards (podules). id is the card's own name, which
  the machine settings use (podule_0 = aka32); dir the folder in podules/
  whose DLL provides it (one DLL can provide several cards: aka31's has the
  AKA31 and AKA32). Some need the card's own ROM copied into that folder,
  under the name the card loads it by.*/
static const struct { const char *id, *label, *rom, *dir; } cards[] =
{
	{"pccard",        "Aleph One PC card (runs PC software)",        "",                           "pccard"},
	{"aka10",         "Acorn I/O podule (analogue joystick, MIDI)",   "",                           "aka10"},
	{"morley_uap",    "Morley User and Analogue Port",               "",                           "morley_uap"},
	{"aka12",         "Acorn User Port / MIDI (AKA12)",               "",                           "aka12"},
	{"aka16",         "Acorn MIDI podule (AKA16)",                    "",                           "aka16"},
	{"midimax",       "Wild Vision MIDI Max",                         "midimax.rom",                "midimax"},
	{"lark",          "Computer Concepts Lark (sound sampler)",       "lark.rom",                   "lark"},
	{"ultimatecdrom", "HCCS Ultimate CD-ROM",                         "ultimatecdrom.rom",          "ultimatecdrom"},
	{"aka32",         "Acorn SCSI podule (AKA32)",                    "aka32.rom",                  "aka31"},
	{"aka31",         "Acorn SCSI podule (AKA31)",                    "scsirom",                    "aka31"},
	{"oak_scsi",      "Oak 16 bit SCSI",                              "OAK 91 SCSI 1V16 - 128.BIN", "oak_scsi"},
	{"aeh50",         "Acorn Ethernet II (AEH50)",                    "",                           "aeh50"},
	{"aeh54",         "Acorn Ethernet III (AEH54)",                   "",                           "aeh54"},
	{"aka05",         "Acorn ROM podule (AKA05)",                     "",                           "aka05"},
	{"e200",          "Design IT E200 Access+",                       "",                           "designit_e200"},
};
#define CARD_COUNT ((int)(sizeof(cards) / sizeof(cards[0])))

char abox_card[32]; /*the card fitted for this launch, "" = none*/

int abox_card_count(void) { return CARD_COUNT; }
const char *abox_card_id(int i) { return (i >= 0 && i < CARD_COUNT) ? cards[i].id : ""; }
const char *abox_card_label(int i) { return (i >= 0 && i < CARD_COUNT) ? cards[i].label : ""; }
const char *abox_card_dir(int i) { return (i >= 0 && i < CARD_COUNT) ? cards[i].dir : ""; }
int abox_card_find(const char *id)
{
	int i;
	if (id && !strcmp(id, "designit_e200"))
		id = "e200"; /*the folder's name, used for it before*/
	for (i = 0; id && i < CARD_COUNT; i++)
		if (!strcmp(cards[i].id, id))
			return i;
	return -1;
}
/*1 if the card's DLL (and ROM, when it needs one) is in the program folder*/
/*Is a card ROM usable for reading CDs? A ROM is read 2K page by page
  through the card's paging register. A dump made with an address line
  stuck repeats every other page (0,0,2,2...) and loses the rest, so such
  a file is half missing even though it looks like a ROM. Blank (erased)
  pages are left out of that test, as they repeat in good ROMs too.*/
int abox_card_rom_check(const char *path)
{
	FILE *f = fopen(path, "rb");
	static unsigned char b[0x40000];
	size_t n, p, pairs = 0, same = 0, i;
	int has_cdfs = 0;

	if (!f)
		return ABOX_CARD_ROM_MISSING;
	n = fread(b, 1, sizeof(b), f);
	fclose(f);
	if (n < 0x1000)
		return ABOX_CARD_ROM_NOT_CD;
	for (p = 0x800; p + 0x800 <= n; p += 0x1000)
	{
		int blank = 1;
		for (i = 1; i < 0x800 && blank; i++)
			if (b[p + i] != b[p])
				blank = 0;
		if (blank)
			continue;
		pairs++;
		if (!memcmp(b + p, b + p - 0x800, 0x800))
			same++;
	}
	if (pairs >= 4 && same * 4 >= pairs * 3)
		return ABOX_CARD_ROM_BAD_DUMP;
	for (i = 0; i + 5 <= n && !has_cdfs; i++)
		if (!memcmp(b + i, "CDFS", 4) && b[i + 4] == 0)
			has_cdfs = 1;
	return has_cdfs ? ABOX_CARD_ROM_OK : ABOX_CARD_ROM_NOT_CD;
}

/*For a CD-ROM card: the ROM file to use, written to rom (a name in the
  card's folder). The card's standard name first; if that's missing or
  unusable, any other ROM file in the folder that is a good CDFS ROM for
  the same card (its first page, the card's ID and loader, must match the
  standard ROM's when that exists; for the AKA32 the card's description
  "CDFS & SCSI Expansion Card" must be in it). Returns the check result
  of the standard name if nothing usable is found.*/
int abox_card_cd_rom(const char *program_dir, int i, char *rom, size_t rom_size)
{
	char dir[ABOX_PATH_MAX], path[ABOX_PATH_MAX + 300];
	int r;
	DIR *d;
	struct dirent *e;

	if (rom_size)
		rom[0] = 0;
	if (i < 0 || i >= CARD_COUNT || !cards[i].rom[0])
		return ABOX_CARD_ROM_MISSING;
	snprintf(dir, sizeof(dir), "%spodules%c%s", program_dir, ABOX_SEP, cards[i].dir);
	snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, cards[i].rom);
	r = abox_card_rom_check(path);
	if (r == ABOX_CARD_ROM_OK)
	{
		snprintf(rom, rom_size, "%s", cards[i].rom);
		return r;
	}
	if (strcmp(cards[i].id, "aka32") || !(d = opendir(dir)))
		return r;
	while ((e = readdir(d)) != NULL)
	{
		char p2[ABOX_PATH_MAX + 300];
		FILE *f;
		static unsigned char b[0x10000];
		size_t n, k;
		int ours = 0;

		if (e->d_name[0] == '.' || !strcasecmp(e->d_name, cards[i].rom) || strlen(e->d_name) >= rom_size)
			continue;
		snprintf(p2, sizeof(p2), "%s%c%s", dir, ABOX_SEP, e->d_name);
		if (!(f = fopen(p2, "rb")))
			continue;
		n = fread(b, 1, sizeof(b), f);
		fclose(f);
		if (n != 0x10000)
			continue;
		for (k = 0; k + 26 <= n && !ours; k++)
			if (!memcmp(b + k, "CDFS & SCSI Expansion Card", 26))
				ours = 1;
		if (ours && abox_card_rom_check(p2) == ABOX_CARD_ROM_OK)
		{
			snprintf(rom, rom_size, "%s", e->d_name);
			r = ABOX_CARD_ROM_OK;
			break;
		}
	}
	closedir(d);
	return r;
}

int abox_card_installed(const char *program_dir, int i)
{
	char path[ABOX_PATH_MAX];
	if (i < 0 || i >= CARD_COUNT)
		return 0;
#ifdef _WIN32
	snprintf(path, sizeof(path), "%spodules%c%s%c%s.dll", program_dir, ABOX_SEP, cards[i].dir, ABOX_SEP, cards[i].dir);
#else
	snprintf(path, sizeof(path), "%spodules%c%s%c%s.so", program_dir, ABOX_SEP, cards[i].dir, ABOX_SEP, cards[i].dir);
#endif
	if (!abox_file_exists(path))
		return 0;
	/*A CD-ROM card needs a good CDFS ROM, not just a file of that name*/
	if (abox_card_is_cd(cards[i].id))
	{
		char rom[256];
		return abox_card_cd_rom(program_dir, i, rom, sizeof(rom)) == ABOX_CARD_ROM_OK;
	}
	if (cards[i].rom[0])
	{
		snprintf(path, sizeof(path), "%spodules%c%s%c%s", program_dir, ABOX_SEP, cards[i].dir, ABOX_SEP, cards[i].rom);
		if (!abox_file_exists(path))
			return 0;
	}
	return 1;
}
const char *abox_card_rom(int i) { return (i >= 0 && i < CARD_COUNT) ? cards[i].rom : ""; }

/*Which card a game gets: the player's choice ("none" = no card), else the
  game database's*/
const char *abox_card_for_game(const char *player_choice, const char *db_card)
{
	if (player_choice && *player_choice && strcmp(player_choice, "auto"))
		return strcmp(player_choice, "none") ? player_choice : "";
	return db_card ? db_card : "";
}

/* ---------------------------------------------------------------- profiles */

/*Values mirror the presets in wx-config.cc so a generated config behaves
  exactly like one made by hand in Arculator's config dialog. The first
  entry is the default.*/
static const abox_profile_t profiles[] =
{
	/*id           label                                               machine  cpu mc fpu  mem   rom_set      fdc st506 monitor      joystick*/
	{"a3000",      "A3000 - ARM2, 2MB, RISC OS 3.11",                   "a3000",  0, 1, 1, 2048, "riscos311", 0, 0, "multisync", ""},
	{"a3010",      "A3010 - ARM250, 2MB, RISC OS 3.11, joystick port",  "a3010",  1, 2, 1, 2048, "riscos311", 1, 0, "multisync", "a3010"},
	{"a5000",      "A5000 - ARM3 25MHz, 4MB, RISC OS 3.11",             "a5000",  3, 2, 0, 4096, "riscos311", 1, 0, "multisync", ""},
	{"a5000-8mb",  "A5000 - ARM3 25MHz, 8MB, RISC OS 3.11 (big games)", "a5000",  3, 2, 0, 8192, "riscos311", 1, 0, "multisync", ""},
	{"a3000-ro2",  "A3000 - ARM2, 1MB, RISC OS 2",                      "a3000",  0, 1, 1, 1024, "riscos200", 0, 0, "multisync", ""},
	{"a310-arthur","Archimedes 310 - ARM2, 1MB, Arthur 1.20",           "a310",   0, 0, 1, 1024, "arthur120", 0, 0, "multisync", ""},
};

#define PROFILE_COUNT ((int)(sizeof(profiles) / sizeof(profiles[0])))

int abox_profile_count(void)
{
	return PROFILE_COUNT;
}

const abox_profile_t *abox_profile_get(int index)
{
	if (index < 0 || index >= PROFILE_COUNT)
		return NULL;
	return &profiles[index];
}

const abox_profile_t *abox_profile_find(const char *id)
{
	int c;

	if (!id)
		return NULL;
	for (c = 0; c < PROFILE_COUNT; c++)
	{
		if (!strcmp(profiles[c].id, id))
			return &profiles[c];
	}
	return NULL;
}

/*The standard machine: the A3010 (ARM250, RISC OS 3.11, joystick ports),
  the middle ground most games run best on*/
const abox_profile_t *abox_profile_default(void)
{
	const abox_profile_t *p = abox_profile_find("a3010");
	return p ? p : &profiles[0];
}

const abox_profile_t *abox_game_profile(const char *player_choice, const char *db_machine, int uses_a3010_port, int *why)
{
	const abox_profile_t *p;
	int w = ABOX_MACHINE_WHY_STANDARD;
	if (player_choice && *player_choice && strcmp(player_choice, "auto") && (p = abox_profile_find(player_choice)))
		w = ABOX_MACHINE_WHY_PLAYER;
	else if (db_machine && *db_machine && (p = abox_profile_find(db_machine)))
		w = ABOX_MACHINE_WHY_DATABASE;
	else if (uses_a3010_port && (p = abox_profile_find("a3010")))
		w = ABOX_MACHINE_WHY_JOYSTICK;
	else
		p = abox_profile_default();
	if (why)
		*why = w;
	return p;
}

/* ------------------------------------------------------------- file helpers */

/*Disc image formats Arculator's disc layer loads (see loaders[] in disc.c).
  JFD is not listed: disc_jfd.c exists upstream but its loader entry is
  commented out, so enabling it is a separate roadmap item.*/
static const char *game_extensions[] =
{
	"adf", "adl", "apd", "hfe", "scp", "fdi", "ssd", "dsd"
};

static const char *last_sep(const char *path)
{
	const char *a = strrchr(path, '/');
	const char *b = strrchr(path, '\\');
	return (a > b) ? a : b;
}

/*The program folder, kept here once found (for the card ROM checks)*/
static char abox_program_dir_cache[1024];
const char *abox_program_dir(void) { return abox_program_dir_cache; }

void abox_get_program_dir(const char *argv0, char *dir, size_t size)
{
	char path[1024];
	const char *sep;

	path[0] = 0;
#ifdef _WIN32
	{
		DWORD len = GetModuleFileNameA(NULL, path, sizeof(path));
		if (!len || len >= sizeof(path))
			path[0] = 0;
	}
#else
	{
		ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
		path[len > 0 ? len : 0] = 0;
	}
#endif
	if (!path[0] && argv0)
	{
		/*Fall back to argv[0], made absolute using the working folder*/
		int absolute = (argv0[0] == '/' || argv0[0] == '\\' || (argv0[0] && argv0[1] == ':'));
		char cwd[512];
		if (!absolute && abox_getcwd(cwd, sizeof(cwd)))
			snprintf(path, sizeof(path), "%s%c%s", cwd, ABOX_SEP, argv0);
		else
			snprintf(path, sizeof(path), "%s", argv0);
	}
	snprintf(dir, size, "%s", path);
	sep = last_sep(dir);
	if (sep)
		dir[sep - dir + 1] = 0;
	else
		dir[0] = 0;
	snprintf(abox_program_dir_cache, sizeof(abox_program_dir_cache), "%s", dir);
}

int abox_is_game_file(const char *path)
{
	const char *dot, *slash;
	char ext[8];
	size_t c, len;

	if (!path)
		return 0;

	dot = strrchr(path, '.');
	slash = last_sep(path);
	if (!dot || (slash && dot < slash))
		return 0;

	len = strlen(dot + 1);
	if (len == 0 || len >= sizeof(ext))
		return 0;
	for (c = 0; c < len; c++)
		ext[c] = (char)tolower((unsigned char)dot[1 + c]);
	ext[len] = 0;

	for (c = 0; c < sizeof(game_extensions) / sizeof(game_extensions[0]); c++)
	{
		if (!strcmp(ext, game_extensions[c]))
			return 1;
	}
	if (abox_experimental_jfd && !strcmp(ext, "jfd"))
		return 1;
	if (abox_is_cd_image(path))
		return 1;
	return 0;
}

/*A CD-ROM image: the disc goes in an emulated CD-ROM drive on an expansion
  card, not in the floppy drive. That is an ISO image (.iso, .cdr: 2048-byte
  sectors) or a raw dump: a cue sheet (.cue) and the .bin it names. A .bin
  counts on its own only when no .cue of the same name sits beside it (the
  .cue is then the game, so the CD is listed once) and it starts with a raw
  CD sector's sync pattern, as .bin is also used for other files.*/
int abox_is_cd_image(const char *path)
{
	const char *dot = path ? strrchr(path, '.') : NULL;
	const char *slash = path ? last_sep(path) : NULL;

	if (!dot || (slash && dot < slash))
		return 0;
	if (!strcasecmp(dot, ".iso") || !strcasecmp(dot, ".cdr") || !strcasecmp(dot, ".cue"))
		return 1;
	if (!strcasecmp(dot, ".bin"))
	{
		static const unsigned char sync[12] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
		unsigned char h[12];
		char cue[1024];
		FILE *f;
		int raw;

		if ((size_t)(dot - path) + 5 > sizeof(cue))
			return 0;
		snprintf(cue, sizeof(cue), "%.*s.cue", (int)(dot - path), path);
		if ((f = fopen(cue, "rb")) != NULL)
		{
			fclose(f);
			return 0;
		}
		if (!(f = fopen(path, "rb")))
			return 0;
		raw = fread(h, 1, 12, f) == 12 && !memcmp(h, sync, 12);
		fclose(f);
		return raw;
	}
	return 0;
}

/*The .bin a cue sheet names (beside it unless given with a full path).
  Returns 0 if the cue sheet names no file.*/
int abox_cue_bin(const char *cue, char *bin, size_t len)
{
	FILE *f = fopen(cue, "r");
	char line[1024];
	int ok = 0;

	if (!f)
		return 0;
	while (!ok && fgets(line, sizeof(line), f))
	{
		char *t = line, *q, *e;

		while (*t == ' ' || *t == '\t')
			t++;
		if (strncasecmp(t, "FILE ", 5) || !(q = strchr(t, '"')) || !(e = strchr(q + 1, '"')))
			continue;
		*e = 0;
		q++;
		if (q[0] == '/' || q[0] == '\\' || (q[0] && q[1] == ':'))
			snprintf(bin, len, "%s", q);
		else
		{
			const char *sep = last_sep(cue);
			snprintf(bin, len, "%.*s%s", sep ? (int)(sep - cue + 1) : 0, cue, q);
		}
		ok = 1;
	}
	fclose(f);
	return ok;
}

/*The CD-ROM cards, best first: on a real Archimedes CDFS came in the ROM of
  the card (Oak's SCSI card is not one: its ROM has SCSIFS only, and CDFS had
  to be loaded from disc, as Arculator's readme notes).
  Originally: on a real Archimedes CDFS came in the ROM of
  the SCSI card the drive was plugged into (Acorn's own, then Oak's), or the
  HCCS Ultimate CD-ROM's own interface for its Mitsumi drive*/
static const char *const cd_cards[] = { "aka32", "ultimatecdrom" };
#define CD_CARD_COUNT ((int)(sizeof(cd_cards) / sizeof(cd_cards[0])))

int abox_card_is_cd(const char *id)
{
	int i;
	for (i = 0; id && i < CD_CARD_COUNT; i++)
		if (!strcmp(id, cd_cards[i]))
			return 1;
	return 0;
}

/*The CD-ROM card to fit for a CD image: the one asked for if it can read
  CDs and is installed, else the first installed; "" if none is*/
const char *abox_cd_card(const char *program_dir, const char *wanted)
{
	int i;
	if (wanted && abox_card_is_cd(wanted) && abox_card_installed(program_dir, abox_card_find(wanted)))
		return wanted;
	for (i = 0; i < CD_CARD_COUNT; i++)
		if (abox_card_installed(program_dir, abox_card_find(cd_cards[i])))
			return cd_cards[i];
	return "";
}

/*What a CD image needs before it can play, for the message when it can't:
  what was found (a bad dump, a ROM without CDFS) and what to get*/
void abox_cd_card_needed(char *out, size_t size)
{
	char found[1400] = "";
	int k;

	for (k = 0; k < CD_CARD_COUNT; k++)
	{
		int i = abox_card_find(cd_cards[k]);
		char rom[256], path[128];
		int r = abox_card_cd_rom(abox_program_dir_cache, i, rom, sizeof(rom));
		size_t l = strlen(found);
		snprintf(path, sizeof(path), "podules%c%s%c%s", ABOX_SEP, cards[i].dir, ABOX_SEP, cards[i].rom);
		if (r == ABOX_CARD_ROM_BAD_DUMP)
			snprintf(found + l, sizeof(found) - l,
				 "Problem found: %s is a bad copy of the ROM. Half of it is missing (every other part repeats "
				 "the part before; it was probably read from the chip with a faulty reader). Look for another copy.\n\n", path);
		else if (r == ABOX_CARD_ROM_NOT_CD)
			snprintf(found + l, sizeof(found) - l,
				 "Problem found: %s has no CD filing system (CDFS) in it, so it can't read CDs.\n\n", path);
	}
	snprintf(out, size,
		 "THIS GAME NEEDS A CD-ROM CARD ROM TO PLAY.\n\n"
		 "To fix it: drag the ROM file onto the library window, or click \"Add ROM...\" in the library. "
		 "%s checks it and installs it for you.\n\n"
		 "%s"
		 "Which ROM: one of these (the ROM is copyright software, so use one you're entitled to):\n"
		 "  Acorn SCSI card with CDFS (AKA32 or AKA35): a 64KB file, often called aka32.rom or aka35_scsi_cdfs.bin\n"
		 "  HCCS Ultimate CD-ROM card: a 128KB file, ultimatecdrom.rom\n"
		 "Oak's SCSI card ROM won't do: it has no CD filing system.\n\n"
		 "Why: an Archimedes read CDs through a drive on an expansion card, and the software that reads "
		 "CDs (CDFS) was in that card's ROM chip.\n\n"
		 "To copy it in yourself instead: podules%caka31 (Acorn) or podules%cultimatecdrom (HCCS) in the program folder.",
		 ABOX_NAME, found, ABOX_SEP, ABOX_SEP);
}

/*Install a CD-ROM card ROM dropped on the library or chosen with Add ROM.
  Returns 1 if it was installed, 0 if it isn't a CD card ROM (it may be a
  RISC OS ROM), -1 if it is one but can't be used; report says what
  happened.*/
int abox_card_rom_import(const char *program_dir, const char *path, char *report, size_t size)
{
	static unsigned char b[0x20000];
	FILE *f = fopen(path, "rb");
	size_t n, k;
	int card = -1, r;
	char dst[ABOX_PATH_MAX + 300], old[ABOX_PATH_MAX + 320];
	const char *name = last_sep(path) ? last_sep(path) + 1 : path;

	if (size)
		report[0] = 0;
	if (!f)
		return 0;
	n = fread(b, 1, sizeof(b), f);
	fclose(f);
	for (k = 0; k + 26 <= n && card < 0; k++)
	{
		if (n == 0x10000 && !memcmp(b + k, "CDFS & SCSI Expansion Card", 26))
			card = abox_card_find("aka32");
		else if (n == 0x20000 && !memcmp(b + k, "Ultimate CD", 11))
			card = abox_card_find("ultimatecdrom");
	}
	if (card < 0)
		return 0;
	r = abox_card_rom_check(path);
	if (r == ABOX_CARD_ROM_BAD_DUMP)
	{
		snprintf(report, size, "%s is a ROM for the %s, but a bad copy: every other part of it repeats the part before, "
			 "so half of it is missing. It wasn't installed; look for another copy.", name, cards[card].label);
		return -1;
	}
	if (r != ABOX_CARD_ROM_OK)
	{
		snprintf(report, size, "%s is a ROM for the %s without the CD filing system (CDFS), so it can't read CDs. "
			 "It wasn't installed.", name, cards[card].label);
		return -1;
	}
	snprintf(dst, sizeof(dst), "%spodules%c%s%c%s", program_dir, ABOX_SEP, cards[card].dir, ABOX_SEP, cards[card].rom);
	/*A bad or CD-less ROM already under the card's own name is kept beside
	  it, renamed, so the good one takes its place*/
	if (abox_file_exists(dst) && abox_card_rom_check(dst) != ABOX_CARD_ROM_OK)
	{
		snprintf(old, sizeof(old), "%s.not-working", dst);
		remove(old);
		rename(dst, old);
	}
	else if (abox_file_exists(dst))
	{
		snprintf(report, size, "%s: a working %s ROM is already installed.", name, cards[card].label);
		return 1;
	}
	{
		char dir[ABOX_PATH_MAX + 300];
		snprintf(dir, sizeof(dir), "%spodules%c%s", program_dir, ABOX_SEP, cards[card].dir);
		abox_mkdir_p(dir);
	}
	if (abox_copy_file(path, dst))
	{
		snprintf(report, size, "Couldn't copy %s into the program folder (podules%c%s). Check it isn't read-only.",
			 name, ABOX_SEP, cards[card].dir);
		return -1;
	}
	snprintf(report, size, "%s: %s ROM installed. CD-ROM games can now play.", name, cards[card].label);
	return 1;
}

int abox_is_launchable_file(const char *path)
{
	return abox_is_game_file(path) || (abox_is_zip_file(path) && abox_zip_contains_game(path)) ||
	       abox_archive_is_app_game(path);
}

/*Returns 0 and the path of the first game disc image in dir, if any.*/
static int find_game_in_dir(const char *dir, char *out, size_t out_size)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int found = -1;

	if (!d)
		return -1;
	while ((e = readdir(d)) != NULL)
	{
		if (e->d_name[0] != '.' && abox_is_game_file(e->d_name))
		{
			snprintf(out, out_size, "%s%c%s", dir, ABOX_SEP, e->d_name);
			found = 0;
			break;
		}
	}
	closedir(d);
	return found;
}

int abox_file_exists(const char *path)
{
	struct stat st;

	if (!path || stat(path, &st))
		return 0;
	return (st.st_mode & S_IFMT) == S_IFREG;
}

int abox_dir_exists(const char *path)
{
	struct stat st;

	if (!path || stat(path, &st))
		return 0;
	return (st.st_mode & S_IFMT) == S_IFDIR;
}

int abox_mkdir_p(const char *path)
{
	char tmp[ABOX_PATH_MAX];
	size_t len, c;

	if (!path || !path[0] || strlen(path) >= sizeof(tmp))
		return -1;
	strcpy(tmp, path);
	len = strlen(tmp);
	while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\'))
		tmp[--len] = 0;

	for (c = 1; c < len; c++)
	{
		if (tmp[c] == '/' || tmp[c] == '\\')
		{
			char saved = tmp[c];
			/*Skip a drive root such as "C:\"*/
			if (c == 2 && tmp[1] == ':')
				continue;
			tmp[c] = 0;
			if (!abox_dir_exists(tmp) && abox_mkdir_one(tmp) && errno != EEXIST)
				return -1;
			tmp[c] = saved;
		}
	}
	if (!abox_dir_exists(tmp) && abox_mkdir_one(tmp) && errno != EEXIST)
		return -1;
	return 0;
}

int abox_copy_file(const char *src, const char *dst)
{
	char buf[65536];
	size_t n;
	int ok = 1;
	FILE *in, *out;

	in = fopen(src, "rb");
	if (!in)
		return -1;
	out = fopen(dst, "wb");
	if (!out)
	{
		fclose(in);
		return -1;
	}
	while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
	{
		if (fwrite(buf, 1, n, out) != n)
		{
			ok = 0;
			break;
		}
	}
	if (ferror(in))
		ok = 0;
	fclose(in);
	if (fclose(out))
		ok = 0;
	if (!ok)
	{
		remove(dst);
		return -1;
	}
	return 0;
}

void abox_display_name(const char *path, char *out, size_t out_size)
{
	const char *start, *dot;
	size_t len, c;

	if (!out_size)
		return;
	out[0] = 0;
	if (!path)
		return;
	start = last_sep(path);
	start = start ? start + 1 : path;
	dot = strrchr(start, '.');
	len = dot ? (size_t)(dot - start) : strlen(start);
	if (len >= out_size)
		len = out_size - 1;
	for (c = 0; c < len; c++)
		out[c] = (start[c] == '_') ? ' ' : start[c];
	out[len] = 0;
}

int abox_crc32_file(const char *path, uint32_t *crc_out)
{
	unsigned char buf[65536];
	uint32_t crc = 0xFFFFFFFFu;
	size_t n, c;
	int k;
	FILE *f = fopen(path, "rb");

	if (!f)
		return -1;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
	{
		for (c = 0; c < n; c++)
		{
			crc ^= buf[c];
			for (k = 0; k < 8; k++)
				crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
		}
	}
	if (ferror(f))
	{
		fclose(f);
		return -1;
	}
	fclose(f);
	*crc_out = crc ^ 0xFFFFFFFFu;
	return 0;
}

/* --------------------------------------------------------------- user data */

static char user_dir[ABOX_PATH_MAX];

static void to_platform_seps(char *s)
{
	for (; *s; s++)
	{
		if (*s == '/' || *s == '\\')
			*s = ABOX_SEP;
	}
}

int abox_init_user_dir(const char *program_dir)
{
	static const char *subdirs[] = {"configs", "cmos", "saves"};
	char path[ABOX_PATH_MAX];
	size_t c;

	snprintf(user_dir, sizeof(user_dir), "%s%suser%c", program_dir ? program_dir : "",
		 (program_dir && program_dir[0] && !strchr("/\\", program_dir[strlen(program_dir) - 1])) ? "/" : "",
		 ABOX_SEP);
	to_platform_seps(user_dir);
	if (abox_mkdir_p(user_dir))
		return -1;
	for (c = 0; c < sizeof(subdirs) / sizeof(subdirs[0]); c++)
	{
		abox_user_path(path, sizeof(path), subdirs[c]);
		if (abox_mkdir_p(path))
			return -1;
	}
	return 0;
}

const char *abox_user_dir(void)
{
	return user_dir;
}

void abox_user_path(char *out, size_t out_size, const char *rel)
{
	snprintf(out, out_size, "%s%s", user_dir, rel);
	to_platform_seps(out);
}

static void safe_folder_name(const char *in, char *out, size_t out_size)
{
	size_t c, o = 0;

	for (c = 0; in[c] && o + 1 < out_size && o < 60; c++)
	{
		unsigned char ch = (unsigned char)in[c];
		out[o++] = (isalnum(ch) || ch >= 0x80 || strchr(" -_.()[],&+'!", ch)) ? (char)ch : '_';
	}
	while (o && (out[o - 1] == ' ' || out[o - 1] == '.')) /*Windows dislikes these at the end*/
		o--;
	out[o] = 0;
	if (!o && out_size > 4)
		strcpy(out, "Game");
}

int abox_game_id(const char *game_path, char *id, size_t size)
{
	char title[128], folder_name[80];
	uint32_t crc;

	if (abox_crc32_file(game_path, &crc))
		return -1;
	abox_display_name(game_path, title, sizeof(title));
	safe_folder_name(title, folder_name, sizeof(folder_name));
	snprintf(id, size, "%s-%08X", folder_name, (unsigned)crc);
	return 0;
}

static int has_ext(const char *path, const char *ext);

int abox_disc_archive(const char *disc_path, char *out, size_t out_size)
{
	static uint8_t disc[2 * 1024 * 1024];
	char id[ABOX_GAME_ID_MAX], rel[ABOX_GAME_ID_MAX + 16], dir[ABOX_PATH_MAX], name[11];
	uint8_t *data;
	size_t got, length = 0;
	FILE *f;
	int ok = -1;

	if (!has_ext(disc_path, "adf") && !has_ext(disc_path, "adl"))
		return -1;
	f = fopen(disc_path, "rb");
	if (!f)
		return -1;
	got = fread(disc, 1, sizeof(disc), f);
	fclose(f);
	if (got == sizeof(disc))
		return -1;
	data = abox_adf_lone_archive(disc, got, name, &length);
	if (!data)
		return -1;
	if (!abox_game_id(disc_path, id, sizeof(id)))
	{
		snprintf(rel, sizeof(rel), "saves/%s", id);
		abox_user_path(dir, sizeof(dir), rel);
		if (!abox_mkdir_p(dir) && snprintf(out, out_size, "%s%c%s,ddc", dir, ABOX_SEP, name) < (int)out_size)
		{
			f = fopen(out, "wb");
			if (f)
			{
				ok = fwrite(data, 1, length, f) == length ? 0 : -1;
				if (fclose(f))
					ok = -1;
			}
		}
	}
	free(data);
	/*only if it really holds applications (not, say, a disc image)*/
	if (ok == 0 && !abox_archive_is_app_game(out))
		ok = -1;
	return ok;
}

/*Mends "Broken directory" folders in the game's protected copy (never the
  original): a dump taken from a disc whose last write stopped half way
  (No-Intro's Xenon 2 demo) otherwise can't start. See abox_adf_repair_dirs.*/
static void repair_copy(const char *path)
{
	static uint8_t disc[2 * 1024 * 1024];
	size_t got;
	int fixed;
	FILE *f;

	if (!has_ext(path, "adf"))
		return;
	f = fopen(path, "rb");
	if (!f)
		return;
	got = fread(disc, 1, sizeof(disc), f);
	fclose(f);
	if (got == sizeof(disc))
		return; /*not a floppy*/
	fixed = abox_adf_repair_dirs(disc, got);
	if (fixed <= 0)
		return;
	f = fopen(path, "r+b");
	if (f)
	{
		if (fwrite(disc, 1, got, f) != got)
			fixed = 0;
		fclose(f);
	}
}

int abox_prepare_save_disc(const char *game_path, char *out, size_t out_size,
			   char *err, size_t err_size)
{
	char id[ABOX_GAME_ID_MAX], rel[ABOX_GAME_ID_MAX + 16], dir[ABOX_PATH_MAX];
	const char *file_name;

	if (abox_game_id(game_path, id, sizeof(id)))
	{
		snprintf(err, err_size, "Could not read the game file:\n%s", game_path);
		return -1;
	}
	snprintf(rel, sizeof(rel), "saves/%s", id);
	abox_user_path(dir, sizeof(dir), rel);
	if (abox_mkdir_p(dir))
	{
		snprintf(err, err_size, "Could not create the save folder:\n%s\nCheck that the %s folder is not read-only.", dir, ABOX_NAME);
		return -1;
	}

	if (abox_archive_is_app_game(game_path))
	{
		/*An archive of application folders is played from HostFS: the floppy
		  drive just gets the game's blank save disc*/
		if (snprintf(out, out_size, "%s%c%s", dir, ABOX_SEP, ABOX_SAVE_DISC_NAME) >= (int)out_size)
			return -1;
		if (!abox_file_exists(out) && abox_make_blank_disc(out))
		{
			snprintf(err, err_size, "Could not make the save disc in:\n%s", dir);
			return -1;
		}
		return 0;
	}
	if (abox_is_zip_file(game_path))
	{
		/*Unzip on first launch; afterwards reuse the unzipped copy (it holds the saves)*/
		if (find_game_in_dir(dir, out, out_size) != 0 &&
		    abox_zip_extract_game(game_path, dir, out, out_size, err, err_size))
			return -1;
		repair_copy(out);
		return 0;
	}

	file_name = last_sep(game_path);
	file_name = file_name ? file_name + 1 : game_path;
	/*A BBC Micro disc (.ssd, .dsd): RISC OS can't read a DFS disc, so its
	  copy is an ADFS floppy holding its files and !PlayBBC, which runs them
	  through Acorn's BBC Micro emulator, !65Host (abox_bbc_disc_to_adl)*/
	{
		const char *dot = strrchr(file_name, '.');
		if (dot && (!strcasecmp(dot, ".ssd") || !strcasecmp(dot, ".dsd")))
		{
			if (snprintf(out, out_size, "%s%c%.*s.adl", dir, ABOX_SEP, (int)(dot - file_name), file_name) >= (int)out_size)
				return -1;
			if (!abox_file_exists(out))
			{
				size_t got = 0;
				uint8_t *disc = malloc(2 * 80 * 10 * 256);
				uint8_t *adl = calloc(1, 655360);
				FILE *in = disc ? fopen(game_path, "rb") : NULL;
				if (in)
				{
					got = fread(disc, 1, 2 * 80 * 10 * 256, in);
					fclose(in);
				}
				int ok = disc && adl && abox_bbc_disc_to_adl(disc, got, !strcasecmp(dot, ".dsd"), adl) > 0;
				FILE *f = ok ? fopen(out, "wb") : NULL;
				if (f)
				{
					ok = fwrite(adl, 1, 655360, f) == 655360;
					fclose(f);
				}
				free(disc);
				free(adl);
				if (!ok || !f)
				{
					remove(out);
					snprintf(err, err_size, "This BBC Micro disc couldn't be read (it isn't a DFS disc Archimedes' Box knows):\n%s", game_path);
					return -1;
				}
			}
			return 0;
		}
	}
	if (snprintf(out, out_size, "%s%c%s", dir, ABOX_SEP, file_name) >= (int)out_size)
	{
		snprintf(err, err_size, "The save folder path is too long. Move %s to a shorter folder path.", ABOX_NAME);
		return -1;
	}

	if (!abox_file_exists(out))
	{
		char note[ABOX_PATH_MAX + 16];
		FILE *f;

		if (abox_copy_file(game_path, out))
		{
			snprintf(err, err_size, "Could not copy the game into its save folder:\n%s", dir);
			return -1;
		}
		/*Record where the copy came from, for people browsing their backups.*/
		snprintf(note, sizeof(note), "%s%csource.txt", dir, ABOX_SEP);
		f = fopen(note, "wt");
		if (f)
		{
			const char *dash = strrchr(id, '-');
			fprintf(f, "Original game file: %s\nCRC-32: %s\n", game_path, dash ? dash + 1 : "?");
			fclose(f);
		}
	}
	repair_copy(out);
	return 0;
}

/* ----------------------------------------------------------------- library */

/*Path comparison for the library: "\\" and "/" alike, no trailing
  separator, and (on Windows) any case.*/
static void norm_path(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (; *in && o + 1 < size; in++)
	{
		char ch = *in == '\\' ? '/' : *in;
#ifdef _WIN32
		ch = (char)tolower((unsigned char)ch);
#endif
		out[o++] = ch;
	}
	while (o > 1 && out[o - 1] == '/')
		o--;
	out[o] = 0;
}

int abox_folder_contains(const char *outer, const char *inner)
{
	char a[ABOX_PATH_MAX], b[ABOX_PATH_MAX];
	size_t n;
	norm_path(outer, a, sizeof(a));
	norm_path(inner, b, sizeof(b));
	n = strlen(a);
	return !strncmp(a, b, n) && (b[n] == 0 || b[n] == '/' || (n && a[n - 1] == '/'));
}

int abox_library_tidy_folders(char folders[][ABOX_PATH_MAX], int count)
{
	int c, k, out = 0;
	for (c = 0; c < count; c++)
	{
		int inside = 0;
		for (k = 0; k < count && !inside; k++)
		{
			if (k == c || !abox_folder_contains(folders[k], folders[c]))
				continue;
			/*c is inside k (or the same folder listed again, first one kept)*/
			inside = !abox_folder_contains(folders[c], folders[k]) || k < c;
		}
		if (!inside)
		{
			if (out != c)
				memmove(folders[out], folders[c], ABOX_PATH_MAX);
			out++;
		}
	}
	return out;
}

int abox_library_load_folders(char folders[][ABOX_PATH_MAX], int max_folders)
{
	char path[ABOX_PATH_MAX], line[ABOX_PATH_MAX + 32];
	int count = 0;
	FILE *f;

	abox_user_path(path, sizeof(path), "library.cfg");
	f = fopen(path, "rt");
	if (!f)
		return 0;
	while (count < max_folders && fgets(line, sizeof(line), f))
	{
		char *p = line, *end;

		while (*p == ' ' || *p == '\t')
			p++;
		if (strncmp(p, "folder", 6))
			continue;
		p += 6;
		while (*p == ' ' || *p == '\t' || *p == '=')
			p++;
		end = p + strlen(p);
		while (end > p && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' '))
			*--end = 0;
		if (!*p)
			continue;
		strncpy(folders[count], p, ABOX_PATH_MAX - 1);
		folders[count][ABOX_PATH_MAX - 1] = 0;
		count++;
	}
	fclose(f);
	count = abox_library_tidy_folders(folders, count);
	return count;
}

int abox_library_save_folders(char folders[][ABOX_PATH_MAX], int count)
{
	char path[ABOX_PATH_MAX];
	int c;
	FILE *f;

	abox_user_path(path, sizeof(path), "library.cfg");
	f = fopen(path, "wt");
	if (!f)
		return -1;
	fprintf(f, "# %s game library folders\n", ABOX_NAME);
	for (c = 0; c < count; c++)
		fprintf(f, "folder = %s\n", folders[c]);
	return fclose(f) ? -1 : 0;
}

static int list_add(abox_game_list_t *list, const char *path)
{
	if (list->count == list->capacity)
	{
		int new_cap = list->capacity ? list->capacity * 2 : 64;
		abox_game_t *g = realloc(list->games, (size_t)new_cap * sizeof(abox_game_t));
		if (!g)
			return -1;
		list->games = g;
		list->capacity = new_cap;
	}
	strncpy(list->games[list->count].path, path, ABOX_PATH_MAX - 1);
	list->games[list->count].path[ABOX_PATH_MAX - 1] = 0;
	abox_display_name(path, list->games[list->count].name, sizeof(list->games[list->count].name));
	list->games[list->count].media = -1;
	list->count++;
	return 0;
}

#define ABOX_SCAN_MAX_DEPTH 8
#define ABOX_SCAN_MAX_GAMES 50000

/* Scan cache: user/library-cache.txt remembers, for each zip seen, its size,
   modification time and whether it holds a game, so a rescan does not open
   every zip again (slow on network drives and with antivirus scanning). One
   line per zip: "<size> <mtime> <0|1|2> <path>": 1 holds a disc image, 2 is
   an archive of application folders (played from HostFS). The first line
   "# 2" marks this version; in older caches a 0 may be an application
   archive, so those zips are looked at again. Version 3 ("# 3") adds 3, a
   zip holding a CD-ROM image (1 is then a floppy); in a version 2 cache a 1
   may be a CD, so that is checked once (inside the zip only). 4 is a zipped
   !System (installed, not listed); a version 2 cache called that 2. */
typedef struct scan_cache_entry_t
{
	char *path;
	long long size, mtime;
	int is_game;
	int used;
} scan_cache_entry_t;

typedef struct scan_state_t
{
	int cache_v3; /*the cache file says which zips hold CDs*/
	abox_game_list_t *list;
	scan_cache_entry_t *old_entries; /*sorted by path, from the cache file*/
	int old_count;
	scan_cache_entry_t *new_entries; /*zips checked during this scan*/
	int new_count, new_cap;
	int files_checked;
	int cancelled;
	abox_scan_progress_fn progress;
	void *user;
} scan_state_t;

static int cache_cmp(const void *a, const void *b)
{
	return strcmp(((const scan_cache_entry_t *)a)->path, ((const scan_cache_entry_t *)b)->path);
}

static void cache_load(scan_state_t *st)
{
	char path[ABOX_PATH_MAX], line[ABOX_PATH_MAX + 64];
	int cap = 0;
	FILE *f;

	abox_user_path(path, sizeof(path), "library-cache.txt");
	f = fopen(path, "rt");
	if (!f)
		return;
	int v2 = 0;
	st->cache_v3 = 0;
	while (fgets(line, sizeof(line), f))
	{
		long long size, mtime;
		int is_game, pos = 0;
		size_t len;

		if (!strncmp(line, "# 2", 3) || !strncmp(line, "# 3", 3))
		{
			v2 = 1;
			st->cache_v3 = line[2] == '3';
			continue;
		}
		if (sscanf(line, "%lld %lld %d %n", &size, &mtime, &is_game, &pos) < 3 || !pos)
			continue;
		if (!v2 && !is_game)
			continue; /*may be an application archive: look again*/
		len = strlen(line + pos);
		while (len && (line[pos + len - 1] == '\n' || line[pos + len - 1] == '\r'))
			line[pos + --len] = 0;
		if (!len)
			continue;
		if (st->old_count == cap)
		{
			int nc = cap ? cap * 2 : 256;
			scan_cache_entry_t *n = realloc(st->old_entries, (size_t)nc * sizeof(*n));
			if (!n)
				break;
			st->old_entries = n;
			cap = nc;
		}
		st->old_entries[st->old_count].path = strdup(line + pos);
		if (!st->old_entries[st->old_count].path)
			break;
		st->old_entries[st->old_count].size = size;
		st->old_entries[st->old_count].mtime = mtime;
		st->old_entries[st->old_count].is_game = is_game;
		st->old_entries[st->old_count].used = 0;
		st->old_count++;
	}
	fclose(f);
	if (st->old_count > 1)
		qsort(st->old_entries, (size_t)st->old_count, sizeof(scan_cache_entry_t), cache_cmp);
}

/*Writes the zips seen in this scan (forgetting ones that have gone).*/
static void cache_save(scan_state_t *st)
{
	char path[ABOX_PATH_MAX];
	int c;
	FILE *f;

	abox_user_path(path, sizeof(path), "library-cache.txt");
	f = fopen(path, "wt");
	if (!f)
		return;
	fprintf(f, "# 3\n");
	for (c = 0; c < st->old_count; c++)
		if (st->old_entries[c].used)
			fprintf(f, "%lld %lld %d %s\n", st->old_entries[c].size, st->old_entries[c].mtime,
				st->old_entries[c].is_game, st->old_entries[c].path);
	for (c = 0; c < st->new_count; c++)
		fprintf(f, "%lld %lld %d %s\n", st->new_entries[c].size, st->new_entries[c].mtime,
			st->new_entries[c].is_game, st->new_entries[c].path);
	fclose(f);
}

static void cache_free(scan_state_t *st)
{
	int c;

	for (c = 0; c < st->old_count; c++)
		free(st->old_entries[c].path);
	for (c = 0; c < st->new_count; c++)
		free(st->new_entries[c].path);
	free(st->old_entries);
	free(st->new_entries);
	st->old_entries = st->new_entries = NULL;
	st->old_count = st->new_count = st->new_cap = 0;
}

/*1 if the zip holds a game, using the cache when the file is unchanged.*/
static int zip_has_game_cached(scan_state_t *st, const char *path, long long size, long long mtime)
{
	scan_cache_entry_t key, *hit = NULL;
	int is_game;

	key.path = (char *)path;
	if (st->old_count)
		hit = bsearch(&key, st->old_entries, (size_t)st->old_count, sizeof(key), cache_cmp);
	if (hit && hit->size == size && hit->mtime == mtime)
	{
		hit->used = 1;
		if (!st->cache_v3 && hit->is_game == 1 && abox_zip_game_is_cd(path))
			hit->is_game = 3; /*an older cache didn't say*/
		if (!st->cache_v3 && hit->is_game == 2 && abox_archive_is_system_pack(path))
			hit->is_game = 4;
		if (hit->is_game == 4)
			snprintf(abox_system_pack_found, sizeof(abox_system_pack_found), "%s", path);
		return hit->is_game == 4 ? 0 : hit->is_game;
	}

	is_game = abox_is_zip_file(path) && abox_zip_contains_game(path) ? (abox_zip_game_is_cd(path) ? 3 : 1)
		  : abox_archive_is_app_game(path) ? (abox_archive_is_system_pack(path) ? 4 : 2) : 0;
	if (is_game == 4)
		snprintf(abox_system_pack_found, sizeof(abox_system_pack_found), "%s", path);
	if (strchr(path, '\n') || strchr(path, '\r'))
		return is_game == 4 ? 0 : is_game;
	if (st->new_count == st->new_cap)
	{
		int nc = st->new_cap ? st->new_cap * 2 : 64;
		scan_cache_entry_t *n = realloc(st->new_entries, (size_t)nc * sizeof(*n));
		if (!n)
			return is_game == 4 ? 0 : is_game;
		st->new_entries = n;
		st->new_cap = nc;
	}
	st->new_entries[st->new_count].path = strdup(path);
	if (st->new_entries[st->new_count].path)
	{
		st->new_entries[st->new_count].size = size;
		st->new_entries[st->new_count].mtime = mtime;
		st->new_entries[st->new_count].is_game = is_game;
		st->new_count++;
	}
	return is_game == 4 ? 0 : is_game; /*a !System is installed, not listed*/
}

static void scan_report(scan_state_t *st, const char *where)
{
	if (st->progress && !st->cancelled &&
	    st->progress(st->user, st->files_checked, st->list->count, where))
		st->cancelled = 1;
}

/*Looks at one directory entry. is_dir/size/mtime come from the directory
  listing itself, so no extra file access is needed for plain disc images.*/
static void scan_entry(scan_state_t *st, const char *path, int is_dir, long long size, long long mtime, int depth);

static void scan_dir(scan_state_t *st, const char *dir, int depth)
{
	size_t dir_len = strlen(dir);
	const char *sep = (dir_len && (dir[dir_len - 1] == '/' || dir[dir_len - 1] == '\\')) ? "" : (const char[]){ABOX_SEP, 0};
	char path[ABOX_PATH_MAX];

	if (depth > ABOX_SCAN_MAX_DEPTH || st->cancelled)
		return;
	scan_report(st, dir);
#ifdef _WIN32
	{
		struct __finddata64_t fd;
		intptr_t h;

		if (snprintf(path, sizeof(path), "%s%s*", dir, sep) >= (int)sizeof(path))
			return;
		h = _findfirst64(path, &fd);
		if (h == -1)
			return;
		do
		{
			if (fd.name[0] == '.')
				continue;
			if ((fd.attrib & _A_SUBDIR) && (fd.attrib & (_A_SYSTEM | _A_HIDDEN)))
				continue; /*$RECYCLE.BIN, System Volume Information...*/
			if (snprintf(path, sizeof(path), "%s%s%s", dir, sep, fd.name) >= (int)sizeof(path))
				continue;
			scan_entry(st, path, (fd.attrib & _A_SUBDIR) != 0, (long long)fd.size, (long long)fd.time_write, depth);
		} while (!st->cancelled && st->list->count < ABOX_SCAN_MAX_GAMES && _findnext64(h, &fd) == 0);
		_findclose(h);
	}
#else
	{
		DIR *d = opendir(dir);
		struct dirent *e;

		if (!d)
			return;
		while (!st->cancelled && st->list->count < ABOX_SCAN_MAX_GAMES && (e = readdir(d)) != NULL)
		{
			struct stat sb;

			if (e->d_name[0] == '.')
				continue;
			if (snprintf(path, sizeof(path), "%s%s%s", dir, sep, e->d_name) >= (int)sizeof(path))
				continue;
			if (stat(path, &sb))
				continue;
			scan_entry(st, path, S_ISDIR(sb.st_mode), (long long)sb.st_size, (long long)sb.st_mtime, depth);
		}
		closedir(d);
	}
#endif
}

/*Spark and ArcFS archives, as the archive sites name them (.spk, .arc) or
  as RISC OS file types on a PC (",ddc", ",3fb", ",a91")*/
static int archive_extension(const char *path)
{
	static const char *const ext[] = { ".spk", ".arc", ",ddc", ",3fb", ",a91", NULL };
	size_t l = strlen(path);
	int k;
	for (k = 0; ext[k]; k++)
	{
		size_t e = strlen(ext[k]);
		if (l > e && !strcasecmp(path + l - e, ext[k]))
			return 1;
	}
	return 0;
}

static void scan_entry(scan_state_t *st, const char *path, int is_dir, long long size, long long mtime, int depth)
{
	if (is_dir)
	{
		scan_dir(st, path, depth + 1);
		return;
	}
	st->files_checked++;
	if (abox_is_game_file(path))
	{
		if (!list_add(st->list, path))
			st->list->games[st->list->count - 1].media = abox_is_cd_image(path) ? ABOX_MEDIA_CD : ABOX_MEDIA_FLOPPY;
	}
	else if (abox_is_zip_file(path) || archive_extension(path))
	{
		int kind = zip_has_game_cached(st, path, size, mtime);
		if (kind && !list_add(st->list, path))
			st->list->games[st->list->count - 1].media =
				kind == 3 ? ABOX_MEDIA_CD : kind == 2 ? ABOX_MEDIA_FOLDER : ABOX_MEDIA_FLOPPY;
	}
	if ((st->files_checked & 31) == 0)
		scan_report(st, NULL);
}

char abox_system_pack_found[ABOX_PATH_MAX];

int abox_scan_folders(char folders[][ABOX_PATH_MAX], int count, abox_game_list_t *list,
		      abox_scan_progress_fn progress, void *user)
{
	abox_system_pack_found[0] = 0;
	scan_state_t st;
	int c;

	if (!list)
		return 0;
	memset(&st, 0, sizeof(st));
	st.list = list;
	st.progress = progress;
	st.user = user;
	cache_load(&st);
	for (c = 0; c < count && !st.cancelled; c++)
	{
		int k, covered = 0;
		/*a folder inside another one in the list is scanned with it*/
		for (k = 0; k < count && !covered; k++)
			covered = k != c && abox_folder_contains(folders[k], folders[c]) &&
				  (!abox_folder_contains(folders[c], folders[k]) || k < c);
		if (!covered)
			scan_dir(&st, folders[c], 0);
	}
	abox_game_list_dedupe(list);
	if (!st.cancelled)
		cache_save(&st); /*a partial scan would forget zips it didn't reach*/
	cache_free(&st);
	return st.cancelled;
}

int abox_scan_folder(const char *dir, abox_game_list_t *list)
{
	scan_state_t st;
	int before;

	if (!dir || !list)
		return 0;
	memset(&st, 0, sizeof(st));
	st.list = list;
	before = list->count;
	scan_dir(&st, dir, 0);
	cache_free(&st);
	return list->count - before;
}

static int compare_ci(const char *a, const char *b)
{
	for (;; a++, b++)
	{
		int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
		if (ca != cb || !ca)
			return ca - cb;
	}
}

static int compare_games(const void *a, const void *b)
{
	const abox_game_t *ga = a, *gb = b;
	int r = compare_ci(ga->name, gb->name);
	return r ? r : strcmp(ga->path, gb->path);
}

/*The same file listed twice (a folder reached two ways): keep one*/
static int compare_paths(const void *a, const void *b)
{
	char x[ABOX_PATH_MAX], y[ABOX_PATH_MAX];
	norm_path(((const abox_game_t *)a)->path, x, sizeof(x));
	norm_path(((const abox_game_t *)b)->path, y, sizeof(y));
	return strcmp(x, y);
}

void abox_game_list_dedupe(abox_game_list_t *list)
{
	int c, out = 0;
	if (!list || list->count < 2)
		return;
	qsort(list->games, (size_t)list->count, sizeof(abox_game_t), compare_paths);
	for (c = 0; c < list->count; c++)
		if (!out || compare_paths(&list->games[out - 1], &list->games[c]))
			list->games[out++] = list->games[c];
	list->count = out;
}

void abox_game_list_sort(abox_game_list_t *list)
{
	if (list && list->count > 1)
		qsort(list->games, (size_t)list->count, sizeof(abox_game_t), compare_games);
}

void abox_game_list_free(abox_game_list_t *list)
{
	if (!list)
		return;
	free(list->games);
	list->games = NULL;
	list->count = list->capacity = 0;
}

/* ------------------------------------------------------------ launch config */

int abox_write_launch_config(const abox_profile_t *profile, const char *game_path,
			     const char *cfg_path, char *err, size_t err_size)
{
	FILE *f;

	if (!profile || !game_path || !cfg_path)
	{
		snprintf(err, err_size, "Internal error: missing launch details.");
		return -1;
	}
	if (strlen(game_path) > ABOX_MAX_GAME_PATH)
	{
		snprintf(err, err_size,
			"The game's file path is too long (%d characters; the limit is %d).\n"
			"Move %s or the game to a shorter folder path, e.g. C:\\ArchimedesBox, and try again.",
			(int)strlen(game_path), ABOX_MAX_GAME_PATH, ABOX_NAME);
		return -1;
	}
	if (strchr(game_path, '\n') || strchr(game_path, '\r'))
	{
		snprintf(err, err_size, "The game's file name contains a line break and cannot be used.");
		return -1;
	}

	f = fopen(cfg_path, "wt");
	if (!f)
	{
		snprintf(err, err_size,
			"Could not write the launch settings file:\n%s\n"
			"Check that the %s folder is not read-only.", cfg_path, ABOX_NAME);
		return -1;
	}

	fprintf(f, "# Generated by %s %s for a game launch. Overwritten on every launch.\n", ABOX_NAME, ABOX_VERSION);
	fprintf(f, "# Profile: %s\n", profile->id);
	fprintf(f, "machine = %s\n", profile->machine);
	/*A CD image goes in the CD-ROM card's drive (below), not drive 0*/
	if (!abox_is_cd_image(game_path))
		fprintf(f, "disc_name_0 = %s\n", game_path);
	/*Games that read two drives at once (Xenon 2, the Magnetic Scrolls
	  Collection) get the next disc of their set in drive 1*/
	if (abox_two_drives)
	{
		static char set[ABOX_MAX_DISCS][ABOX_PATH_MAX];
		int cur = 0, n = abox_disc_set(game_path, set, ABOX_MAX_DISCS, &cur);
		if (n > 1 && !strchr(set[(cur + 1) % n], '\n'))
			fprintf(f, "disc_name_1 = %s\n", set[(cur + 1) % n]);
	}
	fprintf(f, "mem_size = %d\n", profile->mem_size_kb);
	if (getenv("ABOX_TEST_WINDOW_SCALE")) /*test scripts: a bigger game window*/
		fprintf(f, "video_scale = %d\n", atoi(getenv("ABOX_TEST_WINDOW_SCALE")));
	fprintf(f, "cpu_type = %d\n", profile->cpu_type);
	fprintf(f, "memc_type = %d\n", profile->memc_type);
	fprintf(f, "fpa = 0\n");
	fprintf(f, "fpu_type = %d\n", profile->fpu_type);
	fprintf(f, "fdc_type = %d\n", profile->fdc_type);
	fprintf(f, "st506_present = %d\n", profile->st506_present);
	fprintf(f, "rom_set = %s\n", profile->rom_set);
	fprintf(f, "monitor_type = %s\n", profile->monitor_type);
	/*An expansion card: the A3010 only has its mini-podule slot (1);
	  the others take it in slot 0*/
	if (abox_card[0] && abox_card_find(abox_card) >= 0)
		fprintf(f, "podule_%d = %s\n", strcmp(profile->machine, "a3010") ? 0 : 1, abox_card_id(abox_card_find(abox_card)));
	/*Controller: an emulated joystick interface if the game's layout uses
	  one, else the machine's own (the A3010's ports)*/
	if (abox_controls.mode != ABOX_CTRL_KEYS)
		fprintf(f, "joystick_if = %s\n", abox_controls_mode_name(abox_controls.mode));
	else if (profile->joystick_if[0])
		fprintf(f, "joystick_if = %s\n", profile->joystick_if);
	/*Picture (user/settings.cfg)*/
	fprintf(f, "video_fullscreen_scale = %d\n", abox_settings.screen);
	fprintf(f, "video_linear_filtering = %d\n", abox_settings.smoothing ? 1 : 0);
	/*Arculator's support ROM (roms/arcrom_ext) provides HostFS, which a later
	  milestone uses to auto-start games. It is a built-in ROM area, not a
	  podule, so no podule slot is needed.*/
	fprintf(f, "support_rom_enabled = 1\n");
	fprintf(f, "renderer_driver = auto\n");
	/*Controller layouts off: Arculator's own joystick mapping reads the
	  first two controllers into the emulated joysticks (a section, so
	  it comes last)*/
	if (!abox_settings.pad_layouts)
		fprintf(f, "[Joysticks]\njoystick_0_nr = 1\njoystick_1_nr = 2\n");
	/*A CD image: the card's CD-ROM drive holds it (each card reads its
	  settings from a section named after it and its slot). On the SCSI
	  cards the drive is device 4, a usual SCSI ID for a CD-ROM drive.*/
	if (abox_is_cd_image(game_path) && abox_card_is_cd(abox_card))
	{
		fprintf(f, "[%s.%d]\n", abox_card, strcmp(profile->machine, "a3010") ? 0 : 1);
		if (!strcmp(abox_card, "ultimatecdrom"))
			fprintf(f, "drive_path = %s\n", game_path);
		else
		{
			char rom[256];
			fprintf(f, "device4_type = cd\ndevice4_fn = %s\n", game_path);
			if (abox_card_cd_rom(abox_program_dir_cache, abox_card_find(abox_card), rom, sizeof(rom)) == ABOX_CARD_ROM_OK &&
			    strcmp(rom, abox_card_rom(abox_card_find(abox_card))))
				fprintf(f, "rom = %s\n", rom);
		}
	}

	if (fclose(f))
	{
		snprintf(err, err_size, "Could not finish writing the launch settings file:\n%s", cfg_path);
		return -1;
	}
	return 0;
}

/* ---------------------------------------------------------------- auto-boot */

int abox_profile_can_autoboot(const abox_profile_t *profile)
{
	return abox_cmos_set_name(profile) != NULL;
}

const char *abox_cmos_set_name(const abox_profile_t *profile)
{
	/*RISC OS 3.x only: HostFS lives in Arculator's extension ROM, which only
	  RISC OS 3 loads. The A500 prototype ROMs use a different CMOS chip.*/
	if (!profile || strncmp(profile->rom_set, "riscos3", 7) || strstr(profile->rom_set, "a500"))
		return NULL;
	return profile->fdc_type ? "riscos3_new" : "riscos3_old";
}

int abox_cmos_physical(int logical)
{
	return logical < 0xc0 ? (logical + 0x40) & 0xff : logical - 0xb0;
}

#define CMOS_FILESYSTEM   5
#define CMOS_MISC_FLAGS   16
#define CMOS_CHECKSUM     0xef
#define CMOS_BOOT_FLAG    0x10
#define CMOS_RMA_SIZE     0x92 /*module area to reserve at start-up, in pages*/
#define CMOS_SPRITE_SIZE  0x93 /*system sprite area, in pages*/
/*CDFS: bits 0-4 the number of CD-ROM drives, bits 5-7 the buffer size
  (0 none, 1 8K, 2 16K, 3 32K ... 7 512K). With no drives configured CDFS
  doesn't start at all. RISC OS's own default is &60: no drives, 32K.*/
#define CMOS_CDFS         0x8a
int abox_two_drives = 0;
int abox_write_protect = 0;
int abox_sprite_kb = 0; /*game database: system sprite area to reserve, in KB*/

/*Module area (RMA) to reserve before the game starts, from the game
  database. Programs that run outside the desktop own all free memory, so
  the module area can't grow later ("Not enough memory in module area").*/
int abox_rma_kb = 0;
#define FS_NUMBER_HOSTFS  153

uint8_t abox_cmos_checksum(const uint8_t cmos[256])
{
	unsigned sum = 1;
	int logical;

	for (logical = 0; logical < CMOS_CHECKSUM; logical++)
		sum += cmos[abox_cmos_physical(logical)];
	return (uint8_t)(sum & 0xff);
}

void abox_cmos_enable_hostfs_boot(uint8_t cmos[256])
{
	cmos[abox_cmos_physical(CMOS_FILESYSTEM)] = FS_NUMBER_HOSTFS;
	cmos[abox_cmos_physical(CMOS_MISC_FLAGS)] |= CMOS_BOOT_FLAG;
	cmos[abox_cmos_physical(CMOS_CHECKSUM)] = abox_cmos_checksum(cmos);
}

static int read_cmos_file(const char *path, uint8_t cmos[256])
{
	size_t n;
	FILE *f = fopen(path, "rb");

	if (!f)
		return -1;
	n = fread(cmos, 1, 256, f);
	fclose(f);
	return n == 256 ? 0 : -1;
}

static int name_ieq(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

static int has_ext(const char *path, const char *ext)
{
	const char *dot = strrchr(path, '.'), *slash = last_sep(path);
	return dot && (!slash || dot > slash) && name_ieq(dot + 1, ext);
}

/* ---------------------------------------------------------- multi-disc sets */

/*Finds "Disk 2", "disc_1", "Side B"... in a file name. Returns the disc
  number (1-based) and where the number is, or 0.*/
/*A JASPP preservation code on the end of a name: " F1032602.jfd" is F,
  five digits for the title, then two for the disc (01, 02...). Returns
  where the F is, or -1.*/
static long jasp_code(const char *name)
{
	size_t n = strlen(name), i, k;
	const char *dot = strrchr(name, '.');
	size_t end = dot && !strchr(dot, ' ') && strlen(dot) <= 5 ? (size_t)(dot - name) : n;
	if (end < 9)
		return -1;
	i = end - 8;
	if (name[i - 1] != ' ' && name[i - 1] != '_')
		return -1;
	if (name[i] != 'F' && name[i] != 'f')
		return -1;
	for (k = i + 1; k < end; k++)
		if (!isdigit((unsigned char)name[k]))
			return -1;
	return (long)i;
}

static int disc_number(const char *name, size_t *at, size_t *len)
{
	static const char *const words[] = { "disk", "disc", "side" };
	size_t i, n = strlen(name);
	int w;
	long jf = jasp_code(name);
	if (jf >= 0)
	{
		int v = (name[jf + 6] - '0') * 10 + (name[jf + 7] - '0');
		if (v >= 1 && v <= 20)
		{
			*at = (size_t)jf + 6;
			*len = 2;
			return v;
		}
	}
	for (i = 0; i < n; i++)
		for (w = 0; w < 3; w++)
		{
			size_t j = i + 4;
			if (strncasecmp(name + i, words[w], 4) || (i && isalpha((unsigned char)name[i - 1])))
				continue;
			while (name[j] == ' ' || name[j] == '_' || name[j] == '-')
				j++;
			if (isdigit((unsigned char)name[j]))
			{
				int v = 0;
				size_t k = j;
				while (isdigit((unsigned char)name[k]))
					v = v * 10 + (name[k++] - '0');
				if (v < 1 || v > 20)
					continue;
				*at = j;
				*len = k - j;
				return v;
			}
			if (w == 2 && (toupper((unsigned char)name[j]) == 'A' || toupper((unsigned char)name[j]) == 'B') &&
			    !isalnum((unsigned char)name[j + 1]))
			{
				*at = j;
				*len = 1;
				return toupper((unsigned char)name[j]) - 'A' + 1;
			}
		}
	return 0;
}

/* ------------------------------------------------- library names, versions */

static int disc_pattern(const char *name, char *out, size_t size, int *number);

int abox_game_disc_number(const char *name)
{
	size_t at, len;
	return name ? disc_number(name, &at, &len) : 0;
}

/*Copies name without its disc marker: a "(Disk 1 of 2)"-style group goes
  whole, a bare "Disk 1" goes with its word.*/
static void without_disc(const char *name, char *out, size_t size)
{
	size_t at = 0, len = 0, n = strlen(name), from, to, o = 0, i;
	if (!size)
		return;
	if (!disc_number(name, &at, &len))
	{
		snprintf(out, size, "%s", name);
		return;
	}
	if (jasp_code(name) >= 0 && at == (size_t)jasp_code(name) + 6)
	{
		/*the whole JASPP code goes: it names the dump, not the game*/
		from = (size_t)jasp_code(name) - 1;
		to = from + 9;
		for (i = 0; i < n && o + 1 < size; i++)
			if (i < from || i >= to)
				out[o++] = name[i];
		out[o] = 0;
		return;
	}
	from = at;
	while (from > 0 && isalpha((unsigned char)name[from - 1]))
		from--;
	while (from > 0 && (name[from - 1] == ' ' || name[from - 1] == '_' || name[from - 1] == '-'))
		from--;
	while (from > 0 && isalpha((unsigned char)name[from - 1]))
		from--;
	to = at + len;
	{
		/*inside brackets: drop the whole bracketed group*/
		size_t open = from, close = to;
		while (open > 0 && name[open - 1] != '(' && name[open - 1] != '[' && name[open - 1] != ')' && name[open - 1] != ']')
			open--;
		while (close < n && name[close] != ')' && name[close] != ']' && name[close] != '(' && name[close] != '[')
			close++;
		if (open > 0 && (name[open - 1] == '(' || name[open - 1] == '[') && close < n &&
		    (name[close] == ')' || name[close] == ']'))
		{
			from = open - 1;
			to = close + 1;
		}
	}
	for (i = 0; i < n && o + 1 < size; i++)
		if (i < from || i >= to)
			out[o++] = name[i];
	out[o] = 0;
}

static void tidy(char *s)
{
	char *r = s, *w = s;
	int space = 1;
	for (; *r; r++)
	{
		if (*r == ' ' || *r == '_')
		{
			if (!space)
				*w++ = ' ';
			space = 1;
			continue;
		}
		*w++ = *r;
		space = 0;
	}
	*w = 0;
	while (w > s && (w[-1] == ' ' || w[-1] == '-' || w[-1] == ',' || w[-1] == '.'))
		*--w = 0;
}

void abox_game_title(const char *name, char *out, size_t size)
{
	char tmp[256];
	size_t cut;
	if (!size)
		return;
	without_disc(name ? name : "", tmp, sizeof(tmp));
	cut = strcspn(tmp, "([");
	tmp[cut] = 0;
	tidy(tmp);
	if (!tmp[0])
	{
		snprintf(tmp, sizeof(tmp), "%s", name ? name : "");
		tidy(tmp);
	}
	snprintf(out, size, "%s", tmp);
}

void abox_game_version(const char *name, char *out, size_t size)
{
	char tmp[256];
	size_t cut;
	if (!size)
		return;
	without_disc(name ? name : "", tmp, sizeof(tmp));
	cut = strcspn(tmp, "([");
	memmove(tmp, tmp + cut, strlen(tmp + cut) + 1);
	tidy(tmp);
	snprintf(out, size, "%s", tmp[0] ? tmp : "Standard");
}

int abox_game_disc_key(const char *name, char *out, size_t size)
{
	int number;
	return disc_pattern(name, out, size, &number) ? 0 : number;
}

/*The name with its disc number replaced by '#', for matching a set*/
static int disc_pattern(const char *name, char *out, size_t size, int *number)
{
	size_t at = 0, len = 0, o = 0, i, end;
	const char *dot = strrchr(name, '.');
	*number = disc_number(name, &at, &len);
	if (!*number)
		return -1;
	end = dot ? (size_t)(dot - name) : strlen(name); /*zipped or not: same disc*/
	if (at >= end)
		return -1;
	for (i = 0; i < end && o + 1 < size; i++)
	{
		if (i == at)
		{
			out[o++] = '#';
			i += len - 1;
			continue;
		}
		out[o++] = (char)tolower((unsigned char)name[i]);
	}
	out[o] = 0;
	return 0;
}

static int is_disc_file(const char *name)
{
	return abox_is_game_file(name) || has_ext(name, "zip");
}

static int is_dir_path(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/*The disc file inside a folder that holds one disc: a file named for the
  disc if there is one, else the first disc file. Returns 0 if found.*/
static int disc_in_folder(const char *folder, const char *pattern, char *out, size_t size)
{
	DIR *d = opendir(folder);
	struct dirent *e;
	char first[ABOX_PATH_MAX] = "", other[ABOX_PATH_MAX];
	int num, found = 0;

	if (!d)
		return -1;
	while ((e = readdir(d)) != NULL)
	{
		if (!is_disc_file(e->d_name))
			continue;
		if (!disc_pattern(e->d_name, other, sizeof(other), &num) && !strcmp(other, pattern))
		{
			found = snprintf(out, size, "%s%c%s", folder, ABOX_SEP, e->d_name) < (int)size;
			break;
		}
		if (!first[0] || strcmp(e->d_name, first) < 0)
			snprintf(first, sizeof(first), "%s", e->d_name);
	}
	closedir(d);
	if (!found && first[0])
		found = snprintf(out, size, "%s%c%s", folder, ABOX_SEP, first) < (int)size;
	return found ? 0 : -1;
}

static void add_disc(char paths[][ABOX_PATH_MAX], int *numbers, int *n, int max, const char *path, int num)
{
	int i;
	if (*n >= max)
		return;
	for (i = 0; i < *n; i++)
		if (numbers[i] == num)
			return; /*two files for the same disc: keep the first*/
	snprintf(paths[*n], ABOX_PATH_MAX, "%s", path);
	numbers[(*n)++] = num;
}

int abox_is_playlist(const char *path)
{
	return has_ext(path, "m3u") || has_ext(path, "m3u8");
}

int abox_read_playlist(const char *m3u, char paths[][ABOX_PATH_MAX], int max)
{
	char line[ABOX_PATH_MAX], dir[ABOX_PATH_MAX];
	const char *sep = strrchr(m3u, ABOX_SEP);
	FILE *f = fopen(m3u, "rb");
	int n = 0;
#ifdef _WIN32
	if (!sep || strrchr(m3u, '/') > sep)
		sep = strrchr(m3u, '/');
#endif
	snprintf(dir, sizeof(dir), "%.*s", sep ? (int)(sep - m3u) : 0, m3u);
	if (!f)
		return 0;
	while (n < max && fgets(line, sizeof(line), f))
	{
		char *s = line, *e;
		if (!strncmp(s, "\xef\xbb\xbf", 3))
			s += 3; /*a UTF-8 marker at the start*/
		while (*s == ' ' || *s == '\t')
			s++;
		e = s + strlen(s);
		while (e > s && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t'))
			*--e = 0;
		if (!*s || *s == '#')
			continue;
		/*an absolute path, or one relative to the playlist*/
		if (*s == '/' || *s == '\\' || (s[0] && s[1] == ':') || !dir[0])
		{
			if (strlen(s) >= ABOX_PATH_MAX)
				continue;
			memcpy(paths[n], s, strlen(s) + 1);
		}
		else
		{
			size_t dl = strlen(dir), sl = strlen(s);
			if (dl + 1 + sl >= ABOX_PATH_MAX)
				continue; /*too long to be a real file*/
			memcpy(paths[n], dir, dl);
			paths[n][dl] = ABOX_SEP;
			memcpy(paths[n] + dl + 1, s, sl + 1);
		}
#ifdef _WIN32
		for (e = paths[n]; *e; e++)
			if (*e == '/')
				*e = '\\';
#else
		for (e = paths[n]; *e; e++)
			if (*e == '\\')
				*e = '/';
#endif
		if (abox_file_exists(paths[n]))
			n++;
	}
	fclose(f);
	return n;
}

int abox_disc_set(const char *game_path, char paths[][ABOX_PATH_MAX], int max, int *current)
{
	char dir[ABOX_PATH_MAX], parent[ABOX_PATH_MAX], pattern[ABOX_PATH_MAX], other[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	const char *base = last_sep(game_path), *folder;
	int numbers[ABOX_MAX_DISCS], n = 0, mine = 0, i, j;
	DIR *d;
	struct dirent *e;

	*current = 0;
	base = base ? base + 1 : game_path;
	if (max < 1)
		return 0;
	snprintf(paths[0], ABOX_PATH_MAX, "%s", game_path);
	if (max > ABOX_MAX_DISCS)
		max = ABOX_MAX_DISCS;
	snprintf(dir, sizeof(dir), "%.*s", (int)(base - game_path), game_path);

	/*1. Discs side by side: "Game (Disk 1).adf", "Game (Disk 2).adf"*/
	if (!disc_pattern(base, pattern, sizeof(pattern), &mine) && (d = opendir(dir[0] ? dir : ".")) != NULL)
	{
		int num;
		while ((e = readdir(d)) != NULL)
			if (is_disc_file(e->d_name) && !disc_pattern(e->d_name, other, sizeof(other), &num) &&
			    !strcmp(other, pattern) &&
			    snprintf(path, sizeof(path), "%s%s", dir, e->d_name) < (int)sizeof(path))
				add_disc(paths, numbers, &n, max, path, num);
		closedir(d);
	}

	/*2. Each disc in its own folder: "Game (Disk 1)\..." and "Game (Disk 2)\..."
	  (how TOSEC and No-Intro sets are often unpacked)*/
	if (n < 2 && dir[0])
	{
		size_t len = strlen(dir);
		int dmine;
		snprintf(parent, sizeof(parent), "%s", dir);
		while (len && (parent[len - 1] == '/' || parent[len - 1] == '\\'))
			parent[--len] = 0;
		folder = last_sep(parent);
		folder = folder ? folder + 1 : parent;
		if (!disc_pattern(folder, pattern, sizeof(pattern), &dmine))
		{
			char up[ABOX_PATH_MAX];
			int num;
			snprintf(up, sizeof(up), "%.*s", (int)(folder - parent), parent);
			n = 0;
			mine = dmine;
			if ((d = opendir(up[0] ? up : ".")) != NULL)
			{
				while ((e = readdir(d)) != NULL)
				{
					char sub[ABOX_PATH_MAX];
					if (e->d_name[0] == '.' || disc_pattern(e->d_name, other, sizeof(other), &num) ||
					    strcmp(other, pattern) ||
					    snprintf(sub, sizeof(sub), "%s%s", up, e->d_name) >= (int)sizeof(sub) || !is_dir_path(sub))
						continue;
					if (num == dmine)
						add_disc(paths, numbers, &n, max, game_path, num);
					else if (!disc_in_folder(sub, pattern, path, sizeof(path)))
						add_disc(paths, numbers, &n, max, path, num);
				}
				closedir(d);
			}
		}
	}

	/*in disc order*/
	for (i = 1; i < n; i++)
		for (j = i; j > 0 && numbers[j - 1] > numbers[j]; j--)
		{
			char tmp[ABOX_PATH_MAX];
			int t = numbers[j];
			numbers[j] = numbers[j - 1];
			numbers[j - 1] = t;
			memcpy(tmp, paths[j], ABOX_PATH_MAX);
			memcpy(paths[j], paths[j - 1], ABOX_PATH_MAX);
			memcpy(paths[j - 1], tmp, ABOX_PATH_MAX);
		}
	for (i = 0; i < n; i++)
		if (numbers[i] == mine)
			*current = i;
	if (n < 2)
	{
		snprintf(paths[0], ABOX_PATH_MAX, "%s", game_path);
		*current = 0;
		return 1;
	}
	return n;
}

/* --------------------------------------------------------------- save discs */

/*A blank, unformatted 800K floppy (the standard Archimedes double-density
  layout: 80 tracks, 2 sides, 5 x 1K sectors). Games that save to a disc of
  their own format it first; the emulator writes their format to it. (An HFE
  image would also hold non-standard formats, but Arculator doesn't yet
  write formatted tracks back to HFE files.)*/
int abox_make_blank_disc(const char *path)
{
	static const uint8_t zero[1024];
	FILE *f = fopen(path, "wb");
	int c;
	if (!f)
		return -1;
	for (c = 0; c < 800; c++)
		fwrite(zero, 1, sizeof(zero), f);
	return fclose(f) ? -1 : 0;
}

int abox_is_save_disc(const char *path)
{
	const char *base = last_sep(path);
	base = base ? base + 1 : path;
	return !strcmp(base, ABOX_SAVE_DISC_NAME);
}

/* ------------------------------------------------------- hard disc installs */

char abox_install_name[16];
int abox_install_wanted;

/*A RISC OS-safe folder name (letters and digits, at most 10) for a game*/
void abox_install_name_for(const char *title, char *out, size_t size)
{
	size_t o = 0;
	for (; title && *title && o + 1 < size && o < 10; title++)
		if (isalnum((unsigned char)*title))
			out[o++] = *title;
	if (!o && size > 4)
		snprintf(out, size, "Game");
	else
		out[o] = 0;
}

/*user/installs.txt: "<folder> <key>" for each hard disc folder made*/
static int installs_lookup(const char *key, const char *name, char *found, size_t size)
{
	char path[ABOX_PATH_MAX], line[256], n[32], k[200];
	FILE *f;
	int hit = 0;
	abox_user_path(path, sizeof(path), "installs.txt");
	f = fopen(path, "rt");
	if (!f)
		return 0;
	while (!hit && fgets(line, sizeof(line), f))
	{
		if (sscanf(line, "%31s %199s", n, k) != 2)
			continue;
		if (key && !strcmp(k, key))
			hit = 1, snprintf(found, size, "%s", n);
		else if (name && !strcasecmp(n, name))
			hit = 2, snprintf(found, size, "%s", k);
	}
	fclose(f);
	return hit;
}

static void installs_add(const char *name, const char *key)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	abox_user_path(path, sizeof(path), "installs.txt");
	f = fopen(path, "at");
	if (f)
	{
		fprintf(f, "%s %s\n", name, key);
		fclose(f);
	}
}

/*1 if a folder holds an application other than app (and not app itself)*/
static int folder_is_another_game(const char *dir, const char *app)
{
	DIR *d;
	struct dirent *e;
	int other = 0, mine = 0;
	char want[64];
	const char *leaf = strrchr(app, '.');
	snprintf(want, sizeof(want), "%s", leaf ? leaf + 1 : app);
	if (!want[0])
		return 0; /*not known: an existing folder is taken as this game's*/
	d = opendir(dir);
	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL)
	{
		if (e->d_name[0] != '!')
			continue;
		if (!strncasecmp(e->d_name, want, strlen(want)) && (!e->d_name[strlen(want)] || e->d_name[strlen(want)] == ','))
			mine = 1;
		else if (strcasecmp(e->d_name, "!Boot") && strcasecmp(e->d_name, "!System") && strcasecmp(e->d_name, "!Help"))
			other = 1;
	}
	closedir(d);
	return other && !mine;
}

void abox_install_name_claim(const char *key, const char *app)
{
	char base[16], cand[16], found[200], rel[64], dir[ABOX_PATH_MAX];
	int n;
	if (!key || !key[0] || strpbrk(key, " \t\r\n") || !abox_install_name[0])
		return;
	if (installs_lookup(key, NULL, found, sizeof(found)) == 1 && strlen(found) < sizeof(abox_install_name))
	{
		memcpy(abox_install_name, found, strlen(found) + 1); /*fits: checked above*/
		return;
	}
	snprintf(base, sizeof(base), "%s", abox_install_name);
	for (n = 1; n <= 9; n++)
	{
		if (n == 1)
			snprintf(cand, sizeof(cand), "%s", base);
		else
			snprintf(cand, sizeof(cand), "%.9s%d", base, n);
		if (installs_lookup(NULL, cand, found, sizeof(found)) == 2)
			continue; /*another copy's folder*/
		snprintf(rel, sizeof(rel), "hostfs/Games/%s", cand);
		abox_user_path(dir, sizeof(dir), rel);
		/*a folder from before installs.txt: this game's unless it plainly
		  holds another game*/
		if (abox_dir_exists(dir) && folder_is_another_game(dir, app ? app : ""))
			continue;
		snprintf(abox_install_name, sizeof(abox_install_name), "%s", cand);
		installs_add(cand, key);
		return;
	}
}

char abox_companion_lines[512];

void abox_companion_clear(void)
{
	abox_companion_lines[0] = 0;
}

/*The library's file for a database id (user/library-ids.txt: "size date
  id sha1 path"); the first one listed*/
static int library_file_for(const char *id, char *out, size_t size)
{
	char path[ABOX_PATH_MAX], line[ABOX_PATH_MAX + 200], got[128], sum[64];
	long long a, b;
	int pos, found = 0;
	FILE *f;
	abox_user_path(path, sizeof(path), "library-ids.txt");
	f = fopen(path, "rt");
	if (!f)
		return 0;
	while (!found && fgets(line, sizeof(line), f))
	{
		pos = 0;
		if (sscanf(line, "%lld %lld %127s %63s %n", &a, &b, got, sum, &pos) < 4 || !pos || strcmp(got, id))
			continue;
		line[strcspn(line, "\r\n")] = 0;
		if (abox_file_exists(line + pos))
		{
			snprintf(out, size, "%s", line + pos);
			found = 1;
		}
	}
	fclose(f);
	return found;
}

int abox_companion_prepare(const char *id, const char *title)
{
	char saved[sizeof(abox_install_name)], file[ABOX_PATH_MAX], app[96], err[256];
	size_t used = strlen(abox_companion_lines);
	int ok = -1;
	if (!id || !id[0] || !library_file_for(id, file, sizeof(file)))
		return -1;
	memcpy(saved, abox_install_name, sizeof(saved));
	abox_install_name_for(title && title[0] ? title : id, abox_install_name, sizeof(abox_install_name));
	if (!abox_installed_app(app, sizeof(app)))
		abox_install_from_archive(file, err, sizeof(err));
	if (abox_installed_app(app, sizeof(app)))
	{
		snprintf(abox_companion_lines + used, sizeof(abox_companion_lines) - used,
			 "Filer_Boot HostFS:$.Games.%s.%s\n", abox_install_name, app);
		ok = 0;
	}
	memcpy(abox_install_name, saved, sizeof(saved));
	return ok;
}

static void install_dir(char *out, size_t size)
{
	char rel[64];
	snprintf(rel, sizeof(rel), "hostfs/Games/%s", abox_install_name);
	abox_user_path(out, size, rel);
}

/*1 if dir holds a !Run file (any filetype suffix)*/
static int has_run_file(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int found = 0;
	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL && !found)
		if (!strncasecmp(e->d_name, "!Run", 4) && (e->d_name[4] == 0 || e->d_name[4] == ','))
			found = 1;
	closedir(d);
	return found;
}

/*How likely an !App in a game's folder is the game itself (higher is
  better), for archives that hold the game beside its editor*/
static int app_choice_score(const char *name)
{
	static const char *const tools[] = { "ed", "edit", "editor", "design", "designer", "maker", "creator", "setup", "install", "help", "readme", "docs", "manual", NULL };
	const char *n = name[0] == '!' ? name + 1 : name;
	size_t len = strlen(n), k;
	int score = 2;
	for (k = 0; tools[k]; k++)
	{
		size_t t = strlen(tools[k]);
		if (len >= t && !strcasecmp(n + len - t, tools[k]))
			score = 0;
	}
	if (abox_install_name[0] && !strncasecmp(n, abox_install_name, len < 4 ? len : 4) && score)
	{
		/*the longer the name it shares with the game's folder, the likelier
		  it's the game: MonopolyDA holds !Monopoly beside !MonoMaps, and
		  ParadoxDem holds !ParaDemo beside !ParaScrap*/
		size_t same = 0;
		while (n[same] && abox_install_name[same] &&
		       tolower((unsigned char)n[same]) == tolower((unsigned char)abox_install_name[same]))
			same++;
		score += 1 + (int)same + 20 * (!strcasecmp(n, abox_install_name));
	}
	return score;
}

/*A name on the PC as RISC OS shows it on HostFS: the PC's "." is RISC
  OS's "/" ("!High.Low" is !High/Low), as "." separates RISC OS folders*/
static void host_leaf_to_riscos(char *s)
{
	for (; *s; s++)
		if (*s == '.')
			*s = '/';
}

/*A HostFS path's part after "HostFS:$." as a path under hostfs/ on the
  PC: RISC OS's "." separates folders and its "/" is the PC's "."*/
static void riscos_to_host_rel(char *rel, size_t from)
{
	for (; rel[from]; from++)
		if (rel[from] == '.')
			rel[from] = '/';
		else if (rel[from] == '/')
			rel[from] = '.';
}

/*The longest application name looked for: RISC OS 3.1's ten letters, or
  more on the Risc PC, whose RISC OS shows HostFS's longer names
  (!StuntDriver)*/
int abox_app_name_max = 10;

int abox_installed_app(char *app, size_t size)
{
	/*RISC OS's own folders that come on game discs: never the game*/
	static const char *const system_dirs[] = { "!System", "!Scrap", "!Boot", "!Fonts", "!Scrap2", "!PlayIt", "!65Host", NULL };
	char dir[ABOX_PATH_MAX];
	DIR *d;
	struct dirent *e;
	int found = 0;

	app[0] = 0;
	if (!abox_install_name[0])
		return 0;
	install_dir(dir, sizeof(dir));
	/*A file inside the game's folder that the game database names
	  ("!penzance.!Run2"): the railway simulations whose !Run opens them in a
	  graphics task window through a module of the time (WindOpen) start
	  their program this way instead, as a full-screen game*/
	if (strchr(abox_boot_run_override, '.') && strlen(abox_boot_run_override) < size)
	{
		char path[ABOX_PATH_MAX], *leaf;
		size_t k, at = strlen(dir);
		if (snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, abox_boot_run_override) < (int)sizeof(path))
		{
			for (k = at + 1; path[k]; k++)
				if (path[k] == '.')
					path[k] = ABOX_SEP;
			leaf = strrchr(path, ABOX_SEP);
			*leaf++ = 0;
			d = opendir(path);
			if (d)
			{
				size_t n = strlen(leaf);
				while ((e = readdir(d)) != NULL && !found)
					if (!strncasecmp(e->d_name, leaf, n) && (e->d_name[n] == 0 || e->d_name[n] == ','))
						found = 1;
				closedir(d);
			}
			if (found)
			{
				snprintf(app, size, "%s", abox_boot_run_override);
				return 1;
			}
		}
	}
	d = opendir(dir);
	if (!d)
		return 0;
	int best_score = 0;
	while ((e = readdir(d)) != NULL && found < 2)
	{
		char sub[ABOX_PATH_MAX];
		int k, skip = 0;
		if (e->d_name[0] != '!' || strlen(e->d_name) > (size_t)abox_app_name_max ||
		    snprintf(sub, sizeof(sub), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(sub) || !is_dir_path(sub))
			continue;
		for (k = 0; system_dirs[k]; k++)
			skip = skip || !strcasecmp(e->d_name, system_dirs[k]);
		if (skip || !has_run_file(sub))
			continue;
		/*the program the game database names wins; else the first found*/
		if (abox_boot_run_override[0] && !strcasecmp(e->d_name, abox_boot_run_override))
		{
			snprintf(app, size, "%s", e->d_name);
			host_leaf_to_riscos(app);
			found = 2;
		}
		else
		{
			/*else the game rather than its editor: an app named like the
			  game's folder ("Bounder" -> !Bounder, not !BounderEd) wins,
			  and editors and designers (!BM_Design) come last*/
			int score = app_choice_score(e->d_name);
			if (!found || score > best_score)
			{
				snprintf(app, size, "%s", e->d_name);
				host_leaf_to_riscos(app);
				best_score = score;
				found = 1;
			}
		}
	}
	closedir(d);
	if (found)
		return 1;
	/*An !App one folder down, as archives often have it ("Tiles.!Tiles");
	  with a floppy and a hard disc copy, the hard disc one
	  ("HardDisc.!Olympics" rather than "Floppy.Disc-1.!Olympics")*/
	d = opendir(dir);
	if (d)
	{
		int best = 0;
		while ((e = readdir(d)) != NULL)
		{
			char sub[ABOX_PATH_MAX];
			DIR *in;
			struct dirent *f;
			/*(the folder's name can be longer than RISC OS 3.1's ten
			  letters, as HostFS shows it whole: "SuperFoulEgg.!SuperFE")*/
			if (e->d_name[0] == '.' || e->d_name[0] == '!' || strlen(e->d_name) > 40 ||
			    snprintf(sub, sizeof(sub), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(sub) || !is_dir_path(sub))
				continue;
			in = opendir(sub);
			if (!in)
				continue;
			while ((f = readdir(in)) != NULL)
			{
				char app_dir[ABOX_PATH_MAX];
				int score;
				if (f->d_name[0] != '!' || strlen(f->d_name) > (size_t)abox_app_name_max ||
				    snprintf(app_dir, sizeof(app_dir), "%s%c%s", sub, ABOX_SEP, f->d_name) >= (int)sizeof(app_dir) ||
				    !is_dir_path(app_dir) || !has_run_file(app_dir))
					continue;
				/*the program the database names, then the game rather than
				  a tool beside it (Burn_Out.!Burn'Out, not Burn_Out.!SpeedCtrl),
				  then the hard disc copy*/
				score = 1 + (!strncasecmp(e->d_name, "hard", 4) || !strcasecmp(e->d_name, "HD")) +
					2 * app_choice_score(f->d_name) +
					100 * (abox_boot_run_override[0] && !strcasecmp(f->d_name, abox_boot_run_override));
				if (score > best)
				{
					best = score;
					char inner[sizeof(e->d_name)], leaf[sizeof(f->d_name)];
					snprintf(inner, sizeof(inner), "%s", e->d_name);
					snprintf(leaf, sizeof(leaf), "%s", f->d_name);
					host_leaf_to_riscos(inner);
					host_leaf_to_riscos(leaf);
					snprintf(app, size, "%s.%s", inner, leaf);
				}
			}
			closedir(in);
		}
		closedir(d);
		if (best)
			return 1;
	}
	/*No !App: an archive of a program on its own (an absolute file, a BASIC
	  program or an Obey file), at the top or in one folder*/
	{
		static const char *const types[] = { ",ff8", ",ffb", ",feb" };
		int t, level;
		for (t = 0; t < 3 && !found; t++)
			for (level = 0; level < 2 && !found; level++)
			{
				DIR *top = opendir(dir);
				struct dirent *a;
				if (!top)
					return 0;
				while (!found && (a = readdir(top)) != NULL)
				{
					char sub[ABOX_PATH_MAX];
					if (a->d_name[0] == '.')
						continue;
					if (snprintf(sub, sizeof(sub), "%s%c%s", dir, ABOX_SEP, a->d_name) >= (int)sizeof(sub))
						continue;
					if (level == 0)
					{
						size_t n = strlen(a->d_name);
						if (n > 4 && n - 4 < size && !strcasecmp(a->d_name + n - 4, types[t]) && !is_dir_path(sub))
						{
							snprintf(app, size, "%.*s", (int)(n - 4), a->d_name);
							found = 1;
						}
					}
					else if (is_dir_path(sub))
					{
						DIR *in = opendir(sub);
						struct dirent *b;
						while (in && !found && (b = readdir(in)) != NULL)
						{
							size_t n = strlen(b->d_name);
							if (n > 4 && !strcasecmp(b->d_name + n - 4, types[t]) &&
							    strlen(a->d_name) + n - 3 < size)
							{
								snprintf(app, size, "%s.%.*s", a->d_name, (int)(n - 4), b->d_name);
								found = 1;
							}
						}
						if (in)
							closedir(in);
					}
				}
				closedir(top);
			}
	}
	return found != 0;
}

/*An application that only has the high-resolution icons RISC OS 3.5 and
  later look for (!Sprites22): RISC OS 3.1 wants !Sprites, and its !Boot or
  !Run stops with "File '<Obey$Dir>.!Sprites' not found" (Dungeon). A copy
  under the old name, as a player of the time would have made, in the
  applications at the top of the game's folder and one folder down.*/
static void add_old_sprites(const char *dir, int depth)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	if (!d)
		return;
	while ((e = readdir(d)) != NULL)
	{
		char sub[ABOX_PATH_MAX], from[ABOX_PATH_MAX], to[ABOX_PATH_MAX];
		DIR *in;
		struct dirent *f;
		int has22 = 0, has = 0;
		if (e->d_name[0] == '.' || snprintf(sub, sizeof(sub), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(sub) ||
		    !is_dir_path(sub))
			continue;
		if (e->d_name[0] != '!')
		{
			if (depth > 0)
				add_old_sprites(sub, depth - 1);
			continue;
		}
		in = opendir(sub);
		while (in && (f = readdir(in)) != NULL)
		{
			if (!strcasecmp(f->d_name, "!Sprites22,ff9"))
				has22 = 1;
			if (!strncasecmp(f->d_name, "!Sprites", 8) && (f->d_name[8] == 0 || f->d_name[8] == ','))
				has = 1;
		}
		if (in)
			closedir(in);
		if (has22 && !has &&
		    snprintf(from, sizeof(from), "%s%c!Sprites22,ff9", sub, ABOX_SEP) < (int)sizeof(from) &&
		    snprintf(to, sizeof(to), "%s%c!Sprites,ff9", sub, ABOX_SEP) < (int)sizeof(to))
		{
			FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL;
			char buf[8192];
			size_t n;
			while (a && b && (n = fread(buf, 1, sizeof(buf), a)) > 0)
				fwrite(buf, 1, n, b);
			if (a)
				fclose(a);
			if (b)
				fclose(b);
		}
	}
	closedir(d);
}

int abox_install_from_archive(const char *archive, char *err, size_t err_size)
{
	char dir[ABOX_PATH_MAX];
	int n;
	if (!abox_install_name[0])
		return -1;
	install_dir(dir, sizeof(dir));
	n = abox_archive_extract(archive, dir, err, err_size);
	if (n > 0)
		add_old_sprites(dir, 1);
	return n;
}

int abox_install_from_discs(void)
{
	static uint8_t disc[2 * 1024 * 1024];
	char dir[ABOX_PATH_MAX];
	int c, total = 0;

	/*the game's discs only: the last in the list is the blank save disc*/
	int discs = abox_discs.game_count > 0 ? abox_discs.game_count : abox_discs.count - 1;
	if (!abox_install_name[0] || discs < 1)
		return -1;
	install_dir(dir, sizeof(dir));
	for (c = 0; c < discs && c < ABOX_MAX_DISCS; c++)
	{
		FILE *f = fopen(abox_discs.path[c], "rb");
		size_t got;
		int n;
		if (!f)
			return -1;
		got = fread(disc, 1, sizeof(disc), f);
		fclose(f);
		n = abox_adf_extract(disc, got, dir);
		if (n < 0)
			return -1;
		total += n;
	}
	/*A game packed in an ArcFS or Spark archive on its disc (Zelanites on
	  Play It Again Sam 3): early ArcFS can't open it as a folder for the
	  game to run from, so the archive is unpacked into the same folder and
	  the game runs from the hard disc like any other*/
	{
		DIR *d = opendir(dir);
		struct dirent *e;
		while (d && (e = readdir(d)) != NULL)
		{
			char path[ABOX_PATH_MAX], err[96];
			int kind, n;
			if (e->d_name[0] == '.' || snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(path) ||
			    is_dir_path(path))
				continue;
			kind = abox_archive_kind(path);
			if (kind != ABOX_ARCHIVE_ARCFS && kind != ABOX_ARCHIVE_SPARK)
				continue;
			n = abox_archive_extract(path, dir, err, sizeof(err));
			if (n > 0)
				total += n;
		}
		if (d)
			closedir(d);
	}
	return total;
}

/*Starts an application from the desktop the way a real Archimedes does
  when its folder is shown: the Filer "boots" it first (runs its !Boot,
  which often sets the path variables the game needs, such as Flashback:),
  then runs it. A start-up file on HostFS holds the two commands.*/
/*A scratch folder for programs that unpack themselves (CFS-packed games
  such as Moria and Guile stop with "Cfs has no temp directory" without
  one). A disc's own !Scrap, booted afterwards, still takes over.*/
static int disc_has_text(const uint8_t *d, size_t size, const char *text);
/*1 if a small file in the game's hard disc folder (an unpacked archive
  game) holds text, up to a few folders deep*/
static int folder_says(const char *dir, const char *text, int depth)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int found = 0;
	if (!d)
		return 0;
	while (!found && (e = readdir(d)) != NULL)
	{
		char path[ABOX_PATH_MAX];
		FILE *f;
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (depth > 0 && folder_says(path, text, depth - 1))
		{
			found = 1;
			break;
		}
		f = fopen(path, "rb");
		if (f)
		{
			static uint8_t buf[256 * 1024];
			size_t n = fread(buf, 1, sizeof(buf), f);
			fclose(f);
			found = disc_has_text(buf, n, text);
		}
	}
	closedir(d);
	return found;
}
/*A game that loads or makes sprites in the system sprite area, which
  RISC OS 3 leaves empty: by the commands' full names or the short forms
  games use ("*SLO.", "*SG.")*/
static const char *const sprite_commands[] = { "SLOAD ", "*SGET ", "*SNEW", "*SLO.", "*SLOA.", "*SG.", "*SGE.",
	"*SME.", "*SMER.", NULL };
static int folder_uses_sprite_area(const char *dir, int depth)
{
	int k;
	for (k = 0; sprite_commands[k]; k++)
		if (folder_says(dir, sprite_commands[k], depth))
			return 1;
	return 0;
}

/*The leaf names a game *SLOADs (or *SMERGEs): "SLOAD <Phin$Dir>.PHINsprtes"
  gives "PHINsprtes". Found in the small files of its folder.*/
#define SLOAD_NAMES 8
static void sload_names_in(const char *dir, int depth, char names[][32], int *count)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	static uint8_t buf[256 * 1024];
	if (!d)
		return;
	while ((e = readdir(d)) != NULL && *count < SLOAD_NAMES)
	{
		char path[ABOX_PATH_MAX];
		FILE *f;
		size_t n, i;
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (abox_dir_exists(path))
		{
			if (depth > 0)
				sload_names_in(path, depth - 1, names, count);
			continue;
		}
		f = fopen(path, "rb");
		if (!f)
			continue;
		n = fread(buf, 1, sizeof(buf), f);
		fclose(f);
		for (i = 0; i + 6 < n && *count < SLOAD_NAMES; i++)
		{
			size_t k, start, end, leaf;
			/*also the short forms games use: "*SLO. <Obey$Dir>.SUITS3"
			  (Wally Varley's Patience)*/
			if (!strncasecmp((const char *)buf + i, "SLOA.", 5) || !strncasecmp((const char *)buf + i, "SMER.", 5))
				k = i + 5;
			else if (!strncasecmp((const char *)buf + i, "SLO.", 4) || !strncasecmp((const char *)buf + i, "SME.", 4))
				k = i + 4;
			else if (!strncasecmp((const char *)buf + i, "SLOAD", 5) || !strncasecmp((const char *)buf + i, "SMERGE", 6))
			{
				k = i + (toupper(buf[i + 1]) == 'M' ? 6 : 5);
				if (buf[k] != ' ')
					continue;
			}
			else
				continue;
			while (k < n && buf[k] == ' ')
				k++;
			if (k < n && buf[k] == '"')
				k++;
			start = k;
			while (k < n && buf[k] > ' ' && buf[k] != '"' && buf[k] < 127)
				k++;
			end = k;
			for (leaf = start, k = start; k < end; k++)
				if (buf[k] == '.' || buf[k] == ':' || buf[k] == '>')
					leaf = k + 1;
			if (end > leaf && end - leaf < 31)
			{
				memcpy(names[*count], buf + leaf, end - leaf);
				names[(*count)++][end - leaf] = 0;
			}
		}
	}
	closedir(d);
}

/*The biggest of those sprite files in the folder, in KB (0 if none found)*/
static long sloaded_sprites_kb(const char *dir, int depth, char names[][32], int count)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	long best = 0;
	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL)
	{
		char path[ABOX_PATH_MAX];
		size_t len = strcspn(e->d_name, ",");
		int k;
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (abox_dir_exists(path))
		{
			if (depth > 0)
			{
				long sub = sloaded_sprites_kb(path, depth - 1, names, count);
				if (sub > best)
					best = sub;
			}
			continue;
		}
		for (k = 0; k < count; k++)
			if (strlen(names[k]) == len && !strncasecmp(e->d_name, names[k], len))
			{
				FILE *f = fopen(path, "rb");
				if (f)
				{
					long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : 0;
					fclose(f);
					if (size / 1024 + 1 > best)
						best = size / 1024 + 1;
				}
			}
	}
	closedir(d);
	return best;
}

/*The system sprite area a game that *SLOADs its sprites needs: 96K
  (what most asked for), or the game database's sprite_kb, or room for
  the sprite file it loads (Phineas loads 366K), whichever is most; at
  most half the machine's memory or 1MB. "ChangeDynamicArea -SpriteSize"
  sets the size, so it must never be smaller than what was reserved.*/
static long sprite_area_kb(const char *dir)
{
	char names[SLOAD_NAMES][32];
	int count = 0;
	long kb = 96, files = 0;
	if (dir)
	{
		sload_names_in(dir, 3, names, &count);
		if (count)
		{
			files = sloaded_sprites_kb(dir, 3, names, count);
			if (files)
				files += 16;
		}
	}
	if (abox_sprite_kb > kb)
		kb = abox_sprite_kb;
	if (files > kb)
		kb = files;
	/*never so much that the change fails (which would stop the start-up
	  script before the game): at most half the machine's memory, or 1MB*/
	if (abox_machine_running_kb > 0 && kb > abox_machine_running_kb / 2)
		kb = abox_machine_running_kb / 2 > 96 ? abox_machine_running_kb / 2 : 96;
	return kb > 1024 ? 1024 : kb;
}

static int installed_files_say(const char *text)
{
	char dir[ABOX_PATH_MAX];
	install_dir(dir, sizeof(dir));
	return folder_says(dir, text, 3);
}

static const uint8_t *boot_disc;
static char boot_app[96]; /*the disc application that starts (abox_autoboot_command)*/
static size_t boot_disc_size;
int abox_disc_wants_ramdisc(const uint8_t *d, size_t size);
int abox_disc_wants_sprite_area(const uint8_t *d, size_t size);
/*IfThere, the RISC OS command many games' !Run files use ("IfThere
  <file> Then <command> [Else <command>]"): it came with RISC OS 3.5's !Boot,
  not RISC OS 3.1, so those games stopped with "File 'IfThere' not found"
  (Magic Mushrooms, Patience, OpenTTD). Archimedes' Box's own version, a
  452-byte transient utility written for it, put in HostFS:$.Library and
  added to the end of Run$Path, so a real one in the player's !Boot still
  comes first. Its ARM source:
    start:
        stmfd sp!, {r4-r9, lr}
        sub sp, sp, #512
        mov r9, sp              @ name: r9 .. +127 ; command: r9+128 .. +511
        bl skip
        mov r2, r9
        mov r3, #120
    name_loop:
        ldrb r0, [r1]
        cmp r0, #32
        ble name_end
        strb r0, [r2], #1
        add r1, r1, #1
        subs r3, r3, #1
        bne name_loop
        b quiet
    name_end:
        mov r0, #0
        strb r0, [r2]
        bl skip
        @ "then"
        ldrb r0, [r1], #1
        orr r0, r0, #32
        cmp r0, #116
        bne quiet
        ldrb r0, [r1], #1
        orr r0, r0, #32
        cmp r0, #104
        bne quiet
        ldrb r0, [r1], #1
        orr r0, r0, #32
        cmp r0, #101
        bne quiet
        ldrb r0, [r1], #1
        orr r0, r0, #32
        cmp r0, #110
        bne quiet
        ldrb r0, [r1]
        cmp r0, #32
        bne quiet
        bl skip
        mov r4, r1              @ then-command start
        mov r6, #0              @ else-command start (0: none)
        sub r5, r1, #1          @ from the space before it: "Then Else x"
    find_else:
        ldrb r0, [r5]
        cmp r0, #32
        blt found_end
        bne next_char
        ldrb r0, [r5, #1]
        orr r0, r0, #32
        cmp r0, #101
        bne next_char
        ldrb r0, [r5, #2]
        orr r0, r0, #32
        cmp r0, #108
        bne next_char
        ldrb r0, [r5, #3]
        orr r0, r0, #32
        cmp r0, #115
        bne next_char
        ldrb r0, [r5, #4]
        orr r0, r0, #32
        cmp r0, #101
        bne next_char
        ldrb r0, [r5, #5]
        cmp r0, #32
        bgt next_char
        add r6, r5, #5          @ else part (after "else")
        b found_end
    next_char:
        add r5, r5, #1
        b find_else
    found_end:
        @ r5 = end of the then part (kept in r8/r7: OS_File 17 returns
        @ the object's details in r2-r5)
        mov r8, r4
        mov r7, r5
        mov r0, #17
        mov r1, r9
        swi 0x20008             @ XOS_File 17: what is there
        movvs r0, #0
        cmp r0, #0
        beq use_else
        mov r1, r8
        b run
    use_else:
        cmp r6, #0
        beq quiet
        mov r1, r6
        bl skip
        mov r7, #0              @ to the end
    run:
        add r2, r9, #128
        mov r3, #380
    copy_loop:
        cmp r7, #0
        beq copy_any
        cmp r1, r7
        bhs copy_end
    copy_any:
        ldrb r0, [r1], #1
        cmp r0, #32
        blt copy_end
        strb r0, [r2], #1
        subs r3, r3, #1
        bne copy_loop
    copy_end:
        mov r0, #0
        strb r0, [r2]
        add r0, r9, #128
        ldrb r1, [r0]
        cmp r1, #0
        beq quiet               @ nothing to do ("Then Else ...")
        swi 0x20005             @ XOS_CLI
        bvs fail
    quiet:
        add sp, sp, #512
        ldmfd sp!, {r4-r9, lr}
        bics pc, lr, #0x10000000
    fail:
        add sp, sp, #512
        ldmfd sp!, {r4-r9, lr}
        orrs pc, lr, #0x10000000
    skip:
        ldrb r0, [r1]
        cmp r0, #32
        addeq r1, r1, #1
        beq skip
        mov pc, lr
*/
static const uint8_t ifthere_utility[] = {
	0xf0, 0x43, 0x2d, 0xe9, 0x02, 0xdc, 0x4d, 0xe2, 0x0d, 0x90, 0xa0, 0xe1, 0x67, 0x00, 0x00, 0xeb,
	0x09, 0x20, 0xa0, 0xe1, 0x78, 0x30, 0xa0, 0xe3, 0x00, 0x00, 0xd1, 0xe5, 0x20, 0x00, 0x50, 0xe3,
	0x04, 0x00, 0x00, 0xda, 0x01, 0x00, 0xc2, 0xe4, 0x01, 0x10, 0x81, 0xe2, 0x01, 0x30, 0x53, 0xe2,
	0xf8, 0xff, 0xff, 0x1a, 0x57, 0x00, 0x00, 0xea, 0x00, 0x00, 0xa0, 0xe3, 0x00, 0x00, 0xc2, 0xe5,
	0x5a, 0x00, 0x00, 0xeb, 0x01, 0x00, 0xd1, 0xe4, 0x20, 0x00, 0x80, 0xe3, 0x74, 0x00, 0x50, 0xe3,
	0x50, 0x00, 0x00, 0x1a, 0x01, 0x00, 0xd1, 0xe4, 0x20, 0x00, 0x80, 0xe3, 0x68, 0x00, 0x50, 0xe3,
	0x4c, 0x00, 0x00, 0x1a, 0x01, 0x00, 0xd1, 0xe4, 0x20, 0x00, 0x80, 0xe3, 0x65, 0x00, 0x50, 0xe3,
	0x48, 0x00, 0x00, 0x1a, 0x01, 0x00, 0xd1, 0xe4, 0x20, 0x00, 0x80, 0xe3, 0x6e, 0x00, 0x50, 0xe3,
	0x44, 0x00, 0x00, 0x1a, 0x00, 0x00, 0xd1, 0xe5, 0x20, 0x00, 0x50, 0xe3, 0x41, 0x00, 0x00, 0x1a,
	0x46, 0x00, 0x00, 0xeb, 0x01, 0x40, 0xa0, 0xe1, 0x00, 0x60, 0xa0, 0xe3, 0x01, 0x50, 0x41, 0xe2,
	0x00, 0x00, 0xd5, 0xe5, 0x20, 0x00, 0x50, 0xe3, 0x17, 0x00, 0x00, 0xba, 0x14, 0x00, 0x00, 0x1a,
	0x01, 0x00, 0xd5, 0xe5, 0x20, 0x00, 0x80, 0xe3, 0x65, 0x00, 0x50, 0xe3, 0x10, 0x00, 0x00, 0x1a,
	0x02, 0x00, 0xd5, 0xe5, 0x20, 0x00, 0x80, 0xe3, 0x6c, 0x00, 0x50, 0xe3, 0x0c, 0x00, 0x00, 0x1a,
	0x03, 0x00, 0xd5, 0xe5, 0x20, 0x00, 0x80, 0xe3, 0x73, 0x00, 0x50, 0xe3, 0x08, 0x00, 0x00, 0x1a,
	0x04, 0x00, 0xd5, 0xe5, 0x20, 0x00, 0x80, 0xe3, 0x65, 0x00, 0x50, 0xe3, 0x04, 0x00, 0x00, 0x1a,
	0x05, 0x00, 0xd5, 0xe5, 0x20, 0x00, 0x50, 0xe3, 0x01, 0x00, 0x00, 0xca, 0x05, 0x60, 0x85, 0xe2,
	0x01, 0x00, 0x00, 0xea, 0x01, 0x50, 0x85, 0xe2, 0xe4, 0xff, 0xff, 0xea, 0x04, 0x80, 0xa0, 0xe1,
	0x05, 0x70, 0xa0, 0xe1, 0x11, 0x00, 0xa0, 0xe3, 0x09, 0x10, 0xa0, 0xe1, 0x08, 0x00, 0x02, 0xef,
	0x00, 0x00, 0xa0, 0x63, 0x00, 0x00, 0x50, 0xe3, 0x01, 0x00, 0x00, 0x0a, 0x08, 0x10, 0xa0, 0xe1,
	0x04, 0x00, 0x00, 0xea, 0x00, 0x00, 0x56, 0xe3, 0x16, 0x00, 0x00, 0x0a, 0x06, 0x10, 0xa0, 0xe1,
	0x1a, 0x00, 0x00, 0xeb, 0x00, 0x70, 0xa0, 0xe3, 0x80, 0x20, 0x89, 0xe2, 0x5f, 0x3f, 0xa0, 0xe3,
	0x00, 0x00, 0x57, 0xe3, 0x01, 0x00, 0x00, 0x0a, 0x07, 0x00, 0x51, 0xe1, 0x05, 0x00, 0x00, 0x2a,
	0x01, 0x00, 0xd1, 0xe4, 0x20, 0x00, 0x50, 0xe3, 0x02, 0x00, 0x00, 0xba, 0x01, 0x00, 0xc2, 0xe4,
	0x01, 0x30, 0x53, 0xe2, 0xf5, 0xff, 0xff, 0x1a, 0x00, 0x00, 0xa0, 0xe3, 0x00, 0x00, 0xc2, 0xe5,
	0x80, 0x00, 0x89, 0xe2, 0x00, 0x10, 0xd0, 0xe5, 0x00, 0x00, 0x51, 0xe3, 0x01, 0x00, 0x00, 0x0a,
	0x05, 0x00, 0x02, 0xef, 0x02, 0x00, 0x00, 0x6a, 0x02, 0xdc, 0x8d, 0xe2, 0xf0, 0x43, 0xbd, 0xe8,
	0x01, 0xf2, 0xde, 0xe3, 0x02, 0xdc, 0x8d, 0xe2, 0xf0, 0x43, 0xbd, 0xe8, 0x01, 0xf2, 0x9e, 0xe3,
	0x00, 0x00, 0xd1, 0xe5, 0x20, 0x00, 0x50, 0xe3, 0x01, 0x10, 0x81, 0x02, 0xfb, 0xff, 0xff, 0x0a,
	0x0e, 0xf0, 0xa0, 0xe1
};

static void write_ifthere(void)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	abox_user_path(path, sizeof(path), "hostfs/Library");
	abox_mkdir_p(path);
	abox_user_path(path, sizeof(path), "hostfs/Library/IfThere,ffc");
	f = fopen(path, "wb");
	if (!f)
		return;
	fwrite(ifthere_utility, 1, sizeof(ifthere_utility), f);
	fclose(f);
}

static void write_scratch_lines(FILE *f)
{
	char dir[ABOX_PATH_MAX];
	abox_user_path(dir, sizeof(dir), "hostfs/Scrap");
	abox_mkdir_p(dir);
	fprintf(f, "If \"<Wimp$ScrapDir>\" = \"\" Then Set Wimp$ScrapDir HostFS:$.Scrap\n");
	fprintf(f, "If \"<WimpScrap$Dir>\" = \"\" Then Set WimpScrap$Dir HostFS:$.Scrap\n");
	fprintf(f, "If \"<CFSTemp>\" = \"\" Then Set CFSTemp HostFS:$.Scrap\n");
	/*Where programs keep their settings, as the !Boot of RISC OS 3.5 and
	  later set it up (Choices$Write, Choices:): programs written for those
	  save there whatever machine they run on (Scavenger stopped with "Bad
	  file name '.ymbj'"). Kept in the player's user folder.*/
	abox_user_path(dir, sizeof(dir), "hostfs/Choices");
	abox_mkdir_p(dir);
	fprintf(f, "If \"<Choices$Write>\" = \"\" Then Set Choices$Write HostFS:$.Choices\n");
	fprintf(f, "If \"<Choices$Path>\" = \"\" Then Set Choices$Path <Choices$Write>.\n");
	write_ifthere();
	fprintf(f, "Set Run$Path <Run$Path>,HostFS:$.Library.\n");
	/*Programs check for the !System folder every machine had; RISC OS 3.11
	  has what it held in ROM, so an empty one satisfies them. A disc's own
	  !System, booted afterwards, takes over.*/
	/*RISC OS Open's universal !System (added by the player) keeps modules
	  in a folder per RISC OS version (310.Modules, 350.Modules...) and its
	  SysPaths program points System: at the ones this version can use, as
	  the !Boot sequence of a real machine with it would. Games' own !Run
	  files then load what they need from it.*/
	{
		char sp[ABOX_PATH_MAX];
		abox_user_path(sp, sizeof(sp), "hostfs/!System/SysPaths,ffb");
		if (abox_file_exists(sp)) /*on RISC OS 2 it just finds no newer folders*/
		{
			fprintf(f, "If \"<System$Dir>\" = \"\" Then Set System$Dir HostFS:$.!System\n");
			fprintf(f, "If \"<System$Path>\" = \"\" Then Run HostFS:$.!System.SysPaths\n");
			/*...and, as its !Run does on RISC OS 3.1, the newer shared C
			  library: programs built with it stop with "Unknown library
			  chunk" on the ROM's (BHP, Gareth Moore's Connect 4). Not its
			  floating point emulator: games keep the ROM's. Not on a 2MB
			  machine either: the two take about 190K, and older games
			  that need 680K or 800K then don't fit (Diggers, Ground Hog);
			  a game that needs the newer library says so, and is started
			  again on the A5000 (abox_bigger_machine_for)*/
			if (abox_machine_running_ro3)
				fprintf(f, "RMEnsure CallASWI 0.20 RMLoad System:Modules.CallASWI\n");
			/*...and Archimedes' Box's own RO31Compat, which answers RISC OS
			  3.5's OS_ScreenMode for programs built with later libraries
			  ("SWI &65 not known": Pssst, Digger) and lets desktop programs
			  that ask for a newer window manager start ("Bad version number
			  passed to Wimp_Initialise": Scavenger, Kim)*/
			if (abox_machine_running_ro3 && abox_system_module_present("RO31Compat"))
				fprintf(f, "RMEnsure RO31Compat 0 RMLoad System:Modules.RO31Compat\n");
			if (abox_machine_running_ro3 && (abox_machine_running_kb == 0 || abox_machine_running_kb >= 4096))
				fprintf(f, "RMEnsure SharedCLibrary 6.19 RMLoad System:Modules.CLib\n");
		}
	}
	/*!PlayIt, if the player has added it: booted as the desktop would have
	  on a machine of the time, so PlayIt$Path finds its drivers (Mastermind
	  asks for <PlayIt$Path>Standard)*/
	{
		char pb[ABOX_PATH_MAX];
		abox_user_path(pb, sizeof(pb), "hostfs/!PlayIt/!Boot,feb");
		if (abox_file_exists(pb))
		{
			/*a !PlayIt made from PlayIt's modules by an earlier version
			  has no PlayIt:Ensure, which later games run to load the module
			  (Desdemona: "File 'PlayIt:Ensure' not found"): added, where
			  PlayIt$Path looks (the !PlayIt and its Drivers folder)*/
			static const char *const where[] = { "hostfs/!PlayIt/Ensure,feb", "hostfs/!PlayIt/Drivers/Ensure,feb" };
			char ep[ABOX_PATH_MAX], dp[ABOX_PATH_MAX];
			abox_user_path(dp, sizeof(dp), "hostfs/!PlayIt/Drivers");
			abox_user_path(ep, sizeof(ep), "hostfs/!PlayIt/Ensure");
			if (!abox_file_exists(ep))
				for (int k = 0; k < 2; k++)
				{
					abox_user_path(ep, sizeof(ep), where[k]);
					if ((k == 0 || is_dir_path(dp)) && !abox_file_exists(ep))
					{
						FILE *e = fopen(ep, "wb");
						if (e)
						{
							fputs("RMEnsure PlayIt 0 RMLoad <PlayIt$Dir>.PlayIt\n", e);
							fclose(e);
						}
					}
				}
			fprintf(f, "If \"<PlayIt$Dir>\" = \"\" Then Run HostFS:$.!PlayIt.!Boot\n");
		}
		/*!65Host, Acorn's BBC Micro emulator (RISC OS 3's Applications
		  Disc 2), if the player has added it: seen by the desktop, so
		  BBC games run through it find <65Host$Dir> (BBCGames)*/
		abox_user_path(pb, sizeof(pb), "hostfs/!65Host/!Boot,feb");
		if (abox_file_exists(pb))
			fprintf(f, "If \"<65Host$Dir>\" = \"\" Then Run HostFS:$.!65Host.!Boot\n");
	}
	/*a !Fonts the player has added (fonts that aren't in ROM, such as
	  Sassoon from RISC OS's HardDisc4): added to the fonts RISC OS looks
	  through, as a hard disc's !Boot did (Stargate asks for Sassoon.Primary)*/
	{
		char fd[ABOX_PATH_MAX];
		abox_user_path(fd, sizeof(fd), "hostfs/!Fonts");
		if (is_dir_path(fd))
			fprintf(f, "If \"<Fonts$Added>\" = \"\" Then Set Font$Path <Font$Path>,HostFS:$.!Fonts.\nSet Fonts$Added 1\n");
	}
	/*a game ported with UnixLib that keeps its "etc" folder (termcap,
	  passwd) beside it, which UnixLib looks for in $.etc unless UnixFS$/etc
	  says where (NetHack: "Unknown terminal type: acorn12"). Its ReadMe has
	  the player set UnixFS$/etc when it isn't in $.*/
	if (abox_install_name[0])
	{
		char dir[ABOX_PATH_MAX], tc[ABOX_PATH_MAX];
		install_dir(dir, sizeof(dir));
		if (snprintf(tc, sizeof(tc), "%s%cetc%ctermcap", dir, ABOX_SEP, ABOX_SEP) < (int)sizeof(tc) && abox_file_exists(tc))
			fprintf(f, "If \"<UnixFS$/etc>\" = \"\" Then Set UnixFS$/etc HostFS:$.Games.%s.etc\n", abox_install_name);
	}
	/*other programs the game needs beside it (requires.programs)*/
	fputs(abox_companion_lines, f);
	/*a desktop game that needs a particular screen mode (requires.
	  screen_mode): Risk refuses modes with under 256 colours, and the
	  player of the time would have changed mode first*/
	if (abox_boot_wimp_mode >= 0)
		fprintf(f, "WimpMode %d\n", abox_boot_wimp_mode);
	/*modules the game needs from !System loaded first (if the player has
	  them: otherwise the library has already said how to add them)*/
	{
		char list[sizeof(abox_boot_load_modules)], *one = list, *next;
		snprintf(list, sizeof(list), "%s", abox_boot_load_modules);
		for (; one && *one; one = next)
		{
			next = strchr(one, ',');
			if (next)
				*next++ = 0;
			if (abox_system_module_present(one))
				fprintf(f, "RMLoad System:Modules.%s\n", one);
		}
	}
	abox_user_path(dir, sizeof(dir), "hostfs/!System/Modules");
	abox_mkdir_p(dir);
	fprintf(f, "If \"<System$Path>\" = \"\" Then Set System$Path HostFS:$.!System.\n");
	fprintf(f, "If \"<System$Dir>\" = \"\" Then Set System$Dir HostFS:$.!System\n");
	if (abox_disc_wants_ramdisc(boot_disc, boot_disc_size))
		fprintf(f, "ChangeDynamicArea -RamFsSize 128K\n");
	if (abox_disc_wants_sprite_area(boot_disc, boot_disc_size))
		fprintf(f, "ChangeDynamicArea -SpriteSize %ldK\n", sprite_area_kb(NULL));
	else if (!boot_disc && abox_install_name[0])
	{
		char dir[ABOX_PATH_MAX];
		install_dir(dir, sizeof(dir));
		if (folder_uses_sprite_area(dir, 3))
			fprintf(f, "ChangeDynamicArea -SpriteSize %ldK\n", sprite_area_kb(dir));
	}
}

/*Archimedes' Box: Computer Concepts' compressed filing system (CFS), used
  to pack many public-domain games, sets its scratch folder on the RAM disc
  (its !Config ends "%RAM::RamDisc0.$"). With no RAM disc configured it
  stops with "Cfs has no temp directory", so a disc that sets CFS up that way
  gets a small RAM disc. Other games keep all their memory.*/
static int disc_has_text(const uint8_t *d, size_t size, const char *text)
{
	size_t n = strlen(text), i, k;
	if (!d || size < n)
		return 0;
	for (i = 0; i + n <= size; i++)
	{
		for (k = 0; k < n; k++)
			if (tolower(d[i + k]) != tolower((unsigned char)text[k]))
				break;
		if (k == n)
			return 1;
	}
	return 0;
}
/*The size a disc's own start-up asks for with Setspace (a memory-setting
  utility many 4th Dimension and Minerva games carry), "-screen 320": the
  largest number after the option, in KB, or 0*/
static int disc_setspace_kb(const uint8_t *d, size_t size, const char *opt)
{
	size_t n = strlen(opt), i, k;
	int best = 0;
	if (!d || size < n + 1)
		return 0;
	for (i = 0; i + n < size; i++)
	{
		int v = 0, digits = 0;
		for (k = 0; k < n; k++)
			if (tolower(d[i + k]) != tolower((unsigned char)opt[k]))
				break;
		if (k < n)
			continue;
		for (k = i + n; k < size && isdigit(d[k]) && digits < 5; k++, digits++)
			v = v * 10 + (d[k] - '0');
		if (digits && (k >= size || !isdigit(d[k])) && v > best)
			best = v;
	}
	return best;
}

int abox_disc_wants_ramdisc(const uint8_t *d, size_t size)
{
	return disc_has_text(d, size, "Cfssetup") && disc_has_text(d, size, "%RAM:");
}

/*Games that *SLOAD their sprites into the system sprite area, which a
  real machine had configured but the emulated one starts without ("No
  memory in system sprite area"): give them one.*/
int abox_disc_wants_sprite_area(const uint8_t *d, size_t size)
{
	int k;
	if (disc_has_text(d, size, "SpriteLoad "))
		return 1;
	for (k = 0; sprite_commands[k]; k++)
		if (disc_has_text(d, size, sprite_commands[k]))
			return 1;
	return 0;
}

/*A small BASIC program (RISC OS 3's BASIC reads it as text) that starts
  the game and, if the game only puts an icon on the icon bar and waits,
  clicks that icon for the player. It notes the icons already there, runs
  the game, then clicks the first new icon, preferring one named after the
  game (so a helper such as ArcFS isn't chosen). Games that take over the
  screen make no icon, and it gives up after five minutes (slow floppy
  loads). It checks twice a second so it doesn't slow the loading.*/
static const char click_helper[] =
"REM Archimedes' Box: start a game and click its icon-bar icon\n"
"REM Wimp_Poll writes up to 256 bytes (a message such as the one the Wimp\n"
"REM sends when the game's task starts), so b% must hold that much\n"
"DIM b% 256, w% 16384, old%(255), cur%(255)\n"
"ON ERROR ON ERROR OFF:SYS \"XWimp_CloseDown\":END\n"
"SYS \"Wimp_Initialise\",200,&4B534154,\"AboxStart\"\n"
"PROClist(old%())\n"
"IF grow%>0 THEN SYS \"OS_ReadDynamicArea\",2 TO ,s%:IF s%<grow% THEN SYS \"XOS_ChangeDynamicArea\",2,grow%-s%\n"
"IF boot% THEN PROCboot\n"
"OSCLI \"Filer_Run \"+app$\n"
"start%=TIME:last%=0:seen%=-1:done%=FALSE:errs%=0\n"
"SYS \"OS_ReadModeVariable\",-1,11 TO ,,xw%:SYS \"OS_ReadModeVariable\",-1,4 TO ,,xe%\n"
"mid%=((xw%+1)<<xe%) DIV 2:want$=MID$(leaf$,2)\n"
"PROCwait\n"
"SYS \"Wimp_CloseDown\"\n"
"END\n"
"REM the game's !Boot, as the Filer runs it when the disc is opened: an\n"
"REM error in it (Talisman's names a file its disc doesn't have) doesn't\n"
"REM stop the game, as it wouldn't on a real Archimedes\n"
"DEF PROCboot\n"
"LOCAL ERROR\n"
"ON ERROR LOCAL ENDPROC\n"
"OSCLI \"Filer_Boot \"+app$\n"
"ENDPROC\n"
"REM an error while waiting (a game's loader upsetting the Wimp) must not\n"
"REM end the wait\n"
"DEF PROCwait\n"
"LOCAL ERROR\n"
"ON ERROR LOCAL errs%+=1:IF errs%>100 THEN ENDPROC\n"
"REPEAT\n"
"SYS \"Wimp_PollIdle\",0,b%,TIME+50 TO r%\n"
"REM a game that closes the desktop (Zelanites) asks every task to quit:\n"
"REM leave, or the desktop can't close and the game never starts\n"
"IF (r%=17 OR r%=18) AND b%!16=0 THEN done%=TRUE\n"
"IF NOT done% AND TIME-start%<30000 AND TIME-last%>=50 THEN last%=TIME:PROCscan\n"
"UNTIL done% OR TIME-start%>=30000\n"
"ENDPROC\n"
"REM read the whole icon bar in one call: Wimp_GetWindowInfo copies every\n"
"REM icon block, in icon-number order (deleted ones are flagged)\n"
"DEF PROClist(a%())\n"
"LOCAL i%,n%,f%\n"
"FOR i%=0 TO 255:a%(i%)=FALSE:NEXT\n"
"!w%=-2:SYS \"XWimp_GetWindowInfo\",,w% TO ;f%\n"
"IF f% AND 1 THEN ENDPROC\n"
"n%=w%!88:IF n%>256 THEN n%=256\n"
"FOR i%=0 TO n%-1:a%(i%)=(w%!(92+32*i%+16) AND &800000)=0:NEXT\n"
"ENDPROC\n"
"REM the name of icon i% if it's held in the icon itself (an indirected\n"
"REM name lives in the other program's memory, which isn't paged in)\n"
"DEF FNname(i%)\n"
"LOCAL a%,n$,m%\n"
"a%=w%+92+32*i%\n"
"IF (a%!16 AND 3)=0 OR (a%!16 AND &100)<>0 THEN =\"\"\n"
"m%=12:a%+=20\n"
"WHILE m%>0 AND ?a%>32:n$+=CHR$(?a% OR 32):a%+=1:m%-=1:ENDWHILE\n"
"=n$\n"
"DEF PROCscan\n"
"LOCAL i%,n%,pick%,x%,a%\n"
"n%=0:pick%=-1:PROClist(cur%())\n"
"FOR i%=0 TO 255\n"
"IF cur%(i%) AND NOT old%(i%) THEN\n"
"REM only application icons (right half): the left half holds discs and\n"
"REM filing systems, such as an unpacker the game loads first (ArcFS)\n"
"a%=w%+92+32*i%:x%=(a%!0+a%!8) DIV 2\n"
"IF x%>mid% THEN\n"
"n%+=1:nm$=FNname(i%)\n"
"IF pick%<0 THEN pick%=i%\n"
"IF nm$=leaf$ OR (LEN(want$)>2 AND INSTR(nm$,want$)>0) THEN pick%=i%\n"
"ENDIF\n"
"ENDIF\n"
"NEXT\n"
"REM wait until no more icons appear for a second, then click\n"
"IF n%=0 OR n%<>seen% THEN seen%=n%:ENDPROC\n"
"a%=w%+92+32*pick%\n"
"b%!0=(a%!0+a%!8) DIV 2:b%!4=(a%!4+a%!12) DIV 2\n"
"b%!8=4:b%!12=-2:b%!16=pick%\n"
"SYS \"Wimp_SendMessage\",6,b%,-2,pick%\n"
"done%=TRUE\n"
"ENDPROC\n";

int abox_grow_screen_kb;
/*Whether booting an application on HostFS is safe: its !Boot only sets
  things up (the icon, paths), and one that names a file the copy hasn't got
  ("IconSprites <Obey$Dir>.!Sprites" with no !Sprites: Giana Sisters) would
  stop the desktop's start-up file with an error box before the game ever
  ran. A real Filer would show that once and still let the game be run, so
  such a !Boot is skipped and the game is just run.*/
static int hostfs_app_boot_ok(const char *app)
{
	char rel[ABOX_PATH_MAX], dir[ABOX_PATH_MAX], boot[ABOX_PATH_MAX + 16], line[256];
	FILE *f;
	if (strncasecmp(app, "HostFS:$.", 9))
		return 1;
	snprintf(rel, sizeof(rel), "hostfs/%s", app + 9);
	riscos_to_host_rel(rel, 7);
	abox_user_path(dir, sizeof(dir), rel);
	snprintf(boot, sizeof(boot), "%s%c!Boot,feb", dir, ABOX_SEP);
	if (!(f = fopen(boot, "rb")))
		return 1;
	while (fgets(line, sizeof(line), f))
	{
		const char *at = strstr(line, "IconSprites <Obey$Dir>.");
		if (!at)
			at = strstr(line, "iconsprites <Obey$Dir>.");
		if (at)
		{
			char name[64], want[ABOX_PATH_MAX + 80];
			size_t n = strcspn(at + 23, " \r\n\t");
			DIR *d;
			struct dirent *e;
			int found = 0;
			if (n == 0 || n >= sizeof(name))
				continue;
			memcpy(name, at + 23, n);
			name[n] = 0;
			/*the file, with or without its ",ff9" type*/
			snprintf(want, sizeof(want), "%s", name);
			if ((d = opendir(dir)) != NULL)
			{
				while (!found && (e = readdir(d)) != NULL)
				{
					size_t l = strlen(e->d_name);
					found = !strcasecmp(e->d_name, want) ||
						(l == strlen(want) + 4 && e->d_name[l - 4] == ',' && !strncasecmp(e->d_name, want, l - 4));
				}
				closedir(d);
			}
			if (!found)
			{
				fclose(f);
				return 0;
			}
		}
	}
	fclose(f);
	return 1;
}

int abox_write_click_helper(const char *path, const char *app)
{
	const char *leaf = strrchr(app, '.');
	FILE *f = fopen(path, "wb");
	size_t i;
	if (!f)
		return -1;
	leaf = leaf ? leaf + 1 : app;
	fprintf(f, "grow%%=%d\nboot%%=%s\napp$=\"%s\"\nleaf$=\"", abox_grow_screen_kb * 1024,
		hostfs_app_boot_ok(app) ? "TRUE" : "FALSE", app);
	for (i = 0; leaf[i]; i++)
		fputc(tolower((unsigned char)leaf[i]), f);
	fprintf(f, "\"\n%s", click_helper);
	return fclose(f) ? -1 : 0;
}

/*Path variables some games need from the disc's own !System and !Scrap:
  the Filer would have booted them when the disc was opened.*/
/*Only names that are safe to put on a command line*/
static int plain_name(const char *n)
{
	for (; *n; n++)
		if (!isalnum((unsigned char)*n) && !strchr("!_-", *n))
			return 0;
	return 1;
}

/*1 if dir holds a !Boot file (any filetype suffix)*/
static int has_boot_file(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int found = 0;
	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL && !found)
		if (!strncasecmp(e->d_name, "!Boot", 5) && (e->d_name[5] == 0 || e->d_name[5] == ','))
			found = 1;
	closedir(d);
	return found;
}

/*A game copied from several discs onto the hard disc keeps each disc in a
  folder (Birds of War: BirdsOfWar.!BirdOfWar beside BOWSound.!BOW_Sound,
  BOWEra1.!Maps1...). Its player opened those folders, so the Filer booted
  every program in them, and the game finds its other discs through the
  variables their !Boot files set ("Please insert disc 'BOWSound'"
  otherwise). The same here: every other program with a !Boot, at the top
  of the game's folder and one folder down, is booted before the game.*/
static void boot_install_neighbours(FILE *f, const char *app)
{
	char dir[ABOX_PATH_MAX], prefix[96];
	DIR *d;
	struct dirent *e;
	int n = 0;
	snprintf(prefix, sizeof(prefix), "HostFS:$.Games.%s.", abox_install_name);
	if (!abox_install_name[0] || strncasecmp(app, prefix, strlen(prefix)))
		return;
	app += strlen(prefix);
	install_dir(dir, sizeof(dir));
	d = opendir(dir);
	if (!d)
		return;
	while ((e = readdir(d)) != NULL && n < 32)
	{
		char sub[ABOX_PATH_MAX];
		if (e->d_name[0] == '.' || strlen(e->d_name) > 10 || !plain_name(e->d_name) ||
		    snprintf(sub, sizeof(sub), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(sub) || !is_dir_path(sub))
			continue;
		if (e->d_name[0] == '!')
		{
			if (strcasecmp(e->d_name, app) && strcasecmp(e->d_name, "!Boot") && has_boot_file(sub))
			{
				fprintf(f, "Filer_Boot %s%s\n", prefix, e->d_name);
				n++;
			}
			continue;
		}
		{
			DIR *in = opendir(sub);
			struct dirent *g;
			char here[16];
			size_t len = strlen(e->d_name); /*10 at most, checked above*/
			memcpy(here, e->d_name, len);
			here[len] = '.';
			here[len + 1] = 0;
			while (in && (g = readdir(in)) != NULL && n < 32)
			{
				char app_dir[ABOX_PATH_MAX];
				if (g->d_name[0] != '!' || strlen(g->d_name) > 10 || !plain_name(g->d_name) ||
				    !strcasecmp(g->d_name, "!Boot") ||
				    snprintf(app_dir, sizeof(app_dir), "%s%c%s", sub, ABOX_SEP, g->d_name) >= (int)sizeof(app_dir) ||
				    !is_dir_path(app_dir) || !has_boot_file(app_dir))
					continue;
				if (!strncasecmp(app, here, strlen(here)) && !strcasecmp(app + strlen(here), g->d_name))
					continue; /*the game itself: booted as it starts*/
				fprintf(f, "Filer_Boot %s%s.%s\n", prefix, e->d_name, g->d_name);
				n++;
			}
			if (in)
				closedir(in);
		}
	}
	closedir(d);
}

/*Screen memory the game asks for with Setspace -screen (Talisman's
  drawing code writes past an 80K screen), up to 480K*/
static int screen_wanted_kb(void)
{
	int kb = disc_setspace_kb(boot_disc, boot_disc_size, "-screen ");
	return kb > 480 ? 480 : kb < 100 ? 0 : kb;
}

static int desktop_boot_and_run(const char *app, char *cmd, size_t size)
{
	char start[ABOX_PATH_MAX], helper[ABOX_PATH_MAX];
	FILE *f;
	int click;
	abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
	abox_user_path(helper, sizeof(helper), "hostfs/AboxClick,ffb");
	/*Games that check the screen memory before they start ("Program needs
	  at least 160K Screen Memory to Run", "Alone in the Dark needs 84K of
	  screen memory"): the click helper grows the screen area, as a user
	  would by dragging its bar in the Task Manager, just before it starts
	  the game (done earlier, the desktop's mode change shrinks it again)*/
	abox_grow_screen_kb = screen_wanted_kb();
	{
		int wants = disc_has_text(boot_disc, boot_disc_size, "screen memory");
		if (!wants && !strncasecmp(app, "HostFS:$.", 9))
		{
			char rel[ABOX_PATH_MAX], dir[ABOX_PATH_MAX];
			snprintf(rel, sizeof(rel), "hostfs/%s", app + 9);
			riscos_to_host_rel(rel, 7);
			abox_user_path(dir, sizeof(dir), rel);
			wants = folder_says(dir, "screen memory", 2);
		}
		if (wants && abox_grow_screen_kb < 320)
			abox_grow_screen_kb = 320;
	}
	click = !abox_no_icon_click && !abox_write_click_helper(helper, app);
	f = fopen(start, "wb");
	if (!f)
		return -1;
	fprintf(f, "| %s: start the game as the desktop Filer would\n", ABOX_NAME);
	write_scratch_lines(f);
	/*an unpacked archive game on HostFS: look in its own folder*/
	if (!strncasecmp(app, "HostFS:$.", 9))
	{
		char rel[ABOX_PATH_MAX], dir[ABOX_PATH_MAX];
		snprintf(rel, sizeof(rel), "hostfs/%s", app + 9);
		riscos_to_host_rel(rel, 7);
		abox_user_path(dir, sizeof(dir), rel);
		if (!abox_disc_wants_sprite_area(boot_disc, boot_disc_size) && folder_uses_sprite_area(dir, 2))
			fprintf(f, "ChangeDynamicArea -SpriteSize %ldK\n", sprite_area_kb(dir));
		/*a game that keeps things on the RAM disc its player would have
		  configured (Evan R Lewis's MahJong saves the screen there as
		  RAM::RamDisc0.$.Screen): one big enough for a screen*/
		if (!abox_disc_wants_ramdisc(boot_disc, boot_disc_size) &&
		    (folder_says(dir, "RAM::RamDisc0", 2) || folder_says(dir, "RAM::0.$", 2) || folder_says(dir, "RAM:$.", 2)))
			fprintf(f, "ChangeDynamicArea -RamFsSize 192K\n");
		/*a program inside an application ("!penzance.!Run2", named by the
		  game database): its own !Run would have set the current folder
		  to the application first (CHAIN "PZ"). A program on its own, not
		  in an application (an archive of a BASIC game): its folder, where
		  its player would have set the current folder before running it
		  (Bob and Trev's OPENIN "config")*/
		{
			const char *leaf = strrchr(app, '.');
			const char *parent = leaf;
			while (parent > app && parent[-1] != '.')
				parent--;
			if (leaf && parent > app + 9 && (parent[0] == '!' || leaf[1] != '!'))
				fprintf(f, "Dir %.*s\n", (int)(leaf - app), app);
		}
	}
	if (boot_disc && !strncasecmp(app, "adfs::0.$.", 10))
	{
		/*Opening a folder makes the Filer boot every application in it:
		  !System and !Scrap first, then the others (a game's second part,
		  a decompressor such as !Cfs), as on a real Archimedes*/
		static const char *const sys[] = {"!System", "!Scrap"};
		char names[32][11];
		/*...but only when the game is inside an archive: a game that is an
		  ordinary folder on the disc doesn't need it, and an unregistered
		  SparkFS stops with "Press a key to continue" (Guile's 1600K disc)*/
		const int app_is_folder = abox_adf_path_exists(boot_disc, boot_disc_size, app + 10) == 2;
		int k, n = abox_adf_root_names(boot_disc, boot_disc_size, names, 32);
		for (k = 0; k < 2; k++)
			if (abox_adf_path_exists(boot_disc, boot_disc_size, sys[k]) > 0)
				fprintf(f, "Filer_Boot adfs::0.$.%s\n", sys[k]);
		for (k = 0; k < n; k++)
			if (names[k][0] == '!' && strcasecmp(names[k], "!System") && strcasecmp(names[k], "!Scrap") &&
			    strcasecmp(names[k], "!Boot") && strcasecmp(app + 10, names[k]) &&
			    plain_name(names[k]))
			{
				fprintf(f, "Filer_Boot adfs::0.$.%s\n", names[k]);
				/*An archive filing system on the disc (ArcFS, SparkFS) must be
				  running before the game: games packed in an archive, such
				  as cover-disc demos, open the archive as a folder. Run
				  starts it straight away; Filer_Run would only queue it.*/
				if ((!strcasecmp(names[k], "!ArcFS") || !strcasecmp(names[k], "!SparkFS") ||
				     !strcasecmp(names[k], "!SparkPlug")) && !app_is_folder)
					fprintf(f, "Run adfs::0.$.%s\n", names[k]);
			}
	}
	boot_install_neighbours(f, app);
	if (click)
	{
		/*The helper waits as a desktop task until the game's icon turns up
		  (or 5 minutes pass): kept small, so a game that takes the whole
		  machine over (Play It Again Sam 3's Zelanites: "I can't claim
		  enough memory") finds its memory free*/
		fprintf(f, "WimpSlot -min 64K -max 64K\n");
		fprintf(f, "BASIC -quit HostFS:$.AboxClick\n"); /*boots the game first*/
	}
	else
	{
		if (hostfs_app_boot_ok(app))
			fprintf(f, "Filer_Boot %s\n", app);
		fprintf(f, "Filer_Run %s\n", app);
	}
	if (fclose(f))
		return -1;
	snprintf(cmd, size, "desktop -file HostFS:$.AboxStart");
	return 0;
}

/*Builds the auto-boot commands (Obey lines) for a disc image file.*/
char abox_boot_run_override[96];
char abox_launch_choice[96];
char abox_cmdline_card[32];
char abox_copy_about[ABOX_COPY_LINES][72];
int abox_no_icon_click;
int abox_no_jfd_obey;
int abox_jfd_startup;
int abox_os_version = 0x31100;
char abox_boot_commands[1024];
char abox_boot_load_modules[256];
int abox_boot_wimp_mode = -1;
int abox_boot_multisync;

static int ci_prefix(const char *s, const char *p)
{
	for (; *p; s++, p++)
		if (tolower((unsigned char)*s) != tolower((unsigned char)*p))
			return 0;
	return 1;
}

static int name_char(int c) { return isalnum(c) || c == '_' || c == '$'; }

/*The target of a Run: on the floppy, or "Var:rest" for a path variable
  set to the floppy earlier*/
static int floppy_target(const char *t, const char *paths)
{
	const char *colon;
	char name[40], *hit;
	size_t n;
	if (ci_prefix(t, "adfs::0.$."))
		return t[10] != 0;
	colon = strchr(t, ':');
	if (!colon || colon == t || (n = (size_t)(colon - t)) >= sizeof(name) - 1 || !colon[1])
		return 0;
	memcpy(name, t, n);
	name[n] = 0;
	for (size_t c = 0; c < n; c++)
		if (!isalnum((unsigned char)name[c]) && name[c] != '_')
			return 0;
	for (hit = strstr((char *)paths, name); hit; hit = strstr(hit + 1, name))
	{
		size_t len = strlen(name);
		if ((hit == paths || hit[-1] == ' ') && (hit[len] == ' ' || !hit[len]))
			return 1;
	}
	return 0;
}

int abox_boot_line_ok(const char *line, char *paths, size_t paths_size)
{
	const char *c, *arg;
	for (c = line; *c; c++)
		if (!isalnum((unsigned char)*c) && !strchr(" $:._!<>-/", *c))
			return 0;
	if (ci_prefix(line, "SetEval ") || ci_prefix(line, "Set "))
	{
		int eval = ci_prefix(line, "SetEval ");
		char var[40];
		size_t n = 0;
		arg = line + (eval ? 8 : 4);
		while (name_char((unsigned char)arg[n]) && n < sizeof(var) - 1)
			n++;
		if (!n || arg[n] != ' ' || !arg[n + 1])
			return 0;
		memcpy(var, arg, n);
		var[n] = 0;
		arg += n + 1;
		/*nothing that changes how commands, files or the system work*/
		if (ci_prefix(var, "Alias$") || ci_prefix(var, "Run$") || ci_prefix(var, "File$") ||
		    ci_prefix(var, "Obey$") || ci_prefix(var, "Boot$") || ci_prefix(var, "System$") ||
		    ci_prefix(var, "HostFS") || ci_prefix(var, "Wimp$") || ci_prefix(var, "Cli$") ||
		    ci_prefix(var, "Sys$") || ci_prefix(var, "Key$") || strchr(var, '$') == var)
			return 0;
		if (eval)
		{
			if (*arg == '-')
				arg++;
			if (!*arg)
				return 0;
			for (; *arg; arg++)
				if (!isdigit((unsigned char)*arg))
					return 0;
			return 1;
		}
		n = strlen(var);
		if (n > 5 && ci_prefix(var + n - 5, "$Path"))
		{
			/*a path variable must point into the floppy, as one item*/
			if (!ci_prefix(arg, "adfs::0.$.") || strchr(arg, ' ') || strchr(arg, '<') ||
			    arg[strlen(arg) - 1] != '.')
				return 0;
			{
				size_t used = strlen(paths);
				if (used + (n - 5) + 2 > paths_size)
					return 0; /*too many path variables to check: refuse*/
				paths[used] = ' ';
				memcpy(paths + used + 1, var, n - 5);
				paths[used + 1 + (n - 5)] = 0;
			}
			return 1;
		}
		/*other values: plain words and numbers only*/
		for (; *arg; arg++)
			if (!isalnum((unsigned char)*arg) && *arg != '_')
				return 0;
		return 1;
	}
	/*the memory a game's own !Run asks for: "WimpSlot -min 384K -max 384K"
	  (programs that load to fixed addresses quit silently with less)*/
	if (ci_prefix(line, "WimpSlot "))
	{
		const char *w = line + 9;
		int parts = 0;
		while (*w)
		{
			int digits = 0;
			if (ci_prefix(w, "-min "))
				w += 5;
			else if (ci_prefix(w, "-max "))
				w += 5;
			else
				return 0;
			while (isdigit((unsigned char)*w))
				w++, digits++;
			if (!digits || digits > 5 || (*w != 'K' && *w != 'k'))
				return 0;
			w++;
			parts++;
			if (*w == ' ')
				w++;
			else if (*w)
				return 0;
		}
		return parts > 0;
	}
	/*opening a folder on the floppy, for games the player starts from it*/
	if (ci_prefix(line, "Filer_OpenDir "))
	{
		arg = line + 14;
		return ci_prefix(arg, "adfs::0.$") && !strchr(arg, ' ') && !strchr(arg, '<') &&
		       (arg[9] == 0 || arg[9] == '.');
	}
	/*the current folder, a folder on the floppy: a game's own !Run often
	  does "Dir <Obey$Dir>" before loading its files by plain name*/
	if (ci_prefix(line, "Dir "))
	{
		arg = line + 4;
		return ci_prefix(arg, "adfs::0.$") && !strchr(arg, ' ') && !strchr(arg, '<') &&
		       (arg[9] == 0 || arg[9] == '.');
	}
	if (ci_prefix(line, "Filer_Run "))
		arg = line + 10;
	else if (ci_prefix(line, "Filer_Boot "))
		arg = line + 11;
	else if (ci_prefix(line, "Run "))
		arg = line + 4;
	else
		return 0;
	/*one target; Run may carry plain words after it (Code.NoError's command)*/
	{
		char target[160];
		size_t n = strcspn(arg, " ");
		if (!n || n >= sizeof(target))
			return 0;
		memcpy(target, arg, n);
		target[n] = 0;
		if (strchr(target, '<') || strchr(target, '>'))
			return 0;
		if (!floppy_target(target, paths))
			return 0;
		if (arg[n])
		{
			/*"Run X:Code.NoError Run X:Code.Patch1": the second part must be
			  another Run of something on the floppy*/
			if (line[0] == 'F' || line[0] == 'f')
				return 0;
			return abox_boot_line_ok(arg + n + 1, paths, paths_size) && ci_prefix(arg + n + 1, "Run ");
		}
	}
	return 1;
}

/*Is the database's application on this disc? It may be inside an archive
  on the disc (an ArcFS file, which the game opens once ArcFS is running):
  then the archive itself must be there.*/
static int override_on_disc(const uint8_t *disc, size_t got, const char *path)
{
	char part[96];
	char *dot;
	if (abox_adf_path_exists(disc, got, path) > 0)
		return 1;
	snprintf(part, sizeof(part), "%s", path);
	while ((dot = strrchr(part, '.')) != NULL)
	{
		*dot = 0;
		int what = abox_adf_path_exists(disc, got, part);
		if (what == 1 || (strchr(part, '.') && what > 0))
			return 1; /*the archive file itself (Zelanites' disc has one in
				    its root), or a folder holding it*/
	}
	return 0;
}

/*Writes the database's start-up lines to the desktop start file, if every
  line is allowed*/
static int desktop_commands(char *cmd, size_t size)
{
	char start[ABOX_PATH_MAX], paths[256] = "", copy[sizeof(abox_boot_commands)], *line, *next;
	FILE *f;
	snprintf(copy, sizeof(copy), "%s", abox_boot_commands);
	for (line = copy; line && *line; line = next)
	{
		next = strchr(line, '\n');
		if (next)
			*next++ = 0;
		if (!abox_boot_line_ok(line, paths, sizeof(paths)))
			return -1; /*not allowed: use the usual start instead*/
		/*every program or folder the lines name must be on this copy of the
		  disc: copies differ (Guile's 1600K compilation disc has SparkFS
		  where the original has !Cfs), and a missing one is an error box*/
		if (boot_disc)
		{
			const char *at = strstr(line, "adfs::0.$.");
			while (at)
			{
				char target[160];
				size_t n = strcspn(at + 10, " ");
				if (n && n < sizeof(target))
				{
					memcpy(target, at + 10, n);
					target[n] = 0;
					while (n && target[n - 1] == '.') /*a path variable's "!Game."*/
						target[--n] = 0;
					if (n && !override_on_disc(boot_disc, boot_disc_size, target))
						return -1;
				}
				at = strstr(at + 10, "adfs::0.$.");
			}
		}
	}
	abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
	f = fopen(start, "wb");
	if (!f)
		return -1;
	fprintf(f, "| %s: start the game the way its icon bar icon would\n", ABOX_NAME);
	write_scratch_lines(f);
	{
		int kb = screen_wanted_kb();
		char prog[ABOX_PATH_MAX];
		FILE *g;
		abox_user_path(prog, sizeof(prog), "hostfs/AboxScreen,ffb");
		if (kb && (g = fopen(prog, "wb")) != NULL)
		{
			/*the desktop's mode is set by now, so the screen stays grown*/
			fprintf(g, "10SYS \"OS_ReadDynamicArea\",2 TO ,s%%\n"
				   "20IF s%%<%d THEN SYS \"XOS_ChangeDynamicArea\",2,%d-s%%\n", kb * 1024, kb * 1024);
			if (!fclose(g))
				fprintf(f, "BASIC -quit HostFS:$.AboxScreen\n");
		}
	}
	fprintf(f, "%s\n", abox_boot_commands);
	if (fclose(f))
		return -1;
	snprintf(cmd, size, "desktop -file HostFS:$.AboxStart");
	return 0;
}

int abox_disc_file_name(const char *path, char out[11])
{
	uint8_t *data, *adf = NULL;
	size_t got, adf_size = 0;
	long len;
	int r = -1;
	FILE *f;

	out[0] = 0;
	if (!path || !(has_ext(path, "adf") || has_ext(path, "adl") || has_ext(path, "jfd")))
		return -1;
	f = fopen(path, "rb");
	if (!f)
		return -1;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (len <= 0 || len > 8 * 1024 * 1024 || !(data = malloc(len)))
	{
		fclose(f);
		return -1;
	}
	got = fread(data, 1, len, f);
	fclose(f);
	if (has_ext(path, "jfd"))
		adf = abox_jfd_to_adf(data, got, &adf_size);
	r = adf ? abox_adf_disc_name(adf, adf_size, out) : abox_adf_disc_name(data, got, out);
	free(adf);
	free(data);
	return r;
}

/*RISC OS 2 has no HostFS, so no start-up file can be run for it. Instead
  the emulator types this at the desktop's F12 command line, as a player
  would: "Run adfs::0.$.!Game" for an application (its !Run), the program
  itself, or the disc's !Boot. Returns 0 if there is something to type.*/
int abox_ro2_start_line(const char *disc_path, char *out, size_t size)
{
	static uint8_t disc[2 * 1024 * 1024];
	abox_boot_plan_t plan;
	size_t got = 0;
	int kind;
	FILE *f;

	out[0] = 0;
	if (!disc_path || !(has_ext(disc_path, "adf") || has_ext(disc_path, "adl") || has_ext(disc_path, "jfd")))
		return -1;
	f = fopen(disc_path, "rb");
	if (!f)
		return -1;
	got = fread(disc, 1, sizeof(disc), f);
	fclose(f);
	/*a JFD's sectors laid out as a plain disc, to read its catalogue (Fine
	  Racer, a RISC OS 2 game, comes as one)*/
	if (has_ext(disc_path, "jfd"))
	{
		size_t adf_size = 0;
		uint8_t *adf = got ? abox_jfd_to_adf(disc, got, &adf_size) : NULL;
		got = 0;
		if (adf && adf_size <= sizeof(disc))
		{
			memcpy(disc, adf, adf_size);
			got = adf_size;
		}
		free(adf);
		if (!got)
			return -1;
	}
	kind = abox_adf_boot_plan(disc, got, &plan);
	if (abox_boot_run_override[0] && override_on_disc(disc, got, abox_boot_run_override))
		snprintf(out, size, "Run adfs::0.$.%s", abox_boot_run_override);
	else if (kind == ABOX_BOOT_APP || kind == ABOX_BOOT_PROGRAM)
		snprintf(out, size, "Run adfs::0.$.%s", plan.path);
	else if (kind == ABOX_BOOT_DISC)
		snprintf(out, size, "Run adfs::0.$.!Boot");
	return out[0] ? 0 : -1;
}

void abox_autoboot_command(const char *disc_path, char *cmd, size_t size)
{
	/*Developer testing only: ABOX_DEBUG_START names a desktop start file to
	  use as it is*/
	{
		const char *dbg = getenv("ABOX_DEBUG_START");
		if (dbg && dbg[0])
		{
			char start[ABOX_PATH_MAX];
			FILE *in = fopen(dbg, "rb"), *o;
			abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
			o = fopen(start, "wb");
			if (in && o)
			{
				int ch;
				while ((ch = fgetc(in)) != EOF)
					fputc(ch, o);
			}
			if (in)
				fclose(in);
			if (o)
				fclose(o);
			snprintf(cmd, size, "desktop -file HostFS:$.AboxStart");
			return;
		}
	}

	/*A CD-ROM: a single game's CD (the database names its program, or the
	  player picked one) starts that program as a floppy's would, clicking
	  its icon-bar icon when it waits there; anything else (a collection, a
	  magazine CD) opens its top folder on the desktop to choose from*/
	if (abox_is_cd_image(disc_path) && strcmp(abox_launch_choice, "*disc"))
	{
		const char *pick = abox_launch_choice[0] ? abox_launch_choice : abox_boot_run_override;
		if (pick[0] && plain_name(pick))
		{
			char app[160];
			boot_disc = NULL; /*nothing to boot first from a floppy*/
			snprintf(app, sizeof(app), "cdfs::0.$.%s", pick);
			if (!desktop_boot_and_run(app, cmd, size))
				return;
		}
	}
	if (abox_is_cd_image(disc_path))
	{
		char start[ABOX_PATH_MAX];
		FILE *f;
		abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
		f = fopen(start, "wb");
		if (f)
		{
			fprintf(f, "| %s: open the CD-ROM to choose what to run\nFiler_OpenDir CDFS::0.$\n", ABOX_NAME);
			if (!fclose(f))
			{
				snprintf(cmd, size, "desktop -file HostFS:$.AboxStart");
				return;
			}
		}
		snprintf(cmd, size, "desktop filer_opendir cdfs::0.$");
		return;
	}

	static uint8_t disc[2 * 1024 * 1024];
	static char jfd_obey[16 * 1024];
	abox_boot_plan_t plan;
	jfd_obey[0] = 0;
	size_t got = 0;
	int kind = ABOX_BOOT_UNKNOWN;

	if (disc_path && (has_ext(disc_path, "adf") || has_ext(disc_path, "adl")))
	{
		FILE *f = fopen(disc_path, "rb");
		if (f)
		{
			got = fread(disc, 1, sizeof(disc), f);
			fclose(f);
			kind = abox_adf_boot_plan(disc, got, &plan);
		}
	}
	else if (disc_path && has_ext(disc_path, "jfd"))
	{
		/*a JFD's sectors laid out as a plain disc, to read its catalogue*/
		FILE *f = fopen(disc_path, "rb");
		if (f)
		{
			static uint8_t raw[4 * 1024 * 1024];
			size_t n = fread(raw, 1, sizeof(raw), f), adf_size = 0;
			uint8_t *adf;
			fclose(f);
			adf = n ? abox_jfd_to_adf(raw, n, &adf_size) : NULL;
			/*for the games the database says it works better for (or every
			  JFD, for test scripts)*/
			if (n && !abox_no_jfd_obey && (abox_jfd_startup || getenv("ABOX_JFD_OBEY")))
				abox_jfd_boot_obey(raw, n, abox_os_version, jfd_obey, sizeof(jfd_obey));
			if (adf && adf_size <= sizeof(disc))
			{
				memcpy(disc, adf, adf_size);
				got = adf_size;
				kind = abox_adf_boot_plan(disc, got, &plan);
			}
			free(adf);
		}
	}
	boot_disc = got ? disc : NULL;
	boot_disc_size = got;
	/*the application that will run, for the !Run check before it starts*/
	boot_app[0] = 0;
	if (abox_boot_run_override[0] && got && override_on_disc(disc, got, abox_boot_run_override))
		snprintf(boot_app, sizeof(boot_app), "%s", abox_boot_run_override);
	else if (got && kind == ABOX_BOOT_APP)
		snprintf(boot_app, sizeof(boot_app), "%s", plan.path);

	/*Installed to the hard disc: run that copy*/
	{
		char app[96], dir[ABOX_PATH_MAX];
		if (abox_installed_app(app, sizeof(app)))
		{
			char path[160];
			snprintf(path, sizeof(path), "HostFS:$.Games.%s.%s", abox_install_name, app);
			if (desktop_boot_and_run(path, cmd, size))
				snprintf(cmd, size, "desktop filer_run %s", path);
			return;
		}
		/*Needs installing: open the game's hard disc folder beside the
		  disc's installer (a Desktop start-up file runs both)*/
		if (abox_install_wanted == ABOX_INSTALL_DRAG && abox_install_name[0])
		{
			char start[ABOX_PATH_MAX], run[160] = "";
			FILE *f;
			install_dir(dir, sizeof(dir));
			abox_mkdir_p(dir);
			if (abox_boot_run_override[0] && (kind == ABOX_BOOT_UNKNOWN || override_on_disc(disc, got, abox_boot_run_override)))
				snprintf(run, sizeof(run), "Filer_Run adfs::0.$.%s", abox_boot_run_override);
			else if (kind == ABOX_BOOT_APP)
				snprintf(run, sizeof(run), "Filer_Run adfs::0.$.%s", plan.path);
			else
				snprintf(run, sizeof(run), "Filer_OpenDir adfs::0.$");
			abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
			f = fopen(start, "wb");
			if (f)
			{
				fprintf(f, "| %s: install this game to its hard disc folder\n", ABOX_NAME);
				/*the hard disc folder on the right (x y width height, OS units)*/
				fprintf(f, "Filer_OpenDir HostFS:$.Games.%s 680 360 560 420\n%s\n", abox_install_name, run);
				if (!fclose(f))
				{
					snprintf(cmd, size, "desktop -file HostFS:$.AboxStart");
					return;
				}
			}
		}
	}

	/*The library's choice for a magazine disc: open the disc's window on
	  the desktop (so you choose what to run), or run the program chosen*/
	if (!strcmp(abox_launch_choice, "*disc"))
	{
		/*a Desktop start-up file, run once the Filer is going (a command
		  given to *Desktop itself runs before the Filer can open anything)*/
		char start[ABOX_PATH_MAX];
		FILE *f;
		abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
		f = fopen(start, "wb");
		if (f)
		{
			fprintf(f, "| %s: open the disc to choose what to run\nFiler_OpenDir adfs::0.$\n", ABOX_NAME);
			if (!fclose(f))
			{
				snprintf(cmd, size, "desktop -file HostFS:$.AboxStart");
				return;
			}
		}
		snprintf(cmd, size, "desktop filer_opendir adfs::0.$");
		return;
	}
	if (abox_launch_choice[0] && strspn(abox_launch_choice, "!_-abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
				     == strlen(abox_launch_choice))
	{
		char app[160];
		snprintf(app, sizeof(app), "adfs::0.$.%s", abox_launch_choice);
		if (desktop_boot_and_run(app, cmd, size))
			snprintf(cmd, size, "desktop filer_run %s", app);
		return;
	}

	/*The game database can give the start-up lines itself*/
	if (abox_boot_commands[0] && desktop_commands(cmd, size) == 0)
		return;

	/*The game database can name the application, if it's really on this disc*/
	if (abox_boot_run_override[0] &&
	    (kind == ABOX_BOOT_UNKNOWN || override_on_disc(disc, got, abox_boot_run_override)))
	{
		char app[160];
		snprintf(app, sizeof(app), "adfs::0.$.%s", abox_boot_run_override);
		if (desktop_boot_and_run(app, cmd, size))
			snprintf(cmd, size, "desktop filer_run %s", app);
		return;
	}

	/*A JFD disc carries the start-up file JASPP wrote for it (ADFFS reads
	  it): the way the disc is meant to be started, with any patches its
	  protection needs. Run from the command line, as ADFFS does.*/
	if (jfd_obey[0] && getenv("ABOX_JFD_SPOOL"))
	{
		/*test scripts: say each line before it runs*/
		static char traced[32 * 1024];
		char *l = jfd_obey, *e;
		size_t o = 0;
		while (*l && o + 300 < sizeof(traced))
		{
			e = strchr(l, '\n');
			size_t n = e ? (size_t)(e - l) : strlen(l);
			o += (size_t)snprintf(traced + o, sizeof(traced) - o, "Echo > %.*s\n%.*s\n", (int)(n > 60 ? 60 : n), l, (int)n, l);
			l += n + (e ? 1 : 0);
		}
		memcpy(jfd_obey, traced, o < sizeof(jfd_obey) ? o + 1 : sizeof(jfd_obey));
		jfd_obey[sizeof(jfd_obey) - 1] = 0;
	}
	if (jfd_obey[0])
	{
		char path[ABOX_PATH_MAX];
		FILE *f;
		abox_user_path(path, sizeof(path), "hostfs/AboxJFD,feb");
		f = fopen(path, "wb");
		if (f)
		{
			fprintf(f, "| %s: this disc's own start-up file (JASPP's, for ADFFS), for this machine\n%s%s", ABOX_NAME,
				getenv("ABOX_JFD_SPOOL") ? "Spool HostFS:$.JFDLog\n" : "", jfd_obey);
			if (!fclose(f))
			{
				snprintf(cmd, size, "Obey HostFS:$.AboxJFD");
				return;
			}
		}
	}

	switch (kind)
	{
		case ABOX_BOOT_DISC:
		/*What Shift-Break does: the floppy becomes the current directory
		  and its !Boot is run (option 2) or fed to the command line (3)*/
		snprintf(cmd, size, "ADFS\nDir :0.$\n%s :0.$.!Boot",
			 plan.boot_option == 3 ? "Exec" : plan.boot_option == 1 ? "Load" : "Run");
		break;
		case ABOX_BOOT_APP:
		{
			char app[160];
			snprintf(app, sizeof(app), "adfs::0.$.%s", plan.path);
			if (desktop_boot_and_run(app, cmd, size))
				snprintf(cmd, size, "desktop filer_run %s", app);
			else
			{
				/*As the desktop leaves it: drive 0 is the default and no
				  directory is set, so "adfs:$" is whatever disc is in the
				  drive. "Dir :0.$" would tie $ to this disc's name, and a
				  game that asks for disc 2 then keeps looking for disc 1
				  (Son of Gyrinus loads adfs:$.!Gyrn2Mapz after the swap).*/
				char tail[160];
				snprintf(tail, sizeof(tail), "%s", cmd);
				snprintf(cmd, size, "ADFS\nDrive 0\nNoDir\n%s", tail);
			}
		}
		break;
		case ABOX_BOOT_PROGRAM:
		snprintf(cmd, size, "ADFS\nDir :0.$\nRun :0.$.%s", plan.path);
		break;
		case ABOX_BOOT_SHOW:
		snprintf(cmd, size, "desktop filer_opendir adfs::0.$");
		break;
		default:
		/*other formats (HFE, SCP...): the floppy as the current directory,
		  as Shift-Break leaves it (UIM's !Run starts "!UIM" by its leaf
		  name), then the first "!" object*/
		snprintf(cmd, size, "ADFS\nDir :0.$\n%s", ABOX_BOOT_COMMAND);
		break;
	}
}

int abox_prepare_autoboot(const abox_profile_t *profile, const char *program_dir,
			  const char *disc_path, char *err, size_t err_size)
{
	const char *set = abox_cmos_set_name(profile);
	char rel[160], path[ABOX_PATH_MAX];
	uint8_t cmos[256];
	FILE *f;

	if (!set)
	{
		snprintf(err, err_size, "Auto-start needs RISC OS 3; this machine uses %s.", profile ? profile->rom_set : "?");
		return -1;
	}

	/*Start from the machine's own settings so the player's choices are kept*/
	snprintf(rel, sizeof(rel), "cmos/%s.%s.cmos.bin", profile->id, set);
	abox_user_path(path, sizeof(path), rel);
	if (read_cmos_file(path, cmos))
	{
		snprintf(path, sizeof(path), "%scmos%c%s%ccmos.bin", program_dir ? program_dir : "", ABOX_SEP, set, ABOX_SEP);
		if (read_cmos_file(path, cmos))
		{
			snprintf(err, err_size, "Could not read the default machine settings:\n%s", path);
			return -1;
		}
	}
	abox_cmos_enable_hostfs_boot(cmos);
	if (abox_is_cd_image(disc_path))
	{
		uint8_t *b = &cmos[abox_cmos_physical(CMOS_CDFS)];
		if (!(*b & 0x1f))
			*b = (uint8_t)((*b & 0xe0) | 1);
		if (!(*b & 0xe0))
			*b |= 3 << 5;
		cmos[abox_cmos_physical(CMOS_CHECKSUM)] = abox_cmos_checksum(cmos);
	}
	{
		/*Module area and sprite area some games need reserved (in pages)*/
		const int want[2] = { abox_rma_kb, abox_sprite_kb };
		const int where[2] = { CMOS_RMA_SIZE, CMOS_SPRITE_SIZE };
		int k;
		for (k = 0; k < 2; k++)
			if (want[k] > 0 && profile->mem_size_kb > 0)
			{
				int page_kb = profile->mem_size_kb / 128 < 4 ? 4 : profile->mem_size_kb / 128;
				int pages = (want[k] + page_kb - 1) / page_kb;
				uint8_t *b = &cmos[abox_cmos_physical(where[k])];
				if (pages > 127)
					pages = 127;
				if ((*b & 127) < pages)
					*b = (uint8_t)((*b & 128) | pages);
			}
		cmos[abox_cmos_physical(CMOS_CHECKSUM)] = abox_cmos_checksum(cmos);
	}
	/*Games that need the VGA-style modes (25-28: "Modes 21, 27 and 28 are
	  not available"): MonitorType multisync rather than auto, as the
	  player of the time would have configured; the emulated monitor is
	  a multisync one, so they display. Bits 2-6 of VduCMOS (&85).*/
	if (abox_boot_multisync)
	{
		uint8_t *b = &cmos[abox_cmos_physical(0x85)];
		*b = (uint8_t)((*b & ~0x7c) | (1 << 2));
		cmos[abox_cmos_physical(CMOS_CHECKSUM)] = abox_cmos_checksum(cmos);
	}

	snprintf(rel, sizeof(rel), "cmos/%s-autoboot.%s.cmos.bin", profile->id, set);
	abox_user_path(path, sizeof(path), rel);
	f = fopen(path, "wb");
	if (!f || fwrite(cmos, 1, 256, f) != 256)
	{
		if (f)
			fclose(f);
		snprintf(err, err_size, "Could not write the auto-start settings:\n%s", path);
		return -1;
	}
	if (fclose(f))
	{
		snprintf(err, err_size, "Could not write the auto-start settings:\n%s", path);
		return -1;
	}

	abox_user_path(path, sizeof(path), "hostfs");
	if (abox_mkdir_p(path))
	{
		snprintf(err, err_size, "Could not create the HostFS folder:\n%s", path);
		return -1;
	}
	/*",feb" is HostFS's way of giving a host file the RISC OS Obey type*/
	abox_user_path(path, sizeof(path), "hostfs/!Boot,feb");
	f = fopen(path, "wb");
	if (!f)
	{
		snprintf(err, err_size, "Could not write the auto-start file:\n%s", path);
		return -1;
	}
	{
		char cmd[256];
		abox_autoboot_command(disc_path, cmd, sizeof(cmd));
		/*RISC OS line endings are LF; "|" starts a comment in Obey files*/
		fprintf(f, "%s\n", ABOX_BOOT_MARKER);
		/*RISC OS 2 games abbreviate ChannelVoice as "*CH.", which RISC OS 3
		  matches to ChangeDynamicArea ("Bad parameters": Confusion). An
		  alias starting "CH" is matched first, as RISC OS 2 did,*/
		/*only for discs that use it: the alias upsets other games (Super
		  Snail stops with an address exception)*/
		if (disc_has_text(boot_disc, boot_disc_size, "*CH.") ||
		    (abox_install_name[0] && installed_files_say("*CH."))) /*unpacked archives too (BoxIt)*/
			fprintf(f, "Set Alias$CHVoice ChannelVoice %%*0\n");
		fprintf(f, "%s\n", cmd);
	}
	if (fclose(f))
	{
		snprintf(err, err_size, "Could not write the auto-start file:\n%s", path);
		return -1;
	}
	return 0;
}

void abox_remove_autoboot_file(void)
{
	char path[ABOX_PATH_MAX], buf[64];
	size_t n;
	FILE *f;

	abox_user_path(path, sizeof(path), "hostfs/!Boot,feb");
	f = fopen(path, "rb");
	if (!f)
		return;
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;
	if (!strncmp(buf, ABOX_BOOT_MARKER, strlen(ABOX_BOOT_MARKER)) ||
	    !strncmp(buf, ABOX_BOOT_COMMAND, strlen(ABOX_BOOT_COMMAND))) /*0.2.0-dev builds*/
		remove(path);
}

/* ------------------------------------------------------------- fast-forward */

int abox_fast_load = 1;
int abox_cli_fast_load = -1; /*--fast-load (1) / --no-fast-load (0) for this run, -1 if not given*/
static volatile int disc_motor_on = 0;
static volatile int fast_load_budget_ms = 0;

static volatile int drive_busy_ms = 0, busy_drive = 0;

void abox_drive_activity(int drive)
{
	if (drive_busy_ms <= 0)
		fast_load_budget_ms = ABOX_FAST_LOAD_MAX_MS;
	drive_busy_ms = 400;
	busy_drive = drive;
}

int abox_load_drive(void)
{
	if (disc_motor_on)
		return ABOX_DRIVE_FLOPPY;
	return drive_busy_ms > 0 ? busy_drive : 0;
}

void abox_disc_motor_changed(int on)
{
	if (on && !disc_motor_on)
		fast_load_budget_ms = ABOX_FAST_LOAD_MAX_MS;
	disc_motor_on = on ? 1 : 0;
}

/*Any drive running or just used (rewind takes no snapshot then)*/
int abox_drive_busy(void)
{
	return disc_motor_on || drive_busy_ms > 0;
}

abox_turbo_state_t abox_turbo_state(void)
{
	if (abox_turbo_ms > 0)
		return ABOX_TURBO_STARTING;
	if (abox_fast_load && abox_launch_mode != ABOX_LAUNCH_NONE && (disc_motor_on || drive_busy_ms > 0) && fast_load_budget_ms > 0)
		return ABOX_TURBO_LOADING;
	return ABOX_TURBO_OFF;
}

int abox_turbo_progress(void)
{
	int total = abox_boot_ff_ms > 0 ? abox_boot_ff_ms : 1;
	int left = abox_turbo_ms;

	if (left <= 0)
		return 1000;
	if (left > total)
		left = total;
	return (int)(1000LL * (total - left) / total);
}

void abox_turbo_tick(void)
{
	if (abox_turbo_ms > 0)
		abox_turbo_ms -= 10;
	else if ((disc_motor_on || drive_busy_ms > 0) && fast_load_budget_ms > 0)
		fast_load_budget_ms -= 10;
	if (drive_busy_ms > 0)
		drive_busy_ms -= 10;
}

/* -------------------------------------------------------------- portability */

/*Opens a log or dump file inside the program's own folder (user/logs/),
  never the current directory: front ends often start emulators from their
  own folder, and Archimedes' Box keeps everything next to the program.*/
FILE *abox_fopen_log(const char *name, const char *mode)
{
	char path[ABOX_PATH_MAX];

	if (user_dir[0])
	{
		abox_user_path(path, sizeof(path), "logs");
		abox_mkdir_p(path);
		snprintf(path + strlen(path), sizeof(path) - strlen(path), "%c%s", ABOX_SEP, name);
	}
	else
		snprintf(path, sizeof(path), "%s", name);
	return fopen(path, mode);
}

char abox_picture_path[ABOX_PATH_MAX];
volatile int abox_picture_request;
volatile int abox_picture_auto;

void abox_picture_file(const char *title, char *out, size_t size)
{
	char name[96], rel[128];
	size_t n = 0;
	for (; *title && n < sizeof(name) - 1; title++)
	{
		unsigned char c = (unsigned char)*title;
		name[n++] = (isalnum(c) || c == '-' || c == '_' || c == ' ') ? (char)tolower(c) : '_';
	}
	name[n] = 0;
	snprintf(rel, sizeof(rel), "pictures%c%s.bmp", ABOX_SEP, n ? name : "game");
	abox_user_path(out, size, rel);
}

/*What an error message asks of the machine. Games and their !Run files
  say "Application needs at least 2000K to start up" (*WimpSlot), "Not
  enough memory", "No room", or "Bad screen mode" when the machine is too
  small or its RISC OS too old. The answer is the A5000 (RISC OS 3, 4MB)
  from anything smaller or older, then the 8MB A5000 for memory.*/
const char *abox_bigger_machine_for(const char *text, const char *running, int kb, int ro3)
{
	static const char *memory[] = { "needs at least", "requires at least", "not enough memory", "insufficient memory",
		"no room", "out of memory", "not enough application memory", "not enough free memory", "need more memory",
		"needs more memory", "not enough room", "memory is needed", "more memory", NULL };
	static const char *screen[] = { "bad screen mode", "bad mode", "mode not available", "screen mode not available",
		"not enough screen memory", NULL };
	/*a program built with the newer shared C library, which a 2MB machine
	  doesn't load (to leave room for older games)*/
	if (text && strstr(text, "nknown library chunk") && kb > 0 && kb < 4096)
		return "a5000";
	char low[256];
	int k, is_mem = 0, is_screen = 0;
	(void)running;
	if (!text)
		return NULL;
	for (k = 0; text[k] && k < 255; k++)
		low[k] = (char)tolower((unsigned char)text[k]);
	low[k] = 0;
	for (k = 0; memory[k]; k++)
		if (strstr(low, memory[k]))
			is_mem = 1;
	for (k = 0; screen[k]; k++)
		if (strstr(low, screen[k]))
			is_screen = 1;
	if (!is_mem && !is_screen)
		return NULL;
	/*"needs at least 6000K": straight to a machine with room for it (about
	  900K of a machine's memory goes to RISC OS, the screen and modules)*/
	{
		const char *at = strstr(low, "at least ");
		int need = at ? atoi(at + 9) : 0;
		if (need > 0 && strstr(at, "k") && need + 900 > 4096 && kb < 8192)
			return "a5000-8mb";
	}
	if (!ro3 || kb < 4096)
		return "a5000";
	if (is_mem && kb < 8192)
		return "a5000-8mb";
	return NULL;
}

/*Is a module from the RISC OS System resources in the player's !System
  (user/hostfs/!System, which the games see as System:)? name is the path
  under Modules ("ABCLib", "Toolbox.Toolbox"); the leaf is looked for
  anywhere in !System, so the versioned folders of a newer !System
  (!System.310.Modules...) count too. Filetype suffixes (",ffa") are
  ignored.*/
static int find_leaf(const char *dir, const char *leaf, int depth)
{
	DIR *d;
	struct dirent *e;
	int found = 0;
	if (depth > 6 || !(d = opendir(dir)))
		return 0;
	while (!found && (e = readdir(d)) != NULL)
	{
		char path[ABOX_PATH_MAX], base[300];
		size_t n;
		if (e->d_name[0] == '.')
			continue;
		snprintf(base, sizeof(base), "%.255s", e->d_name);
		n = strlen(base);
		if (n > 4 && base[n - 4] == ',')
			base[n - 4] = 0;
		snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name);
		if (!strcasecmp(base, leaf) && !abox_dir_exists(path))
			found = 1;
		else if (abox_dir_exists(path))
			found = find_leaf(path, leaf, depth + 1);
	}
	closedir(d);
	return found;
}

int abox_system_module_present(const char *name)
{
	char dir[ABOX_PATH_MAX];
	const char *leaf = strrchr(name, '.');
	/*"!PlayIt": Rick Hudson's sample player, which some games play their
	  sounds through; added next to !System and booted like it*/
	if (!strcasecmp(name, "!PlayIt"))
	{
		abox_user_path(dir, sizeof(dir), "hostfs/!PlayIt/!Boot,feb");
		return abox_file_exists(dir);
	}
	/*"!65Host": Acorn's BBC Micro emulator, which BBC games run through*/
	if (!strcasecmp(name, "!65Host"))
	{
		abox_user_path(dir, sizeof(dir), "hostfs/!65Host/!Boot,feb");
		return abox_file_exists(dir);
	}
	abox_user_path(dir, sizeof(dir), "hostfs/!System");
	return find_leaf(dir, leaf ? leaf + 1 : name, 0);
}


/*Help strings of the ROM's modules: "Title<tab(s)>1.23 (date)"*/
int abox_rom_module_version(const uint8_t *rom, size_t size, const char *title)
{
	size_t i;
	int best = -1;
	if (!rom)
		return -1;
	for (i = 1; i + 6 < size; i++)
	{
		size_t start = i, j, k = 0;
		char name[32];
		if (rom[i] != '\t')
			continue;
		while (start > 0 && i - start < 30 && (isalnum(rom[start - 1]) || rom[start - 1] == ' ' || rom[start - 1] == '_'))
			start--;
		if (start == i || (start > 0 && rom[start - 1] != 0 && rom[start - 1] != 10))
			continue;
		for (j = start; j < i && k < sizeof(name) - 1; j++)
			if (rom[j] != ' ')
				name[k++] = (char)tolower(rom[j]);
		name[k] = 0;
		/*compare without spaces, ignoring case*/
		{
			char want[32];
			size_t w = 0, t;
			for (t = 0; title[t] && w < sizeof(want) - 1; t++)
				if (title[t] != ' ')
					want[w++] = (char)tolower((unsigned char)title[t]);
			want[w] = 0;
			/*module titles whose help string says something else*/
			{
				static const char *const alias[][2] = { {"sharedclibrary", "clibrary"}, {"clib", "clibrary"},
					{"basic", "bbcbasicv"}, {"draw", "drawingmodule"}, {"drawmod", "drawingmodule"},
					{"spriteextend", "spriteextension"}, {"filtermgr", "filtermanager"},
					{"territorymanager", "territorymgr"}, {"colours", "colourselector"} };
				size_t a;
				for (a = 0; a < sizeof(alias) / sizeof(alias[0]); a++)
					if (!strcmp(want, alias[a][0]))
						snprintf(want, sizeof(want), "%s", alias[a][1]);
			}
			if (strcmp(name, want))
				continue;
		}
		j = i;
		while (j < size && rom[j] == '\t')
			j++;
		if (j + 4 < size && isdigit(rom[j]) && rom[j + 1] == '.' && isdigit(rom[j + 2]) && isdigit(rom[j + 3]))
		{
			int v = (rom[j] - '0') * 100 + (rom[j + 2] - '0') * 10 + (rom[j + 3] - '0');
			if (v > best)
				best = v;
		}
	}
	/*Not by its help string: the module's title itself, which sits just
	  before its help string in the header ("\0ColourTrans\0Colour
	  Selector\t1.07"). Found with no version after it: taken as there.*/
	if (best < 0 && title[0])
	{
		size_t tl = strlen(title);
		for (i = 0; i + tl + 2 < size; i++)
		{
			size_t j;
			if (rom[i] || rom[i + tl + 1] || strncasecmp((const char *)rom + i + 1, title, tl))
				continue;
			best = 999;
			for (j = i + tl + 2; j < size && j < i + tl + 40 && (rom[j] >= 32 || rom[j] == 9); j++)
				if (rom[j - 1] == '\t' || (rom[j - 1] == ' ' && rom[j - 2] != ' '))
					if (j + 3 < size && isdigit(rom[j]) && rom[j + 1] == '.' && isdigit(rom[j + 2]) && isdigit(rom[j + 3]))
					{
						best = (rom[j] - '0') * 100 + (rom[j + 2] - '0') * 10 + (rom[j + 3] - '0');
						break;
					}
			break;
		}
	}
	return best;
}

static int parse_version(const char *v)
{
	int whole = 0, frac = 0, digits = 0;
	while (isdigit((unsigned char)*v))
		whole = whole * 10 + (*v++ - '0');
	if (*v == '.')
		for (v++; isdigit((unsigned char)*v) && digits < 2; v++, digits++)
			frac = frac * 10 + (*v - '0');
	if (digits == 1)
		frac *= 10;
	return whole * 100 + frac;
}

static uint8_t *read_rom_folder(const char *rom_dir, size_t *size)
{
	DIR *d = opendir(rom_dir);
	struct dirent *e;
	uint8_t *all = NULL;
	*size = 0;
	if (!d)
		return NULL;
	while ((e = readdir(d)) != NULL)
	{
		char path[ABOX_PATH_MAX];
		FILE *f;
		long len;
		uint8_t *more;
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "%s%c%s", rom_dir, ABOX_SEP, e->d_name);
		if (abox_dir_exists(path) || !(f = fopen(path, "rb")))
			continue;
		fseek(f, 0, SEEK_END);
		len = ftell(f);
		fseek(f, 0, SEEK_SET);
		if (len > 0 && len <= 8 * 1024 * 1024 && (more = realloc(all, *size + len)))
		{
			all = more;
			*size += fread(all + *size, 1, len, f);
		}
		fclose(f);
	}
	closedir(d);
	return all;
}

int abox_run_file_missing_modules(const char *rom_dir, char *out, size_t size)
{
	static char text[16 * 1024];
	char path[160];
	long len;
	uint8_t *rom = NULL;
	size_t rom_size = 0;
	int missing = 0;
	char *line, *next;

	out[0] = 0;
	if (!boot_disc || !boot_app[0])
		return 0;
	snprintf(path, sizeof(path), "%s.!Run", boot_app);
	if ((len = abox_adf_read_file(boot_disc, boot_disc_size, path, text, sizeof(text) - 1)) <= 0)
		return 0;
	text[len] = 0;
	for (line = text; line && *line; line = next)
	{
		char low[256], *m, title[40] = "", mod[40];
		int want = 0, k;
		size_t n;
		next = strpbrk(line, "\n\r");
		if (next)
			*next++ = 0;
		for (k = 0; line[k] && k < 255; k++)
			low[k] = (char)tolower((unsigned char)line[k]);
		low[k] = 0;
		if (!(m = strstr(low, "system:modules.")) && !(m = strstr(low, "<system$dir>.modules.")))
			continue;
		m = strstr(m, "modules.") + 8;
		n = strcspn(m, " \t\"");
		if (!n || n >= sizeof(mod))
			continue;
		memcpy(mod, line + (m - low), n);
		mod[n] = 0;
		/*"RMEnsure <title> <version> RMLoad System:Modules.<file>"*/
		{
			const char *t = low;
			while (*t == ' ' || *t == '|' || *t == '*')
				t++;
			if (!strncmp(t, "rmensure", 8))
			{
				char vers[16] = "";
				const char *orig = line + (t - low) + 8;
				if (sscanf(orig, " %39s %15s", title, vers) >= 1)
					want = parse_version(vers);
			}
		}
		if (!rom)
			rom = read_rom_folder(rom_dir, &rom_size);
		{
			const char *leaf = strrchr(mod, '.');
			const char *name = title[0] ? title : (leaf ? leaf + 1 : mod);
			int have = abox_rom_module_version(rom, rom_size, name);
			char on_disc[200];
			if (have >= 0 && have >= want)
				continue;
			/*the disc's own !System has it*/
			snprintf(on_disc, sizeof(on_disc), "!System.Modules.%s", mod);
			if (abox_adf_path_exists(boot_disc, boot_disc_size, on_disc) > 0)
				continue;
			snprintf(on_disc, sizeof(on_disc), "!System.310.Modules.%s", mod);
			if (abox_adf_path_exists(boot_disc, boot_disc_size, on_disc) > 0)
				continue;
			if (abox_system_module_present(mod) || strstr(out, mod))
				continue;
		}
		{
			size_t l = strlen(out);
			snprintf(out + l, size - l, "%s%s", missing ? ", " : "", mod);
			missing++;
		}
	}
	free(rom);
	return missing;
}

/*Plain text from a RISC OS text file: tabs to spaces, CR/LF line ends,
  other control codes dropped; wrapped at ABOX_HELP_WIDTH on spaces.*/
static int help_add_text(const char *t, long len)
{
	char line[512];
	int ll = 0, blank = 0;
	long i;
	for (i = 0; i <= len && abox_help_count < ABOX_HELP_LINES; i++)
	{
		unsigned char c = i < len ? (unsigned char)t[i] : '\n';
		if (c == '\r' && i + 1 < len && t[i + 1] == '\n')
			continue;
		if (c == '\n' || c == '\r')
		{
			line[ll] = 0;
			while (ll > 0 && line[ll - 1] == ' ')
				line[--ll] = 0;
			if (!ll)
			{
				if (!blank && abox_help_count)
					abox_help_text[abox_help_count++][0] = 0;
				blank = 1;
			}
			else
			{
				/*wrap on spaces*/
				const char *p = line;
				blank = 0;
				while (*p && abox_help_count < ABOX_HELP_LINES)
				{
					size_t n = strlen(p), cut = n;
					if (n > ABOX_HELP_WIDTH)
					{
						cut = ABOX_HELP_WIDTH;
						while (cut > 20 && p[cut] != ' ')
							cut--;
						if (p[cut] != ' ')
							cut = ABOX_HELP_WIDTH;
					}
					snprintf(abox_help_text[abox_help_count++], ABOX_HELP_WIDTH + 1, "%.*s", (int)cut, p);
					p += cut;
					while (*p == ' ')
						p++;
				}
			}
			ll = 0;
			continue;
		}
		if (c == '\t')
		{
			do
				line[ll++] = ' ';
			while (ll % 8 && ll < (int)sizeof(line) - 1);
			continue;
		}
		if (c < 32 || c == 127)
			continue;
		if (ll < (int)sizeof(line) - 1)
			line[ll++] = (char)c;
	}
	return abox_help_count;
}

/*Looks like text a person wrote: mostly printable, with spaces*/
static int looks_like_text(const char *t, long len)
{
	long i, printable = 0, spaces = 0;
	if (len < 40)
		return 0;
	for (i = 0; i < len; i++)
	{
		unsigned char c = (unsigned char)t[i];
		if ((c >= 32 && c < 127) || c == '\n' || c == '\r' || c == '\t' || c >= 160)
			printable++;
		if (c == ' ')
			spaces++;
	}
	return printable * 100 / len >= 95 && spaces * 100 / len >= 5;
}

int abox_read_disc_instructions(void)
{
	static char text[64 * 1024];
	static const char *const names[] = { "!Help", "Help", "ReadMe", "Read_Me", "Instruct", "Instructions", "Docs",
		"Manual", "Info", "!ReadMe", NULL };
	char path[200];
	int k, pass;

	abox_help_count = 0;
	abox_help_file[0] = 0;
	if (!boot_disc)
		return 0;
	/*the application's own first, then the disc's*/
	for (pass = 0; pass < 2 && !abox_help_count; pass++)
	{
		if (pass == 0 && !boot_app[0])
			continue;
		for (k = 0; names[k] && !abox_help_count; k++)
		{
			long len;
			int type;
			if (pass == 0)
				snprintf(path, sizeof(path), "%s.%s", boot_app, names[k]);
			else
				snprintf(path, sizeof(path), "%s", names[k]);
			type = abox_adf_file_type(boot_disc, boot_disc_size, path);
			/*text files, and untyped ones that read as text (not Obey
			  files, programs or pictures)*/
			if (type != 0xfff && type != 0xffd && type != -1)
				continue;
			len = abox_adf_read_file(boot_disc, boot_disc_size, path, text, sizeof(text));
			if (len <= 0 || !looks_like_text(text, len))
				continue;
			help_add_text(text, len);
			snprintf(abox_help_file, sizeof(abox_help_file), "%.63s", path);
		}
	}
	/*no trailing blank line*/
	while (abox_help_count > 0 && !abox_help_text[abox_help_count - 1][0])
		abox_help_count--;
	return abox_help_count;
}

/*INKEY numbers (the key number for OS_Byte 129, -1-n) to the Controls
  window's key names; NULL for keys a controller layout doesn't use*/
static const char *const inkey_names[128] = {
	"Left Shift", "Left Ctrl", "Left Alt", "Left Shift", "Left Ctrl", "Left Alt", "Right Shift", "Right Ctrl", "Right Alt",
	"Mouse Select", "Mouse Menu", "Mouse Adjust", 0, 0, 0, 0,
	"Q", "3", "4", "5", "F4", "8", "F7", "-", 0, "Left", "Keypad 6", "Keypad 7", "F11", "F12", "F10", 0,
	0, "W", "E", "T", "7", "I", "9", "0", 0, "Down", "Keypad 8", "Keypad 9", 0, "`", 0, "Backspace",
	"1", "2", "D", "R", "6", "U", "O", "P", "[", "Up", "Keypad +", "Keypad -", "Keypad Enter", "Insert", "Home", "PageUp",
	0, "A", "X", "F", "Y", "J", "K", 0, 0, "Return", "Keypad /", 0, "Keypad .", 0, "PageDown", "'",
	0, "S", "C", "G", "H", "N", "L", ";", "]", "Delete", 0, "Keypad *", 0, "=", "\\", 0,
	"Tab", "Z", "Space", "V", "B", "M", ",", ".", "/", "End", "Keypad 0", "Keypad 1", "Keypad 3", 0, 0, 0,
	"Escape", "F1", "F2", "F3", "F5", "F6", "F8", "F9", 0, "Right", "Keypad 4", "Keypad 5", "Keypad 2", 0, 0, 0 };

void abox_keys_read_reset(void)
{
	memset(abox_keys_read_count, 0, sizeof(abox_keys_read_count));
}

int abox_keys_read_names(char names[][24], int max)
{
	unsigned c[128], best = 0;
	int k, n = 0;
	memcpy(c, abox_keys_read_count, sizeof(c));
	for (k = 0; k < 128; k++)
		if (inkey_names[k] && c[k] > best)
			best = c[k];
	/*a game's own controls are checked again and again; a key checked a
	  few times (a "press any key" sweep, a loader) isn't one*/
	while (n < max && best >= 50)
	{
		int top = -1, d;
		for (k = 0; k < 128; k++)
			if (inkey_names[k] && c[k] && (top < 0 || c[k] > c[top]))
				top = k;
		if (top < 0 || c[top] * 20 < best || c[top] < 50)
			break;
		for (d = 0; d < n && strcmp(names[d], inkey_names[top]); d++)
			;
		if (d == n && strcmp(inkey_names[top], "Escape"))
			snprintf(names[n++], 24, "%s", inkey_names[top]);
		c[top] = 0;
	}
	return n;
}

void abox_keys_save(const char *game_id)
{
	char names[16][24], rel[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	int n = abox_keys_read_names(names, 16), k;
	FILE *f;
	if (!game_id || !game_id[0] || n <= 0)
		return;
	abox_user_path(path, sizeof(path), "games");
	abox_mkdir_p(path);
	snprintf(rel, sizeof(rel), "games/%s-keys.txt", game_id);
	abox_user_path(path, sizeof(path), rel);
	if (!(f = fopen(path, "wt")))
		return;
	fprintf(f, "# The keys this game checked most when it last ran, most first\n");
	for (k = 0; k < n; k++)
		fprintf(f, "%s\n", names[k]);
	fclose(f);
}

int abox_keys_load(const char *game_id, char names[][24], int max)
{
	char rel[ABOX_PATH_MAX], path[ABOX_PATH_MAX], line[64];
	int n = 0;
	FILE *f;
	if (!game_id || !game_id[0])
		return 0;
	snprintf(rel, sizeof(rel), "games/%s-keys.txt", game_id);
	abox_user_path(path, sizeof(path), rel);
	if (!(f = fopen(path, "rt")))
		return 0;
	while (n < max && fgets(line, sizeof(line), f))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (line[0] && line[0] != '#')
			snprintf(names[n++], 24, "%.23s", line);
	}
	fclose(f);
	return n;
}

static int key_in(char names[][24], int n, const char *k)
{
	int i;
	for (i = 0; i < n; i++)
		if (!strcmp(names[i], k))
			return i;
	return -1;
}

int abox_keys_suggest(char names[][24], int n, abox_controls_t *c)
{
	static const char *const pairs[][2] = { {"Left", "Right"}, {"Z", "X"}, {"O", "P"}, {",", "."}, {"Keypad 4", "Keypad 6"} };
	static const char *const vpairs[][2] = { {"Up", "Down"}, {"Q", "A"}, {"'", "/"}, {"Keypad 8", "Keypad 2"} };
	static const int fire[] = { ABOX_PAD_A, ABOX_PAD_B, ABOX_PAD_X, ABOX_PAD_Y, ABOX_PAD_RB, ABOX_PAD_LB };
	int used[32] = {0}, k, set = 0, f = 0;
	if (n > 32)
		n = 32;
	for (k = 0; k < (int)(sizeof(pairs) / sizeof(pairs[0])); k++)
	{
		int a = key_in(names, n, pairs[k][0]), b = key_in(names, n, pairs[k][1]);
		if (a >= 0 && b >= 0)
		{
			snprintf(c->action[ABOX_PAD_LEFT], sizeof(c->action[0]), "%s", names[a]);
			snprintf(c->action[ABOX_PAD_RIGHT], sizeof(c->action[0]), "%s", names[b]);
			used[a] = used[b] = 1;
			set += 2;
			break;
		}
	}
	for (k = 0; k < (int)(sizeof(vpairs) / sizeof(vpairs[0])); k++)
	{
		int a = key_in(names, n, vpairs[k][0]), b = key_in(names, n, vpairs[k][1]);
		if (a >= 0 && b >= 0 && !used[a] && !used[b])
		{
			snprintf(c->action[ABOX_PAD_UP], sizeof(c->action[0]), "%s", names[a]);
			snprintf(c->action[ABOX_PAD_DOWN], sizeof(c->action[0]), "%s", names[b]);
			used[a] = used[b] = 1;
			set += 2;
			break;
		}
	}
	/*the rest, most checked first, on the face buttons then the shoulders*/
	for (k = 0; k < n && f < (int)(sizeof(fire) / sizeof(fire[0])); k++)
		if (!used[k])
		{
			snprintf(c->action[fire[f++]], sizeof(c->action[0]), "%s", names[k]);
			used[k] = 1;
			set++;
		}
	return set;
}

/* ---------------------------------------------------------- media pictures */

int abox_game_media_quick(const char *path, int known, int install_wanted)
{
	const char *dot = path ? strrchr(path, '.') : NULL;
	int m = known;
	if (m < 0)
		m = dot && (!strcasecmp(dot, ".iso") || !strcasecmp(dot, ".cdr") || !strcasecmp(dot, ".cue")) ? ABOX_MEDIA_CD
		    : ABOX_MEDIA_FLOPPY;
	if (m == ABOX_MEDIA_FLOPPY && install_wanted)
		m = ABOX_MEDIA_HARD_DISC;
	return m;
}

int abox_game_media(const char *path, int install_wanted)
{
	if (!path || !path[0])
		return ABOX_MEDIA_FLOPPY;
	if (abox_is_cd_image(path) || (abox_is_zip_file(path) && abox_zip_game_is_cd(path)))
		return ABOX_MEDIA_CD;
	if (abox_archive_is_app_game(path))
		return ABOX_MEDIA_FOLDER;
	if (install_wanted)
		return ABOX_MEDIA_HARD_DISC;
	return ABOX_MEDIA_FLOPPY;
}

/* ------------------------------------------- kind of an unrecognised disc */

static int path_has(const char *lower, const char *word)
{
	return strstr(lower, word) != NULL;
}

const char *abox_guess_kind_from_path(const char *path)
{
	char lower[ABOX_PATH_MAX];
	size_t k;
	if (!path)
		return "";
	for (k = 0; path[k] && k < sizeof(lower) - 2; k++)
		lower[k] = path[k] == '\\' ? '/' : (char)tolower((unsigned char)path[k]);
	lower[k] = 0;
	/*system software and ROMs: not something to play*/
	if (path_has(lower, "/roms/") || path_has(lower, "/os/") || path_has(lower, "/podule") ||
	    path_has(lower, "risc os ") || path_has(lower, "riscbsd") || path_has(lower, "netbsd"))
		return "other";
	if (path_has(lower, "magazine") || path_has(lower, "cover cd") || path_has(lower, "cover disc") ||
	    path_has(lower, "coverdisc") || path_has(lower, "acorn user") || path_has(lower, "risc user") ||
	    path_has(lower, "risc world") || path_has(lower, "archimedes world") || path_has(lower, "micro user") ||
	    path_has(lower, "risc domain") || path_has(lower, "/eureka") || path_has(lower, "drag 'n drop") ||
	    path_has(lower, "wrocc"))
		return "magazine";
	if (path_has(lower, "/educational/") || path_has(lower, "/education/"))
		return "educational";
	if (path_has(lower, "/applications/") || path_has(lower, "/utilities/") || path_has(lower, "/apps/"))
		return "application";
	if (path_has(lower, "/demos/"))
		return "demo";
	if (path_has(lower, "/games/"))
		return "game";
	return "";
}
