/*Archimedes' Box - automatic RISC OS ROM installation

  Players get ROMs in many shapes: a .7z/.zip/.rar holding the chip files
  (often in a subfolder, next to readme .txt files), loose chip files
  (IC24.ROM ... IC27.ROM), or one combined image. Arculator wants the ROM
  file(s) unpacked in roms/<set>/ and loads every file there in alphabetical
  order, so an archive left in that folder is "loaded" as garbage and the
  machine shows a black screen.

  This module unpacks such files, works out which RISC OS version they are
  from the version string inside the ROM, files them in the right
  roms/<set>/ folder, and moves the archive into roms/_imported/ so it is
  never loaded as ROM data. It runs at start-up, when the library opens and
  for files the player adds with "Add ROM..." or by dragging them onto the
  library.

  Licensed under GPL v2.0, see COPYING.*/

#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <archive.h>
#include <archive_entry.h>
#ifdef _WIN32
#include <io.h>
#endif
#include "abox.h"

/*Paths here are built with snprintf into ABOX_PATH_MAX buffers; an
  over-long path is simply cut short, the file then can't be opened, and the
  ROM is reported as not installed.*/
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif

#define ROM_MAX_FILES 16
#define ROM_MAX_TOTAL (4 * 1024 * 1024)

typedef struct rom_file_t
{
	char name[256];
	uint8_t *data;
	size_t size;
} rom_file_t;

typedef struct rom_group_t
{
	rom_file_t files[ROM_MAX_FILES];
	int count;
	size_t total;
} rom_group_t;

static const char *ext_of(const char *name)
{
	const char *dot = strrchr(name, '.');
	const char *sep1 = strrchr(name, '/'), *sep2 = strrchr(name, '\\');
	if (!dot || (sep1 && sep1 > dot) || (sep2 && sep2 > dot))
		return "";
	return dot + 1;
}

static int ext_in(const char *name, const char *const *list)
{
	const char *ext = ext_of(name);
	for (; *list; list++)
	{
		const char *a = ext, *b = *list;
		while (*a && *b && tolower((unsigned char)*a) == *b)
			a++, b++;
		if (!*a && !*b)
			return 1;
	}
	return 0;
}

static const char *const archive_exts[] = { "7z", "zip", "rar", NULL };
static const char *const ignored_exts[] = {
	"txt", "nfo", "diz", "md", "url", "htm", "html", "pdf", "doc", "rtf", "ini", "db",
	"jpg", "jpeg", "png", "gif", "bmp", "ico", "lnk", "sfv", "md5", "sha1", "crc",
	"7z", "zip", "rar", "gz", "tar", "bz2", "xz", "exe", "dll", "cfg", "xml", "json", NULL
};

int abox_rom_is_archive(const char *name)
{
	return ext_in(name, archive_exts);
}

int abox_rom_is_ignored_file(const char *name)
{
	const char *base = name + strlen(name);
	while (base > name && base[-1] != '/' && base[-1] != '\\')
		base--;
	if (!*base || base[0] == '.' || base[0] == '_')
		return 1; /*hidden files, ".", "..", our _imported folder*/
	if (!strcmp(base, "A4 5th Column.rom"))
		return 1; /*loaded separately by Arculator for the A4*/
	return ext_in(base, ignored_exts);
}

/*1 if the data starts like an ARM ROM: a branch, or "LDR PC, [PC, #x]",
  at the reset vector.*/
int abox_rom_data_valid(const uint8_t *data, size_t size)
{
	uint32_t w;

	if (!data || size < 256 * 1024)
		return 0;
	w = data[0] | (data[1] << 8) | (data[2] << 16) | ((uint32_t)data[3] << 24);
	return (w & 0xff000000u) == 0xea000000u || (w & 0xfffff000u) == 0xe59ff000u;
}

static const uint8_t *find_bytes(const uint8_t *data, size_t size, const char *needle, size_t from)
{
	size_t n = strlen(needle), i;
	if (size < n)
		return NULL;
	for (i = from; i + n <= size; i++)
		if (data[i] == (uint8_t)needle[0] && !memcmp(data + i, needle, n))
			return data + i;
	return NULL;
}

