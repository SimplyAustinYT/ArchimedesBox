/*Archimedes' Box - reading ADFS floppy images, and deciding how to start them

  Supports the floppy formats games came on:
    L  640K, old map, old directories ("Hugo", 47 entries), root at 0x200
    D  800K, old map, new directories ("Hugo", 77 entries), root at 0x400
    E  800K, new map, new directories ("Hugo"/"Nick"), root at 0x800
    F  1600K, new map in several zones (the map sits mid-disc, the disc
       record in the boot block at 0xDC0), new directories
  (Hard disc formats are read for their root only.)

  How a disc is started, in order, the way a real Archimedes would:
    1. The disc has a boot option (*Opt 4) and a !Boot: do what Shift-Break
       does - make the floppy the current directory and Run/Exec its !Boot.
    2. An application (a "!" directory with a !Run), searching inside folders
       up to 4 levels deep: run it from the desktop. The shallowest wins.
       An application whose !Run only opens a folder (a demo disc's
       launcher) is looked into instead.
    3. A program file at the top level (untyped, Absolute, BASIC, Obey,
       Utility): run it from the command line.
    4. Otherwise open the disc in the desktop.

  Licensed under GPL v2.0, see COPYING.*/
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <zlib.h>
#include <dirent.h>
#include "abox.h"

typedef struct adfs_t
{
	const uint8_t *d;
	size_t size;
	int format;      /*'L', 'D', 'E', 'F' or 0*/
	size_t root;     /*byte offset of the root directory*/
	int boot_option; /**Opt 4 value, 0-3*/
	/*new map*/
	int log2secsize, idlen, log2bpmb, zone_spare, nzones;
	size_t map;      /*byte offset of the map's first zone*/
	char disc_name[11]; /*from the disc record (new map discs)*/
} adfs_t;

typedef struct adfs_entry_t
{
	char name[11];
	int is_dir;
	int type;        /*RISC OS filetype, -1 if untyped*/
	uint32_t load, exec, length, indirect;
} adfs_entry_t;

#define ADFS_MAX_ENTRIES 77

