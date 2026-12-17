/*Archimedes' Box: a small PNG reader (for bezel pictures)

  Reads 8-bit PNGs that aren't interlaced: greyscale, RGB, palette (with
  transparency) and RGBA, which is what bezel pictures are. Gives RGBA
  bytes, top row first.

  Licensed under GPL v2.0, see COPYING.*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "abox_png.h"

static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static int paeth(int a, int b, int c)
{
	int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
	if (pa <= pb && pa <= pc)
		return a;
	return pb <= pc ? b : c;
}

uint8_t *abox_png_decode(const uint8_t *d, size_t size, int *w_out, int *h_out)
{
	static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
	uint32_t w = 0, h = 0;
	int depth = 0, type = -1, interlace = 0, channels, k;
	uint8_t palette[256][4];
	uint8_t *z = NULL, *raw = NULL, *rgba = NULL;
	size_t zlen = 0, zcap = 0, pos = 8, stride, need;
	uLongf got;

	if (size < 8 || memcmp(d, sig, 8))
		return NULL;
	for (k = 0; k < 256; k++)
	{
		palette[k][0] = palette[k][1] = palette[k][2] = 0;
		palette[k][3] = 255;
	}
	while (pos + 12 <= size)
	{
		uint32_t len = be32(d + pos);
		const uint8_t *tag = d + pos + 4, *body = d + pos + 8;
		if (len > size - pos - 12)
			goto fail;
		if (!memcmp(tag, "IHDR", 4) && len >= 13)
		{
			w = be32(body);
			h = be32(body + 4);
			depth = body[8];
			type = body[9];
			interlace = body[12];
		}
		else if (!memcmp(tag, "PLTE", 4))
		{
			for (k = 0; k < 256 && (uint32_t)k * 3 + 2 < len; k++)
			{
				palette[k][0] = body[k * 3];
				palette[k][1] = body[k * 3 + 1];
				palette[k][2] = body[k * 3 + 2];
			}
		}
		else if (!memcmp(tag, "tRNS", 4) && type == 3)
		{
			for (k = 0; k < 256 && (uint32_t)k < len; k++)
				palette[k][3] = body[k];
		}
		else if (!memcmp(tag, "IDAT", 4))
		{
			if (zlen + len > zcap)
			{
				uint8_t *nz;
				zcap = (zlen + len) * 2;
				nz = realloc(z, zcap);
				if (!nz)
					goto fail;
				z = nz;
			}
			memcpy(z + zlen, body, len);
			zlen += len;
		}
		else if (!memcmp(tag, "IEND", 4))
			break;
		pos += 12 + len;
	}
	if (!w || !h || w > 16384 || h > 16384 || depth != 8 || interlace || !z)
		goto fail;
	channels = type == 0 ? 1 : type == 2 ? 3 : type == 3 ? 1 : type == 4 ? 2 : type == 6 ? 4 : 0;
	if (!channels)
		goto fail;
	stride = (size_t)w * channels;
	need = (stride + 1) * h;
	raw = malloc(need);
	rgba = malloc((size_t)w * h * 4);
	if (!raw || !rgba)
		goto fail;
	got = (uLongf)need;
	if (uncompress(raw, &got, z, (uLong)zlen) != Z_OK || got != need)
		goto fail;
	/*undo each row's filter*/
	for (uint32_t y = 0; y < h; y++)
	{
		uint8_t *row = raw + y * (stride + 1), f = row[0], *cur = row + 1;
		const uint8_t *prev = y ? raw + (y - 1) * (stride + 1) + 1 : NULL;
		for (size_t x = 0; x < stride; x++)
		{
			int a = x >= (size_t)channels ? cur[x - channels] : 0;
			int b = prev ? prev[x] : 0;
			int c = prev && x >= (size_t)channels ? prev[x - channels] : 0;
			switch (f)
			{
				case 0: break;
				case 1: cur[x] = (uint8_t)(cur[x] + a); break;
				case 2: cur[x] = (uint8_t)(cur[x] + b); break;
				case 3: cur[x] = (uint8_t)(cur[x] + ((a + b) >> 1)); break;
				case 4: cur[x] = (uint8_t)(cur[x] + paeth(a, b, c)); break;
				default: goto fail;
			}
		}
		for (uint32_t x = 0; x < w; x++)
		{
			uint8_t *o = rgba + ((size_t)y * w + x) * 4;
			const uint8_t *s = cur + (size_t)x * channels;
			switch (type)
			{
				case 0: o[0] = o[1] = o[2] = s[0]; o[3] = 255; break;
				case 2: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = 255; break;
				case 3: memcpy(o, palette[s[0]], 4); break;
				case 4: o[0] = o[1] = o[2] = s[0]; o[3] = s[1]; break;
				default: memcpy(o, s, 4); break;
			}
		}
	}
	free(z);
	free(raw);
	*w_out = (int)w;
	*h_out = (int)h;
	return rgba;
fail:
	free(z);
	free(raw);
	free(rgba);
	return NULL;
}

uint8_t *abox_png_load(const char *path, int *w, int *h)
{
	FILE *f = fopen(path, "rb");
	long n;
	uint8_t *d, *img;
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) || (n = ftell(f)) <= 0 || n > 128 * 1024 * 1024 || fseek(f, 0, SEEK_SET))
	{
		fclose(f);
		return NULL;
	}
	d = malloc((size_t)n);
	if (!d || fread(d, 1, (size_t)n, f) != (size_t)n)
	{
		free(d);
		fclose(f);
		return NULL;
	}
	fclose(f);
	img = abox_png_decode(d, (size_t)n, w, h);
	free(d);
	return img;
}

int abox_png_window(const uint8_t *rgba, int w, int h, int *x, int *y, int *ww, int *wh)
{
	/*the see-through run through the middle row, then the middle column*/
	int cx = w / 2, cy = h / 2, l = cx, r = cx, t = cy, b = cy;
	if (!rgba || w < 4 || h < 4 || rgba[((size_t)cy * w + cx) * 4 + 3] > 16)
		return -1;
	while (l > 0 && rgba[((size_t)cy * w + l - 1) * 4 + 3] <= 16)
		l--;
	while (r < w - 1 && rgba[((size_t)cy * w + r + 1) * 4 + 3] <= 16)
		r++;
	while (t > 0 && rgba[((size_t)(t - 1) * w + cx) * 4 + 3] <= 16)
		t--;
	while (b < h - 1 && rgba[((size_t)(b + 1) * w + cx) * 4 + 3] <= 16)
		b++;
	*x = l;
	*y = t;
	*ww = r - l + 1;
	*wh = b - t + 1;
	return 0;
}