/*Finds "RISC OS <spaces/tabs> N.NN" (the kernel's help string) or Arthur's
  version string, and returns Arculator's ROM set name.*/
const char *abox_rom_detect_set(const uint8_t *data, size_t size)
{
	static const struct { const char *version, *set; } risc_os[] = {
		{ "3.11", "riscos311" }, { "3.10", "riscos310" }, { "3.19", "riscos319" },
		{ "3.00", "riscos300" }, { "2.01", "riscos201" }, { "2.00", "riscos200" },
	};
	const uint8_t *p;
	size_t from = 0;
	char kernel[5] = "", highest[5] = "";
	const char *pick;
	size_t c;

	/*The ROM's own version is the kernel's help string, written with tabs
	  ("RISC OS<tab><tab>3.11"). Other "RISC OS 3.10" texts can be anywhere
	  (RISC OS 3.50, for the Risc PC, mentions 3.10), so they only count if
	  there's no kernel string, and then the highest wins.*/
	while ((p = find_bytes(data, size, "RISC OS", from)) != NULL)
	{
		const uint8_t *v = p + 7, *end = data + size;
		int tab = v < end && *v == '\t';
		while (v < end && (*v == ' ' || *v == '\t'))
			v++;
		if (end - v >= 4 && v[0] >= '0' && v[0] <= '9' && v[1] == '.' && v[2] >= '0' && v[2] <= '9' && v[3] >= '0' && v[3] <= '9')
		{
			char ver[5] = { (char)v[0], '.', (char)v[2], (char)v[3], 0 };
			if (tab && !kernel[0])
				memcpy(kernel, ver, 5);
			if (strcmp(ver, highest) > 0)
				memcpy(highest, ver, 5);
		}
		from = (size_t)(p - data) + 1;
	}
	pick = kernel[0] ? kernel : highest;
	if (pick[0])
	{
		for (c = 0; c < sizeof(risc_os) / sizeof(risc_os[0]); c++)
			if (!strcmp(pick, risc_os[c].version))
				return risc_os[c].set;
		return NULL; /*a RISC OS this emulator doesn't run (3.50 and later: Risc PC)*/
	}
	from = 0;
	while ((p = find_bytes(data, size, "Arthur", from)) != NULL)
	{
		const uint8_t *v = p + 6, *end = data + size;
		while (v < end && (*v == ' ' || *v == '\t'))
			v++;
		if (end - v >= 4 && !memcmp(v, "1.20", 4))
			return "arthur120";
		if (end - v >= 4 && !memcmp(v, "0.30", 4))
			return "arthur030";
		from = (size_t)(p - data) + 1;
	}
	return NULL;
}

/*Friendly name of a ROM set, for messages.*/
static const char *set_label(const char *set)
{
	if (!strcmp(set, "riscos311")) return "RISC OS 3.11";
	if (!strcmp(set, "riscos310")) return "RISC OS 3.10";
	if (!strcmp(set, "riscos319")) return "RISC OS 3.19";
	if (!strcmp(set, "riscos300")) return "RISC OS 3.00";
	if (!strcmp(set, "riscos201")) return "RISC OS 2.01";
	if (!strcmp(set, "riscos200")) return "RISC OS 2.00";
	if (!strcmp(set, "arthur120")) return "Arthur 1.20";
	if (!strcmp(set, "arthur030")) return "Arthur 0.30";
	return set;
}

static const char *base_name(const char *path)
{
	const char *b = path + strlen(path);
	while (b > path && b[-1] != '/' && b[-1] != '\\')
		b--;
	return b;
}

static void report_add(char *report, size_t size, const char *fmt, const char *a, const char *b)
{
	size_t len;
	if (!report || !size)
		return;
	len = strlen(report);
	if (len + 1 >= size)
		return;
	snprintf(report + len, size - len, fmt, a, b);
}

static void group_free(rom_group_t *g)
{
	int c;
	for (c = 0; c < g->count; c++)
		free(g->files[c].data);
	memset(g, 0, sizeof(*g));
}