static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static int name_ieq(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

static int dir_ok(const adfs_t *fs, size_t base, size_t dir_size)
{
	const uint8_t *d = fs->d;
	if (base + dir_size > fs->size)
		return 0;
	if (memcmp(d + base + 1, "Hugo", 4) && memcmp(d + base + 1, "Nick", 4))
		return 0;
	/*the tail repeats the name*/
	return !memcmp(d + base + dir_size - 5, "Hugo", 4) || !memcmp(d + base + dir_size - 5, "Nick", 4);
}

static size_t dir_size(const adfs_t *fs) { return fs->format == 'L' ? 1280 : 2048; }

static size_t newmap_address(const adfs_t *fs, uint32_t indirect);

/*A new-map disc record keeps the disc's name at offset 22 ("Guile")*/
static void disc_name(adfs_t *fs, const uint8_t *dr)
{
	int k;
	for (k = 0; k < 10 && dr[22 + k] > 32 && dr[22 + k] < 127; k++)
		fs->disc_name[k] = (char)dr[22 + k];
	fs->disc_name[k] = 0;
}

static int adfs_open(adfs_t *fs, const uint8_t *d, size_t size)
{
	memset(fs, 0, sizeof(*fs));
	fs->d = d;
	fs->size = size;

	/*F: 1600K, new map in several zones. The disc record is in the boot
	  block; the map's zones sit in the middle of the disc, where a zone's
	  worth of bits each (less the disc record kept in zone 0) puts them.*/
	if (size >= 0xe00)
	{
		const uint8_t *dr = d + 0xdc0;
		int log2sec = dr[0], idlen = dr[4], log2bpmb = dr[5], nzones = dr[9];
		int spare = dr[10] | (dr[11] << 8);
		if (log2sec == 10 && nzones > 1 && nzones <= 16 && idlen >= 8 && idlen <= 19 &&
		    log2bpmb >= 6 && log2bpmb <= 10 && spare < (8 << log2sec))
		{
			long zone_size = (8L << log2sec) - spare;
			long map_bits = (nzones >> 1) * zone_size - 480;
			size_t root;
			fs->format = 'F';
			fs->log2secsize = log2sec;
			fs->idlen = idlen;
			fs->log2bpmb = log2bpmb;
			fs->zone_spare = spare;
			fs->nzones = nzones;
			fs->map = map_bits > 0 ? (size_t)map_bits << log2bpmb : 0;
			fs->boot_option = dr[7] & 3;
			if (fs->map + ((size_t)nzones << log2sec) <= size)
			{
				disc_name(fs, d + fs->map + 4); /*the map's copy has the name*/
				root = newmap_address(fs, rd32(dr + 12));
				if (root != (size_t)-1 && dir_ok(fs, root, 2048))
				{
					fs->root = root;
					return 0;
				}
			}
		}
		memset(fs, 0, sizeof(*fs));
		fs->d = d;
		fs->size = size;
	}

	/*E: new map; disc record follows the 4-byte zone header at address 0*/
	if (size >= 0x1000)
	{
		const uint8_t *dr = d + 4;
		int log2sec = dr[0], idlen = dr[4], log2bpmb = dr[5], nzones = dr[9];
		uint32_t root = rd32(dr + 12);
		if (log2sec == 10 && nzones == 1 && idlen >= 8 && idlen <= 19 && log2bpmb >= 6 && log2bpmb <= 10)
		{
			fs->format = 'E';
			fs->log2secsize = log2sec;
			fs->idlen = idlen;
			fs->log2bpmb = log2bpmb;
			fs->zone_spare = dr[10] | (dr[11] << 8);
			fs->boot_option = dr[7] & 3;
			disc_name(fs, dr);
			fs->root = 0x800;
			(void)root;
			if (dir_ok(fs, 0x800, 2048))
				return 0;
		}
	}
	memset(fs, 0, sizeof(*fs));
	fs->d = d;
	fs->size = size;
	/*Old map: boot option in byte &FD of the second map sector*/
	fs->boot_option = size > 0x1fd ? (d[0x1fd] & 3) : 0;
	fs->format = 'D';
	fs->root = 0x400;
	if (dir_ok(fs, 0x400, 2048))
		return 0;
	fs->format = 'L';
	fs->root = 0x200;
	if (dir_ok(fs, 0x200, 1280))
		return 0;
	/*Other layouts (F, hard discs): root only, as before*/
	fs->format = 0;
	fs->boot_option = 0;
	if (size >= 0x800 + 2048 && !memcmp(d + 0x801, "Hugo", 4))
		fs->root = 0x800;
	else if (size >= 0x800 + 2048 && !memcmp(d + 0x801, "Nick", 4))
		fs->root = 0x800;
	else
		return -1;
	return 0;
}

/*The zone to start looking for an object in: ids are handed out zone by
  zone, and the root's id (2) is the map's own object, in the middle zone*/
static int start_zone(const adfs_t *fs, uint32_t id)
{
	long zone_size = (8L << fs->log2secsize) - fs->zone_spare;
	long per_zone = zone_size / (fs->idlen + 1);
	int zones = fs->nzones > 0 ? fs->nzones : 1;
	if (zones == 1)
		return 0;
	if (id == 2)
		return zones / 2;
	return per_zone > 0 && id / per_zone < (uint32_t)zones ? (int)(id / per_zone) : 0;
}

/*New map: the disc address of an object from its indirect address.
  Each zone is one sector: a 4-byte header, then fragments (an id, zeros,
  and a set bit to end). Zone 0 also holds the 60-byte disc record.
  Returns (size_t)-1 if it can't be found.*/
static size_t newmap_address(const adfs_t *fs, uint32_t indirect)
{
	uint32_t id = indirect >> 8, sector = indirect & 0xff;
	long zone_size = (8L << fs->log2secsize) - fs->zone_spare;
	int zones = fs->nzones > 0 ? fs->nzones : 1, zi, z;

	for (zi = 0; zi < zones; zi++)
	{
		const uint8_t *map;
		z = (start_zone(fs, id) + zi) % zones;
		map = fs->d + fs->map + ((size_t)z << fs->log2secsize);
		long first = z ? 32 : 32 + 480;
		long end = zones == 1 ? zone_size : 32 + zone_size; /*E: as before*/
		if (end > (8L << fs->log2secsize))
			end = 8L << fs->log2secsize;
		long startblk = z ? z * zone_size - 480 : 0;
		long bit = first;
		if (fs->map + ((size_t)(z + 1) << fs->log2secsize) > fs->size)
			break;
		while (bit + fs->idlen < end)
		{
			uint32_t frag = 0;
			long start = bit;
			int k;
			for (k = 0; k < fs->idlen; k++, bit++)
				if (map[bit >> 3] & (1 << (bit & 7)))
					frag |= 1u << k;
			/*zeros, then a set bit ends the fragment*/
			while (bit < end && !(map[bit >> 3] & (1 << (bit & 7))))
				bit++;
			bit++;
			if (frag == id)
			{
				size_t addr = (size_t)(start - first + startblk) << fs->log2bpmb;
				if (sector)
					addr += (size_t)(sector - 1) << fs->log2secsize;
				return addr;
			}
		}
	}
	return (size_t)-1;
}

static size_t object_address(const adfs_t *fs, uint32_t indirect)
{
	if (fs->format == 'E' || fs->format == 'F')
		return newmap_address(fs, indirect);
	if (fs->format == 'L' || fs->format == 'D')
		return (size_t)indirect * 256;
	return (size_t)-1;
}

static int read_dir(const adfs_t *fs, size_t base, adfs_entry_t *out, int max)
{
	const uint8_t *d = fs->d;
	int old = fs->format == 'L';
	int entries = old ? 47 : 77, n = 0, i;
	size_t dsize = fs->format ? dir_size(fs) : 2048;

	if (fs->format ? !dir_ok(fs, base, dsize)
	    : (base + 2048 > fs->size || (memcmp(d + base + 1, "Hugo", 4) && memcmp(d + base + 1, "Nick", 4))))
		return -1;
	for (i = 0; i < entries && n < max; i++)
	{
		const uint8_t *e = d + base + 5 + i * 26;
		int c;
		if (e[0] == 0)
			break;
		for (c = 0; c < 10; c++)
		{
			/*old directories keep attributes in the top bits of the name;
			  new ones use full 8-bit (Latin-1) names, such as "!élite"*/
			uint8_t ch = old ? (e[c] & 0x7f) : e[c];
			if (ch < 0x21 || ch == 0x7f)
				break;
			out[n].name[c] = (char)ch;
		}
		out[n].name[c] = 0;
		if (!c)
			continue;
		out[n].load = rd32(e + 10);
		out[n].exec = rd32(e + 14);
		out[n].length = rd32(e + 18);
		out[n].indirect = e[22] | (e[23] << 8) | ((uint32_t)e[24] << 16);
		out[n].type = (out[n].load & 0xfff00000u) == 0xfff00000u ? (int)((out[n].load >> 8) & 0xfff) : -1;
		/*Old directories keep attributes in the top bits of the name
		  (bit 7 of the 4th character = directory); new ones in byte 25.*/
		out[n].is_dir = old ? (e[3] & 0x80) != 0 : (e[25] & 0x08) != 0;
		n++;
	}
	return n;
}

static int find_entry(const adfs_entry_t *e, int n, const char *name)
{
	int c;
	for (c = 0; c < n; c++)
		if (name_ieq(e[c].name, name))
			return c;
	return -1;
}

/*Names in the floppy's root directory (all of them), for recognising games.*/
int abox_adf_root_names(const uint8_t *d, size_t size, char names[][11], int max)
{
	adfs_t fs;
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	int n, c;

	if (adfs_open(&fs, d, size) || (n = read_dir(&fs, fs.root, e, ADFS_MAX_ENTRIES)) < 0)
		return -1;
	for (c = 0; c < n && c < max; c++)
	{
		memcpy(names[c], e[c].name, 11);
		names[c][10] = 0;
	}
	return c;
}

/*Does a path like "!XenonDemo.Xenon2.!Xenon2" exist on the disc?
  0 = no, 1 = file, 2 = directory, -1 = can't tell (unknown format).*/
/*The disc's name, as FileCore asks for it ("Please insert disc Fred_08").
  New map discs keep it in the disc record; old map (L and D) discs keep it
  split across the two map sectors, even letters at &F7-&FB of sector 0
  and odd ones at &F6-&FA of sector 1. Returns 0 with a name.*/
int abox_adf_disc_name(const uint8_t *d, size_t size, char out[11])
{
	adfs_t fs;
	int k;
	out[0] = 0;
	if (adfs_open(&fs, d, size))
		return -1;
	if (fs.disc_name[0])
	{
		memcpy(out, fs.disc_name, 11);
		return 0;
	}
	if (size < 0x200)
		return -1;
	for (k = 0; k < 10; k++)
	{
		uint8_t c = (k & 1) ? d[0x1f6 + k / 2] : d[0xf7 + k / 2];
		if (c <= 32 || c >= 127)
			break;
		out[k] = (char)c;
	}
	out[k] = 0;
	return out[0] ? 0 : -1;
}

int abox_adf_path_exists(const uint8_t *d, size_t size, const char *path)
{
	adfs_t fs;
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	size_t dir;
	char part[16];
	int n, c;

	if (adfs_open(&fs, d, size))
		return -1;
	dir = fs.root;
	while (*path)
	{
		size_t len = strcspn(path, ".");
		if (!len || len > 10)
			return 0;
		memcpy(part, path, len);
		part[len] = 0;
		path += len;
		if (*path == '.')
			path++;
		if ((n = read_dir(&fs, dir, e, ADFS_MAX_ENTRIES)) < 0)
			return -1;
		if ((c = find_entry(e, n, part)) < 0)
			return 0;
		if (!*path)
			return e[c].is_dir ? 2 : 1;
		if (!e[c].is_dir)
			return 0;
		dir = object_address(&fs, e[c].indirect);
		if (dir == (size_t)-1)
			return fs.format ? 0 : -1;
	}
	return 0;
}

/*The filetype of a file on the disc (0-&FFF), -2 for a folder, -1 if it isn't there or has none*/
int abox_adf_file_type(const uint8_t *d, size_t size, const char *path)
{
	adfs_t fs;
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	size_t dir;
	char part[16];
	int n, c;

	if (adfs_open(&fs, d, size))
		return -1;
	dir = fs.root;
	while (*path)
	{
		size_t len = strcspn(path, ".");
		if (!len || len > 10)
			return -1;
		memcpy(part, path, len);
		part[len] = 0;
		path += len;
		if (*path == '.')
			path++;
		if ((n = read_dir(&fs, dir, e, ADFS_MAX_ENTRIES)) < 0)
			return -1;
		if ((c = find_entry(e, n, part)) < 0)
			return -1;
		if (!*path)
			return e[c].is_dir ? -2 : e[c].type;
		if (!e[c].is_dir)
			return -1;
		dir = object_address(&fs, e[c].indirect);
		if (dir == (size_t)-1)
			return -1;
	}
	return -1;
}

/*An application whose !Run only opens folders (Filer_OpenDir) is a
  launcher that hands you a folder, not the program itself.*/
static int opens_folder_only(const adfs_t *fs, const adfs_entry_t *sub, int m)
{
	char text[1024];
	size_t addr, len;
	int c = find_entry(sub, m, "!Run"), commands = 0;
	char *line, *save = NULL;

	if (c < 0 || sub[c].is_dir || sub[c].length >= sizeof(text))
		return 0;
	addr = object_address(fs, sub[c].indirect);
	len = sub[c].length;
	if (addr == (size_t)-1 || addr + len > fs->size)
		return 0;
	memcpy(text, fs->d + addr, len);
	text[len] = 0;
	for (line = strtok_r(text, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save))
	{
		while (*line == ' ' || *line == '*' || *line == '\t')
			line++;
		if (!*line || *line == '|')
			continue;
		if (strncasecmp(line, "Filer_OpenDir", 13) && strncasecmp(line, "Set ", 4) &&
		    strncasecmp(line, "IconSprites", 11))
			return 0;
		if (!strncasecmp(line, "Filer_OpenDir", 13))
			commands++;
	}
	return commands > 0;
}

static int skip_app(const char *name)
{
	static const char *const skip[] = { "!System", "!SysMerge", "!Scrap", "!Fonts", "!Boot", "!Help",
					     "!Configure", "!Printers", "!Edit", "!Draw", "!Paint", NULL };
	int k;
	for (k = 0; skip[k]; k++)
		if (name_ieq(name, skip[k]))
			return 1;
	return 0;
}

/*Letters and digits only, lower case: "Core Wars" and "!CoreWars" -> "corewars"*/
static void plain_name(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (; *in && o + 1 < size; in++)
		if (isalnum((unsigned char)*in) && !((unsigned char)*in & 0x80))
			out[o++] = (char)tolower((unsigned char)*in);
	out[o] = 0;
}

/*How likely an application is to be the game itself, when a folder holds
  several. A disc often carries helpers beside the game: a debugger, an
  info or help reader, an installer, an unpacker (Corewars has !CoreDebug,
  !CoreInfo and !CoreProgsC next to !CoreWars; Cycloids has !CycKeys to
  change its keys; Scrabble has !GrabMem to free memory). The one named after its folder or the disc wins;
  helpers lose.*/
static int app_score(const char *name, const char *folder, const char *disc)
{
	static const char *const helper[] = { "debug", "info", "help", "readme", "install", "setup",
					      "config", "arcfs", "sparkplug", "sparkfs", "cfs", "fonts",
					      "modules", "progs", "manual", "docs", "editor", "designer", "keys",
					      "modoff", "grabmem", "freemem", NULL };
	char n[64], f[96], t[64];
	int score = 0, k;
	plain_name(name, n, sizeof(n));
	plain_name(folder, f, sizeof(f));
	plain_name(disc, t, sizeof(t));
	if (!n[0])
		return 0;
	if ((f[0] && !strcmp(n, f)) || (t[0] && !strcmp(n, t)))
		score += 10;
	else if ((f[0] && (strstr(f, n) || strstr(n, f))) || (t[0] && (strstr(t, n) || strstr(n, t))))
		score += 5;
	for (k = 0; helper[k]; k++)
		if (strstr(n, helper[k]))
			score -= 8;
	return score;
}

/*Breadth-first search for the shallowest application (a "!" directory
  holding a !Run). Writes its path (relative to $) and returns 1.*/
static int find_app(const adfs_t *fs, char *out, size_t out_size)
{
	struct { size_t addr; char path[96]; int depth; } queue[64];
	int head = 0, tail = 0;
	adfs_entry_t e[ADFS_MAX_ENTRIES], sub[ADFS_MAX_ENTRIES];

	queue[tail].addr = fs->root;
	queue[tail].path[0] = 0;
	queue[tail++].depth = 0;
	while (head < tail)
	{
		size_t here = queue[head].addr;
		char base[96];
		int depth = queue[head].depth, n, c, pass;
		snprintf(base, sizeof(base), "%s", queue[head].path);
		head++;
		if ((n = read_dir(fs, here, e, ADFS_MAX_ENTRIES)) < 0)
			continue;
		/*pass 0: applications in this directory (the likeliest one wins);
		  pass 1: folders to look in*/
		int best = -1, best_score = -1000;
		char best_path[96];
		const char *folder = strrchr(base, '.') ? strrchr(base, '.') + 1 : base;
		for (pass = 0; pass < 2; pass++)
		{
			if (pass == 1 && best >= 0)
			{
				snprintf(out, out_size, "%s", best_path);
				return 1;
			}
			for (c = 0; c < n; c++)
			{
				size_t addr;
				int m;
				char path[96];
				if (!e[c].is_dir || skip_app(e[c].name))
					continue;
				if (snprintf(path, sizeof(path), "%s%s%s", base, base[0] ? "." : "", e[c].name) >= (int)sizeof(path))
					continue;
				addr = object_address(fs, e[c].indirect);
				if (addr == (size_t)-1)
					continue;
				m = read_dir(fs, addr, sub, ADFS_MAX_ENTRIES);
				int app = e[c].name[0] == '!' && m > 0 && find_entry(sub, m, "!Run") >= 0 &&
					  !opens_folder_only(fs, sub, m);
				if (pass == 0)
				{
					int sc = app ? app_score(e[c].name, folder, fs->disc_name) : 0;
					if (app && sc > best_score)
					{
						best = c;
						best_score = sc;
						snprintf(best_path, sizeof(best_path), "%s", path);
					}
				}
				else if (depth < 3 && m > 0 && tail < 64 && !app)
				{
					queue[tail].addr = addr;
					snprintf(queue[tail].path, sizeof(queue[tail].path), "%s", path);
					queue[tail++].depth = depth + 1;
				}
			}
		}
		if (!fs->format)
			break; /*unknown format: root only*/
	}
	return 0;
}

static int is_program(const adfs_entry_t *e)
{
	if (e->is_dir)
		return 0;
	if (e->type == 0xff8 || e->type == 0xffb || e->type == 0xfeb || e->type == 0xffc || e->type == 0xffa)
		return 1;
	/*Untyped with an execution address: an Arthur-era program*/
	return e->type < 0 && e->exec != 0 && e->exec != 0xffffffffu && e->length > 0;
}

static uint8_t *object_read(const adfs_t *fs, const adfs_entry_t *e);

/*A !Boot file written only for Arthur (RISC OS 1), which on RISC OS 2 and
  later just prints "intended for Arthur OS users only" and stops (Mad
  Professor Mariarti): the disc's application is the way in instead*/
static int arthur_only_boot(const adfs_t *fs, const adfs_entry_t *e)
{
	uint8_t *data;
	size_t i, n;
	int found = 0;
	if (e->is_dir || e->length == 0 || e->length > 4096 || !(data = object_read(fs, e)))
		return 0;
	n = e->length;
	for (i = 0; i + 6 <= n && !found; i++)
		if (!strncasecmp((const char *)data + i, "Arthur", 6))
			found = 1;
	free(data);
	return found;
}

int abox_adf_boot_plan(const uint8_t *d, size_t size, abox_boot_plan_t *plan)
{
	adfs_t fs;
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	int n, c, boot;

	memset(plan, 0, sizeof(*plan));
	if (adfs_open(&fs, d, size) || (n = read_dir(&fs, fs.root, e, ADFS_MAX_ENTRIES)) < 0)
		return plan->kind = ABOX_BOOT_UNKNOWN;
	plan->disc_format = fs.format;
	plan->boot_option = fs.boot_option;
	boot = find_entry(e, n, "!Boot");

	/*1. Shift-Break: the disc says what to do at start-up*/
	if (fs.boot_option && boot >= 0 && !arthur_only_boot(&fs, &e[boot]))
		return plan->kind = ABOX_BOOT_DISC;

	/*2. An application, wherever it is*/
	if (find_app(&fs, plan->path, sizeof(plan->path)))
	{
		return plan->kind = ABOX_BOOT_APP;
	}
	/*A lone !Boot application is the program*/
	if (boot >= 0 && e[boot].is_dir)
	{
		snprintf(plan->path, sizeof(plan->path), "!Boot");
		return plan->kind = ABOX_BOOT_APP;
	}

	/*3. A program at the top level ("!" names first)*/
	for (c = 0; c < n; c++)
		if (e[c].name[0] == '!' && is_program(&e[c]))
			goto program;
	for (c = 0; c < n; c++)
		if (is_program(&e[c]))
			goto program;
	if (boot >= 0)
	{
		c = boot;
		goto program;
	}
	return plan->kind = ABOX_BOOT_SHOW;
program:
	snprintf(plan->path, sizeof(plan->path), "%.10s", e[c].name);
	return plan->kind = ABOX_BOOT_PROGRAM;
}

/*Old interface: the name to run at the top level, if any*/
int abox_adf_choose_boot(const uint8_t *d, size_t size, char *name, size_t name_size)
{
	abox_boot_plan_t plan;
	switch (abox_adf_boot_plan(d, size, &plan))
	{
		case ABOX_BOOT_UNKNOWN:
		return -1;
		case ABOX_BOOT_DISC:
		snprintf(name, name_size, "!Boot");
		return 1;
		case ABOX_BOOT_APP:
		case ABOX_BOOT_PROGRAM:
		snprintf(name, name_size, "%s", plan.path);
		return 1;
		default:
		return 0;
	}
}

/* ------------------------------------------------- copying files off a disc */

/*New map: an object's data, joining its fragments in map order. Returns a
  malloc'd buffer of length bytes, or NULL.*/
static uint8_t *newmap_read(const adfs_t *fs, uint32_t indirect, uint32_t length)
{
	uint32_t id = indirect >> 8, sector = indirect & 0xff;
	long zone_size = (8L << fs->log2secsize) - fs->zone_spare;
	int zones = fs->nzones > 0 ? fs->nzones : 1, zi, z;
	size_t skip = sector ? (size_t)(sector - 1) << fs->log2secsize : 0, have = 0;
	uint8_t *out = malloc(length ? length : 1);

	if (!out)
		return NULL;
	for (zi = 0; zi < zones && have < length; zi++)
	{
		const uint8_t *map;
		z = (start_zone(fs, id) + zi) % zones;
		map = fs->d + fs->map + ((size_t)z << fs->log2secsize);
		long first = z ? 32 : 32 + 480;
		long end = zones == 1 ? zone_size : 32 + zone_size;
		long startblk = z ? z * zone_size - 480 : 0;
		long bit = first;
		if (end > (8L << fs->log2secsize))
			end = 8L << fs->log2secsize;
		if (fs->map + ((size_t)(z + 1) << fs->log2secsize) > fs->size)
			break;
		while (bit + fs->idlen < end && have < length)
		{
			uint32_t frag = 0;
			long start = bit;
			int k;
			for (k = 0; k < fs->idlen; k++, bit++)
				if (map[bit >> 3] & (1 << (bit & 7)))
					frag |= 1u << k;
			while (bit < end && !(map[bit >> 3] & (1 << (bit & 7))))
				bit++;
			bit++;
			if (frag == id)
			{
				size_t addr = (size_t)(start - first + startblk) << fs->log2bpmb;
				size_t len = (size_t)(bit - start) << fs->log2bpmb, n;
				if (skip >= len)
				{
					skip -= len;
					continue;
				}
				addr += skip;
				len -= skip;
				skip = 0;
				if (addr >= fs->size)
					break;
				if (addr + len > fs->size)
					len = fs->size - addr;
				n = length - have < len ? length - have : len;
				memcpy(out + have, fs->d + addr, n);
				have += n;
			}
		}
	}
	if (have < length)
	{
		free(out);
		return NULL;
	}
	return out;
}

static uint8_t *object_read(const adfs_t *fs, const adfs_entry_t *e)
{
	if (fs->format == 'E' || fs->format == 'F')
		return newmap_read(fs, e->indirect, e->length);
	if (fs->format == 'L' || fs->format == 'D')
	{
		size_t addr = (size_t)e->indirect * 256;
		uint8_t *out;
		if (addr + e->length > fs->size)
			return NULL;
		out = malloc(e->length ? e->length : 1);
		if (out)
			memcpy(out, fs->d + addr, e->length);
		return out;
	}
	return NULL;
}

/*A RISC OS leaf name as HostFS stores it: '/' becomes '.', and a filetype
  (other than Text) or load/exec addresses go after a comma*/
static void host_leaf(const adfs_entry_t *e, char *out, size_t size)
{
	char name[11];
	size_t i;
	for (i = 0; e->name[i] && i < 10; i++)
	{
		char c = e->name[i];
		/*as HostFS names them ("ready?" is "ready#" on the host)*/
		name[i] = c == '/' ? '.' : c == '?' ? '#' : c == '<' ? '$' : c == '>' ? '^' :
			  (strchr("\\:*\"|", c) ? '_' : c);
	}
	name[i] = 0;
	if (e->is_dir)
		snprintf(out, size, "%s", name);
	else if (e->type >= 0)
		snprintf(out, size, e->type == 0xfff ? "%s" : "%s,%03x", name, e->type);
	else
		snprintf(out, size, "%s,%x-%x", name, (unsigned)e->load, (unsigned)e->exec);
}

static int extract_dir(const adfs_t *fs, size_t base, const char *dest, int depth)
{
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	int n = read_dir(fs, base, e, ADFS_MAX_ENTRIES), i, files = 0;

	if (n < 0 || depth > 12 || abox_mkdir_p(dest))
		return -1;
	for (i = 0; i < n; i++)
	{
		char leaf[32], path[ABOX_PATH_MAX];
		host_leaf(&e[i], leaf, sizeof(leaf));
		if (snprintf(path, sizeof(path), "%s%c%s", dest, ABOX_SEP, leaf) >= (int)sizeof(path))
			return -1;
		if (e[i].is_dir)
		{
			size_t sub = object_address(fs, e[i].indirect);
			int got;
			if (sub == (size_t)-1)
				return -1;
			got = extract_dir(fs, sub, path, depth + 1);
			if (got < 0)
				return -1;
			files += got;
		}
		else
		{
			uint8_t *data = object_read(fs, &e[i]);
			FILE *f;
			if (!data)
				return -1;
			f = fopen(path, "wb");
			if (!f || fwrite(data, 1, e[i].length, f) != e[i].length)
			{
				if (f)
					fclose(f);
				free(data);
				return -1;
			}
			fclose(f);
			free(data);
			files++;
		}
	}
	return files;
}

int abox_adf_extract(const uint8_t *d, size_t size, const char *dest_dir)
{
	adfs_t fs;
	if (adfs_open(&fs, d, size) || !fs.format)
		return -1;
	return extract_dir(&fs, fs.root, dest_dir, 0);
}

/* ----------------------------------------------------- broken directories */

static uint32_t ror13(uint32_t x) { return (x >> 13) | (x << 19); }

/*A new-format ("Nick") directory's check byte: the words, then the odd
  bytes, of its entries up to the terminating zero; then the tail's words
  from 40 bytes before the end, leaving out the last word (which holds the
  check byte); folded to a byte. Worked out from good directories and
  checked against FileCore, which says "Broken directory" when it differs.*/
static uint8_t nick_check_byte(const uint8_t *dir, size_t dsize)
{
	size_t end = 5, p;
	uint32_t r = 0;

	while (end + 26 <= dsize - 41 && dir[end])
		end += 26;
	for (p = 0; p + 4 <= end; p += 4)
		r = ror13(r) ^ rd32(dir + p);
	for (; p < end; p++)
		r = ror13(r) ^ dir[p];
	for (p = dsize - 40; p + 4 <= dsize - 4; p += 4)
		r = ror13(r) ^ rd32(dir + p);
	r ^= r >> 16;
	r ^= r >> 8;
	return (uint8_t)r;
}

static int repair_dir(const adfs_t *fs, uint8_t *d, size_t base, int depth)
{
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	const size_t dsize = 2048;
	int fixed = 0, n, i;

	if (depth > 12 || base + dsize > fs->size || memcmp(d + base + 1, "Nick", 4) ||
	    memcmp(d + base + dsize - 5, "Nick", 4))
		return 0;
	/*The start and end of a directory carry the same sequence number, so
	  a directory written only half way shows; the check byte covers the
	  rest. Either wrong and FileCore refuses the whole folder.*/
	if (d[base] != d[base + dsize - 6] || nick_check_byte(d + base, dsize) != d[base + dsize - 1])
	{
		d[base + dsize - 6] = d[base];
		d[base + dsize - 1] = nick_check_byte(d + base, dsize);
		fixed++;
	}
	n = read_dir(fs, base, e, ADFS_MAX_ENTRIES);
	for (i = 0; i < n; i++)
		if (e[i].is_dir)
		{
			size_t sub = object_address(fs, e[i].indirect);
			if (sub != (size_t)-1)
				fixed += repair_dir(fs, d, sub, depth + 1);
		}
	return fixed;
}

int abox_adf_repair_dirs(uint8_t *d, size_t size)
{
	adfs_t fs;
	if (adfs_open(&fs, d, size) || (fs.format != 'E' && fs.format != 'F'))
		return 0;
	return repair_dir(&fs, d, fs.root, 0);
}

/* ------------------------------------------------ an archive on a floppy */

/*A disc holding nothing but one archive file (Spark &DDC or ArcFS &3FB),
  as freeware was often passed on ("Gags" on a disc of its own): a real
  Archimedes needs SparkFS or ArcFS loaded to open it. Returns the archive's
  data (to free) and its name, or NULL if the disc isn't like that.*/
uint8_t *abox_adf_lone_archive(const uint8_t *d, size_t size, char name[11], size_t *length)
{
	adfs_t fs;
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	int n, i, found = -1;

	if (adfs_open(&fs, d, size) || !fs.format || (n = read_dir(&fs, fs.root, e, ADFS_MAX_ENTRIES)) <= 0)
		return NULL;
	for (i = 0; i < n; i++)
	{
		if (e[i].is_dir)
			return NULL; /*an application or folder: started the usual way*/
		if (e[i].type == 0xddc || e[i].type == 0x3fb)
		{
			if (found >= 0)
				return NULL; /*several: which is the game isn't clear*/
			found = i;
		}
	}
	if (found < 0)
		return NULL;
	memcpy(name, e[found].name, 11);
	*length = e[found].length;
	return object_read(&fs, &e[found]);
}

static uint32_t jfd_le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

uint8_t *abox_jfd_to_adf(const uint8_t *data, size_t size, size_t *out_size)
{
	uint8_t *raw = NULL, *adf = NULL;
	size_t raw_size = 0;
	uint32_t off_track, off_sector, off_data, tracks, i;
	int spt = 0;

	/*unzip it if it's gzipped*/
	if (size > 2 && data[0] == 0x1f && data[1] == 0x8b)
	{
		z_stream z;
		size_t cap = 4 * 1024 * 1024;
		memset(&z, 0, sizeof(z));
		if (inflateInit2(&z, 16 + MAX_WBITS) != Z_OK)
			return NULL;
		raw = malloc(cap);
		z.next_in = (Bytef *)data;
		z.avail_in = (uInt)size;
		z.next_out = raw;
		z.avail_out = (uInt)cap;
		if (!raw || inflate(&z, Z_FINISH) != Z_STREAM_END)
		{
			inflateEnd(&z);
			free(raw);
			return NULL;
		}
		raw_size = z.total_out;
		inflateEnd(&z);
	}
	else
	{
		raw = malloc(size ? size : 1);
		if (!raw)
			return NULL;
		memcpy(raw, data, size);
		raw_size = size;
	}
	if (raw_size < 48 + 256 || memcmp(raw, "JFDI", 4))
		goto fail;
	off_track = jfd_le32(raw + 24);
	off_sector = jfd_le32(raw + 28);
	off_data = jfd_le32(raw + 32);
	if (off_sector <= off_track || off_sector > raw_size || off_data > raw_size || off_data == 0xffffffff)
		goto fail;
	tracks = (off_sector - off_track) / 4;
	if (tracks > 200)
		tracks = 200;
	/*sectors per track: the 1024-byte sectors on track 0, side 0*/
	{
		uint32_t t0 = jfd_le32(raw + off_track);
		if (t0 == 0xffffffff)
			goto fail;
		for (i = 0; i < 256; i++)
		{
			size_t at = (size_t)off_sector + t0 + i * 8;
			uint32_t h;
			if (at + 8 > raw_size || (h = jfd_le32(raw + at)) == 0xffffffff)
				break;
			if ((h & 3) == 3)
				spt++;
		}
	}
	if (spt != 5 && spt != 10)
		goto fail;
	*out_size = (size_t)160 * spt * 1024;
	adf = calloc(1, *out_size);
	if (!adf)
		goto fail;
	for (i = 0; i < tracks && i < 160; i++)
	{
		uint32_t to = jfd_le32(raw + off_track + i * 4), s;
		if (to == 0xffffffff)
			continue;
		for (s = 0; s < 256; s++)
		{
			size_t at = (size_t)off_sector + to + s * 8;
			uint32_t h, d, id;
			if (at + 8 > raw_size || (h = jfd_le32(raw + at)) == 0xffffffff)
				break;
			d = jfd_le32(raw + at + 4);
			id = (h >> 8) & 0xff;
			if ((h & 3) != 3 || id >= (uint32_t)spt || (size_t)off_data + d + 1024 > raw_size)
				continue;
			memcpy(adf + ((size_t)i * spt + id) * 1024, raw + off_data + d, 1024);
		}
	}
	free(raw);
	return adf;
fail:
	free(raw);
	free(adf);
	return NULL;
}

/* ---------------------------------------------- JFD boot files (ADFFS) */

/*Unzips a JFD if needed: returns a malloc'd copy and its size*/
static uint8_t *jfd_raw(const uint8_t *data, size_t size, size_t *raw_size)
{
	uint8_t *raw;
	if (size > 2 && data[0] == 0x1f && data[1] == 0x8b)
	{
		z_stream z;
		size_t cap = 4 * 1024 * 1024;
		memset(&z, 0, sizeof(z));
		if (inflateInit2(&z, 16 + MAX_WBITS) != Z_OK)
			return NULL;
		raw = malloc(cap);
		z.next_in = (Bytef *)data;
		z.avail_in = (uInt)size;
		z.next_out = raw;
		z.avail_out = (uInt)cap;
		if (!raw || inflate(&z, Z_FINISH) != Z_STREAM_END)
		{
			inflateEnd(&z);
			free(raw);
			return NULL;
		}
		*raw_size = z.total_out;
		inflateEnd(&z);
		return raw;
	}
	raw = malloc(size ? size : 1);
	if (raw)
		memcpy(raw, data, size);
	*raw_size = size;
	return raw;
}

static const char *ci_strstr(const char *h, const char *n);
/*"ADFFS$OSVersion>=&35000": 1 true, 0 false, -1 not a condition on ADFFS's
  variables*/
static int adffs_condition(const char *c, int os_version, int cpu_id)
{
	const char *v;
	int value, have;
	long rhs;
	char op[3] = "";
	while (*c == ' ')
		c++;
	/*ADFFS's other settings (ADFFS$LCDGM: LCD game modes...) don't exist
	  without ADFFS, so a test on one is false - and so is "it AND
	  anything". RISC OS would stop on it with "Unknown operand" (Lotus
	  Turbo Challenge 2).*/
	if (!strncasecmp(c, "ADFFS$", 6) && strncasecmp(c, "ADFFS$OSVersion", 15) && strncasecmp(c, "ADFFS$CPUID", 11) &&
	    !ci_strstr(c, " OR "))
		return 0;
	if (!strncasecmp(c, "ADFFS$OSVersion", 15))
		value = os_version, v = c + 15;
	else if (!strncasecmp(c, "ADFFS$CPUID", 11))
		value = cpu_id, v = c + 11;
	else
		return -1;
	while (*v == ' ')
		v++;
	while ((*v == '<' || *v == '>' || *v == '=') && strlen(op) < 2)
	{
		op[strlen(op)] = *v++;
	}
	while (*v == ' ')
		v++;
	if (*v == '&')
		rhs = strtol(v + 1, NULL, 16);
	else if (isdigit((unsigned char)*v))
		rhs = strtol(v, NULL, 10);
	else
		return -1;
	have = 1;
	if (!strcmp(op, ">="))
		return value >= rhs;
	if (!strcmp(op, "<="))
		return value <= rhs;
	if (!strcmp(op, "<>"))
		return value != rhs;
	if (!strcmp(op, ">"))
		return value > rhs;
	if (!strcmp(op, "<"))
		return value < rhs;
	if (!strcmp(op, "="))
		return value == rhs;
	return have ? -1 : -1;
}

/*strstr, ignoring case (strcasestr isn't on Windows)*/
static const char *ci_strstr(const char *h, const char *n)
{
	size_t l = strlen(n);
	for (; *h; h++)
		if (!strncasecmp(h, n, l))
			return h;
	return NULL;
}

/*JASPP's start-up files name the floppy ("ADFS::FlyingH1.$.Joust"): ADFFS
  gives each disc of a set that name, but here the drive holds the disc as
  it is, whose own name is usually blank, and RISC OS stops with "Disc not
  found" (Flying High). A name for the first disc (ending in 1, or with no
  number) becomes drive 0. Shrinks the line in place.*/
static void jfd_disc_names_to_drive(char *line)
{
	char *at = line;
	while ((at = (char *)ci_strstr(at, "ADFS::")) != NULL)
	{
		char *name = at + 6, *end = name;
		while (*end && *end != '.' && *end != ' ' && *end != '"')
			end++;
		if (*end == '.' && end > name && !(end - name == 1 && isdigit((unsigned char)*name)))
		{
			int first = !isdigit((unsigned char)end[-1]) || (end[-1] == '1' && !(end - name >= 2 && isdigit((unsigned char)end[-2])));
			if (first)
			{
				*name = '0';
				memmove(name + 1, end, strlen(end) + 1);
				end = name + 1;
			}
		}
		at = end;
	}
}

/*Is there a file at host (any ",xxx" filetype suffix)?*/
static int adffs_host_file(const char *host)
{
	char dir[ABOX_PATH_MAX];
	const char *leaf = strrchr(host, '/');
	DIR *d;
	struct dirent *e;
	size_t l;
	int found = 0;
	if (!leaf)
		return 0;
	snprintf(dir, sizeof(dir), "%.*s", (int)(leaf - host), host);
	leaf++;
	l = strlen(leaf);
	if (!l || (d = opendir(dir)) == NULL)
		return 0;
	while ((e = readdir(d)) != NULL && !found)
		if (!strncasecmp(e->d_name, leaf, l) && (e->d_name[l] == 0 || e->d_name[l] == ','))
			found = 1;
	closedir(d);
	return found;
}

/*What the start-up file has set so far, to tell what its lines run*/
typedef struct jfd_ctx_t
{
	const uint8_t *adf;  /*the disc's catalogue, or NULL*/
	size_t adf_size;
	char dir[96];        /*current directory on the floppy ("!!MUFC!!")*/
	char obey_dir[96];   /*Obey$Dir*/
	int sets_dir;        /*the file changes directory itself*/
	int dir_done;        /*...or one has been put in for it*/
	char keys[16][2048]; /*function key strings it builds up with Set Key$n*/
	int key_set[16];
	char typed[8192];    /*what pressing them types, in order*/
	int no_music;        /*ADFFS's music player was left out*/
} jfd_ctx_t;

/*A floppy path as the catalogue reader wants it ("!Game.File"), from
  "ADFS::0.$.!Game", ":0.$.!Game", "$.!Game", "<Obey$Dir>.File" or a name
  in the current directory. Returns 0, or -1 if it isn't on the floppy.*/
static int jfd_disc_path(const jfd_ctx_t *c, const char *in, char *out, size_t size)
{
	const char *p = in;
	if (!strncasecmp(p, "<Obey$Dir>", 10))
	{
		snprintf(out, size, "%s%s", c->obey_dir, p + 10);
		if (out[0] == '.')
			memmove(out, out + 1, strlen(out));
		return 0;
	}
	if (!strncasecmp(p, "ADFS:", 5))
		p += 5;
	if (!strncasecmp(p, ":0.", 3))
		p += 3;
	if (*p == '$')
	{
		p++;
		if (*p == '.')
			p++;
		snprintf(out, size, "%s", p);
		return 0;
	}
	if (strchr(p, ':') || strchr(p, '<'))
		return -1;
	if (c->dir[0])
	{
		size_t dl = strlen(c->dir), pl = strlen(p);
		if (dl + pl + 2 > size)
			return -1;
		memcpy(out, c->dir, dl);
		out[dl] = '.';
		memcpy(out + dl + 1, p, pl + 1);
	}
	else
		snprintf(out, size, "%s", p);
	return 0;
}

/*Writes what the start-up file's function keys type to a file and reads
  it in with Exec*/
static void jfd_flush_typed(jfd_ctx_t *ctx, char *out, size_t out_size, size_t *o)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	size_t n;
	abox_user_path(path, sizeof(path), "hostfs/AboxKeys,fff");
	f = fopen(path, "wb");
	if (f)
	{
		fwrite(ctx->typed, 1, strlen(ctx->typed), f);
		if (!fclose(f))
		{
			n = (size_t)snprintf(out + *o, out_size - *o, "Exec HostFS:$.AboxKeys\n");
			if (*o + n < out_size)
				*o += n;
		}
	}
	ctx->typed[0] = 0;
}

