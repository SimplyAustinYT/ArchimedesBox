/*Archimedes' Box - game database

  gamedb/archimedes-games.json (CC0, see docs/GAMEDB.md) describes known
  games: how to recognise them, their original controls, a suggested
  controller layout and how to start them. Games are recognised by, in
  order:

    1. the player's own answer to "which game is this?" (by SHA-1)
    2. the exact disc image: SHA-1, or CRC32 + size (TOSEC/other dumps)
    3. the programs on the disc (e.g. "!Chess3D"), so renamed files, other
       dump groups and cracked copies are still recognised
    4. the title from the file name, with TOSEC/GoodTools tags removed

  Hashes are of the disc image itself (unzipped), never of a zip, so the
  same disc is recognised whatever it is called or packed in.

  Licensed under GPL v2.0, see COPYING.*/

#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "abox_gamedb.h"
#include "abox.h"
#include "abox_archive.h"
#include "abox_update.h"
#include <zlib.h>
#include "thirdparty/cjson/cJSON.h"

/* -------------------------------------------------------------------- SHA-1 */

typedef struct
{
	uint32_t h[5];
	uint64_t len;
	uint8_t buf[64];
	size_t used;
} sha1_ctx;

#define ROL(v, n) (((v) << (n)) | ((v) >> (32 - (n))))

static void sha1_block(sha1_ctx *c, const uint8_t *p)
{
	uint32_t w[80], a, b, d, e, f, k, t, cc;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (i = 16; i < 80; i++)
		w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4];
	for (i = 0; i < 80; i++)
	{
		if (i < 20)      { f = (b & cc) | (~b & d);           k = 0x5a827999; }
		else if (i < 40) { f = b ^ cc ^ d;                    k = 0x6ed9eba1; }
		else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8f1bbcdc; }
		else             { f = b ^ cc ^ d;                    k = 0xca62c1d6; }
		t = ROL(a, 5) + f + e + k + w[i];
		e = d; d = cc; cc = ROL(b, 30); b = a; a = t;
	}
	c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}