static int group_add(rom_group_t *g, const char *name, uint8_t *data, size_t size)
{
	if (g->count >= ROM_MAX_FILES || g->total + size > ROM_MAX_TOTAL || strlen(name) >= sizeof(g->files[0].name))
	{
		free(data);
		return -1;
	}
	strcpy(g->files[g->count].name, name);
	g->files[g->count].data = data;
	g->files[g->count].size = size;
	g->count++;
	g->total += size;
	return 0;
}

static int ci_compare(const char *a, const char *b)
{
	for (;; a++, b++)
	{
		int ca = toupper((unsigned char)*a), cb = toupper((unsigned char)*b);
		if (ca != cb || !ca)
			return ca - cb;
	}
}

static int file_cmp(const void *a, const void *b)
{
	return ci_compare(((const rom_file_t *)a)->name, ((const rom_file_t *)b)->name);
}

/*Reads every ROM-like file in an archive into g.*/
static int group_from_archive(rom_group_t *g, const char *path)
{
	struct archive *a = archive_read_new();
	struct archive_entry *e;
	int r = 0;

	archive_read_support_filter_all(a);
	archive_read_support_format_7zip(a);
	archive_read_support_format_zip(a);
	archive_read_support_format_rar(a);
	archive_read_support_format_rar5(a);
	if (archive_read_open_filename(a, path, 65536) != ARCHIVE_OK)
	{
		archive_read_free(a);
		return -1;
	}
	while (archive_read_next_header(a, &e) == ARCHIVE_OK)
	{
		const char *name = archive_entry_pathname(e);
		int64_t size = archive_entry_size(e);
		uint8_t *data;
		la_ssize_t got;

		if (!name)
			name = archive_entry_pathname_utf8(e);
		if (!name || archive_entry_filetype(e) != AE_IFREG || abox_rom_is_ignored_file(base_name(name)))
			continue;
		if (size <= 0 || size > ROM_MAX_TOTAL)
			continue;
		data = malloc((size_t)size);
		if (!data)
		{
			r = -1;
			break;
		}
		got = archive_read_data(a, data, (size_t)size);
		if (got != size)
		{
			free(data);
			r = -1;
			break;
		}
		group_add(g, base_name(name), data, (size_t)size);
	}
	archive_read_free(a);
	return g->count ? 0 : r ? r : -1;
}

static int group_add_file(rom_group_t *g, const char *path)
{
	FILE *f = fopen(path, "rb");
	long size;
	uint8_t *data;

	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) || (size = ftell(f)) <= 0 || size > ROM_MAX_TOTAL || fseek(f, 0, SEEK_SET))
	{
		fclose(f);
		return -1;
	}
	data = malloc((size_t)size);
	if (!data || fread(data, 1, (size_t)size, f) != (size_t)size)
	{
		free(data);
		fclose(f);
		return -1;
	}
	fclose(f);
	return group_add(g, base_name(path), data, (size_t)size);
}

/*1 if the folder holds files Arculator would load as ROM data.*/
static int folder_has_rom_files(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int found = 0;

	if (!d)
		return 0;
	while (!found && (e = readdir(d)) != NULL)
	{
		char path[ABOX_PATH_MAX];
		if (abox_rom_is_ignored_file(e->d_name))
			continue;
		snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name);
		if (abox_file_exists(path) && !abox_dir_exists(path))
			found = 1;
	}
	closedir(d);
	return found;
}

/*Checks and installs a group of ROM files. hint is the set folder the files
  were found in (or NULL). Returns 1 if installed, 0 if not a usable ROM,
  -1 on error (with a reason in report).*/