/*One command, after IF has been decided: what to write for it (or nothing)*/
static void adffs_command(jfd_ctx_t *ctx, const char *cmd, char *out, size_t out_size, size_t *o)
{
	/*ADFFS's own commands: settings for its JIT and Risc PC support, which
	  this machine doesn't need, or nothing to do here*/
	static const char *const nothing[] = { "ADFRemapVideoMemory", "ADFEmulateRISCOS", "GOARM3JIT", "JITMEMORYA",
					       "ADFHideHourglass", "ADFPause", "ADFMemorySize", "ADFFlush",
					       "ADFSaveCMOS", "ADFLoadCMOS", "ADFBreak", "FontFree", "StoreCSD", "RestoreCSD", NULL };
	int k;
	size_t n;
	while (*cmd == ' ' || *cmd == '*')
		cmd++;
	if (!*cmd)
		return;
	/*test scripts: keep the screen on (VDU 21 hides what the file types)*/
	if (getenv("ABOX_JFD_SHOW") && !strncasecmp(cmd, "ECHO <21>", 9))
		return;
	/*Function keys that type into BASIC (Minotaur's patches): the file
	  builds each one up with "Set Key$0 <Key$0>more", which soon passes
	  RISC OS's 255-character command line and gets cut off. Collect the
	  whole strings, then put each in as pieces on spare keys when the file
	  presses the key with FX 138,0,128+n.*/
	if (ctx && !strncasecmp(cmd, "Set Key$", 8) && isdigit((unsigned char)cmd[8]))
	{
		int kn = atoi(cmd + 8);
		const char *v = cmd + 8;
		while (isdigit((unsigned char)*v))
			v++;
		if (kn >= 0 && kn < 16 && *v == ' ')
		{
			char self[16];
			size_t have, add;
			while (*v == ' ')
				v++;
			snprintf(self, sizeof(self), "<Key$%d>", kn);
			if (!strncasecmp(v, self, strlen(self)))
				v += strlen(self);
			else
				ctx->keys[kn][0] = 0;
			have = strlen(ctx->keys[kn]);
			add = strlen(v);
			if (have + add < sizeof(ctx->keys[kn]))
			{
				memcpy(ctx->keys[kn] + have, v, add + 1);
				ctx->key_set[kn] = 1;
				return;
			}
		}
	}
	if (ctx && (!strncasecmp(cmd, "FX 138,0,", 9) || !strncasecmp(cmd, "FX138,0,", 8)))
	{
		int code = atoi(cmd + (cmd[2] == ' ' ? 9 : 8)), kn = code - 128;
		if (kn >= 0 && kn < 16 && ctx->key_set[kn])
		{
			/*The keys' text goes into a file read with Exec instead: RISC
			  OS 3 drops what is left in the keyboard buffer when BASIC
			  starts (only "BASIC -load MINOM" got typed). GSTrans by hand:
			  |M is Return, |F Ctrl-F, || a bar.*/
			const char *v = ctx->keys[kn];
			size_t have = strlen(ctx->typed);
			for (; *v && have + 2 < sizeof(ctx->typed); v++)
			{
				char ch = *v;
				if (ch == '|' && v[1])
				{
					v++;
					if (*v == '|')
						ch = '|';
					else if (*v == '?')
						ch = 127;
					else if (*v == '!')
						ch = 0; /*top-bit prefix: not used by these files*/
					else
						ch = (char)(toupper((unsigned char)*v) & 31);
					if (!ch)
						continue;
				}
				ctx->typed[have++] = ch;
			}
			ctx->typed[have] = 0;
			return;
		}
	}
	/*the next command after the presses is what reads them: start the
	  file of their text just before it*/
	if (ctx && ctx->typed[0] && strncasecmp(cmd, "FX 225", 6) && strncasecmp(cmd, "FX225", 5) &&
	    strncasecmp(cmd, "ECHO", 4))
	{
		/*GOS then a typed "BASIC -load MINOM": every line, that one too, is
		  read from the file at the Supervisor prompt, as ADFFS typed them
		  there (Minotaur)*/
		jfd_flush_typed(ctx, out, out_size, o);
	}
	/*a newer floating point emulator from the disc (for later machines):
	  RISC OS 3's own is used*/
	if (!strncasecmp(cmd, "RMEnsure FPEmulator", 19))
		return;
	/*any other ADFFS command ("ADFMount", "ADFForceVSync"...: ADF and a
	  capital, where ADFS's own commands go on with an S), its QTM
	  settings, and IfThere (a later RISC OS's command, here only used
	  around ADFFS's ones or optional settings files)*/
	if ((!strncasecmp(cmd, "ADF", 3) && isalpha((unsigned char)cmd[3]) && toupper((unsigned char)cmd[3]) != 'S') ||
	    !strncasecmp(cmd, "Mus2QTM_", 8) || !strncasecmp(cmd, "IfThere ", 8))
		return;
	for (k = 0; nothing[k]; k++)
	{
		n = strlen(nothing[k]);
		if (!strncasecmp(cmd, nothing[k], n) && (cmd[n] == 0 || cmd[n] == ' '))
			return;
	}
	/*Files that come with ADFFS (music players such as QTM, decompressors),
	  as "<ADFFS$Dir>.trackers.QTMModule" or "ADFFS:trackers.QTMModule".
	  If ADFFS's folder has been put in HostFS (user/hostfs/ADFFS), they
	  are used from there. Otherwise, where JASPP put ADFFS's copy of a
	  module in place of one on the disc ("MusMod2" for the disc's
	  "MusMod"), the disc's own is loaded; else the line is left out.*/
	{
		const char *at = ci_strstr(cmd, "<ADFFS$Dir>.");
		size_t skip = 12;
		if (!at)
		{
			at = ci_strstr(cmd, "ADFFS:");
			skip = 6;
		}
		if (at)
		{
			const char *rel = at + skip, *end = rel + strcspn(rel, " ");
			char host[ABOX_PATH_MAX], name[16], path[96], hrel[160];
			size_t len = (size_t)(end - rel), k;
			if (len < 120)
			{
				snprintf(hrel, sizeof(hrel), "hostfs/ADFFS/%.*s", (int)len, rel);
				for (k = 13; hrel[k]; k++)
					if (hrel[k] == '.')
						hrel[k] = '/';
				abox_user_path(host, sizeof(host), hrel);
				if (adffs_host_file(host))
				{
					n = (size_t)snprintf(out + *o, out_size - *o, "%.*sHostFS:$.ADFFS.%.*s%s\n", (int)(at - cmd), cmd,
							     (int)len, rel, end);
					if (*o + n < out_size)
						*o += n;
					return;
				}
			}
			const size_t before = *o;
			if (ctx && ctx->adf && ci_strstr(cmd, "RMLoad"))
			{
				const char *leaf = end;
				while (leaf > rel && leaf[-1] != '.')
					leaf--;
				len = (size_t)(end - leaf);
				while (len && isdigit((unsigned char)leaf[len - 1]))
					len--;
				if (len && len < sizeof(name))
				{
					memcpy(name, leaf, len);
					name[len] = 0;
					if (!jfd_disc_path(ctx, name, path, sizeof(path)) &&
					    abox_adf_file_type(ctx->adf, ctx->adf_size, path) == 0xffa)
					{
						n = (size_t)snprintf(out + *o, out_size - *o, "RMLoad %s\n", name);
						if (*o + n < out_size)
							*o += n;
					}
				}
			}
			/*ADFFS's music player isn't here: the game plays without its
			  music, so the lines that use the player go too*/
			if (ctx && *o == before && ci_strstr(cmd, "trackers."))
				ctx->no_music = 1;
			return;
		}
	}
	if (ctx && ctx->no_music)
	{
		static const char *const music[] = { "musload", "muson", "musoff", "musstop", "musplay", "QTMLoad", "QTMStart",
						     "QTMPlay", "QTMStop", "QTMPause", "QTMClear", "QTMVolume", NULL };
		for (k = 0; music[k]; k++)
		{
			n = strlen(music[k]);
			if (!strncasecmp(cmd, music[k], n) && (cmd[n] == 0 || cmd[n] == ' '))
				return;
		}
		if (!strncasecmp(cmd, "RMKill ", 7) && (ci_strstr(cmd, "musicmodule") || ci_strstr(cmd, "QTM")))
			return;
	}
	/*ADFVoices 4: ADFFS's way of setting the number of sound channels*/
	if (!strncasecmp(cmd, "ADFVoices ", 10))
	{
		n = (size_t)snprintf(out + *o, out_size - *o, "Voices %d\n", atoi(cmd + 10));
		if (*o + n < out_size)
			*o += n;
		return;
	}
	/*ScreenSize 160: ADFFS reserving screen memory. RISC OS 3 grows the
	  screen itself when the game changes mode, and ChangeDynamicArea
	  refuses sizes the current mode can't spare ("Bad parameters"), which
	  would stop the whole start-up file*/
	if (!strncasecmp(cmd, "ScreenSize ", 11))
		return;
	/*RMAFree 200: ADFFS making that much room in the module area. Started
	  outside the desktop, the program's memory takes everything else, so
	  the module area can't grow by itself when the game loads its modules:
	  a small BASIC program grows it now.*/
	if (!strncasecmp(cmd, "RMAFree ", 8) && atoi(cmd + 8) > 0 && atoi(cmd + 8) <= 4096)
	{
		char path[ABOX_PATH_MAX], rel[48];
		FILE *f;
		int kb = atoi(cmd + 8);
		snprintf(rel, sizeof(rel), "hostfs/AboxRMA%d,ffb", kb);
		abox_user_path(path, sizeof(path), rel);
		f = fopen(path, "wb");
		if (f)
		{
			fprintf(f, "10SYS \"XOS_ChangeDynamicArea\",1,%d\n", kb * 1024);
			if (!fclose(f))
			{
				n = (size_t)snprintf(out + *o, out_size - *o, "BASIC -quit HostFS:$.AboxRMA%d\n", kb);
				if (*o + n < out_size)
					*o += n;
			}
		}
		return;
	}
	/*SpriteFree 256: ADFFS making room in the system sprite area for the
	  game's *SLOAD (Orion: "No memory in system sprite area")*/
	if (!strncasecmp(cmd, "SpriteFree ", 11) && atoi(cmd + 11) > 0)
	{
		n = (size_t)snprintf(out + *o, out_size - *o, "ChangeDynamicArea -SpriteSize %dK\n", atoi(cmd + 11));
		if (*o + n < out_size)
			*o += n;
		return;
	}
	/*RAMFSSize 32: the RAM disc's size in KB*/
	if (!strncasecmp(cmd, "RAMFSSize ", 10))
	{
		n = (size_t)snprintf(out + *o, out_size - *o, "ChangeDynamicArea -RamFsSize %dK\n", atoi(cmd + 10));
		if (*o + n < out_size)
			*o += n;
		return;
	}
	/*Where it is on the floppy: Dir and Set Obey$Dir*/
	if (ctx && (!strncasecmp(cmd, "Dir ", 4) || !strncasecmp(cmd, "Set Obey$Dir ", 13)))
	{
		const char *arg = cmd + (cmd[0] == 'D' || cmd[0] == 'd' ? 4 : 13);
		char path[96];
		while (*arg == ' ')
			arg++;
		if (!jfd_disc_path(ctx, arg, path, sizeof(path)) || !strncasecmp(arg, "<Obey$Dir>", 10))
		{
			if (cmd[0] == 'D' || cmd[0] == 'd')
				snprintf(ctx->dir, sizeof(ctx->dir), "%s", path);
			else
				snprintf(ctx->obey_dir, sizeof(ctx->obey_dir), "%s", path);
		}
	}
	/*A line that runs a file of a type with no run action here (a tune
	  for ADFFS's music player): RISC OS would stop the whole file with
	  "No run action specified for this file type"*/
	else if (ctx && ctx->adf && !strchr(cmd, ' ') && strncasecmp(cmd, "GOS", 3))
	{
		char path[96];
		const char *w = cmd;
		if (!strncasecmp(w, "Run ", 4))
			w += 4;
		if (!jfd_disc_path(ctx, w, path, sizeof(path)))
		{
			int t = abox_adf_file_type(ctx->adf, ctx->adf_size, path);
			if (t >= 0 && t != 0xff8 && t != 0xffa && t != 0xffb && t != 0xffc && t != 0xfeb && t != 0xffe)
				return;
		}
	}
	n = (size_t)snprintf(out + *o, out_size - *o, "%s\n", cmd);
	if (*o + n < out_size)
		*o += n;
	/*ADFFS starts the game in its own folder: a file that never changes
	  directory expects to be there once it has named that folder*/
	if (ctx && !ctx->sets_dir && !ctx->dir_done && !strncasecmp(cmd, "Set Obey$Dir ", 13))
	{
		ctx->dir_done = 1;
		snprintf(ctx->dir, sizeof(ctx->dir), "%s", ctx->obey_dir);
		n = (size_t)snprintf(out + *o, out_size - *o, "Dir <Obey$Dir>\n");
		if (*o + n < out_size)
			*o += n;
	}
}