void abox_sha1_hex(const uint8_t *data, size_t size, char out[41])
{
	sha1_ctx c = { { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 }, 0, { 0 }, 0 };
	size_t i, n;
	uint64_t bits = (uint64_t)size * 8;

	for (i = 0; i + 64 <= size; i += 64)
		sha1_block(&c, data + i);
	n = size - i;
	memcpy(c.buf, data + i, n);
	c.buf[n++] = 0x80;
	if (n > 56)
	{
		memset(c.buf + n, 0, 64 - n);
		sha1_block(&c, c.buf);
		n = 0;
	}
	memset(c.buf + n, 0, 56 - n);
	for (i = 0; i < 8; i++)
		c.buf[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
	sha1_block(&c, c.buf);
	for (i = 0; i < 5; i++)
		sprintf(out + i * 8, "%08x", c.h[i]);
	out[40] = 0;
}

/*SHA-1 of data that comes in pieces (a CD image too big to read at once)*/
static void sha1_add(sha1_ctx *c, const uint8_t *data, size_t size)
{
	c->len += size;
	while (size)
	{
		size_t n = 64 - c->used < size ? 64 - c->used : size;
		memcpy(c->buf + c->used, data, n);
		c->used += n;
		data += n;
		size -= n;
		if (c->used == 64)
		{
			sha1_block(c, c->buf);
			c->used = 0;
		}
	}
}

static void sha1_finish(sha1_ctx *c, char out[41])
{
	uint64_t bits = c->len * 8;
	size_t n = c->used, i;

	c->buf[n++] = 0x80;
	if (n > 56)
	{
		memset(c->buf + n, 0, 64 - n);
		sha1_block(c, c->buf);
		n = 0;
	}
	memset(c->buf + n, 0, 56 - n);
	for (i = 0; i < 8; i++)
		c->buf[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
	sha1_block(c, c->buf);
	for (i = 0; i < 5; i++)
		sprintf(out + i * 8, "%08x", c->h[i]);
	out[40] = 0;
}

/* ------------------------------------------------------------------ titles */

static int ieq(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

void abox_title_key(const char *name, char *out, size_t size)
{
	char tmp[256];
	const char *base = name + strlen(name), *dot;
	size_t o = 0, i;
	int depth = 0;

	while (base > name && base[-1] != '/' && base[-1] != '\\')
		base--;
	snprintf(tmp, sizeof(tmp), "%s", base);
	dot = strrchr(tmp, '.');
	/*a file extension (".adf", ".zip"), not a version ("Countrysides 1.0")*/
	if (dot && strlen(dot) <= 5 && isalpha((unsigned char)dot[1]))
	{
		static const char *const inner[] = { ".iso", ".bincue", ".cue", ".bin", ".adf", ".jfd", ".hfe", ".img", ".cdr" };
		size_t k;
		tmp[dot - tmp] = 0;
		/*a disc image packed in an archive: "Ankh (1998).bincue.zip"*/
		dot = strrchr(tmp, '.');
		for (k = 0; dot && k < sizeof(inner) / sizeof(inner[0]); k++)
			if (!strcasecmp(dot, inner[k]))
			{
				tmp[dot - tmp] = 0;
				break;
			}
	}
	/*JASPP's file names end in the disc's product code: "Sensible Soccer
	  (1993) (Renegade) F1032601"*/
	{
		size_t l = strlen(tmp), k;
		if (l > 9 && tmp[l - 9] == ' ' && tmp[l - 8] == 'F')
		{
			for (k = l - 7; k < l && isdigit((unsigned char)tmp[k]); k++)
				;
			if (k == l)
				tmp[l - 9] = 0;
		}
	}
	/*Archive-style names: "Last Ninja, The (1992)..." is "The Last Ninja"*/
	{
		static const char *const articles[] = { ", The", ", A", ", An" };
		size_t k, end = strcspn(tmp, "([{");
		while (end > 0 && tmp[end - 1] == ' ')
			end--;
		for (k = 0; k < sizeof(articles) / sizeof(articles[0]); k++)
		{
			size_t al = strlen(articles[k]);
			if (end > al && !strncasecmp(tmp + end - al, articles[k], al))
			{
				char moved[256];
				snprintf(moved, sizeof(moved), "%s %.*s%s", articles[k] + 2, (int)(end - al), tmp, tmp + end);
				snprintf(tmp, sizeof(tmp), "%s", moved);
				break;
			}
		}
	}
	/*Drop (year)(publisher)[cr] style tags and anything after them*/
	for (i = 0; tmp[i] && o + 1 < size; i++)
	{
		char ch = tmp[i];
		if (ch == '(' || ch == '[' || ch == '{')
		{
			depth++;
			continue;
		}
		if (ch == ')' || ch == ']' || ch == '}')
		{
			if (depth)
				depth--;
			continue;
		}
		if (depth)
			continue;
		if (ch == '&' && o + 4 < size)
		{
			/*"Humanoids & Robotix" is "Humanoids and Robotix"*/
			memcpy(out + o, "and", 3);
			o += 3;
		}
		else if (isalnum((unsigned char)ch))
			out[o++] = (char)tolower((unsigned char)ch);
	}
	out[o] = 0;
	/*"... disc 1", "... disk1of2", "... side a" at the end*/
	{
		static const char *const tails[] = { "disc", "disk", "side" };
		size_t t;
		for (t = 0; t < 3; t++)
		{
			char *p = strstr(out, tails[t]);
			if (p && p != out)
			{
				char *q = p + strlen(tails[t]);
				int ok = 1;
				for (; *q; q++)
					if (!isdigit((unsigned char)*q) && !strchr("ofab", *q))
						ok = 0;
				if (ok)
					*p = 0;
			}
		}
	}
}

/* ------------------------------------------------------------- fingerprint */

/*A JFD disc (JASPP's capture of a floppy, usually gzipped) laid out as a
  plain ADFS image, so its catalogue can be read before the game starts:
  every 1024-byte sector by its track, side and number. Returns a new
  buffer (free it) and its size, or NULL for a disc that isn't a standard
  800K or 1.6MB ADFS one.*/

int abox_disc_fingerprint_data(const uint8_t *data, size_t size, const char *file_name, abox_disc_info_t *info)
{
	memset(info, 0, sizeof(*info));
	info->size = (uint32_t)size;
	snprintf(info->crc32, sizeof(info->crc32), "%08lx", (unsigned long)crc32(crc32(0L, Z_NULL, 0), data, (uInt)size));
	abox_sha1_hex(data, size, info->sha1);
	info->name_count = -1;
	if (file_name)
	{
		const char *base = file_name + strlen(file_name);
		while (base > file_name && base[-1] != '/' && base[-1] != '\\')
			base--;
		snprintf(info->file_name, sizeof(info->file_name), "%s", base);
		abox_title_key(file_name, info->title_key, sizeof(info->title_key));
		{
			const char *dot = strrchr(base, '.');
			if (dot && (ieq(dot, ".adf") || ieq(dot, ".adl")))
				info->name_count = abox_adf_root_names(data, size, info->names, ABOX_DISC_MAX_NAMES);
			else if (dot && ieq(dot, ".jfd"))
			{
				size_t adf_size;
				uint8_t *adf = abox_jfd_to_adf(data, size, &adf_size);
				if (adf)
				{
					int n = abox_adf_root_names(adf, adf_size, info->names, ABOX_DISC_MAX_NAMES);
					if (n > 0)
						info->name_count = n;
					free(adf);
				}
			}
		}
	}
	return 0;
}

static int read_whole(const char *path, uint8_t **data, size_t *size)
{
	FILE *f = fopen(path, "rb");
	long n;

	*data = NULL;
	if (!f)
		return -1;
	if (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 || n > 64 * 1024 * 1024 || fseek(f, 0, SEEK_SET))
	{
		fclose(f);
		return -1;
	}
	*data = malloc(n ? (size_t)n : 1);
	if (!*data || fread(*data, 1, (size_t)n, f) != (size_t)n)
	{
		free(*data);
		*data = NULL;
		fclose(f);
		return -1;
	}
	fclose(f);
	*size = (size_t)n;
	return 0;
}

/*Remove an (empty) folder*/
static void abox_rmdir(const char *dir)
{
#ifdef _WIN32
	_rmdir(dir);
#else
	rmdir(dir);
#endif
}

static int fingerprint_stream(const char *path, abox_disc_info_t *info)
{
	/*(its own buffer: discs are checked on several threads at once)*/
	enum { BUF = 1 << 20 };
	uint8_t *buf;
	sha1_ctx c = { { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 }, 0, { 0 }, 0 };
	uLong crc = crc32(0L, Z_NULL, 0);
	uint64_t total = 0;
	size_t got;
	FILE *f = fopen(path, "rb");

	if (!f)
		return -1;
	buf = (uint8_t *)malloc(BUF);
	if (!buf)
	{
		fclose(f);
		return -1;
	}
	abox_disc_fingerprint_data((const uint8_t *)"", 0, path, info);
	while ((got = fread(buf, 1, BUF, f)) > 0)
	{
		crc = crc32(crc, buf, (uInt)got);
		sha1_add(&c, buf, got);
		total += got;
	}
	fclose(f);
	free(buf);
	if (total > 0xffffffffu)
		return -1;
	info->size = (uint32_t)total;
	snprintf(info->crc32, sizeof(info->crc32), "%08lx", (unsigned long)crc);
	sha1_finish(&c, info->sha1);
	return 0;
}

int abox_disc_fingerprint(const char *game_path, abox_disc_info_t *info)
{
	char image[ABOX_PATH_MAX], tmp_dir[ABOX_PATH_MAX], err[256];
	const char *use = game_path;
	uint8_t *data;
	size_t size;
	int r, unzipped = 0;

	/*An archive of application folders (Spark, ArcFS or a RISC OS zip, no
	  disc image): the archive file itself is what's checked, and the
	  applications in it stand in for a disc's root folder*/
	if (abox_archive_is_app_game(game_path))
	{
		char apps[ABOX_DISC_MAX_NAMES][11];
		int n, k;
		if (read_whole(game_path, &data, &size))
			return -1;
		r = abox_disc_fingerprint_data(data, size, game_path, info);
		free(data);
		n = abox_archive_apps(game_path, apps, ABOX_DISC_MAX_NAMES);
		info->name_count = n < 0 ? -1 : n;
		for (k = 0; k < n; k++)
		{
			memcpy(info->names[k], apps[k], sizeof(info->names[k]));
			info->names[k][sizeof(info->names[k]) - 1] = 0;
		}
		return r;
	}
	/*A zipped floppy: unzipped in memory and checked there, with no file
	  written (quicker, and Windows' virus scanner doesn't check a new
	  temporary file for each zip). A zipped CD is too big for that.*/
	if (abox_is_zip_file(game_path) && !abox_zip_game_is_cd(game_path))
	{
		char name[256];
		if (abox_zip_read_game(game_path, &data, &size, name, sizeof(name), err, sizeof(err)))
			return -1;
		r = abox_disc_fingerprint_data(data, size, name, info);
		free(data);
		/*Titles come from the name the player gave the zip, when it has tags*/
		abox_title_key(game_path, info->title_key, sizeof(info->title_key));
		return r;
	}
	if (abox_is_zip_file(game_path))
	{
		/*a folder of its own for each call: discs are checked on several
		  threads at once*/
		{
			static volatile long calls;
			char rel[64];
			snprintf(rel, sizeof(rel), "tmp/fingerprint-%ld", (long)__sync_add_and_fetch(&calls, 1));
			abox_user_path(tmp_dir, sizeof(tmp_dir), rel);
		}
		abox_mkdir_p(tmp_dir);
		if (abox_zip_extract_game(game_path, tmp_dir, image, sizeof(image), err, sizeof(err)))
			return -1;
		use = image;
		unzipped = 1;
	}
	/*A cue sheet: the CD's checksums are those of the .bin it names*/
	{
		const char *dot = strrchr(use, '.');
		if (dot && ieq(dot, ".cue") && abox_cue_bin(use, image, sizeof(image)))
		{
			r = fingerprint_stream(image, info);
			if (!r)
				abox_title_key(game_path, info->title_key, sizeof(info->title_key));
			return r;
		}
	}
	if (read_whole(use, &data, &size))
	{
		/*Too big to read at once: only a CD image is, and it is checked
		  piece by piece (its checksums and name, no catalogue)*/
		{
			const char *dot = strrchr(use, '.');
			r = dot && (ieq(dot, ".iso") || ieq(dot, ".cdr") || ieq(dot, ".bin")) ? fingerprint_stream(use, info) : -1;
		}
		if (unzipped)
		{
			remove(image);
			abox_rmdir(tmp_dir);
			abox_title_key(game_path, info->title_key, sizeof(info->title_key));
		}
		return r;
	}
	r = abox_disc_fingerprint_data(data, size, use, info);
	free(data);
	if (unzipped)
	{
		remove(image);
		abox_rmdir(tmp_dir);
		/*Titles come from the name the player gave the zip, when it has tags*/
		abox_title_key(game_path, info->title_key, sizeof(info->title_key));
	}
	return r;
}

/* ---------------------------------------------------------------- database */

static cJSON **entries;
static cJSON **roots;
static int entry_count, root_count;

static const char *str(const cJSON *obj, const char *name)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, name);
	return cJSON_IsString(v) && v->valuestring ? v->valuestring : "";
}


/*Lookup indexes, built on first use and dropped whenever the entries
  change: the library looks up every file's checksum and game id each time
  it is shown (back from a game too), and a walk through every entry for
  each of 2000+ files took several seconds*/
typedef struct { char sha1[41]; int entry; const cJSON *dump; } sha_ix_t;
typedef struct { const char *id; int entry; } id_ix_t;
static sha_ix_t *sha_ix;
static int sha_ix_count = -1;
static id_ix_t *id_ix;
static int id_ix_count = -1;

static void index_drop(void)
{
	free(sha_ix);
	free(id_ix);
	sha_ix = NULL;
	id_ix = NULL;
	sha_ix_count = id_ix_count = -1;
}

static int sha_ix_cmp(const void *a, const void *b)
{
	const sha_ix_t *x = a, *y = b;
	int r = strcmp(x->sha1, y->sha1);
	return r ? r : x->entry - y->entry; /*the first entry holding it first*/
}

static int id_ix_cmp(const void *a, const void *b)
{
	return strcmp(((const id_ix_t *)a)->id, ((const id_ix_t *)b)->id);
}

static void sha_lower(const char *in, char out[41])
{
	int k;
	for (k = 0; k < 40 && in[k]; k++)
		out[k] = (char)tolower((unsigned char)in[k]);
	out[k] = 0;
}

static void add_entry(cJSON *e)
{
	index_drop();
	cJSON **n;
	if (!cJSON_IsObject(e) || !str(e, "id")[0] || !str(e, "title")[0])
		return;
	n = realloc(entries, (size_t)(entry_count + 1) * sizeof(*n));
	if (!n)
		return;
	entries = n;
	/*A later file (the player's own) replaces an entry with the same id*/
	{
		int c;
		for (c = 0; c < entry_count; c++)
			if (!strcmp(str(entries[c], "id"), str(e, "id")))
			{
				entries[c] = e;
				return;
			}
	}
	entries[entry_count++] = e;
}

int abox_gamedb_load_file(const char *path)
{
	uint8_t *data;
	size_t size;
	cJSON *root, *games, *g, **nr;
	int before = entry_count;

	if (read_whole(path, &data, &size))
		return -1;
	data = realloc(data, size + 1);
	if (!data)
		return -1;
	data[size] = 0;
	root = cJSON_Parse((const char *)data);
	free(data);
	if (!root)
		return -1;
	nr = realloc(roots, (size_t)(root_count + 1) * sizeof(*nr));
	if (!nr)
	{
		cJSON_Delete(root);
		return -1;
	}
	roots = nr;
	roots[root_count++] = root;
	games = cJSON_GetObjectItemCaseSensitive(root, "games");
	if (cJSON_IsArray(games))
	{
		cJSON_ArrayForEach(g, games)
			add_entry(g);
	}
	else
		add_entry(root); /*a single game, as in the gamedb/games folder*/
	return entry_count - before;
}

void abox_gamedb_free(void)
{
	int c;
	index_drop();
	for (c = 0; c < root_count; c++)
		cJSON_Delete(roots[c]);
	free(roots);
	free(entries);
	roots = NULL;
	entries = NULL;
	root_count = entry_count = 0;
}

int abox_gamedb_load_all(const char *program_dir)
{
	char path[ABOX_PATH_MAX];
	DIR *d;
	struct dirent *e;

	abox_gamedb_free();
	/*The shipped database, or a newer signed download of it*/
	abox_gamedb_pick(program_dir, path, sizeof(path));
	abox_gamedb_load_file(path);
	abox_user_path(path, sizeof(path), "gamedb");
	d = opendir(path);
	while (d && (e = readdir(d)) != NULL)
	{
		size_t len = strlen(e->d_name);
		char file[ABOX_PATH_MAX];
		if (len < 6 || !ieq(e->d_name + len - 5, ".json"))
			continue;
		if (snprintf(file, sizeof(file), "%s%c%s", path, ABOX_SEP, e->d_name) < (int)sizeof(file))
			abox_gamedb_load_file(file);
	}
	if (d)
		closedir(d);
	return entry_count;
}

/*Which saved layout a game uses: shared by every copy of the same game
  (TOSEC, No-Intro, renamed, each disc of a set), not tied to one file.*/
void abox_layout_key(int entry, const char *game_path, char *out, size_t size)
{
	char key[80];
	if (entry >= 0 && abox_gamedb_id(entry)[0])
	{
		snprintf(out, size, "db-%.80s", abox_gamedb_id(entry));
		return;
	}
	abox_title_key(game_path ? game_path : "", key, sizeof(key));
	snprintf(out, size, "t-%s", key[0] ? key : "unknown");
}

int abox_gamedb_count(void) { return entry_count; }
const char *abox_gamedb_id(int i)    { return (i >= 0 && i < entry_count) ? str(entries[i], "id") : ""; }
const char *abox_gamedb_title(int i) { return (i >= 0 && i < entry_count) ? str(entries[i], "title") : ""; }
const char *abox_gamedb_notes(int i) { return (i >= 0 && i < entry_count) ? str(entries[i], "notes") : ""; }
const char *abox_gamedb_status(int i) { return (i >= 0 && i < entry_count) ? str(entries[i], "status") : ""; }
const char *abox_gamedb_works(int i) { return (i >= 0 && i < entry_count) ? str(entries[i], "works") : ""; }

int abox_gamedb_install(int i)
{
	const cJSON *v = (i >= 0 && i < entry_count) ? cJSON_GetObjectItemCaseSensitive(entries[i], "install") : NULL;
	if (cJSON_IsString(v) && v->valuestring && !strcmp(v->valuestring, "discs"))
		return ABOX_INSTALL_FROM_DISCS;
	return cJSON_IsTrue(v) ? ABOX_INSTALL_DRAG : 0;
}

/*the machine a game needs: "machine", or else from requires.ram_kb as the
  database's FORMAT.md says (over 2048 picks the A5000, over 4096 the 8MB
  A5000), so a game like Pandora's Box doesn't start on a 2MB machine first*/
const char *abox_gamedb_machine(int i)
{
	const char *m;
	const cJSON *r, *kb;
	if (i < 0 || i >= entry_count)
		return "";
	m = str(entries[i], "machine");
	if (m[0])
		return m;
	r = cJSON_GetObjectItemCaseSensitive(entries[i], "requires");
	kb = r ? cJSON_GetObjectItemCaseSensitive(r, "ram_kb") : NULL;
	if (cJSON_IsNumber(kb) && kb->valueint > 4096)
		return "a5000-8mb";
	if (cJSON_IsNumber(kb) && kb->valueint > 2048)
		return "a5000";
	return "";
}
int abox_gamedb_sprite_kb(int i)
{
	const cJSON *v;
	if (i < 0 || i >= entry_count)
		return 0;
	v = cJSON_GetObjectItemCaseSensitive(entries[i], "sprite_kb");
	return (cJSON_IsNumber(v) && v->valueint > 0 && v->valueint <= 4096) ? v->valueint : 0;
}
/*requires.write_protected: the game checks that its disc is write-protected,
  as it was in the box (Ibix the Viking: "This disk MUST be write-protected")*/
int abox_gamedb_write_protect(int i)
{
	const cJSON *r;
	if (i < 0 || i >= entry_count)
		return 0;
	r = cJSON_GetObjectItemCaseSensitive(entries[i], "requires");
	return r && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "write_protected"));
}
/*requires.drives: 2 for games that read their second disc from drive 1*/
int abox_gamedb_drives(int i)
{
	const cJSON *r, *v;
	if (i < 0 || i >= entry_count)
		return 1;
	r = cJSON_GetObjectItemCaseSensitive(entries[i], "requires");
	v = r ? cJSON_GetObjectItemCaseSensitive(r, "drives") : NULL;
	return (cJSON_IsNumber(v) && v->valueint == 2) ? 2 : 1;
}
const char *abox_gamedb_card(int i) { return (i >= 0 && i < entry_count) ? str(entries[i], "card") : ""; }
int abox_gamedb_rma_kb(int i)
{
	const cJSON *v;
	if (i < 0 || i >= entry_count)
		return 0;
	v = cJSON_GetObjectItemCaseSensitive(entries[i], "rma_kb");
	return (cJSON_IsNumber(v) && v->valueint > 0 && v->valueint <= 4096) ? v->valueint : 0;
}
const char *abox_gamedb_fast_load(int i) { return (i >= 0 && i < entry_count) ? str(entries[i], "fast_load") : ""; }