static int install_group(rom_group_t *g, const char *roms_dir, const char *hint, const char *source,
			 char *report, size_t report_size)
{
	uint8_t *all;
	size_t pos = 0;
	const char *set;
	char dir[ABOX_PATH_MAX];
	int c;

	if (!g->count)
		return 0;
	qsort(g->files, (size_t)g->count, sizeof(rom_file_t), file_cmp);
	all = malloc(g->total);
	if (!all)
		return -1;
	for (c = 0; c < g->count; c++)
	{
		memcpy(all + pos, g->files[c].data, g->files[c].size);
		pos += g->files[c].size;
	}
	set = abox_rom_detect_set(all, pos);
	if (!abox_rom_data_valid(all, pos))
	{
		free(all);
		if (set || hint)
			report_add(report, report_size, "%s doesn't look like a complete, working ROM, so it wasn't installed.%s\n", source, "");
		return 0;
	}
	free(all);
	if (!set)
		set = hint;
	if (!set)
	{
		report_add(report, report_size, "Couldn't tell which RISC OS version %s is. Put its files in the right roms folder yourself (e.g. roms\\riscos311).%s\n", source, "");
		return 0;
	}

	snprintf(dir, sizeof(dir), "%s%s", roms_dir, set);
	if (abox_mkdir_p(dir))
		return -1;
	if (folder_has_rom_files(dir))
	{
		/*Same files already there (e.g. a re-import) is fine; anything else
		  is left alone rather than mixing two ROMs together.*/
		int same = 1;
		for (c = 0; c < g->count && same; c++)
		{
			char path[ABOX_PATH_MAX];
			FILE *f;
			snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, g->files[c].name);
			f = fopen(path, "rb");
			if (!f)
				same = 0;
			else
			{
				uint8_t *buf = malloc(g->files[c].size + 1);
				size_t got = buf ? fread(buf, 1, g->files[c].size + 1, f) : 0;
				same = buf && got == g->files[c].size && !memcmp(buf, g->files[c].data, got);
				free(buf);
				fclose(f);
			}
		}
		if (same)
			return 1;
		{
			char msg[ABOX_PATH_MAX];
			snprintf(msg, sizeof(msg), "%s is %s, but roms\\%s already has other ROM files in it. "
				 "Empty that folder first to use this one.\n", source, set_label(set), set);
			report_add(report, report_size, "%s%s", msg, "");
		}
		return 0;
	}
	for (c = 0; c < g->count; c++)
	{
		char path[ABOX_PATH_MAX];
		FILE *f;
		snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, g->files[c].name);
		f = fopen(path, "wb");
		if (!f || fwrite(g->files[c].data, 1, g->files[c].size, f) != g->files[c].size)
		{
			if (f)
				fclose(f);
			report_add(report, report_size, "Couldn't write the ROM into roms\\%s. Check the folder isn't read-only.%s\n", set, "");
			return -1;
		}
		fclose(f);
	}
	report_add(report, report_size, "Installed the %s ROM from %s.\n", set_label(set), source);
	return 1;
}

/*Moves an imported archive into roms/_imported/ so it's never loaded.*/
static void move_aside(const char *roms_dir, const char *path)
{
	char dest_dir[ABOX_PATH_MAX], dest[ABOX_PATH_MAX];
	int n;

	snprintf(dest_dir, sizeof(dest_dir), "%s_imported", roms_dir);
	abox_mkdir_p(dest_dir);
	snprintf(dest, sizeof(dest), "%s%c%s", dest_dir, ABOX_SEP, base_name(path));
	for (n = 2; abox_file_exists(dest) && n < 100; n++)
		snprintf(dest, sizeof(dest), "%s%c%d-%s", dest_dir, ABOX_SEP, n, base_name(path));
	rename(path, dest);
}

/*An expansion card's ROM (aka32.rom for the Acorn SCSI podule, the HCCS
  Ultimate CD-ROM's ultimatecdrom.rom...), known by the file name the card
  loads it by: copied into that card's folder in podules. Returns 1 if the
  file was one.*/
/*An expansion card's ROM: a CD-ROM card's is recognised by what's in it
  (whatever it's called) and checked (a bad dump, or one without CDFS,
  isn't installed); other cards' by their file name. Returns 1 if
  installed, -1 if it's a card ROM that can't be used, 0 if not a card ROM.*/