size_t abox_jfd_boot_obey(const uint8_t *data, size_t size, int os_version, char *out, size_t out_size)
{
	size_t raw_size = 0, o = 0, len;
	uint8_t *raw = jfd_raw(data, size, &raw_size);
	const int cpu_id = 0x200; /*no ARM3 JIT here: ADFFS's ARM2 lines*/
	jfd_ctx_t ctx;
	char *text, *line, *next;
	if (!out_size)
		return 0;
	out[0] = 0;
	if (!raw || raw_size < 316 || memcmp(raw, "JFDI", 4))
	{
		free(raw);
		return 0;
	}
	len = jfd_le32(raw + 312);
	if (!len || len > raw_size - 316 || len > 64 * 1024)
	{
		free(raw);
		return 0;
	}
	text = malloc(len + 1);
	if (!text)
	{
		free(raw);
		return 0;
	}
	memcpy(text, raw + raw_size - len, len);
	text[len] = 0;
	free(raw);
	/*some discs carry an empty (zeroed) one*/
	if (!text[0])
	{
		free(text);
		return 0;
	}
	memset(&ctx, 0, sizeof(ctx));
	ctx.adf = abox_jfd_to_adf(data, size, &ctx.adf_size);
	/*Calls into ADFFS itself (its SWIs, such as its decompressor at &CD100)
	  can't work without it: start such a disc the usual way*/
	if (strstr(text, "&CD1") || strstr(text, "&cd1") || strstr(text, "ADFFS_"))
	{
		free((void *)ctx.adf);
		free(text);
		return 0;
	}
	/*does it change directory itself?*/
	for (line = text; *line; line++)
		if ((line == text || line[-1] == '\n') && !strncasecmp(line, "Dir ", 4))
			ctx.sets_dir = 1;
	/*where ADFFS starts it: the floppy, with Obey$Dir "@" (some files test
	  for that before setting their own)*/
	/*(no Dir :0.$: a protected disc's own format isn't one ADFS reads)*/
	o = (size_t)snprintf(out, out_size, "ADFS\nSet Obey$Dir @\n");
	if (o >= out_size)
		o = 0;
	for (line = text; line && *line; line = next)
	{
		char *t, *then, *els;
		next = strpbrk(line, "\r\n");
		if (next)
		{
			*next++ = 0;
			while (*next == '\n' || *next == '\r')
				next++;
		}
		t = line;
		while (*t == ' ' || *t == '\t')
			t++;
		if (!*t || *t == '|')
			continue;
		jfd_disc_names_to_drive(t);
		/*IF <ADFFS condition> THEN a [ELSE b]*/
		if (!strncasecmp(t, "IF ", 3) && (then = strstr(t, " THEN ")) != NULL)
		{
			int c;
			*then = 0;
			c = adffs_condition(t + 3, os_version, cpu_id);
			if (c >= 0)
			{
				char *a = then + 6;
				els = strstr(a, " ELSE ");
				if (els)
					*els = 0;
				if (c)
					adffs_command(&ctx, a, out, out_size, &o);
				else if (els)
					adffs_command(&ctx, els + 6, out, out_size, &o);
				continue;
			}
			*then = ' '; /*another kind of IF: RISC OS decides it*/
		}
		adffs_command(&ctx, t, out, out_size, &o);
	}
	if (ctx.typed[0])
		jfd_flush_typed(&ctx, out, out_size, &o);
	free(text);
	free((void *)ctx.adf);
	return o;
}