const char *abox_gamedb_disc_app(int i)
{
	const cJSON *match, *apps;
	if (i < 0 || i >= entry_count)
		return "";
	match = cJSON_GetObjectItemCaseSensitive(entries[i], "match");
	apps = match ? cJSON_GetObjectItemCaseSensitive(match, "disc_apps") : NULL;
	if (cJSON_GetArraySize(apps) != 1 || !cJSON_IsString(cJSON_GetArrayItem(apps, 0)))
		return "";
	return cJSON_GetArrayItem(apps, 0)->valuestring;
}

/*The disc being started, for "boot": {"dumps": [sha1...]}: a start-up
  written for one copy of a game (Talisman's alternate copy, whose !Boot is
  broken) is used only for those copies, not for the others it would break*/
static char boot_disc_sha1[41];

void abox_gamedb_set_boot_disc(const char *sha1)
{
	snprintf(boot_disc_sha1, sizeof(boot_disc_sha1), "%s", sha1 ? sha1 : "");
}

static const cJSON *boot_of(int i)
{
	const cJSON *boot, *dumps, *d;
	if (i < 0 || i >= entry_count)
		return NULL;
	boot = cJSON_GetObjectItemCaseSensitive(entries[i], "boot");
	dumps = boot ? cJSON_GetObjectItemCaseSensitive(boot, "dumps") : NULL;
	if (!cJSON_IsArray(dumps))
		return boot;
	cJSON_ArrayForEach(d, dumps)
		if (cJSON_IsString(d) && boot_disc_sha1[0] && ieq(d->valuestring, boot_disc_sha1))
			return boot;
	return NULL;
}

const char *abox_gamedb_boot_run(int i)
{
	const cJSON *boot;
	if (i < 0 || i >= entry_count)
		return "";
	boot = boot_of(i);
	return boot ? str(boot, "run") : "";
}

/*"boot": {"jfd_startup": true}: start a JFD copy with the start-up file
  JASPP put in it (checked to work better than the usual start)*/
int abox_gamedb_jfd_startup(int i)
{
	const cJSON *boot = boot_of(i);
	return boot && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(boot, "jfd_startup"));
}

/*"boot": {"click_icon": false} for programs whose icon-bar icon shouldn't
  be clicked for the player*/
int abox_gamedb_click_icon(int i)
{
	const cJSON *boot;
	if (i < 0 || i >= entry_count)
		return 1;
	boot = boot_of(i);
	return !(boot && cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(boot, "click_icon")));
}

void abox_gamedb_load_modules(int i, char *out, size_t size)
{
	const cJSON *boot, *list, *one;
	size_t used = 0;
	out[0] = 0;
	if (i < 0 || i >= entry_count)
		return;
	boot = boot_of(i);
	list = boot ? cJSON_GetObjectItemCaseSensitive(boot, "load_modules") : NULL;
	if (!cJSON_IsArray(list))
		return;
	cJSON_ArrayForEach(one, list)
	{
		const char *n = cJSON_IsString(one) ? one->valuestring : "";
		size_t k, len = strlen(n);
		/*only a module's name or path (Toolbox.Window): nothing to run*/
		for (k = 0; k < len; k++)
			if (!isalnum((unsigned char)n[k]) && n[k] != '.' && n[k] != '_')
				len = 0;
		if (!len || used + len + 2 > size)
		{
			out[0] = 0;
			return;
		}
		if (used)
			out[used++] = ',';
		memcpy(out + used, n, len + 1);
		used += len;
	}
}

void abox_gamedb_boot_commands(int i, char *out, size_t size)
{
	const cJSON *boot, *list, *line;
	size_t used = 0;
	out[0] = 0;
	if (i < 0 || i >= entry_count)
		return;
	boot = boot_of(i);
	list = boot ? cJSON_GetObjectItemCaseSensitive(boot, "commands") : NULL;
	if (!cJSON_IsArray(list))
		return;
	cJSON_ArrayForEach(line, list)
	{
		size_t n;
		if (!cJSON_IsString(line) || strchr(line->valuestring, '\n'))
		{
			out[0] = 0;
			return;
		}
		n = strlen(line->valuestring);
		if (used + n + 2 > size)
		{
			out[0] = 0;
			return;
		}
		if (used)
			out[used++] = '\n';
		memcpy(out + used, line->valuestring, n + 1);
		used += n;
	}
}


static void sha_ix_build(void)
{
	int i, n = 0, cap = 0;
	sha_ix_count = 0;
	for (i = 0; i < entry_count; i++)
	{
		const cJSON *match = cJSON_GetObjectItemCaseSensitive(entries[i], "match");
		const cJSON *dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL, *d;
		cJSON_ArrayForEach(d, dumps)
		{
			const char *h = str(d, "sha1");
			if (!h[0])
				continue;
			if (n == cap)
			{
				sha_ix_t *g = realloc(sha_ix, (size_t)(cap = cap ? cap * 2 : 1024) * sizeof(*g));
				if (!g)
					return;
				sha_ix = g;
			}
			sha_lower(h, sha_ix[n].sha1);
			sha_ix[n].entry = i;
			sha_ix[n++].dump = d;
		}
	}
	qsort(sha_ix, (size_t)n, sizeof(*sha_ix), sha_ix_cmp);
	sha_ix_count = n;
}

