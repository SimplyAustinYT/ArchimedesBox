/*Archimedes' Box - application archives (Spark, ArcFS and RISC OS zips).
  See abox_archive.h.

  The LZW decoder follows the original Unix compress (which Spark and ArcFS
  used), including its habit of reading codes in groups of n_bits bytes and
  throwing away the rest of a group when the code size changes. Implode
  follows PKWARE's APPNOTE (section 5.4): Shannon-Fano trees whose code bits
  are stored inverted.*/
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <zlib.h>
#include "abox.h"
#include "abox_archive.h"

#define MAX_DEPTH 16
#define MAX_FILE (64 * 1024 * 1024)

/*-------------------------------------------------------------------------*/
/*Reading the whole file*/

static unsigned char *read_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	long n;
	unsigned char *d;
	*size = 0;
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 || n > MAX_FILE || fseek(f, 0, SEEK_SET))
	{
		fclose(f);
		return NULL;
	}
	d = malloc(n ? (size_t)n : 1);
	if (d && fread(d, 1, (size_t)n, f) != (size_t)n)
	{
		free(d);
		d = NULL;
	}
	fclose(f);
	*size = (size_t)n;
	return d;
}

static uint32_t rd32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }

/*-------------------------------------------------------------------------*/
/*Arc CRC-16 (as stored by Spark and ArcFS)*/

static unsigned crc16(const unsigned char *d, size_t n)
{
	unsigned crc = 0;
	size_t i;
	int k;
	for (i = 0; i < n; i++)
	{
		crc ^= d[i];
		for (k = 0; k < 8; k++)
			crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
	}
	return crc & 0xffff;
}

/*-------------------------------------------------------------------------*/
/*RLE ("packed"): 0x90 n repeats the previous byte n-1 more times; 0x90 0
  is a literal 0x90*/

static size_t unrle(const unsigned char *in, size_t n, unsigned char *out, size_t max)
{
	size_t i, o = 0;
	int last = -1;
	for (i = 0; i < n && o < max; i++)
	{
		if (in[i] == 0x90)
		{
			unsigned c;
			if (++i >= n)
				break;
			c = in[i];
			if (c == 0)
			{
				out[o++] = 0x90;
				last = 0x90;
			}
			else if (last >= 0)
				while (--c && o < max)
					out[o++] = (unsigned char)last;
		}
		else
		{
			out[o++] = in[i];
			last = in[i];
		}
	}
	return o;
}

/*-------------------------------------------------------------------------*/
/*LZW as Unix compress did it (block mode: code 256 clears the table)*/

typedef struct
{
	const unsigned char *in;
	size_t n, pos;
	int n_bits, maxbits, clear_flg;
	long maxcode, maxmaxcode, free_ent;
	unsigned char buf[32];
	int offset, size;
} lzw_t;

static long lzw_getcode(lzw_t *z)
{
	long code;
	int r_off, bits, bp;
	if (z->clear_flg > 0 || z->offset >= z->size || z->free_ent > z->maxcode)
	{
		int got;
		if (z->free_ent > z->maxcode)
		{
			z->n_bits++;
			z->maxcode = z->n_bits == z->maxbits ? z->maxmaxcode : (1L << z->n_bits) - 1;
		}
		if (z->clear_flg > 0)
		{
			z->n_bits = 9;
			z->maxcode = (1L << 9) - 1;
			z->clear_flg = 0;
		}
		got = 0;
		while (got < z->n_bits && z->pos < z->n)
			z->buf[got++] = z->in[z->pos++];
		if (got <= 0)
			return -1;
		z->offset = 0;
		z->size = (got << 3) - (z->n_bits - 1);
		if (z->size <= 0)
			return -1;
	}
	r_off = z->offset;
	bits = z->n_bits;
	bp = r_off >> 3;
	r_off &= 7;
	code = z->buf[bp++] >> r_off;
	bits -= 8 - r_off;
	r_off = 8 - r_off;
	while (bits >= 8)
	{
		code |= (long)z->buf[bp++] << r_off;
		r_off += 8;
		bits -= 8;
	}
	if (bits > 0)
		code |= (long)(z->buf[bp] & ((1 << bits) - 1)) << r_off;
	z->offset += z->n_bits;
	return code;
}

