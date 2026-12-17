/*Archimedes' Box - minimal zip reader for zipped games
  Licensed under GPL v2.0, see COPYING.

  Reads a zip's central directory, finds the game disc image in it and
  extracts that one file (stored or deflated) with zlib. Only the entry's
  bare file name is used when writing, so a zip can't write outside the
  destination folder, and sizes are capped against "zip bombs".*/

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "abox.h"

#define ZIP_MAX_UNCOMPRESSED (64u * 1024u * 1024u) /*floppy images are ~1 MB*/
#define ZIP_MAX_CD (900u * 1024u * 1024u)          /*a CD holds up to ~700 MB*/
#define ZIP_EOCD_SIG  0x06054b50u
#define ZIP_CDIR_SIG  0x02014b50u
#define ZIP_LOCAL_SIG 0x04034b50u

typedef struct
{
	char name[256];     /*Bare file name (no folders)*/
	uint32_t crc;
	uint32_t comp_size;
	uint32_t size;
	uint32_t local_offset;
	uint16_t method;
	uint16_t flags;
} zip_entry_t;

static uint32_t rd16(const unsigned char *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const unsigned char *p) { return rd16(p) | (rd16(p + 2) << 16); }

int abox_is_zip_file(const char *path)
{
	size_t len = path ? strlen(path) : 0;
	return len > 4 && path[len - 4] == '.' && tolower((unsigned char)path[len - 3]) == 'z' &&
	       tolower((unsigned char)path[len - 2]) == 'i' && tolower((unsigned char)path[len - 1]) == 'p';
}

static int compare_names(const char *a, const char *b)
{
	for (;; a++, b++)
	{
		int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
		if (ca != cb || !ca)
			return ca - cb;
	}
}

/*Finds the game in the zip: the supported disc image whose name sorts first
  (so "Disc 1" is chosen before "Disc 2"). Returns 0 if one was found.*/
static int find_game_entry(FILE *f, zip_entry_t *best)
{
	unsigned char buf[65536 + 22], hdr[46];
	long file_size, start;
	size_t n, i;
	uint32_t cd_offset, cd_count, e;
	int found = 0, have_eocd = 0, pass;

	if (fseek(f, 0, SEEK_END))
		return -1;
	file_size = ftell(f);
	if (file_size < 22)
		return -1;
	/*The end record is normally in the last few hundred bytes; only read
	  the full 64 KB (the most a zip comment allows) if it isn't.*/
	for (pass = 0; pass < 2 && !have_eocd; pass++)
	{
		long want = pass ? (long)sizeof(buf) : 4096;
		start = file_size > want ? file_size - want : 0;
		if (pass && start == 0 && file_size <= 4096)
			break; /*already read the whole file*/
		if (fseek(f, start, SEEK_SET))
			return -1;
		n = fread(buf, 1, (size_t)(file_size - start), f);
		if (n < 22)
			return -1;
		for (i = n - 22 + 1; i-- > 0;)
		{
			if (rd32(buf + i) == ZIP_EOCD_SIG)
			{
				have_eocd = 1;
				break;
			}
		}
	}
	if (!have_eocd)
		return -1;
	cd_count = rd16(buf + i + 10);
	cd_offset = rd32(buf + i + 16);
	if (cd_offset >= (uint32_t)file_size || fseek(f, (long)cd_offset, SEEK_SET))
		return -1;

	for (e = 0; e < cd_count; e++)
	{
		char full[1024];
		const char *base;
		uint32_t name_len, extra_len, comment_len;
		zip_entry_t entry;

		if (fread(hdr, 1, 46, f) != 46 || rd32(hdr) != ZIP_CDIR_SIG)
			return -1;
		name_len = rd16(hdr + 28);
		extra_len = rd16(hdr + 30);
		comment_len = rd16(hdr + 32);
		if (name_len >= sizeof(full) || fread(full, 1, name_len, f) != name_len)
			return -1;
		full[name_len] = 0;
		if (fseek(f, (long)(extra_len + comment_len), SEEK_CUR))
			return -1;

		base = full + strlen(full);
		while (base > full && base[-1] != '/' && base[-1] != '\\')
			base--;
		if (!*base || strlen(base) >= sizeof(entry.name) || !abox_is_game_file(base))
			continue;

		memset(&entry, 0, sizeof(entry));
		strcpy(entry.name, base);
		entry.flags = (uint16_t)rd16(hdr + 8);
		entry.method = (uint16_t)rd16(hdr + 10);
		entry.crc = rd32(hdr + 16);
		entry.comp_size = rd32(hdr + 20);
		entry.size = rd32(hdr + 24);
		entry.local_offset = rd32(hdr + 42);
		if (!found || compare_names(entry.name, best->name) < 0)
		{
			*best = entry;
			found = 1;
		}
	}
	return found ? 0 : -1;
}