/*The first entry (and its dump) holding this checksum, or -1*/
static int sha_ix_find(const char *sha1, const cJSON **dump)
{
	char key[41];
	int lo = 0, hi;
	if (sha_ix_count < 0)
		sha_ix_build();
	sha_lower(sha1, key);
	hi = sha_ix_count;
	while (lo < hi)
	{
		int mid = (lo + hi) / 2;
		if (strcmp(sha_ix[mid].sha1, key) < 0)
			lo = mid + 1;
		else
			hi = mid;
	}
	if (lo < sha_ix_count && !strcmp(sha_ix[lo].sha1, key))
	{
		if (dump)
			*dump = sha_ix[lo].dump;
		return sha_ix[lo].entry;
	}
	return -1;
}

int abox_gamedb_find(const char *id)
{
	int lo = 0, hi;
	if (!id)
		return -1;
	if (id_ix_count < 0)
	{
		int c;
		id_ix = malloc((size_t)(entry_count ? entry_count : 1) * sizeof(*id_ix));
		if (!id_ix)
		{
			for (c = 0; c < entry_count; c++)
				if (!strcmp(str(entries[c], "id"), id))
					return c;
			return -1;
		}
		for (c = 0; c < entry_count; c++)
		{
			id_ix[c].id = str(entries[c], "id");
			id_ix[c].entry = c;
		}
		qsort(id_ix, (size_t)entry_count, sizeof(*id_ix), id_ix_cmp);
		id_ix_count = entry_count;
	}
	hi = id_ix_count;
	while (lo < hi)
	{
		int mid = (lo + hi) / 2;
		if (strcmp(id_ix[mid].id, id) < 0)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo < id_ix_count && !strcmp(id_ix[lo].id, id) ? id_ix[lo].entry : -1;
}

static void fill_dump_info(const cJSON *d, abox_dump_info_t *info);

/* ---------------------------------------------------------------- matching */

static int match_hash(const cJSON *e, const abox_disc_info_t *info)
{
	const cJSON *match = cJSON_GetObjectItemCaseSensitive(e, "match");
	const cJSON *dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL, *d;

	cJSON_ArrayForEach(d, dumps)
	{
		const cJSON *size = cJSON_GetObjectItemCaseSensitive(d, "size");
		if (str(d, "sha1")[0] && ieq(str(d, "sha1"), info->sha1))
			return 1;
		if (!str(d, "sha1")[0] && str(d, "crc32")[0] && ieq(str(d, "crc32"), info->crc32) &&
		    cJSON_IsNumber(size) && (uint32_t)size->valuedouble == info->size)
			return 1;
	}
	return 0;
}

static int match_disc(const cJSON *e, const abox_disc_info_t *info)
{
	const cJSON *match = cJSON_GetObjectItemCaseSensitive(e, "match");
	const cJSON *apps = match ? cJSON_GetObjectItemCaseSensitive(match, "disc_apps") : NULL, *a;
	int n, wanted = 0, found = 0;

	if (info->name_count <= 0)
		return 0;
	cJSON_ArrayForEach(a, apps)
	{
		if (!cJSON_IsString(a))
			continue;
		wanted++;
		for (n = 0; n < info->name_count; n++)
			if (ieq(a->valuestring, info->names[n]))
			{
				found++;
				break;
			}
	}
	return wanted && found == wanted; /*every listed program must be there*/
}

static int match_title(const cJSON *e, const abox_disc_info_t *info)
{
	char key[128];
	const cJSON *aliases, *a;

	if (!info->title_key[0])
		return 0;
	abox_title_key(str(e, "title"), key, sizeof(key));
	if (key[0] && !strcmp(key, info->title_key))
		return 1;
	aliases = cJSON_GetObjectItemCaseSensitive(e, "aliases");
	cJSON_ArrayForEach(a, aliases)
	{
		if (!cJSON_IsString(a))
			continue;
		abox_title_key(a->valuestring, key, sizeof(key));
		if (key[0] && !strcmp(key, info->title_key))
			return 1;
	}
	return 0;
}

int abox_gamedb_identify(const abox_disc_info_t *info, abox_match_t *how)
{
	char chosen[96];
	int c, pass;

	if (how)
		*how = ABOX_MATCH_NONE;
	if (info->sha1[0] && abox_gamedb_choice_get(info->sha1, chosen, sizeof(chosen)) == 0)
	{
		if (!strcmp(chosen, "none"))
			return -1; /*the player said it isn't in the database*/
		c = abox_gamedb_find(chosen);
		if (c >= 0)
		{
			if (how)
				*how = ABOX_MATCH_CHOSEN;
			return c;
		}
	}
	for (pass = 0; pass < 3; pass++)
	{
		if (pass == 2 && info->file_name[0])
		{
			/*by name: demos with demos, and the publisher when several games
			  share the name*/
			int amb = 0;
			c = abox_gamedb_identify_name(info->file_name, &amb);
			if (c >= 0)
			{
				if (how)
					*how = ABOX_MATCH_TITLE;
				return c;
			}
			if (amb)
				return -1; /*several games have this name: don't guess*/
		}
		for (c = 0; c < entry_count; c++)
		{
			int ok = pass == 0 ? match_hash(entries[c], info)
			       : pass == 1 ? match_disc(entries[c], info)
			       : match_title(entries[c], info);
			if (ok)
			{
				if (how)
					*how = pass == 0 ? ABOX_MATCH_HASH : pass == 1 ? ABOX_MATCH_DISC : ABOX_MATCH_TITLE;
				return c;
			}
		}
	}
	return -1;
}

int abox_gamedb_dump_is_demo(int index, const char *sha1)
{
	const cJSON *match, *dumps, *d;
	if (index < 0 || index >= entry_count || !sha1 || !sha1[0])
		return 0;
	match = cJSON_GetObjectItemCaseSensitive(entries[index], "match");
	dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL;
	cJSON_ArrayForEach(d, dumps)
		if (ieq(str(d, "sha1"), sha1))
		{
			abox_dump_info_t info;
			fill_dump_info(d, &info);
			return (info.flags & (ABOX_DUMP_DEMO | ABOX_DUMP_PREVIEW)) != 0;
		}
	return 0;
}

const char *abox_gamedb_category(int index)
{
	const char *c;
	if (index < 0 || index >= entry_count)
		return "game";
	c = str(entries[index], "category");
	return c[0] ? c : "game";
}

const char *abox_gamedb_protection(int index)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	return r ? str(r, "protection") : "";
}

int abox_gamedb_system_modules(int index, char out[][40], int max)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	const cJSON *list = r ? cJSON_GetObjectItemCaseSensitive(r, "system_modules") : NULL, *m;
	int n = 0;
	if (cJSON_IsArray(list))
		cJSON_ArrayForEach(m, list)
			if (cJSON_IsString(m) && m->valuestring[0] && strlen(m->valuestring) < 40 && n < max)
				snprintf(out[n++], 40, "%s", m->valuestring);
	/*requires.resources: shared applications from !Boot.Resources the game
	  uses ("!PlayIt"), or Acorn's BBC Micro emulator for a BBC game
	  ("!65Host"), checked and added the same way*/
	list = r ? cJSON_GetObjectItemCaseSensitive(r, "resources") : NULL;
	if (cJSON_IsArray(list))
		cJSON_ArrayForEach(m, list)
			if (cJSON_IsString(m) && (!strcasecmp(m->valuestring, "!PlayIt") || !strcasecmp(m->valuestring, "!65Host")) && n < max)
				snprintf(out[n++], 40, "%s", m->valuestring);
	return n;
}

int abox_gamedb_required_programs(int index, char out[][64], int max)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	const cJSON *list = r ? cJSON_GetObjectItemCaseSensitive(r, "programs") : NULL, *m;
	int n = 0;
	if (cJSON_IsArray(list))
		cJSON_ArrayForEach(m, list)
			if (cJSON_IsString(m) && m->valuestring[0] && strlen(m->valuestring) < 64 && n < max)
				snprintf(out[n++], 64, "%s", m->valuestring);
	return n;
}

/*requires.cpu: "risc-pc" or "strongarm" for software that needs a Risc PC*/
/*requires.monitor: "vga" for games that need a multisync/VGA monitor's modes*/
const char *abox_gamedb_monitor(int index)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	return r ? str(r, "monitor") : "";
}

/*requires.screen_mode: the desktop mode it needs (-1 if none)*/
int abox_gamedb_screen_mode(int index)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	const cJSON *m = r ? cJSON_GetObjectItemCaseSensitive(r, "screen_mode") : NULL;
	return cJSON_IsNumber(m) && m->valueint >= 0 && m->valueint < 64 ? m->valueint : -1;
}

/*requires.riscos_max: the newest RISC OS it was found to run on ("3.71"),
  for the Risc PC's choice of ROM; "" if any*/
const char *abox_gamedb_riscos_max(int index)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	return r ? str(r, "riscos_max") : "";
}

const char *abox_gamedb_cpu(int index)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	return r ? str(r, "cpu") : "";
}

/*requires.fonts: outline fonts the game uses that aren't in the ROM
  ("Sassoon.Primary"), which the player adds as a !Fonts*/
int abox_gamedb_fonts(int index, char out[][40], int max)
{
	const cJSON *r = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "requires") : NULL;
	const cJSON *list = r ? cJSON_GetObjectItemCaseSensitive(r, "fonts") : NULL, *m;
	int n = 0;
	if (cJSON_IsArray(list))
		cJSON_ArrayForEach(m, list)
			if (cJSON_IsString(m) && m->valuestring[0] && strlen(m->valuestring) < 40 && n < max)
				snprintf(out[n++], 40, "%s", m->valuestring);
	return n;
}