static long unlzw(const unsigned char *in, size_t n, int maxbits, unsigned char *out, size_t max)
{
	static uint16_t prefix[1 << 16];
	static unsigned char suffix[1 << 16];
	static unsigned char stack[1 << 16];
	lzw_t z;
	long code, oldcode, incode, finchar, o = 0;
	int sp;

	if (maxbits < 9 || maxbits > 16)
		return -1;
	memset(&z, 0, sizeof(z));
	z.in = in;
	z.n = n;
	z.n_bits = 9;
	z.maxbits = maxbits;
	z.maxcode = (1L << 9) - 1;
	z.maxmaxcode = 1L << maxbits;
	z.free_ent = 257;
	for (code = 0; code < 256; code++)
	{
		prefix[code] = 0;
		suffix[code] = (unsigned char)code;
	}
	finchar = oldcode = lzw_getcode(&z);
	if (oldcode < 0)
		return 0;
	if (oldcode > 255)
		return -1;
	if ((size_t)o < max)
		out[o++] = (unsigned char)finchar;
	while ((code = lzw_getcode(&z)) > -1)
	{
		if (code == 256)
		{
			for (code = 0; code < 256; code++)
				prefix[code] = 0;
			z.clear_flg = 1;
			z.free_ent = 256;
			if ((code = lzw_getcode(&z)) == -1)
				break;
		}
		incode = code;
		sp = 0;
		if (code >= z.free_ent)
		{
			if (code > z.free_ent)
				return o; /*corrupt, or padding after the last code (ArcFS
				             crunched files end this way): keep what we have,
				             and let the caller check the length*/
			stack[sp++] = (unsigned char)finchar;
			code = oldcode;
		}
		while (code >= 256)
		{
			if (sp >= (int)sizeof(stack))
				return -1;
			stack[sp++] = suffix[code];
			code = prefix[code];
		}
		finchar = suffix[code];
		stack[sp++] = (unsigned char)finchar;
		while (sp > 0)
		{
			if ((size_t)o >= max)
				return o;
			out[o++] = stack[--sp];
		}
		if ((code = z.free_ent) < z.maxmaxcode)
		{
			prefix[code] = (uint16_t)oldcode;
			suffix[code] = (unsigned char)finchar;
			z.free_ent = code + 1;
		}
		oldcode = incode;
	}
	return o;
}

/*Unpacks one Spark/ArcFS object. method is the low 7 bits of the method
  byte; bits the LZW code size if known (ArcFS keeps it in the attributes;
  Spark puts it in the first data byte). Returns a buffer of out_len bytes.*/
static unsigned char *unpack(int method, const unsigned char *in, size_t n, size_t out_len, int bits)
{
	unsigned char *out = malloc(out_len ? out_len : 1), *tmp;
	long got;
	if (!out)
		return NULL;
	switch (method)
	{
	case 1:
	case 2: /*stored*/
		if (n < out_len)
			goto fail;
		memcpy(out, in, out_len);
		return out;
	case 3: /*packed*/
		if (unrle(in, n, out, out_len) != out_len)
			goto fail;
		return out;
	case 8: /*crunched: LZW then RLE*/
		if (!bits)
		{
			if (n < 1)
				goto fail;
			bits = in[0];
			in++;
			n--;
		}
		tmp = malloc(out_len * 2 + 65536);
		if (!tmp)
			goto fail;
		got = unlzw(in, n, bits, tmp, out_len * 2 + 65536);
		if (got < 0 || unrle(tmp, (size_t)got, out, out_len) != out_len)
		{
			free(tmp);
			goto fail;
		}
		free(tmp);
		return out;
	case 9: /*squashed: 13-bit LZW*/
		if (unlzw(in, n, 13, out, out_len) != (long)out_len)
			goto fail;
		return out;
	case 127: /*compressed: LZW, code size in the first byte*/
		if (!bits)
		{
			if (n < 1)
				goto fail;
			bits = in[0];
			in++;
			n--;
		}
		if (unlzw(in, n, bits, out, out_len) != (long)out_len)
			goto fail;
		return out;
	default:
		break;
	}
fail:
	free(out);
	return NULL;
}

/*-------------------------------------------------------------------------*/
/*Writing files with HostFS names*/