static int install_card_rom(const char *program_dir, const char *path, char *report, size_t report_size)
{
	const char *name = base_name(path);
	char cd_report[600];
	int i, r;

	r = abox_card_rom_import(program_dir, path, cd_report, sizeof(cd_report));
	if (r)
	{
		report_add(report, report_size, "%s\n", cd_report, "");
		return r;
	}
	for (i = 0; i < abox_card_count(); i++)
	{
		const char *rom = abox_card_rom(i);
		char dir[ABOX_PATH_MAX], dest[ABOX_PATH_MAX];
		if (!rom[0] || ci_compare(rom, name) || abox_card_is_cd(abox_card_id(i)))
			continue;
		snprintf(dir, sizeof(dir), "%spodules%c%s", program_dir, ABOX_SEP, abox_card_dir(i));
		snprintf(dest, sizeof(dest), "%s%c%s", dir, ABOX_SEP, rom);
		if (abox_mkdir_p(dir) || abox_copy_file(path, dest))
			report_add(report, report_size, "Couldn't copy %s into %s.\n", name, dir);
		else
			report_add(report, report_size, "Installed the ROM for the %s card (%s).\n", abox_card_label(i), name);
		return 1;
	}
	return 0;
}

static int import_archive(const char *roms_dir, const char *path, const char *hint, int move,
			  char *report, size_t report_size)
{
	rom_group_t g;
	int r;

	memset(&g, 0, sizeof(g));
	if (group_from_archive(&g, path))
	{
		group_free(&g);
		if (hint)
			report_add(report, report_size, "Couldn't open %s (in roms\\%s).\n", base_name(path), hint);
		return 0;
	}
	r = install_group(&g, roms_dir, hint, base_name(path), report, report_size);
	group_free(&g);
	/*Inside a set folder the archive must go even if unusable, or it would
	  be loaded as ROM data.*/
	if (move && (r == 1 || hint))
		move_aside(roms_dir, path);
	return r;
}

/*Lists a folder's files (not subfolders) into names[].*/
static int list_files(const char *dir, char names[][256], int max)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int n = 0;

	if (!d)
		return 0;
	while (n < max && (e = readdir(d)) != NULL)
	{
		char path[ABOX_PATH_MAX];
		if (e->d_name[0] == '.' || strlen(e->d_name) >= 256)
			continue;
		snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name);
		if (abox_dir_exists(path))
			continue;
		strcpy(names[n++], e->d_name);
	}
	closedir(d);
	return n;
}

int abox_rom_import_folder(const char *program_dir, char *report, size_t report_size)
{
	char roms_dir[ABOX_PATH_MAX], root[ABOX_PATH_MAX];
	char (*names)[256];
	int n, c, r, installed = 0;
	DIR *d;
	struct dirent *e;
	rom_group_t loose;

	if (report && report_size)
		report[0] = 0;
	snprintf(roms_dir, sizeof(roms_dir), "%sroms%c", program_dir, ABOX_SEP);
	snprintf(root, sizeof(root), "%sroms", program_dir);
	if (!abox_dir_exists(root))
		return 0;
	names = malloc(sizeof(*names) * 256);
	if (!names)
		return 0;

	/*1. Archives and loose ROM files dropped straight into roms/*/
	n = list_files(root, names, 256);
	memset(&loose, 0, sizeof(loose));
	for (c = 0; c < n; c++)
	{
		char path[ABOX_PATH_MAX];
		snprintf(path, sizeof(path), "%s%s", roms_dir, names[c]);
		if (abox_rom_is_archive(names[c]))
			installed += import_archive(roms_dir, path, NULL, 1, report, report_size) == 1;
		else if ((r = install_card_rom(program_dir, path, report, report_size)) != 0)
		{
			if (r > 0)
				move_aside(roms_dir, path), installed++;
		}
		else if (!abox_rom_is_ignored_file(names[c]))
			group_add_file(&loose, path);
	}
	if (loose.count && install_group(&loose, roms_dir, NULL, "the ROM files in the roms folder", report, report_size) == 1)
	{
		installed++;
		for (c = 0; c < loose.count; c++)
		{
			char path[ABOX_PATH_MAX];
			snprintf(path, sizeof(path), "%s%s", roms_dir, loose.files[c].name);
			move_aside(roms_dir, path);
		}
	}
	group_free(&loose);

	/*2. Archives left inside roms/<set>/ (Arculator would load them as ROM data)*/
	d = opendir(root);
	while (d && (e = readdir(d)) != NULL)
	{
		char set_dir[ABOX_PATH_MAX];
		if (e->d_name[0] == '.' || e->d_name[0] == '_')
			continue;
		snprintf(set_dir, sizeof(set_dir), "%s%s", roms_dir, e->d_name);
		if (!abox_dir_exists(set_dir))
			continue;
		{
			char (*inner)[256] = malloc(sizeof(*inner) * 64);
			int m, k;
			if (!inner)
				continue;
			m = list_files(set_dir, inner, 64);
			for (k = 0; k < m; k++)
			{
				char path[ABOX_PATH_MAX];
				if (!abox_rom_is_archive(inner[k]))
					continue;
				snprintf(path, sizeof(path), "%s%c%s", set_dir, ABOX_SEP, inner[k]);
				installed += import_archive(roms_dir, path, e->d_name, 1, report, report_size) == 1;
			}
			free(inner);
		}
	}
	if (d)
		closedir(d);
	free(names);
	return installed;
}