const char *abox_protection_words(const char *protection)
{
	if (!protection || !protection[0])
		return NULL;
	if (!strcmp(protection, "code-wheel"))
		return "a code from the code wheel that came with it";
	if (!strcmp(protection, "colour-codes"))
		return "a colour code from the card that came with it";
	return "a word from its manual";
}

int abox_gamedb_year(int index)
{
	const cJSON *v = index >= 0 && index < entry_count ? cJSON_GetObjectItemCaseSensitive(entries[index], "year") : NULL;
	return cJSON_IsNumber(v) ? (int)v->valuedouble : 0;
}

const char *abox_gamedb_publisher(int index)
{
	return index >= 0 && index < entry_count ? str(entries[index], "publisher") : "";
}

int abox_gamedb_has_tag(int index, const char *tag)
{
	const cJSON *tags, *t;
	if (index < 0 || index >= entry_count || !tag)
		return 0;
	tags = cJSON_GetObjectItemCaseSensitive(entries[index], "tags");
	cJSON_ArrayForEach(t, tags)
		if (cJSON_IsString(t) && ieq(t->valuestring, tag))
			return 1;
	return 0;
}

static const char *const dump_flag_names[] = {
	"good", "verified", "bad", "alternate", "cracked", "hacked", "trained", "fixed", "modified", "pirated",
	"overdump", "underdump", "virus", "demo", "preview", "beta", "prototype", "public-domain", "freeware",
	"unlicensed", "unlisted", "maintainer-copy", "extra", NULL
};

static void fill_dump_info(const cJSON *d, abox_dump_info_t *info)
{
	const cJSON *v, *x;
	int k;
	memset(info, 0, sizeof(*info));
	snprintf(info->name, sizeof(info->name), "%s", str(d, "name"));
	v = cJSON_GetObjectItemCaseSensitive(d, "disc");
	if (cJSON_IsNumber(v))
		info->disc = (int)v->valuedouble;
	v = cJSON_GetObjectItemCaseSensitive(d, "lists");
	cJSON_ArrayForEach(x, v)
		if (cJSON_IsString(x))
			info->lists |= ieq(x->valuestring, "TOSEC") ? ABOX_LIST_TOSEC : ieq(x->valuestring, "No-Intro") ? ABOX_LIST_NOINTRO
				     : ieq(x->valuestring, "MAME") ? ABOX_LIST_MAME : ieq(x->valuestring, "Redump") ? ABOX_LIST_REDUMP : 0;
	v = cJSON_GetObjectItemCaseSensitive(d, "flags");
	cJSON_ArrayForEach(x, v)
		for (k = 0; cJSON_IsString(x) && dump_flag_names[k]; k++)
			if (ieq(x->valuestring, dump_flag_names[k]))
				info->flags |= 1 << k;
	/*older entries: "status": "bad", "demo": true*/
	if (ieq(str(d, "status"), "bad"))
		info->flags |= ABOX_DUMP_BAD;
	if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(d, "demo")))
		info->flags |= ABOX_DUMP_DEMO;
	if (!info->lists)
		info->flags |= ABOX_DUMP_UNLISTED;
}

int abox_gamedb_dump_info(int index, const char *sha1, abox_dump_info_t *info)
{
	int i, from = index < 0 ? 0 : index, to = index < 0 ? entry_count : index + 1;
	if (!sha1 || !sha1[0] || index >= entry_count)
		return -1;
	if (index < 0)
	{
		const cJSON *d = NULL;
		i = sha_ix_find(sha1, &d);
		if (i >= 0 && info)
			fill_dump_info(d, info);
		return i;
	}
	for (i = from; i < to; i++)
	{
		const cJSON *match = cJSON_GetObjectItemCaseSensitive(entries[i], "match");
		const cJSON *dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL, *d;
		cJSON_ArrayForEach(d, dumps)
			if (ieq(str(d, "sha1"), sha1))
			{
				if (info)
					fill_dump_info(d, info);
				return i;
			}
	}
	return -1;
}

const char *abox_gamedb_dump_listed_as(int index, const char *sha1, const char *list)
{
	const cJSON *match, *dumps, *d;
	if (index < 0 || index >= entry_count || !sha1 || !sha1[0] || !list)
		return "";
	match = cJSON_GetObjectItemCaseSensitive(entries[index], "match");
	dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL;
	cJSON_ArrayForEach(d, dumps)
		if (ieq(str(d, "sha1"), sha1))
			return str(cJSON_GetObjectItemCaseSensitive(d, "listed_as"), list);
	return "";
}

int abox_dump_rank(const abox_dump_info_t *info, int unknown)
{
	int f = info ? info->flags : 0;
	if (unknown || !info)
		return 60;
	if (f & ABOX_DUMP_EXTRA)
		return 95; /*source code or a tool: never played in the game's place*/
	if (f & (ABOX_DUMP_BAD | ABOX_DUMP_OVERDUMP | ABOX_DUMP_UNDERDUMP | ABOX_DUMP_VIRUS))
		return 90;
	if (f & (ABOX_DUMP_DEMO | ABOX_DUMP_PREVIEW | ABOX_DUMP_BETA | ABOX_DUMP_PROTOTYPE))
		return 70;
	if (f & ABOX_DUMP_UNLISTED)
		return 50;
	if (f & (ABOX_DUMP_HACKED | ABOX_DUMP_MODIFIED | ABOX_DUMP_TRAINED | ABOX_DUMP_PIRATED))
		return 30;
	if (f & (ABOX_DUMP_CRACKED | ABOX_DUMP_FIXED))
		return 20;
	if (f & ABOX_DUMP_ALTERNATE)
		return 10;
	return f & ABOX_DUMP_VERIFIED ? 0 : 1;
}

const char *abox_dump_verdict(const abox_dump_info_t *info, int unknown)
{
	int f = info ? info->flags : 0;
	if (unknown || !info)
		return "Unknown";
	if (f & ABOX_DUMP_EXTRA)
		return "Extra";
	if (f & (ABOX_DUMP_BAD | ABOX_DUMP_OVERDUMP | ABOX_DUMP_UNDERDUMP | ABOX_DUMP_VIRUS))
		return "Bad dump";
	if (f & (ABOX_DUMP_DEMO | ABOX_DUMP_PREVIEW))
		return "Demo";
	if (f & ABOX_DUMP_UNLISTED)
		return "Unlisted";
	if (f & (ABOX_DUMP_HACKED | ABOX_DUMP_MODIFIED | ABOX_DUMP_TRAINED | ABOX_DUMP_PIRATED))
		return "Changed";
	if (f & (ABOX_DUMP_CRACKED | ABOX_DUMP_FIXED))
		return "Cracked";
	if (f & ABOX_DUMP_ALTERNATE)
		return "Alternate";
	return f & ABOX_DUMP_VERIFIED ? "Verified" : "Good";
}

void abox_dump_lists_text(int lists, char *out, size_t size)
{
	static const char *const names[] = { "TOSEC", "No-Intro", "MAME", "Redump" };
	size_t k, o = 0;
	if (!size)
		return;
	out[0] = 0;
	for (k = 0; k < 4; k++)
		if (lists & (1 << k))
			o += (size_t)snprintf(out + o, o < size ? size - o : 0, "%s%s", o ? ", " : "", names[k]);
}

/*Is this file a demo? "(Demo)", "(demo-playable)", "(Preview)"*/
static int name_is_demo(const char *name)
{
	const char *p;
	for (p = name; (p = strchr(p, '(')) != NULL; p++)
		if (!strncasecmp(p + 1, "demo", 4) || !strncasecmp(p + 1, "preview", 7))
			return 1;
	return 0;
}

static int entry_is_demo(const cJSON *e)
{
	char key[128];
	abox_title_key(str(e, "title"), key, sizeof(key));
	return strstr(key, "demo") != NULL || strstr(str(e, "id"), "-demo") != NULL;
}

/*Letters and digits, lower case*/
static void plain_lower(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (; *in && o + 1 < size; in++)
		if (isalnum((unsigned char)*in))
			out[o++] = (char)tolower((unsigned char)*in);
	out[o] = 0;
}

/*TOSEC names carry "(year)(publisher)": the publisher, plain, or ""*/
static void name_publisher(const char *name, char *out, size_t size)
{
	const char *a = strchr(name, '('), *b;
	out[0] = 0;
	if (!a || !(b = strchr(a, ')')) || b[1] != '(')
		return;
	a = b + 2;
	b = strchr(a, ')');
	if (!b)
		return;
	{
		char tmp[128];
		snprintf(tmp, sizeof(tmp), "%.*s", (int)(b - a), a);
		plain_lower(tmp, out, size);
	}
	if (!strcmp(out, "") || !strcmp(out, "unknown"))
		out[0] = 0;
}

/*Which of the entries (all of them if cand is NULL) lists a file by
  exactly this name; -1 if none or more than one*/
static int entry_by_dump_name(const char *file_name, const int *cand, int n)
{
	const char *base = file_name + strlen(file_name);
	int found = -1, entries_found = 0, i;
	while (base > file_name && base[-1] != '/' && base[-1] != '\\')
		base--;
	for (i = 0; i < (cand ? n : entry_count) && entries_found < 2; i++)
	{
		int c = cand ? cand[i] : i;
		const cJSON *match = cJSON_GetObjectItemCaseSensitive(entries[c], "match");
		const cJSON *dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL, *d;
		cJSON_ArrayForEach(d, dumps)
		{
			const char *dn = str(d, "name"), *db, *colon;
			if (!dn[0])
				continue;
			db = strrchr(dn, '/') ? strrchr(dn, '/') + 1 : dn;
			while ((colon = strstr(db, ": ")) != NULL)
				db = colon + 2;
			if (!strcasecmp(db, base))
			{
				if (found != c)
					entries_found++;
				found = c;
				break;
			}
		}
	}
	return entries_found == 1 ? found : -1;
}