typedef struct
{
	char *err;
	size_t err_size;
	int files;
	int apps_only; /*listing top-level !Apps instead of writing*/
	char (*apps)[11];
	int max_apps, n_apps;
	int n_progs; /*runnable files (absolute, BASIC, Obey) near the top, for
		       archives of a program with no !App folder round it*/
	int n_nested; /*!Apps one folder down ("Tiles.!Tiles", "HardDisc.!Olympics")*/
} out_t;

static void leaf_name(const char *name, size_t len, uint32_t load, uint32_t exec, int is_dir, int typed_ok, char *out, size_t size)
{
	char clean[64];
	size_t i, o = 0;
	for (i = 0; i < len && name[i] && o + 1 < sizeof(clean); i++)
	{
		unsigned char c = (unsigned char)name[i];
		if (c < 32 || c == 127)
			break;
		/*as HostFS names them, so the game finds them again ("ready?" is
		  "ready#" on the host: RHFT's sounds)*/
		clean[o++] = c == '/' ? '.' : c == '?' ? '#' : c == '<' ? '$' : c == '>' ? '^' :
			     (strchr("\\:*\"|", c) ? '_' : (char)c);
	}
	clean[o] = 0;
	if (!o)
		snprintf(clean, sizeof(clean), "_");
	if (is_dir || !typed_ok)
		snprintf(out, size, "%s", clean);
	else if ((load >> 20) == 0xfff)
	{
		unsigned type = (load >> 8) & 0xfff;
		snprintf(out, size, type == 0xfff ? "%s" : "%s,%03x", clean, type);
	}
	else
		snprintf(out, size, "%s,%x-%x", clean, (unsigned)load, (unsigned)exec);
}

/*RISC OS names are case-insensitive, so an archive made on it can hold
  "Graphics/alphabet/33" and "Graphics/alphAbet/89" for one folder (Hive).
  On a case-sensitive disc they'd become two folders and the game would
  find only one: a folder already made under another case is used again.
  (Windows' own folders already work this way.)*/
static void same_folder_as_before(const char *parent, char *leaf, size_t size)
{
#ifndef _WIN32
	DIR *d = opendir(parent);
	struct dirent *e;
	if (!d)
		return;
	while ((e = readdir(d)) != NULL)
		if (strcmp(e->d_name, leaf) && !strcasecmp(e->d_name, leaf) && strlen(e->d_name) < size)
		{
			memcpy(leaf, e->d_name, strlen(e->d_name) + 1); /*same length: the same name in another case*/
			break;
		}
	closedir(d);
#else
	(void)parent;
	(void)leaf;
	(void)size;
#endif
}

static int write_file(out_t *o, const char *path, const unsigned char *d, size_t n)
{
	FILE *f = fopen(path, "wb");
	if (!f || (n && fwrite(d, 1, n, f) != n))
	{
		if (f)
			fclose(f);
		snprintf(o->err, o->err_size, "Couldn't write %s", path);
		return -1;
	}
	if (fclose(f))
	{
		snprintf(o->err, o->err_size, "Couldn't write %s", path);
		return -1;
	}
	o->files++;
	return 0;
}

static int runnable_leaf(const char *leaf)
{
	size_t n = strlen(leaf);
	return n > 4 && (!strcasecmp(leaf + n - 4, ",ff8") || !strcasecmp(leaf + n - 4, ",ffb") || !strcasecmp(leaf + n - 4, ",feb"));
}

static void note_app(out_t *o, const char *leaf, int depth, int is_dir)
{
	if (!is_dir && depth <= 1 && runnable_leaf(leaf))
		o->n_progs++;
	if (is_dir && depth == 1 && leaf[0] == '!')
		o->n_nested++;
	int k;
	if (!o->apps || depth || !is_dir || leaf[0] != '!' || o->n_apps >= o->max_apps)
		return;
	for (k = 0; k < o->n_apps; k++)
		if (!strcmp(o->apps[k], leaf))
			return;
	snprintf(o->apps[o->n_apps++], 11, "%.10s", leaf);
}

/*-------------------------------------------------------------------------*/
/*Spark: 0x1A, method; name[13]; compressed size; date, time, crc16;
  original size (not for method 1); load, exec, attributes (method with the
  top bit set). A directory is a stored object of type &DDC holding an
  archive of its contents, which ends with 0x1A 0x00.*/