/*1 if the zip's game is a CD-ROM image (.iso)*/
int abox_zip_game_is_cd(const char *zip_path)
{
	zip_entry_t entry;
	int r;
	FILE *f = fopen(zip_path, "rb");

	if (!f)
		return 0;
	r = find_game_entry(f, &entry);
	fclose(f);
	return r == 0 && abox_is_cd_image(entry.name);
}

int abox_zip_contains_game(const char *zip_path)
{
	zip_entry_t entry;
	int r;
	FILE *f = fopen(zip_path, "rb");

	if (!f)
		return 0;
	r = find_game_entry(f, &entry);
	fclose(f);
	return r == 0;
}

/*Makes a zip entry's name safe as a Windows/Linux file name.*/
static void safe_file_name(char *name)
{
	for (; *name; name++)
	{
		if (strchr("<>:\"|?*", *name) || (unsigned char)*name < 32)
			*name = '_';
	}
}

/*Where the unzipped game goes: a file, or (mem set) a buffer in memory*/
typedef struct { FILE *f; uint8_t *mem; size_t len, cap; } zip_sink_t;

static int sink_write(zip_sink_t *s, const void *p, size_t n)
{
	if (s->f)
		return fwrite(p, 1, n, s->f) == n;
	if (s->len + n > s->cap)
		return 0;
	memcpy(s->mem + s->len, p, n);
	s->len += n;
	return 1;
}

/*Unzip the game to dest_dir (out: its path), or into memory when mem is
  set (out: just its name in the zip): checking a disc then needs no file
  written, which also spares the PC's virus scanner a new file each time*/