int abox_gamedb_identify_name(const char *file_name, int *ambiguous)
{
	char key[128], k2[128], pub[96];
	int cand[16], n = 0, c, demo = name_is_demo(file_name);

	if (ambiguous)
		*ambiguous = 0;
	abox_title_key(file_name, key, sizeof(key));
	if (!key[0])
		return -1;
	{
		/*a version on the end of the title ("Chess 3D v1.33", "Gorm v1.40")
		  doesn't make another game*/
		char trimmed[256];
		const char *base = file_name + strlen(file_name);
		size_t cut, k;
		while (base > file_name && base[-1] != '/' && base[-1] != '\\')
			base--;
		snprintf(trimmed, sizeof(trimmed), "%s", base);
		cut = strcspn(trimmed, "([");
		/*find " v<digit>" or " - <digit>" (AMCOG: "Cyborg - 2.20") in the title part*/
		for (k = 0; k + 2 < cut; k++)
		{
			size_t at = 0;
			if (trimmed[k] == ' ' && (trimmed[k + 1] == 'v' || trimmed[k + 1] == 'V') && isdigit((unsigned char)trimmed[k + 2]))
				at = k + 2;
			else if (k + 3 < cut && !strncmp(trimmed + k, " - ", 3) && isdigit((unsigned char)trimmed[k + 3]))
				at = k + 3;
			if (at)
			{
				size_t e = at;
				int dotted = 0;
				while (e < cut && (isdigit((unsigned char)trimmed[e]) || trimmed[e] == '.' || isalpha((unsigned char)trimmed[e])))
					dotted |= trimmed[e++] == '.';
				/*" - 2.20" is a version; " - 21" is part of the title
				  ("Archive - Volume 1 - 21")*/
				if (at == k + 3 && !dotted)
					continue;
				if (e == cut || trimmed[e] == ' ')
				{
					memmove(trimmed + k, trimmed + e, strlen(trimmed + e) + 1);
					abox_title_key(trimmed, key, sizeof(key));
				}
				break;
			}
		}
	}
	for (c = 0; c < entry_count && n < 16; c++)
	{
		const cJSON *aliases, *a;
		int hit = 0;
		abox_title_key(str(entries[c], "title"), k2, sizeof(k2));
		hit = !strcmp(k2, key);
		/*a demo file and a demo entry: "Wavelength (Demo)" is "Wavelength Demo"*/
		if (!hit && demo)
		{
			char kd[140];
			snprintf(kd, sizeof(kd), "%sdemo", key);
			hit = !strcmp(k2, kd);
		}
		aliases = cJSON_GetObjectItemCaseSensitive(entries[c], "aliases");
		cJSON_ArrayForEach(a, aliases)
		{
			if (hit || !cJSON_IsString(a))
				continue;
			abox_title_key(a->valuestring, k2, sizeof(k2));
			hit = !strcmp(k2, key);
		}
		if (hit)
			cand[n++] = c;
	}
	if (n > 1)
	{
		/*a demo file goes with a demo entry, a full game with a full one*/
		int keep[16], m = 0, k;
		for (k = 0; k < n; k++)
			if (entry_is_demo(entries[cand[k]]) == demo)
				keep[m++] = cand[k];
		if (m)
		{
			memcpy(cand, keep, sizeof(int) * (size_t)m);
			n = m;
		}
	}
	if (n > 1)
	{
		/*different games with one name ("Invaders"): the publisher in the
		  file name decides, if it names exactly one of them*/
		int pick = entry_by_dump_name(file_name, cand, n), picks = 0, k;
		/*the one of them that lists this very file*/
		if (pick >= 0)
			return pick;
		name_publisher(file_name, pub, sizeof(pub));
		for (k = 0; pub[0] && k < n; k++)
		{
			char ep[96];
			plain_lower(str(entries[cand[k]], "publisher"), ep, sizeof(ep));
			if (ep[0] && (strstr(ep, pub) || strstr(pub, ep)))
			{
				pick = cand[k];
				picks++;
			}
		}
		if (picks == 1)
			return pick;
		if (ambiguous)
			*ambiguous = 1;
		return -1;
	}
	if (n == 1)
		return cand[0];
	{
		/*no title matched: a file the database lists by its exact name (a
		  copy in a known archive or a set), if only one entry has it*/
		int by_dump = entry_by_dump_name(file_name, NULL, 0);
		if (by_dump >= 0)
			return by_dump;
	}
	{
		/*TOSEC-style names put a bare version after the title ("Ankh 1.0
		  (1998)(Artex Software)"). Entries named with their version are
		  matched above; otherwise try again without it (it needs a dot:
		  "Lemmings 2" is another game)*/
		char trimmed[256];
		const char *base = file_name + strlen(file_name);
		size_t cut, k;
		while (base > file_name && base[-1] != '/' && base[-1] != '\\')
			base--;
		snprintf(trimmed, sizeof(trimmed), "%s", base);
		cut = strcspn(trimmed, "([");
		for (k = 0; k + 3 < cut; k++)
		{
			size_t e = k + 1, d;
			if (trimmed[k] != ' ' || !isdigit((unsigned char)trimmed[e]))
				continue;
			while (e < cut && isdigit((unsigned char)trimmed[e]))
				e++;
			if (e >= cut || trimmed[e] != '.' || !isdigit((unsigned char)trimmed[e + 1]))
				continue;
			d = e + 1;
			while (d < cut && (isdigit((unsigned char)trimmed[d]) || isalpha((unsigned char)trimmed[d])))
				d++;
			if (d < cut && trimmed[d] != ' ')
				continue;
			memmove(trimmed + k, trimmed + d, strlen(trimmed + d) + 1);
			return abox_gamedb_identify_name(trimmed, ambiguous);
		}
	}
	return -1;
}

const char *abox_match_label(abox_match_t how)
{
	switch (how)
	{
		case ABOX_MATCH_CHOSEN: return "chosen by you";
		case ABOX_MATCH_HASH:   return "exact disc match";
		case ABOX_MATCH_DISC:   return "recognised from the disc";
		case ABOX_MATCH_TITLE:  return "recognised from the file name";
		default:                return "not recognised";
	}
}

/* ---------------------------------------------------------------- controls */

/*Pad button names as used by SDL_GameControllerDB, in ABOX_PAD_* order*/
static const char *const pad_names[ABOX_PAD_COUNT] = {
	"a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick",
	"leftshoulder", "rightshoulder", "dpup", "dpdown", "dpleft", "dpright",
	"lefttrigger", "righttrigger",
	"rightstickup", "rightstickdown", "rightstickleft", "rightstickright"
};

int abox_gamedb_player2(int index, abox_player2_t *p2)
{
	const cJSON *pad, *item;
	int b;

	memset(p2, 0, sizeof(*p2));
	if (index < 0 || index >= entry_count)
		return -1;
	pad = cJSON_GetObjectItemCaseSensitive(entries[index], "pad2");
	if (!cJSON_IsObject(pad))
		return -1;
	for (b = 0; b < ABOX_PAD_COUNT; b++)
	{
		if (abox_pad_button_reserved(b))
			continue;
		item = cJSON_GetObjectItemCaseSensitive(pad, pad_names[b]);
		if (!cJSON_IsString(item) || ieq(item->valuestring, "none") || !item->valuestring[0])
			continue;
		/*keyboard keys only: the mouse and joysticks belong to player 1's layout*/
		if (!strncmp(item->valuestring, "Mouse", 5) || !strncmp(item->valuestring, "Joy ", 4))
			continue;
		snprintf(p2->action[b], sizeof(p2->action[b]), "%s", item->valuestring);
		p2->count++;
	}
	return p2->count ? 0 : -1;
}

int abox_gamedb_controls(int index, abox_controls_t *c)
{
	const cJSON *pad, *item;
	const char *mode, *stick;
	int m, b;

	if (index < 0 || index >= entry_count)
		return -1;
	pad = cJSON_GetObjectItemCaseSensitive(entries[index], "pad");
	if (!cJSON_IsObject(pad))
		return -1;
	mode = str(pad, "mode");
	for (m = 0; m < ABOX_CTRL_MODE_COUNT; m++)
		if (!strcmp(mode, abox_controls_mode_name(m)))
			break;
	abox_controls_defaults(c, m < ABOX_CTRL_MODE_COUNT ? m : ABOX_CTRL_KEYS);
	/*An entry that only carries settings (machine, joystick interface) has
	  no buttons: it keeps the standard layout for its mode*/
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		if (cJSON_GetObjectItemCaseSensitive(pad, pad_names[b]))
			break;
	if (b == ABOX_PAD_COUNT)
		return 0;
	/*A database layout is complete: buttons it doesn't list do nothing, so
	  the game never gets keys it wasn't designed for*/
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		c->action[b][0] = 0;
	c->mouse_style = !strcmp(str(pad, "mouse_style"), "steer") ? ABOX_MOUSE_STYLE_STEER : ABOX_MOUSE_STYLE_POINTER;
	stick = str(pad, "mouse_stick");
	c->mouse_stick = !strcmp(stick, "left") ? ABOX_MOUSE_STICK_LEFT : !strcmp(stick, "none") ? ABOX_MOUSE_STICK_NONE
		       : ABOX_MOUSE_STICK_RIGHT;
	item = cJSON_GetObjectItemCaseSensitive(pad, "mouse_speed");
	if (cJSON_IsNumber(item) && item->valuedouble >= 1 && item->valuedouble <= 10)
		c->mouse_speed = (int)item->valuedouble;
	for (b = 0; b < ABOX_PAD_COUNT; b++)
	{
		const char *v;
		if (abox_pad_button_reserved(b))
			continue;
		item = cJSON_GetObjectItemCaseSensitive(pad, pad_names[b]);
		if (!cJSON_IsString(item))
			continue;
		v = item->valuestring;
		snprintf(c->action[b], sizeof(c->action[b]), "%s", ieq(v, "none") ? "" : v);
	}
	return 0;
}