/*A file's contents by path ("!Game.!Run"), up to max bytes. Returns the
  length read, or -1.*/
long abox_adf_read_file(const uint8_t *d, size_t size, const char *path, char *out, size_t max)
{
	adfs_t fs;
	adfs_entry_t e[ADFS_MAX_ENTRIES];
	size_t dir;
	char part[16];
	int n, c;
	if (!d || adfs_open(&fs, d, size))
		return -1;
	dir = fs.root;
	while (*path)
	{
		size_t len = strcspn(path, ".");
		if (!len || len > 10)
			return -1;
		memcpy(part, path, len);
		part[len] = 0;
		path += len;
		if (*path == '.')
			path++;
		if ((n = read_dir(&fs, dir, e, ADFS_MAX_ENTRIES)) < 0 || (c = find_entry(e, n, part)) < 0)
			return -1;
		if (!*path)
		{
			uint8_t *data;
			size_t l = e[c].length < max ? e[c].length : max;
			if (e[c].is_dir || !(data = object_read(&fs, &e[c])))
				return -1;
			memcpy(out, data, l);
			free(data);
			return (long)l;
		}
		if (!e[c].is_dir)
			return -1;
		dir = object_address(&fs, e[c].indirect);
		if (dir == (size_t)-1)
			return -1;
	}
	return -1;
}