static int spark_dir(out_t *o, const unsigned char *d, size_t n, const char *dest, int depth)
{
	size_t p = 0;
	if (depth > MAX_DEPTH)
		return -1;
	if (!o->apps_only && abox_mkdir_p(dest))
	{
		snprintf(o->err, o->err_size, "Couldn't make the folder %s", dest);
		return -1;
	}
	while (p + 2 <= n)
	{
		int m, method;
		size_t h, csize, osize;
		uint32_t load = 0, exec = 0;
		unsigned crc;
		const char *name;
		char leaf[80], path[ABOX_PATH_MAX + 96];
		int is_dir;

		if (d[p] != 0x1a)
		{
			snprintf(o->err, o->err_size, "Damaged Spark archive");
			return -1;
		}
		m = d[p + 1];
		method = m & 0x7f;
		if (!method)
			return 0;
		h = method == 1 ? 25 : 29;
		if (m & 0x80)
			h += 12;
		if (p + h > n)
			return -1;
		name = (const char *)d + p + 2;
		csize = rd32(d + p + 15);
		crc = rd16(d + p + 23);
		osize = method == 1 ? csize : rd32(d + p + 25);
		if (m & 0x80)
		{
			load = rd32(d + p + h - 12);
			exec = rd32(d + p + h - 8);
		}
		if (p + h + csize > n)
		{
			snprintf(o->err, o->err_size, "Damaged Spark archive");
			return -1;
		}
		is_dir = (m & 0x80) && (load >> 8) == 0xfffddc && method == 2;
		leaf_name(name, 13, load, exec, is_dir, (m & 0x80) != 0, leaf, sizeof(leaf));
		note_app(o, leaf, depth, is_dir);
		if (snprintf(path, sizeof(path), "%s%c%s", dest, ABOX_SEP, leaf) >= (int)sizeof(path))
			return -1; /*path too long*/
		if (is_dir)
		{
			/*listing: look one folder down too, for !Apps inside a folder*/
			if ((!o->apps_only || depth == 0) && spark_dir(o, d + p + h, csize, path, depth + 1) < 0)
				return -1;
		}
		else if (!o->apps_only)
		{
			unsigned char *data = unpack(method, d + p + h, csize, osize, 0);
			if (!data || crc16(data, osize) != crc)
			{
				free(data);
				snprintf(o->err, o->err_size, "Couldn't unpack %.13s (method %d)", name, method);
				return -1;
			}
			if (write_file(o, path, data, osize))
			{
				free(data);
				return -1;
			}
			free(data);
		}
		p += h + csize;
	}
	return 0;
}

/*-------------------------------------------------------------------------*/
/*ArcFS: "Archive\0", the length of the object table, where the data
  starts; 36-byte objects from 0x60: type/method, name[11], original
  length, load, exec, attributes (CRC in the top 16 bits, LZW bits in bits
  8-15), compressed length, info (top bit: a directory; otherwise where its
  data is, from the data start). A directory's contents follow it, ended by
  an object of type 0.*/