/*What a key or mouse button does in the game, from its "controls" list:
  "Roll left" for "Z". Returns the number of names found.*/
int abox_gamedb_jobs(int index, char keys[][24], char names[][48], int max)
{
	const cJSON *list, *item;
	int n = 0;
	if (index < 0 || index >= entry_count)
		return 0;
	list = cJSON_GetObjectItemCaseSensitive(entries[index], "controls");
	cJSON_ArrayForEach(item, list)
	{
		const char *action = str(item, "action"), *key = str(item, "key"), *mouse = str(item, "mouse");
		static const char *const buttons[] = { "Select", "Menu", "Adjust" };
		int k;
		if (n >= max || !action[0])
			break;
		if (key[0] && !strchr(key, ' ') && strlen(key) < 20)
		{
			snprintf(keys[n], 24, "%s", key);
			snprintf(names[n++], 48, "%s", action);
			continue;
		}
		for (k = 0; k < 3; k++)
			if (ieq(mouse, buttons[k]))
			{
				snprintf(keys[n], 24, "Mouse %s", buttons[k]);
				snprintf(names[n++], 48, "%s", action);
			}
	}
	return n;
}

/* ----------------------------------------------------------- player choice */

int abox_gamedb_choice_get(const char *sha1, char *id, size_t size)
{
	char path[ABOX_PATH_MAX], line[256];
	FILE *f;
	int found = -1;

	abox_user_path(path, sizeof(path), "gamedb-choices.cfg");
	f = fopen(path, "rt");
	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f))
	{
		char hash[64], value[128];
		if (sscanf(line, " %63s = %127s", hash, value) == 2 && ieq(hash, sha1))
		{
			snprintf(id, size, "%s", value);
			found = 0;
		}
	}
	fclose(f);
	return found;
}

int abox_gamedb_choice_set(const char *sha1, const char *id)
{
	char path[ABOX_PATH_MAX], line[256], *rest = NULL;
	size_t rest_len = 0;
	FILE *f;

	abox_user_path(path, sizeof(path), "gamedb-choices.cfg");
	f = fopen(path, "rt");
	while (f && fgets(line, sizeof(line), f))
	{
		char hash[64];
		size_t len = strlen(line);
		char *n;
		if (line[0] == '#' || (sscanf(line, " %63s", hash) == 1 && ieq(hash, sha1)))
			continue;
		n = realloc(rest, rest_len + len + 1);
		if (!n)
			break;
		rest = n;
		memcpy(rest + rest_len, line, len + 1);
		rest_len += len;
	}
	if (f)
		fclose(f);
	f = fopen(path, "wt");
	if (!f)
	{
		free(rest);
		return -1;
	}
	fprintf(f, "# %s: which game each disc image is (by SHA-1), as chosen by you\n", ABOX_NAME);
	if (rest)
		fputs(rest, f);
	if (id && *id)
		fprintf(f, "%s = %s\n", sha1, id);
	free(rest);
	return fclose(f) ? -1 : 0;
}

/* ------------------------------------------------------------------ export */