/* ------------------------------------------------- BBC Micro discs (.ssd) */

/*A BBC Micro DFS disc (.ssd, or side 0 of a .dsd) made into an ADFS L-format
  floppy that Acorn's BBC Micro emulator, !65Host, can read: its ARFS filing
  system reads the floppy in drive 0 (ADFS::0), not a DFS disc or HostFS.
  The BBC files go in $ (DFS directories other than $ become folders, so
  "1.LEVD1" is found), with their BBC load and execution addresses, and a
  !PlayBBC application that starts !65Host with the disc's own boot option
  (&B03 !BOOT runs !BOOT as an exec file, as SHIFT-BREAK did). The image is
  written as an .adl file stores it: sides interleaved by track, while
  FileCore numbers an L-format disc's sectors side 0 first (tracks 0-79),
  then side 1.*/
#define BBC_L_SECTORS 2560
typedef struct { char name[11]; uint32_t load, exec, len, sector; int dir; } bbc_entry_t;

static int bbc_entry_cmp(const void *a, const void *b)
{
	return strcasecmp(((const bbc_entry_t *)a)->name, ((const bbc_entry_t *)b)->name);
}

static void bbc_write_dir(uint8_t *img, uint32_t sector, const char *name, uint32_t parent, bbc_entry_t *e, int n)
{
	uint8_t *d = img + (size_t)sector * 256;
	int k, c;
	memset(d, 0, 0x500);
	memcpy(d + 1, "Hugo", 4);
	qsort(e, n, sizeof(*e), bbc_entry_cmp);
	for (k = 0; k < n && k < 47; k++)
	{
		uint8_t *o = d + 5 + k * 26;
		for (c = 0; c < 10; c++)
			o[c] = e[k].name[c] && c < (int)strlen(e[k].name) ? (uint8_t)e[k].name[c] : '\r';
		o[0] |= 0x80; /*R*/
		o[1] |= 0x80; /*W*/
		if (e[k].dir)
			o[3] |= 0x80; /*D*/
		o[10] = e[k].load; o[11] = e[k].load >> 8; o[12] = e[k].load >> 16; o[13] = e[k].load >> 24;
		o[14] = e[k].exec; o[15] = e[k].exec >> 8; o[16] = e[k].exec >> 16; o[17] = e[k].exec >> 24;
		o[18] = e[k].len; o[19] = e[k].len >> 8; o[20] = e[k].len >> 16; o[21] = e[k].len >> 24;
		o[22] = e[k].sector; o[23] = e[k].sector >> 8; o[24] = e[k].sector >> 16;
	}
	for (c = 0; c < 10; c++)
		d[0x4CC + c] = c < (int)strlen(name) ? (uint8_t)name[c] : '\r';
	d[0x4D6] = parent; d[0x4D7] = parent >> 8; d[0x4D8] = parent >> 16;
	for (c = 0; c < 19; c++)
		d[0x4D9 + c] = c < (int)strlen(name) ? (uint8_t)name[c] : '\r';
	memcpy(d + 0x4FB, "Hugo", 4);
}