static int arcfs(out_t *o, const unsigned char *d, size_t n, const char *dest)
{
	size_t table, data_start, p, end;
	char paths[MAX_DEPTH + 1][ABOX_PATH_MAX];
	int depth = 0;

	if (n < 0x60 || memcmp(d, "Archive\0", 8))
		return -1;
	table = rd32(d + 8);
	data_start = rd32(d + 12);
	end = 0x60 + table;
	if (end > n || data_start > n)
	{
		snprintf(o->err, o->err_size, "Damaged ArcFS archive");
		return -1;
	}
	snprintf(paths[0], sizeof(paths[0]), "%s", dest);
	if (!o->apps_only && abox_mkdir_p(dest))
		return -1;
	for (p = 0x60; p + 36 <= end; p += 36)
	{
		const unsigned char *e = d + p;
		int type = e[0], method = type & 0x7f;
		uint32_t olen = rd32(e + 12), load = rd32(e + 16), exec = rd32(e + 20), attr = rd32(e + 24);
		uint32_t clen = rd32(e + 28), info = rd32(e + 32);
		char leaf[80];
		int is_dir;

		if (type == 0)
		{
			if (depth == 0)
				break;
			depth--;
			continue;
		}
		if (type == 1)
			continue; /*deleted*/
		is_dir = (info & 0x80000000u) != 0;
		leaf_name((const char *)e + 1, 11, load, exec, is_dir, 1, leaf, sizeof(leaf));
		note_app(o, leaf, depth, is_dir);
		if (is_dir)
		{
			if (depth >= MAX_DEPTH)
				return -1;
			{
				char next[ABOX_PATH_MAX + 96];
				snprintf(next, sizeof(next), "%s%c%s", paths[depth], ABOX_SEP, leaf);
				if (strlen(next) >= sizeof(paths[0]))
					return -1;
				memcpy(paths[depth + 1], next, strlen(next) + 1);
			}
			depth++;
			if (!o->apps_only && abox_mkdir_p(paths[depth]))
				return -1;
		}
		else if (!o->apps_only)
		{
			size_t at = data_start + (info & 0x7fffffffu);
			char path[ABOX_PATH_MAX + 96];
			unsigned char *data;
			if (at + clen > n)
				continue; /*cut off at the end of a damaged copy (the James
					    Pond 2 demo loses only its ReadMe): keep the rest*/
			data = unpack(method, d + at, clen, olen, (attr >> 8) & 0xff);
			/*a CRC of 0 means none was stored (older ArcFS)*/
			if (!data || ((attr >> 16) && crc16(data, olen) != (attr >> 16)))
			{
				free(data);
				snprintf(o->err, o->err_size, "Couldn't unpack %.11s (method %d)", (const char *)e + 1, method);
				return -1;
			}
			if (snprintf(path, sizeof(path), "%s%c%s", paths[depth], ABOX_SEP, leaf) >= (int)sizeof(path))
				return -1; /*path too long*/
			if (write_file(o, path, data, olen))
			{
				free(data);
				return -1;
			}
			free(data);
		}
	}
	return 0;
}

/*-------------------------------------------------------------------------*/
/*Implode (zip method 6)*/

typedef struct
{
	const unsigned char *in;
	size_t n, pos;
	uint32_t bitbuf;
	int bitcnt;
} bits_t;

static int getbits(bits_t *b, int need)
{
	int v;
	while (b->bitcnt < need)
	{
		if (b->pos >= b->n)
			return -1;
		b->bitbuf |= (uint32_t)b->in[b->pos++] << b->bitcnt;
		b->bitcnt += 8;
	}
	v = (int)(b->bitbuf & ((1u << need) - 1));
	b->bitbuf >>= need;
	b->bitcnt -= need;
	return v;
}

typedef struct
{
	short count[17];
	short symbol[256];
} sf_tree_t;

/*Reads a Shannon-Fano tree of n symbols and makes canonical decoding
  tables: shorter codes first, symbols in order within a length. With the
  code bits inverted this gives the APPNOTE's codes (checked against the
  zip CRCs of real RISC OS zips).*/
static int read_tree(bits_t *b, sf_tree_t *t, int n)
{
	int len[256], bytes, k = 0, i, l, offs[17];
	bytes = getbits(b, 8);
	if (bytes < 0)
		return -1;
	for (i = 0; i <= bytes; i++)
	{
		int v = getbits(b, 8), cnt, bl;
		if (v < 0)
			return -1;
		bl = (v & 15) + 1;
		cnt = (v >> 4) + 1;
		while (cnt-- && k < n)
			len[k++] = bl;
	}
	if (k != n)
		return -1;
	memset(t->count, 0, sizeof(t->count));
	for (i = 0; i < n; i++)
		t->count[len[i]]++;
	offs[1] = 0;
	for (l = 1; l < 16; l++)
		offs[l + 1] = offs[l] + t->count[l];
	for (i = 0; i < n; i++)
		t->symbol[offs[len[i]]++] = (short)i;
	return 0;
}

/*Code bits come most significant first, inverted*/
static int decode_sf(bits_t *b, const sf_tree_t *t)
{
	int code = 0, first = 0, index = 0, l;
	for (l = 1; l <= 16; l++)
	{
		int bit = getbits(b, 1), count;
		if (bit < 0)
			return -1;
		code |= bit ^ 1;
		count = t->count[l];
		if (code - count < first)
			return t->symbol[index + (code - first)];
		index += count;
		first += count;
		first <<= 1;
		code <<= 1;
	}
	return -1;
}