/*Our action names back to the database's Acorn key names*/
static const char *acorn_key_name(const char *a)
{
	static const char *const map[][2] = {
		{ "Left Shift", "Shift" }, { "Left Ctrl", "Ctrl" }, { "Left Alt", "Alt" },
		{ "End", "Copy" }, { "Pause", "Break" }, { "PrintScreen", "Print" }
	};
	size_t i;
	for (i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (ieq(a, map[i][0]))
			return map[i][1];
	return a;
}

/* ---------------------------------------------------------------- sharing */

/*A shared layout holds the game's name (and database id, if recognised) and
  the controller layout. Nothing else: no file names, checksums, paths,
  versions, install numbers or anything about the player or their PC.*/

static int title_char_ok(char ch)
{
	return isalnum((unsigned char)ch) || strchr(" '!&:.,()+-", ch) != NULL;
}

void abox_layout_title(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (; in && *in && o + 1 < size && o < 80; in++)
	{
		char ch = *in;
		if (ch == '_' || ch == '\t')
			ch = ' ';
		if (!title_char_ok(ch) || (ch == ' ' && (!o || out[o - 1] == ' ')))
			continue;
		out[o++] = ch;
	}
	while (o && out[o - 1] == ' ')
		o--;
	out[o] = 0;
	if (!o)
		snprintf(out, size, "Unknown game");
}

static int game_id_ok(const char *id)
{
	size_t i, n = id ? strlen(id) : 0;
	if (!n || n > 64 || id[0] == '-' || id[n - 1] == '-')
		return 0;
	for (i = 0; i < n; i++)
		if (!(islower((unsigned char)id[i]) || isdigit((unsigned char)id[i]) ||
		      (id[i] == '-' && id[i + 1] != '-')))
			return 0;
	return 1;
}

char *abox_layout_payload(const char *title, const char *game_id, const abox_controls_t *c, int pretty)
{
	cJSON *root = cJSON_CreateObject(), *pad;
	char clean[96];
	char *text;
	int b;

	abox_layout_title(title, clean, sizeof(clean));
	cJSON_AddStringToObject(root, "format", "archimedes-layout");
	cJSON_AddNumberToObject(root, "version", 1);
	cJSON_AddStringToObject(root, "title", clean);
	if (game_id_ok(game_id))
		cJSON_AddStringToObject(root, "game_id", game_id);
	pad = cJSON_AddObjectToObject(root, "pad");
	cJSON_AddStringToObject(pad, "mode", abox_controls_mode_name(c->mode));
	cJSON_AddStringToObject(pad, "mouse_stick", c->mouse_stick == ABOX_MOUSE_STICK_LEFT ? "left"
				: c->mouse_stick == ABOX_MOUSE_STICK_NONE ? "none" : "right");
	if (c->mouse_style == ABOX_MOUSE_STYLE_STEER)
		cJSON_AddStringToObject(pad, "mouse_style", "steer");
	cJSON_AddNumberToObject(pad, "mouse_speed", c->mouse_speed < 1 ? 1 : c->mouse_speed > 10 ? 10 : c->mouse_speed);
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		if (!abox_pad_button_reserved(b))
			cJSON_AddStringToObject(pad, pad_names[b], c->action[b][0] ? acorn_key_name(c->action[b]) : "none");
	text = pretty ? cJSON_Print(root) : cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	return text; /*free with abox_layout_free*/
}

void abox_layout_free(char *payload)
{
	cJSON_free(payload);
}

int abox_layout_save(const char *payload, const char *out_path)
{
	FILE *f = fopen(out_path, "wb");
	if (!f)
		return -1;
	fputs(payload, f);
	fputc('\n', f);
	return fclose(f) ? -1 : 0;
}

/* ------------------------------------------------ discs found by checksum */

int abox_gamedb_disc_set(const char *game_path, char paths[][ABOX_PATH_MAX], int max, int *current)
{
	abox_disc_info_t me, other;
	abox_dump_info_t di;
	char dir[ABOX_PATH_MAX];
	int entry, numbers[ABOX_MAX_DISCS], n = 0, checked = 0, i, j;
	uint32_t sizes[64];
	int nsizes = 0, most = 0;
	const cJSON *match, *dumps, *d;
	const char *sep;
	DIR *dh;
	struct dirent *e;

	*current = 0;
	if (max < 1)
		return 0;
	snprintf(paths[0], ABOX_PATH_MAX, "%s", game_path);
	if (max > ABOX_MAX_DISCS)
		max = ABOX_MAX_DISCS;
	memset(&me, 0, sizeof(me));
	if (abox_disc_fingerprint(game_path, &me) || !me.sha1[0])
		return 1;
	entry = abox_gamedb_dump_info(-1, me.sha1, &di);
	if (entry < 0 || di.disc < 1)
		return 1;
	/*the sizes of the entry's other discs*/
	match = cJSON_GetObjectItemCaseSensitive(entries[entry], "match");
	dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL;
	cJSON_ArrayForEach(d, dumps)
	{
		const cJSON *v = cJSON_GetObjectItemCaseSensitive(d, "disc"), *sz = cJSON_GetObjectItemCaseSensitive(d, "size");
		int dn = cJSON_IsNumber(v) ? (int)v->valuedouble : 0;
		if (dn > most)
			most = dn;
		if (dn > 0 && dn != di.disc && cJSON_IsNumber(sz) && nsizes < 64)
			sizes[nsizes++] = (uint32_t)sz->valuedouble;
	}
	if (most < 2 || !nsizes)
		return 1;
	numbers[n++] = di.disc;
	sep = strrchr(game_path, ABOX_SEP);
#ifdef _WIN32
	if (!sep || strrchr(game_path, '/') > sep)
		sep = strrchr(game_path, '/');
#endif
	snprintf(dir, sizeof(dir), "%.*s", sep ? (int)(sep - game_path) : 1, sep ? game_path : ".");
	if ((dh = opendir(dir)) == NULL)
		return 1;
	while ((e = readdir(dh)) != NULL && n < max && checked < 64)
	{
		char path[ABOX_PATH_MAX];
		struct stat st;
		int fits = 0, k;
		if (e->d_name[0] == '.' || (!abox_is_game_file(e->d_name) && !abox_is_zip_file(e->d_name)))
			continue;
		if (snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(path) ||
		    !strcmp(path, game_path) || stat(path, &st) || !S_ISREG(st.st_mode))
			continue;
		for (k = 0; k < nsizes; k++)
			if ((uint32_t)st.st_size == sizes[k])
				fits = 1;
		/*a zipped disc: its size says nothing, so its checksum decides*/
		if (abox_is_zip_file(e->d_name) && st.st_size < 4 * 1024 * 1024)
			fits = 1;
		if (!fits)
			continue;
		checked++;
		memset(&other, 0, sizeof(other));
		if (abox_disc_fingerprint(path, &other) || abox_gamedb_dump_info(entry, other.sha1, &di) != entry || di.disc < 1)
			continue;
		for (k = 0; k < n; k++)
			if (numbers[k] == di.disc)
				break;
		if (k < n)
			continue;
		numbers[n] = di.disc;
		snprintf(paths[n++], ABOX_PATH_MAX, "%s", path);
	}
	closedir(dh);
	if (n < 2)
		return 1;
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
		if (!strcmp(paths[i], game_path))
			*current = i;
	return n;
}

/*A dump name with its disc marker taken out, for finding the other discs
  of the same set among an entry's dumps (an entry can hold several sets:
  a 2-disc release and a 15-disc one). Names without a "Disk 2" or JASPP
  marker lose their last short token instead: "AW_1994-04_1", "AU 1997-10 B".*/
static int set_key(const char *name, char *out, size_t size)
{
	const char *dot, *end, *t;
	size_t n;
	if (abox_game_disc_key(name, out, size) > 0)
		return 0;
	dot = strrchr(name, '.');
	end = dot && !strchr(dot, ' ') && strlen(dot) <= 5 ? dot : name + strlen(name);
	t = end;
	while (t > name && isalnum((unsigned char)t[-1]))
		t--;
	n = (size_t)(end - t);
	if (t == name || (t[-1] != ' ' && t[-1] != '_' && t[-1] != '-') || n < 1 || n > 2 ||
	    (n == 2 && !(isdigit((unsigned char)t[0]) && isdigit((unsigned char)t[1]))) ||
	    (n == 1 && !isdigit((unsigned char)t[0]) && toupper((unsigned char)t[0]) > 'H'))
		return -1;
	snprintf(out, size, "%.*s#%s", (int)(t - name), name, end);
	for (char *c = out; *c; c++)
		*c = (char)tolower((unsigned char)*c);
	return 0;
}

/*"(Disk 1 of 15)": the 15, or 0*/
static int of_total(const char *name)
{
	size_t i, n = strlen(name);
	for (i = 1; i + 4 < n; i++)
		if (!strncasecmp(name + i, " of ", 4) && isdigit((unsigned char)name[i - 1]))
		{
			int v = atoi(name + i + 4);
			if (v >= 2 && v <= 20)
				return v;
		}
	return 0;
}

int abox_gamedb_set_size(int index, const char *sha1)
{
	abox_dump_info_t di;
	const cJSON *match, *dumps, *d;
	char key[256], other[256];
	int most;
	if (index < 0 || index >= entry_count || abox_gamedb_dump_info(index, sha1, &di) != index || di.disc < 1)
		return 0;
	most = of_total(di.name);
	if (di.disc > most)
		most = di.disc;
	if (set_key(di.name, key, sizeof(key)))
		return most;
	match = cJSON_GetObjectItemCaseSensitive(entries[index], "match");
	dumps = match ? cJSON_GetObjectItemCaseSensitive(match, "dumps") : NULL;
	cJSON_ArrayForEach(d, dumps)
	{
		const cJSON *v = cJSON_GetObjectItemCaseSensitive(d, "disc");
		if (!cJSON_IsNumber(v) || (int)v->valuedouble <= most || (int)v->valuedouble > 20 ||
		    set_key(str(d, "name"), other, sizeof(other)) || strcmp(key, other))
			continue;
		most = (int)v->valuedouble;
	}
	return most;
}

const char *abox_gamedb_addon_of(int index)
{
	return (index >= 0 && index < entry_count) ? str(entries[index], "addon_of") : "";
}

/*Letters and digits only, lower case*/
static void plain_name(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (; *in && o + 1 < size; in++)
		if (isalnum((unsigned char)*in))
			out[o++] = (char)tolower((unsigned char)*in);
	out[o] = 0;
}

typedef struct addon_scan_t
{
	int entry;          /*the main game*/
	char prefix[16];    /*what names near it start with*/
	char (*paths)[ABOX_PATH_MAX];
	int max, n, checked;
	int found[16];      /*add-on entries already found*/
} addon_scan_t;

static void addon_check_dir(addon_scan_t *s, const char *dir)
{
	DIR *dh = opendir(dir);
	struct dirent *e;
	if (!dh)
		return;
	while ((e = readdir(dh)) != NULL && s->n < s->max && s->checked < 32)
	{
		char path[ABOX_PATH_MAX], pl[256];
		struct stat st;
		abox_disc_info_t info;
		abox_dump_info_t di;
		int idx, k;
		if (e->d_name[0] == '.' || (!abox_is_game_file(e->d_name) && !abox_is_zip_file(e->d_name)))
			continue;
		plain_name(e->d_name, pl, sizeof(pl));
		if (strncmp(pl, s->prefix, strlen(s->prefix)))
			continue;
		if (snprintf(path, sizeof(path), "%s%c%s", dir, ABOX_SEP, e->d_name) >= (int)sizeof(path) || stat(path, &st) ||
		    !S_ISREG(st.st_mode) || st.st_size > 4 * 1024 * 1024)
			continue;
		s->checked++;
		memset(&info, 0, sizeof(info));
		if (abox_disc_fingerprint(path, &info) || !info.sha1[0])
			continue;
		idx = abox_gamedb_dump_info(-1, info.sha1, &di);
		if (idx < 0 || strcmp(abox_gamedb_addon_of(idx), str(entries[s->entry], "id")))
			continue;
		for (k = 0; k < s->n; k++)
			if (s->found[k] == idx)
				break;
		if (k < s->n || s->n >= 16)
			continue;
		s->found[s->n] = idx;
		snprintf(s->paths[s->n++], ABOX_PATH_MAX, "%s", path);
	}
	closedir(dh);
}

int abox_gamedb_addon_discs(int index, const char *game_path, char paths[][ABOX_PATH_MAX], int max)
{
	addon_scan_t s;
	char dir[ABOX_PATH_MAX], parent[ABOX_PATH_MAX], title[256];
	const char *sep;
	DIR *dh;
	struct dirent *e;
	int i, any = 0;

	if (index < 0 || index >= entry_count || max < 1)
		return 0;
	/*only games that have add-ons in the database*/
	for (i = 0; i < entry_count && !any; i++)
		any = !strcmp(abox_gamedb_addon_of(i), str(entries[index], "id"));
	if (!any)
		return 0;
	memset(&s, 0, sizeof(s));
	s.entry = index;
	s.paths = paths;
	s.max = max;
	plain_name(str(entries[index], "title"), title, sizeof(title));
	snprintf(s.prefix, sizeof(s.prefix), "%.6s", title);
	if (strlen(s.prefix) < 3)
		return 0;
	sep = strrchr(game_path, ABOX_SEP);
#ifdef _WIN32
	if (!sep || strrchr(game_path, '/') > sep)
		sep = strrchr(game_path, '/');
#endif
	snprintf(dir, sizeof(dir), "%.*s", sep ? (int)(sep - game_path) : 1, sep ? game_path : ".");
	addon_check_dir(&s, dir);
	/*folders beside this one whose names start like the game's*/
	sep = strrchr(dir, ABOX_SEP);
#ifdef _WIN32
	if (!sep || strrchr(dir, '/') > sep)
		sep = strrchr(dir, '/');
#endif
	if (!sep)
		return s.n;
	snprintf(parent, sizeof(parent), "%.*s", (int)(sep - dir), dir);
	if ((dh = opendir(parent[0] ? parent : "/")) == NULL)
		return s.n;
	while ((e = readdir(dh)) != NULL && s.n < max)
	{
		char sub[ABOX_PATH_MAX], pl[256];
		struct stat st;
		if (e->d_name[0] == '.')
			continue;
		plain_name(e->d_name, pl, sizeof(pl));
		if (strncmp(pl, s.prefix, strlen(s.prefix)) ||
		    snprintf(sub, sizeof(sub), "%s%c%s", parent, ABOX_SEP, e->d_name) >= (int)sizeof(sub) ||
		    !strcmp(sub, dir) || stat(sub, &st) || !S_ISDIR(st.st_mode))
			continue;
		addon_check_dir(&s, sub);
	}
	closedir(dh);
	return s.n;
}

int abox_system_modules_missing(int entry, char *out, size_t size)
{
	char mods[16][40];
	int n = abox_gamedb_system_modules(entry, mods, 16), k, missing = 0;
	out[0] = 0;
	for (k = 0; k < n; k++)
		if (!abox_system_module_present(mods[k]))
		{
			size_t l = strlen(out);
			snprintf(out + l, size - l, "%s%s", missing ? ", " : "", mods[k]);
			missing++;
		}
	return missing;
}

int abox_gamedb_boot_keys(int index, char *out, size_t size)
{
	const cJSON *boot, *keys, *after, *type;
	out[0] = 0;
	if (index < 0 || index >= entry_count)
		return 0;
	boot = boot_of(index);
	keys = boot ? cJSON_GetObjectItemCaseSensitive(boot, "keys") : NULL;
	after = keys ? cJSON_GetObjectItemCaseSensitive(keys, "after") : NULL;
	type = keys ? cJSON_GetObjectItemCaseSensitive(keys, "type") : NULL;
	if (!cJSON_IsNumber(after) || !cJSON_IsString(type) || after->valueint < 1 || after->valueint > 300 ||
	    !type->valuestring[0] || strlen(type->valuestring) >= size)
		return 0;
	snprintf(out, size, "%s", type->valuestring);
	return after->valueint * 1000;
}