int abox_rom_import_files(const char *program_dir, const char *const *paths, int count,
			  char *report, size_t report_size)
{
	char roms_dir[ABOX_PATH_MAX];
	rom_group_t loose;
	int c, r, installed = 0;

	if (report && report_size)
		report[0] = 0;
	snprintf(roms_dir, sizeof(roms_dir), "%sroms%c", program_dir, ABOX_SEP);
	memset(&loose, 0, sizeof(loose));
	for (c = 0; c < count; c++)
	{
		if (abox_rom_is_archive(paths[c]))
		{
			if (import_archive(roms_dir, paths[c], NULL, 0, report, report_size) == 1)
				installed++;
		}
		else if ((r = install_card_rom(program_dir, paths[c], report, report_size)) != 0)
			installed += r > 0;
		else if (!abox_rom_is_ignored_file(paths[c]))
			group_add_file(&loose, paths[c]);
	}
	if (loose.count)
	{
		if (install_group(&loose, roms_dir, NULL, loose.count == 1 ? loose.files[0].name : "the selected files",
				  report, report_size) == 1)
			installed++;
	}
	group_free(&loose);
	if (!installed && report && report_size && !report[0])
		report_add(report, report_size, "No RISC OS ROM was found in %s.%s\n", count == 1 ? base_name(paths[0]) : "those files", "");
	return installed;
}

/*Finds the RISC OS VDU system font (8x8, characters 32-127) in a ROM image,
  so the in-game menus can use the machine's own font without it being
  shipped with Archimedes' Box. Recognised by the shapes of space, "!" and
  "A", which are the same in Arthur, RISC OS 2 and RISC OS 3.*/
long abox_rom_find_system_font(const uint8_t *rom, size_t size)
{
	static const uint8_t glyph_a[8] = { 0x3c, 0x66, 0x66, 0x7e, 0x66, 0x66, 0x66, 0x00 };
	static const uint8_t glyph_bang[8] = { 0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18, 0x00 };
	static const uint8_t blank[8] = { 0 };
	size_t i;

	if (!rom || size < 96 * 8)
		return -1;
	for (i = 33 * 8; i + 8 <= size; i++)
	{
		size_t base;
		if (rom[i] != 0x3c || memcmp(rom + i, glyph_a, 8))
			continue;
		base = i - 33 * 8; /*"A" is character 65, the table starts at 32*/
		if (base + 96 * 8 <= size && !memcmp(rom + base, blank, 8) && !memcmp(rom + base + 8, glyph_bang, 8))
			return (long)base;
	}
	return -1;
}


static int name256_cmp(const void *a, const void *b)
{
	return ci_compare((const char *)a, (const char *)b);
}

/*The RISC OS system font from an installed ROM set (roms/<set>/, files
  joined in name order as romload.c does). 0 if found.*/