static int explode(const unsigned char *in, size_t n, unsigned flags, unsigned char *out, size_t out_len)
{
	static sf_tree_t lit, lens, dists;
	bits_t b;
	int big = (flags & 2) != 0, three = (flags & 4) != 0;
	int low = big ? 7 : 6, min_match = three ? 3 : 2;
	size_t o = 0;

	memset(&b, 0, sizeof(b));
	b.in = in;
	b.n = n;
	if (three && read_tree(&b, &lit, 256))
		return -1;
	if (read_tree(&b, &lens, 64) || read_tree(&b, &dists, 64))
		return -1;
	while (o < out_len)
	{
		int flag = getbits(&b, 1);
		if (flag < 0)
			return -1;
		if (flag)
		{
			int c = three ? decode_sf(&b, &lit) : getbits(&b, 8);
			if (c < 0)
				return -1;
			out[o++] = (unsigned char)c;
		}
		else
		{
			int lo = getbits(&b, low), hi = decode_sf(&b, &dists), len;
			size_t dist;
			if (lo < 0 || hi < 0)
				return -1;
			dist = (((size_t)hi << low) | (size_t)lo) + 1;
			len = decode_sf(&b, &lens);
			if (len < 0)
				return -1;
			if (len == 63)
			{
				int more = getbits(&b, 8);
				if (more < 0)
					return -1;
				len += more;
			}
			len += min_match;
			while (len-- && o < out_len)
			{
				out[o] = o >= dist ? out[o - dist] : 0;
				o++;
			}
		}
	}
	return 0;
}

/*-------------------------------------------------------------------------*/
/*Zip*/

static int unzip_entry(int method, unsigned flags, const unsigned char *in, size_t clen, unsigned char *out, size_t olen)
{
	if (method == 0)
	{
		if (clen < olen)
			return -1;
		memcpy(out, in, olen);
		return 0;
	}
	if (method == 8)
	{
		z_stream zs;
		int r;
		memset(&zs, 0, sizeof(zs));
		if (inflateInit2(&zs, -15) != Z_OK)
			return -1;
		zs.next_in = (Bytef *)in;
		zs.avail_in = (uInt)clen;
		zs.next_out = out;
		zs.avail_out = (uInt)olen;
		r = inflate(&zs, Z_FINISH);
		inflateEnd(&zs);
		return (r == Z_STREAM_END || (r == Z_BUF_ERROR && zs.avail_out == 0)) && zs.total_out == olen ? 0 : -1;
	}
	if (method == 6)
		return explode(in, clen, flags, out, olen);
	return -1;
}

static int is_disc_image_name(const char *name)
{
	static const char *const ext[] = { ".adf", ".adl", ".apd", ".hfe", ".scp", ".fdi", ".jfd", ".ssd", ".dsd", NULL };
	size_t l = strlen(name);
	int k;
	for (k = 0; ext[k]; k++)
	{
		size_t e = strlen(ext[k]);
		size_t c;
		if (l <= e)
			continue;
		for (c = 0; c < e && tolower((unsigned char)name[l - e + c]) == ext[k][c]; c++)
			;
		if (c == e)
			return 1;
	}
	return 0;
}