static uint8_t bbc_map_check(const uint8_t *b)
{
	unsigned s = 255;
	int i;
	for (i = 254; i >= 0; i--)
	{
		s += b[i];
		if (s > 255)
			s = (s & 255) + 1;
	}
	return (uint8_t)s;
}

int abox_bbc_disc_to_adl(const uint8_t *disc, size_t size, int dsd, uint8_t *adl)
{
	/*DFS sector n: track n/10, sector n%10 (a .dsd interleaves its sides by track)*/
	#define BBC_SECT(n) (dsd ? ((size_t)((n) / 10) * 20 + (n) % 10) * 256 : (size_t)(n) * 256)
	static uint8_t img[BBC_L_SECTORS * 256];
	bbc_entry_t root[47], sub[8][31];
	char subname[8];
	int nsub = 0, nroot = 0, nsubent[8] = { 0 };
	uint32_t next = 7, subsect[8];
	const uint8_t *cat0 = disc, *cat1 = disc + 256;
	int files, k, boot = -1, opt;
	if (size < 512)
		return -1;
	files = cat1[5] >> 3;
	if ((cat1[5] & 7) || files > 31 || ((cat1[6] & 3) << 8 | cat1[7]) < 2)
		return -1;
	opt = (cat1[6] >> 4) & 3;
	memset(img, 0, sizeof(img));
	/*(!PlayBBC first, in track 0, where Archimedes' Box looks for the disc's
	  program before it starts)*/
	for (k = 0; k < files; k++)
		if ((cat0[15 + k * 8] & 0x7F) == '$' && !strncasecmp((const char *)cat0 + 8 + k * 8, "!BOOT  ", 7))
			boot = 1;
	/*!PlayBBC: starts !65Host on this disc*/
	{
		char run[400];
		uint32_t app = next, file = next + 5;
		bbc_entry_t ae[1];
		int n;
		if (boot > 0)
			n = snprintf(run, sizeof(run), "| Archimedes' Box: plays this BBC Micro disc through !65Host\n"
				     "If \"<65Host$Dir>\" = \"\" Then Error 0 !65host cannot be found.\n"
				     "Dir <Obey$Dir>.^\nRun <65Host$Dir>.!Run &B0%d !BOOT\n", opt ? opt : 3);
		else
			n = snprintf(run, sizeof(run), "| Archimedes' Box: plays this BBC Micro disc through !65Host\n"
				     "If \"<65Host$Dir>\" = \"\" Then Error 0 !65host cannot be found.\n"
				     "Dir <Obey$Dir>.^\nRun <65Host$Dir>.!Run\n");
		memcpy(img + (size_t)file * 256, run, n);
		snprintf(ae[0].name, sizeof(ae[0].name), "!Run");
		ae[0].load = 0xFFFFEB00; ae[0].exec = 0; ae[0].len = n; ae[0].sector = file; ae[0].dir = 0;
		bbc_write_dir(img, app, "!PlayBBC", 2, ae, 1);
		next = file + 2;
		bbc_entry_t *e = &root[nroot++];
		snprintf(e->name, sizeof(e->name), "!PlayBBC");
		e->load = e->exec = 0; e->len = 0x500; e->sector = app; e->dir = 1;
	}
	for (k = 0; k < files; k++)
	{
		const uint8_t *nm = cat0 + 8 + k * 8, *in = cat1 + 8 + k * 8;
		char dirc = (char)(nm[7] & 0x7F), name[11];
		uint32_t load = in[0] | in[1] << 8 | ((in[6] >> 2) & 3) << 16;
		uint32_t exec = in[2] | in[3] << 8 | ((in[6] >> 6) & 3) << 16;
		uint32_t len = in[4] | in[5] << 8 | ((in[6] >> 4) & 3) << 16;
		uint32_t start = in[7] | (in[6] & 3) << 8, sectors = (len + 255) / 256, s;
		int c, j;
		bbc_entry_t *e;
		for (c = 0; c < 7 && nm[c] != ' ' && nm[c]; c++)
		{
			char ch = (char)(nm[c] & 0x7F);
			/*characters an ADFS name can't have*/
			name[c] = strchr(" .:*#$&@^%\\\"", ch) || ch < 33 ? '_' : ch;
		}
		name[c] = 0;
		if (!c)
			continue;
		if ((load & 0x30000) == 0x30000)
			load |= 0xFFFF0000;
		if ((exec & 0x30000) == 0x30000)
			exec |= 0xFFFF0000;
		if (next + sectors + 64 > BBC_L_SECTORS)
			return -1;
		for (s = 0; s < sectors; s++)
		{
			size_t from = BBC_SECT(start + s);
			if (from + 256 <= size)
				memcpy(img + (size_t)(next + s) * 256, disc + from, 256);
		}
		if (len % 256 && sectors)
			memset(img + (size_t)(next + sectors - 1) * 256 + len % 256, 0, 256 - len % 256);
		if (dirc == '$')
		{
			e = &root[nroot++];
		}
		else
		{
			for (j = 0; j < nsub && subname[j] != dirc; j++)
				;
			if (j == nsub)
			{
				if (nsub == 8)
					return -1;
				subname[nsub++] = dirc;
			}
			e = &sub[j][nsubent[j]++];
		}
		snprintf(e->name, sizeof(e->name), "%s", name);
		e->load = load; e->exec = exec; e->len = len; e->sector = next; e->dir = 0;
		next += sectors ? sectors : 1;
	}
	/*the DFS directories as folders*/
	for (k = 0; k < nsub; k++)
	{
		char nm[2] = { subname[k], 0 };
		subsect[k] = next;
		next += 5;
		bbc_write_dir(img, subsect[k], nm, 2, sub[k], nsubent[k]);
		bbc_entry_t *e = &root[nroot++];
		snprintf(e->name, sizeof(e->name), "%c", strchr(" .:*#$&@^%\\\"", subname[k]) ? '_' : subname[k]);
		e->load = e->exec = 0; e->len = 0x500; e->sector = subsect[k]; e->dir = 1;
	}
	bbc_write_dir(img, 2, "$", 2, root, nroot);
	/*the free space map: one run from the first free sector to the end*/
	img[0] = next; img[1] = next >> 8; img[2] = next >> 16;
	img[256] = (BBC_L_SECTORS - next); img[257] = (BBC_L_SECTORS - next) >> 8; img[258] = (BBC_L_SECTORS - next) >> 16;
	img[252] = BBC_L_SECTORS & 255; img[253] = BBC_L_SECTORS >> 8; img[254] = 0;
	img[256 + 254] = 3;
	img[255] = bbc_map_check(img);
	img[511] = bbc_map_check(img + 256);
	/*side 0 first as FileCore counts, interleaved by track as the .adl holds it*/
	for (k = 0; k < BBC_L_SECTORS; k++)
	{
		int t = k / 16, s = k % 16;
		int phys = t < 80 ? (t * 2) * 16 + s : ((t - 80) * 2 + 1) * 16 + s;
		memcpy(adl + (size_t)phys * 256, img + (size_t)k * 256, 256);
	}
	return (int)next;
	#undef BBC_SECT
}
