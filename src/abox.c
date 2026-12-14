/*Archimedes' Box - game-first front end for the Arculator emulator core
  Licensed under GPL v2.0, see COPYING.*/

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define abox_getcwd _getcwd
#define abox_mkdir_one(p) _mkdir(p)
#else
#define abox_mkdir_one(p) mkdir(p, 0755)
#include <unistd.h>
#define abox_getcwd getcwd
#endif
#include "abox.h"

abox_launch_mode_t abox_launch_mode = ABOX_LAUNCH_NONE;
int abox_start_fullscreen = 0;
const abox_profile_t *abox_active_profile = NULL;
int abox_autoboot = 1;
int abox_autoboot_active = 0;
int abox_boot_ff_ms = ABOX_DEFAULT_BOOT_FF_MS;
volatile int abox_turbo_ms = 0;
int abox_experimental_jfd = 0;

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

const abox_profile_t *abox_profile_default(void)
{
	return &profiles[0];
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
	return 0;
}

int abox_is_launchable_file(const char *path)
{
	return abox_is_game_file(path) || (abox_is_zip_file(path) && abox_zip_contains_game(path));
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

int abox_prepare_save_disc(const char *game_path, char *out, size_t out_size,
			   char *err, size_t err_size)
{
	char title[128], folder_name[80], rel[160], dir[ABOX_PATH_MAX];
	const char *file_name;
	uint32_t crc;

	if (abox_crc32_file(game_path, &crc))
	{
		snprintf(err, err_size, "Could not read the game file:\n%s", game_path);
		return -1;
	}
	abox_display_name(game_path, title, sizeof(title));
	safe_folder_name(title, folder_name, sizeof(folder_name));
	snprintf(rel, sizeof(rel), "saves/%s-%08X", folder_name, (unsigned)crc);
	abox_user_path(dir, sizeof(dir), rel);
	if (abox_mkdir_p(dir))
	{
		snprintf(err, err_size, "Could not create the save folder:\n%s\nCheck that the %s folder is not read-only.", dir, ABOX_NAME);
		return -1;
	}

	if (abox_is_zip_file(game_path))
	{
		/*Unzip on first launch; afterwards reuse the unzipped copy (it holds the saves)*/
		if (find_game_in_dir(dir, out, out_size) == 0)
			return 0;
		return abox_zip_extract_game(game_path, dir, out, out_size, err, err_size);
	}

	file_name = last_sep(game_path);
	file_name = file_name ? file_name + 1 : game_path;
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
			fprintf(f, "Original game file: %s\nCRC-32: %08X\n", game_path, (unsigned)crc);
			fclose(f);
		}
	}
	return 0;
}

/* ----------------------------------------------------------------- library */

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
	list->count++;
	return 0;
}

#define ABOX_SCAN_MAX_DEPTH 8
#define ABOX_SCAN_MAX_GAMES 50000

static int scan_dir(const char *dir, abox_game_list_t *list, int depth)
{
	DIR *d;
	struct dirent *e;
	int added = 0;
	size_t dir_len = strlen(dir);
	int has_sep = dir_len && (dir[dir_len - 1] == '/' || dir[dir_len - 1] == '\\');

	if (depth > ABOX_SCAN_MAX_DEPTH)
		return 0;
	d = opendir(dir);
	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL && list->count < ABOX_SCAN_MAX_GAMES)
	{
		char path[ABOX_PATH_MAX];

		if (e->d_name[0] == '.') /*".", ".." and hidden folders*/
			continue;
		if (snprintf(path, sizeof(path), "%s%s%s", dir, has_sep ? "" : (char[]){ABOX_SEP, 0}, e->d_name) >= (int)sizeof(path))
			continue;
		if (abox_dir_exists(path))
			added += scan_dir(path, list, depth + 1);
		else if ((abox_is_game_file(path) || (abox_is_zip_file(path) && abox_zip_contains_game(path))) &&
			 !list_add(list, path))
			added++;
	}
	closedir(d);
	return added;
}

int abox_scan_folder(const char *dir, abox_game_list_t *list)
{
	if (!dir || !list)
		return 0;
	return scan_dir(dir, list, 0);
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
	fprintf(f, "disc_name_0 = %s\n", game_path);
	fprintf(f, "mem_size = %d\n", profile->mem_size_kb);
	fprintf(f, "cpu_type = %d\n", profile->cpu_type);
	fprintf(f, "memc_type = %d\n", profile->memc_type);
	fprintf(f, "fpa = 0\n");
	fprintf(f, "fpu_type = %d\n", profile->fpu_type);
	fprintf(f, "fdc_type = %d\n", profile->fdc_type);
	fprintf(f, "st506_present = %d\n", profile->st506_present);
	fprintf(f, "rom_set = %s\n", profile->rom_set);
	fprintf(f, "monitor_type = %s\n", profile->monitor_type);
	if (profile->joystick_if[0])
		fprintf(f, "joystick_if = %s\n", profile->joystick_if);
	/*Arculator's support ROM (roms/arcrom_ext) provides HostFS, which a later
	  milestone uses to auto-start games. It is a built-in ROM area, not a
	  podule, so no podule slot is needed.*/
	fprintf(f, "support_rom_enabled = 1\n");
	fprintf(f, "renderer_driver = auto\n");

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

int abox_prepare_autoboot(const abox_profile_t *profile, const char *program_dir,
			  char *err, size_t err_size)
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
	fprintf(f, "%s\n", ABOX_BOOT_COMMAND); /*RISC OS line ending: LF*/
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
	if (!strncmp(buf, ABOX_BOOT_COMMAND, strlen(ABOX_BOOT_COMMAND)))
		remove(path);
}

/* ------------------------------------------------------------- fast-forward */

void abox_turbo_tick(void)
{
	if (abox_turbo_ms > 0)
		abox_turbo_ms -= 10;
}