static int zip(out_t *o, const unsigned char *d, size_t n, const char *dest, int *has_image)
{
	size_t eocd = 0, p, cd;
	int entries, i;
	int found = 0;

	if (n < 22)
		return -1;
	for (p = n - 22; ; p--)
	{
		if (rd32(d + p) == 0x06054b50)
		{
			eocd = p;
			found = 1;
			break;
		}
		if (p == 0 || n - p > 65557)
			break;
	}
	if (!found)
		return -1;
	entries = (int)rd16(d + eocd + 10);
	cd = rd32(d + eocd + 16);
	if (!o->apps_only && abox_mkdir_p(dest))
		return -1;
	for (i = 0, p = cd; i < entries; i++)
	{
		unsigned flags, method, nl, xl, cl;
		uint32_t crc, clen, olen, local;
		char name[512], path[ABOX_PATH_MAX + 96], built[ABOX_PATH_MAX + 96];
		uint32_t load = 0, exec = 0;
		int have_info = 0, is_dir;
		size_t x, q, start;
		char *seg;

		if (p + 46 > n || rd32(d + p) != 0x02014b50)
		{
			snprintf(o->err, o->err_size, "Damaged zip file");
			return -1;
		}
		flags = rd16(d + p + 8);
		method = rd16(d + p + 10);
		crc = rd32(d + p + 16);
		clen = rd32(d + p + 20);
		olen = rd32(d + p + 24);
		nl = rd16(d + p + 28);
		xl = rd16(d + p + 30);
		cl = rd16(d + p + 32);
		local = rd32(d + p + 42);
		if (p + 46 + nl + xl > n || nl >= sizeof(name))
			return -1;
		memcpy(name, d + p + 46, nl);
		name[nl] = 0;
		/*RISC OS information (SparkFS): "AC" extra field holding "ARC0"*/
		for (x = p + 46 + nl; x + 4 <= p + 46 + nl + xl;)
		{
			unsigned id = rd16(d + x), sz = rd16(d + x + 2);
			if (id == 0x4341 && sz >= 12 && x + 4 + sz <= n && !memcmp(d + x + 4, "ARC0", 4))
			{
				load = rd32(d + x + 8);
				exec = rd32(d + x + 12);
				have_info = 1;
			}
			x += 4 + sz;
		}
		p += 46 + nl + xl + cl;
		if (is_disc_image_name(name) && has_image)
			*has_image = 1;
		is_dir = nl && name[nl - 1] == '/';
		if (is_dir)
			name[--nl] = 0;
		/*the path: each part a HostFS leaf; the last gets the file type*/
		snprintf(built, sizeof(built), "%s", dest);
		{
			char work[512];
			char *segs[64];
			int nseg = 0, k;
			snprintf(work, sizeof(work), "%s", name);
			for (seg = work; seg && nseg < 64;)
			{
				char *slash = strchr(seg, '/');
				if (slash)
					*slash = 0;
				if (*seg && strcmp(seg, ".") && strcmp(seg, ".."))
					segs[nseg++] = seg;
				seg = slash ? slash + 1 : NULL;
			}
			for (k = 0; k < nseg; k++)
			{
				char leaf[80];
				if (k == nseg - 1 && !is_dir)
				{
					if (have_info)
						leaf_name(segs[k], strlen(segs[k]), load, exec, 0, 1, leaf, sizeof(leaf));
					else
						leaf_name(segs[k], strlen(segs[k]), 0, 0, 1, 0, leaf, sizeof(leaf));
					note_app(o, leaf, k, 0);
				}
				else
				{
					leaf_name(segs[k], strlen(segs[k]), 0, 0, 1, 0, leaf, sizeof(leaf));
					note_app(o, leaf, k, 1);
					same_folder_as_before(built, leaf, sizeof(leaf));
				}
				q = strlen(built);
				snprintf(built + q, sizeof(built) - q, "%c%s", ABOX_SEP, leaf);
			}
		}
		if (snprintf(path, sizeof(path), "%s", built) >= (int)sizeof(path))
			return -1; /*path too long*/
		if (o->apps_only)
			continue;
		if (is_dir)
		{
			if (abox_mkdir_p(path))
				return -1;
			continue;
		}
		{
			char parent[ABOX_PATH_MAX + 96];
			char *sep = strrchr(path, ABOX_SEP);
			snprintf(parent, sizeof(parent), "%.*s", sep ? (int)(sep - path) : 0, path);
			if (parent[0] && abox_mkdir_p(parent))
				return -1;
		}
		if (local + 30 > n || rd32(d + local) != 0x04034b50)
			return -1;
		start = local + 30 + rd16(d + local + 26) + rd16(d + local + 28);
		if (start + clen > n || olen > MAX_FILE)
			return -1;
		{
			unsigned char *out = malloc(olen ? olen : 1);
			if (!out)
				return -1;
			if (unzip_entry((int)method, flags, d + start, clen, out, olen) ||
			    (uint32_t)crc32(crc32(0L, Z_NULL, 0), out, olen) != crc)
			{
				free(out);
				snprintf(o->err, o->err_size, "Couldn't unpack %s from the zip (method %u)", name, method);
				return -1;
			}
			if (write_file(o, path, out, olen))
			{
				free(out);
				return -1;
			}
			free(out);
		}
	}
	return 0;
}