int abox_rom_load_system_font(const char *program_dir, const char *set, uint8_t font[96][8])
{
	char dir[ABOX_PATH_MAX], names[16][256], path[ABOX_PATH_MAX + 256];
	uint8_t *data;
	size_t pos = 0;
	long off;
	int n, c;

	snprintf(dir, sizeof(dir), "%sroms%c%s", program_dir, ABOX_SEP, set);
	n = list_files(dir, names, 16);
	if (n > 1)
		qsort(names, n, sizeof(names[0]), name256_cmp);
	if (n <= 0 || !(data = (uint8_t *)malloc(0x200000)))
		return -1;
	for (c = 0; c < n && pos < 0x200000; c++)
	{
		FILE *f;
		if (abox_rom_is_ignored_file(names[c]))
			continue;
		snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, names[c]);
		if ((f = fopen(path, "rb")) != NULL)
		{
			pos += fread(data + pos, 1, 0x200000 - pos, f);
			fclose(f);
		}
	}
	off = abox_rom_find_system_font(data, pos);
	if (off >= 0)
		memcpy(font, data + off, 96 * 8);
	free(data);
	return off >= 0 ? 0 : -1;
}

/* ------------------------------------------------- ROMs in a games folder */

/*Disc images and other game files are never ROMs: they aren't opened*/
static int game_file_ext(const char *name)
{
	static const char *const exts[] = { "adf", "adl", "apd", "hfe", "scp", "fdi", "jfd", "ssd", "dsd",
					    "iso", "cdr", "cue", "m3u", "txt", "pdf", "jpg", "png", "nfo", "dat", NULL };
	return ext_in(name, exts);
}

static void find_roms(const char *dir, int depth, abox_found_rom_t *out, int max, int *n)
{
	DIR *d;
	struct dirent *e;

	if (depth > 10 || *n >= max || !(d = opendir(dir)))
		return;
	while ((e = readdir(d)) != NULL && *n < max)
	{
		char path[ABOX_PATH_MAX];
		struct stat st;

		if (e->d_name[0] == '.')
			continue;
		if (snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(path) || stat(path, &st))
			continue;
		if (S_ISDIR(st.st_mode))
		{
			find_roms(path, depth + 1, out, max, n);
			continue;
		}
		if (!S_ISREG(st.st_mode) || game_file_ext(e->d_name))
			continue;
		/*a RISC OS or Arthur ROM: one file of 512KB (RISC OS 2, Arthur) or
		  2MB (RISC OS 3), sometimes with a stray byte on the end*/
		if (st.st_size == 512 * 1024 || st.st_size == 512 * 1024 + 1 ||
		    st.st_size == 2048 * 1024 || st.st_size == 2048 * 1024 + 1)
		{
			FILE *f = fopen(path, "rb");
			uint8_t *data = f ? (uint8_t *)malloc((size_t)st.st_size) : NULL;
			if (data && fread(data, 1, (size_t)st.st_size, f) == (size_t)st.st_size && abox_rom_data_valid(data, (size_t)st.st_size))
			{
				const char *set = abox_rom_detect_set(data, (size_t)st.st_size);
				if (set)
				{
					snprintf(out[*n].path, sizeof(out[*n].path), "%s", path);
					snprintf(out[*n].set, sizeof(out[*n].set), "%s", set);
					(*n)++;
				}
			}
			free(data);
			if (f)
				fclose(f);
		}
		/*a CD-ROM card's ROM (it holds the CD filing system)*/
		else if (st.st_size == 64 * 1024 || st.st_size == 128 * 1024)
		{
			FILE *f = fopen(path, "rb");
			uint8_t *data = f ? (uint8_t *)malloc((size_t)st.st_size) : NULL;
			if (data && fread(data, 1, (size_t)st.st_size, f) == (size_t)st.st_size &&
			    ((st.st_size == 64 * 1024 && find_bytes(data, (size_t)st.st_size, "CDFS & SCSI Expansion Card", 0)) ||
			     (st.st_size == 128 * 1024 && find_bytes(data, (size_t)st.st_size, "Ultimate CD", 0))))
			{
				snprintf(out[*n].path, sizeof(out[*n].path), "%s", path);
				snprintf(out[*n].set, sizeof(out[*n].set), "cd-card");
				(*n)++;
			}
			free(data);
			if (f)
				fclose(f);
		}
	}
	closedir(d);
}

int abox_rom_find_in_folder(const char *dir, abox_found_rom_t *out, int max)
{
	int n = 0;
	find_roms(dir, 0, out, max, &n);
	return n;
}