static int zip_extract(const char *zip_path, const char *dest_dir, char *out, size_t out_size,
		       char *err, size_t err_size, uint8_t **mem, size_t *mem_size)
{
	zip_sink_t sink = { NULL, NULL, 0, 0 };
	unsigned char local[30], in_buf[16384], out_buf[32768];
	zip_entry_t entry;
	uint32_t data_offset, remaining, written = 0;
	uLong crc = crc32(0L, Z_NULL, 0);
	z_stream zs;
	int zs_ready = 0, ok = 0;
	FILE *in;

	in = fopen(zip_path, "rb");
	if (!in)
	{
		snprintf(err, err_size, "Could not open the zip file:\n%s", zip_path);
		return -1;
	}
	if (find_game_entry(in, &entry))
	{
		fclose(in);
		snprintf(err, err_size, "No Archimedes disc image (.adf, .apd, .hfe, .scp...) was found in:\n%s", zip_path);
		return -1;
	}
	if (entry.flags & 1)
	{
		fclose(in);
		snprintf(err, err_size, "The zip file is password-protected, which isn't supported:\n%s", zip_path);
		return -1;
	}
	const uint32_t max_size = abox_is_cd_image(entry.name) ? ZIP_MAX_CD : ZIP_MAX_UNCOMPRESSED;
	if ((entry.method != 0 && entry.method != 8) || entry.size > max_size)
	{
		fclose(in);
		snprintf(err, err_size, "The game in this zip uses an unsupported compression method or is too large:\n%s", zip_path);
		return -1;
	}
	if (fseek(in, (long)entry.local_offset, SEEK_SET) || fread(local, 1, 30, in) != 30 || rd32(local) != ZIP_LOCAL_SIG)
	{
		fclose(in);
		snprintf(err, err_size, "The zip file is damaged:\n%s", zip_path);
		return -1;
	}
	data_offset = entry.local_offset + 30 + rd16(local + 26) + rd16(local + 28);
	if (fseek(in, (long)data_offset, SEEK_SET))
	{
		fclose(in);
		snprintf(err, err_size, "The zip file is damaged:\n%s", zip_path);
		return -1;
	}

	safe_file_name(entry.name);
	if (mem)
	{
		snprintf(out, out_size, "%s", entry.name);
		sink.cap = entry.size;
		sink.mem = (uint8_t *)malloc(entry.size ? entry.size : 1);
		if (!sink.mem)
		{
			fclose(in);
			snprintf(err, err_size, "Not enough memory to unzip:\n%s", zip_path);
			return -1;
		}
	}
	else
	{
		if (snprintf(out, out_size, "%s%s%s", dest_dir,
			     (dest_dir[0] && !strchr("/\\", dest_dir[strlen(dest_dir) - 1])) ? (char[]){ABOX_SEP, 0} : "",
			     entry.name) >= (int)out_size)
		{
			fclose(in);
			snprintf(err, err_size, "The game's folder path is too long.");
			return -1;
		}
		sink.f = fopen(out, "wb");
		if (!sink.f)
		{
			fclose(in);
			snprintf(err, err_size, "Could not write the unzipped game:\n%s", out);
			return -1;
		}
	}

	if (entry.method == 8)
	{
		memset(&zs, 0, sizeof(zs));
		if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)
			goto done;
		zs_ready = 1;
	}

	remaining = entry.comp_size;
	for (;;)
	{
		size_t chunk = remaining < sizeof(in_buf) ? remaining : sizeof(in_buf);
		size_t got = chunk ? fread(in_buf, 1, chunk, in) : 0;

		if (got != chunk)
			goto done;
		remaining -= (uint32_t)got;

		if (entry.method == 0)
		{
			if (!sink_write(&sink, in_buf, got))
				goto done;
			crc = crc32(crc, in_buf, (uInt)got);
			written += (uint32_t)got;
			if (!remaining)
				break;
			continue;
		}

		zs.next_in = in_buf;
		zs.avail_in = (uInt)got;
		do
		{
			int r;
			size_t produced;

			zs.next_out = out_buf;
			zs.avail_out = sizeof(out_buf);
			r = inflate(&zs, Z_NO_FLUSH);
			if (r != Z_OK && r != Z_STREAM_END)
				goto done;
			produced = sizeof(out_buf) - zs.avail_out;
			written += (uint32_t)produced;
			if (written > max_size || !sink_write(&sink, out_buf, produced))
				goto done;
			crc = crc32(crc, out_buf, (uInt)produced);
			if (r == Z_STREAM_END)
			{
				remaining = 0;
				break;
			}
		} while (zs.avail_out == 0 || zs.avail_in > 0);
		if (!remaining)
			break;
	}
	ok = (written == entry.size && (uint32_t)crc == entry.crc);

done:
	if (zs_ready)
		inflateEnd(&zs);
	fclose(in);
	if (sink.f && fclose(sink.f))
		ok = 0;
	if (!ok)
	{
		if (sink.f)
			remove(out);
		free(sink.mem);
		snprintf(err, err_size, "Could not unzip the game; the zip file may be damaged:\n%s", zip_path);
		return -1;
	}
	if (mem)
	{
		*mem = sink.mem;
		*mem_size = sink.len;
	}
	return 0;
}

int abox_zip_extract_game(const char *zip_path, const char *dest_dir, char *out, size_t out_size,
			  char *err, size_t err_size)
{
	return zip_extract(zip_path, dest_dir, out, out_size, err, err_size, NULL, NULL);
}

int abox_zip_read_game(const char *zip_path, uint8_t **data, size_t *size, char *name, size_t name_size,
		       char *err, size_t err_size)
{
	return zip_extract(zip_path, "", name, name_size, err, err_size, data, size);
}