/*-------------------------------------------------------------------------*/

static int kind_of(const unsigned char *d, size_t n)
{
	if (n >= 8 && !memcmp(d, "Archive\0", 8))
		return ABOX_ARCHIVE_ARCFS;
	if (n >= 2 && d[0] == 0x1a && (d[1] & 0x7f) >= 1 && (d[1] & 0x7f) <= 0x7f)
		return ABOX_ARCHIVE_SPARK;
	if (n >= 4 && rd32(d) == 0x04034b50)
		return ABOX_ARCHIVE_ZIP;
	return ABOX_ARCHIVE_NONE;
}

int abox_archive_kind(const char *path)
{
	unsigned char head[8];
	size_t got;
	FILE *f = fopen(path, "rb");
	if (!f)
		return ABOX_ARCHIVE_NONE;
	got = fread(head, 1, sizeof(head), f);
	fclose(f);
	return kind_of(head, got);
}

static int run(const unsigned char *d, size_t n, const char *dest, out_t *o, int *has_image)
{
	switch (kind_of(d, n))
	{
	case ABOX_ARCHIVE_SPARK:
		return spark_dir(o, d, n, dest, 0);
	case ABOX_ARCHIVE_ARCFS:
		return arcfs(o, d, n, dest);
	case ABOX_ARCHIVE_ZIP:
		return zip(o, d, n, dest, has_image);
	}
	snprintf(o->err, o->err_size, "Not an archive Archimedes' Box can unpack");
	return -1;
}

int abox_archive_apps(const char *path, char names[][11], int max)
{
	size_t n;
	unsigned char *d = read_file(path, &n);
	char err[96];
	out_t o;
	int has_image = 0, r;
	if (!d)
		return -1;
	memset(&o, 0, sizeof(o));
	o.err = err;
	o.err_size = sizeof(err);
	o.apps_only = 1;
	o.apps = names;
	o.max_apps = max;
	r = run(d, n, "", &o, &has_image);
	free(d);
	return r < 0 ? -1 : o.n_apps;
}

int abox_archive_is_app_game(const char *path)
{
	size_t n;
	unsigned char *d = read_file(path, &n);
	char err[96], names[8][11];
	out_t o;
	int has_image = 0, r;
	if (!d)
		return 0;
	memset(&o, 0, sizeof(o));
	o.err = err;
	o.err_size = sizeof(err);
	o.apps_only = 1;
	o.apps = names;
	o.max_apps = 8;
	r = run(d, n, "", &o, &has_image);
	free(d);
	/*an !App folder, or (with no disc image in it) a program on its own*/
	return r == 0 && !has_image && (o.n_apps > 0 || o.n_progs > 0 || o.n_nested > 0);
}

int abox_archive_extract_data(const unsigned char *data, size_t size, const char *dest_dir, char *err, size_t err_size)
{
	out_t o;
	int has_image = 0;
	char dummy[8];
	memset(&o, 0, sizeof(o));
	o.err = err ? err : dummy;
	o.err_size = err ? err_size : sizeof(dummy);
	o.err[0] = 0;
	if (run(data, size, dest_dir, &o, &has_image) < 0)
	{
		if (!o.err[0])
			snprintf(o.err, o.err_size, "Couldn't unpack the archive");
		return -1;
	}
	return o.files;
}

int abox_archive_extract(const char *path, const char *dest_dir, char *err, size_t err_size)
{
	size_t n;
	unsigned char *d = read_file(path, &n);
	int r;
	if (!d)
	{
		snprintf(err, err_size, "Couldn't read %s", path);
		return -1;
	}
	r = abox_archive_extract_data(d, n, dest_dir, err, err_size);
	free(d);
	return r;
}

int abox_archive_is_system_pack(const char *path)
{
	char names[16][11];
	int n = abox_archive_apps(path, names, 16), k;
	for (k = 0; k < n; k++)
		if (!strcasecmp(names[k], "!System"))
			return 1;
	return 0;
}
