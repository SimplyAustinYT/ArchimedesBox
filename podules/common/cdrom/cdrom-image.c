/*CD-ROM image support: an ISO 9660 image file (.iso, .cdr) used as the disc in
  an emulated CD-ROM drive, in place of a real drive on the host.

  An ISO image is the disc's data track as a run of 2048-byte sectors, which is
  what a RISC OS CD-ROM holds: CDFS reads Mode 1 (or Mode 2 Form 1) sectors only
  (Acorn's CDFS 3.00 specification). So the image is presented as a disc with
  one data track starting at sector 0 and a lead-out after its last sector.
  There is no audio track in an ISO image, so audio commands do nothing.

  Most CD dumps are instead a raw image (.bin) of 2352-byte sectors, each the
  2048 data bytes wrapped in a sync pattern, a header and error correction,
  with a cue sheet (.cue) naming the .bin and the type of each track. Either
  can be given: a .cue is read for its first data track's file, sector type
  and start; a .bin (or an .iso that turns out to be raw) is recognised by the
  sync pattern at its start. Only the data track is used, as CDFS reads only
  data, and it ends where the next track in the same file starts.*/
#ifndef _WIN32
#define _FILE_OFFSET_BITS 64
#endif
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "cdrom.h"

#if defined(_WIN32)
#define cd_fseek _fseeki64
#define cd_ftell _ftelli64
#else
#define cd_fseek fseeko
#define cd_ftell ftello
#endif

#define SECTOR_SIZE 2048
#define LEAD_OUT 0xaa

static FILE *image_f;
static uint32_t image_sectors;
static int image_stride = SECTOR_SIZE;	/*bytes from one sector to the next: 2048, 2336 or 2352*/
static int image_offset;		/*where the 2048 data bytes start within a sector*/
static int64_t image_start;		/*where the data track starts in the file*/
static int image_changed;

/*Logical block address to minute/second/frame: a disc's addresses count from
  2 seconds in (150 frames), and there are 75 frames to a second.*/
static void lba_to_msf(uint32_t lba, uint8_t *m, uint8_t *s, uint8_t *f)
{
	lba += 150;
	*m = lba / (75 * 60);
	*s = (lba / 75) % 60;
	*f = lba % 75;
}

static int add_address(uint8_t *b, int len, uint32_t lba, int msf)
{
	if (msf)
	{
		uint8_t m, s, f;

		lba_to_msf(lba, &m, &s, &f);
		b[len++] = 0;
		b[len++] = m;
		b[len++] = s;
		b[len++] = f;
	}
	else
	{
		b[len++] = lba >> 24;
		b[len++] = lba >> 16;
		b[len++] = lba >> 8;
		b[len++] = lba;
	}
	return len;
}

static int image_ready(void)
{
	return image_f != NULL;
}

static int image_medium_changed(void)
{
	int changed = image_changed;

	image_changed = 0;
	return changed;
}

/*READ TOC format 0: a 4-byte header (length, first track, last track), then
  8 bytes for each track from starttrack on, ending with the lead-out.*/
static int image_readtoc(uint8_t *b, uint8_t starttrack, int msf, int maxlen, int single)
{
	int len = 4;

	if (!image_f)
		return 0;

	b[2] = 1;
	b[3] = 1;
	if (starttrack <= 1 && len + 8 <= maxlen)
	{
		b[len++] = 0;
		b[len++] = 0x14; /*ADR 1 (position), control 4 (data track)*/
		b[len++] = 1;
		b[len++] = 0;
		len = add_address(b, len, 0, msf);
	}
	if (!(single && len > 4) && len + 8 <= maxlen)
	{
		b[len++] = 0;
		b[len++] = 0x14;
		b[len++] = LEAD_OUT;
		b[len++] = 0;
		len = add_address(b, len, image_sectors, msf);
	}
	b[0] = ((len - 2) >> 8) & 0xff;
	b[1] = (len - 2) & 0xff;
	return len;
}

/*READ TOC format 1: one session, which starts at track 1, sector 0.*/
static int image_readtoc_session(uint8_t *b, int msf, int maxlen)
{
	int len = 4;

	if (!image_f || maxlen < 12)
		return 0;
	b[2] = 1;
	b[3] = 1;
	b[len++] = 0;
	b[len++] = 0x14;
	b[len++] = 1;
	b[len++] = 0;
	len = add_address(b, len, 0, msf);
	b[0] = 0;
	b[1] = len - 2;
	return len;
}

/*READ TOC format 2: the raw entries (points 1, A0, A1, A2) in MSF.*/
static int image_readtoc_raw(uint8_t *b, int maxlen)
{
	static const uint8_t points[4] = {0xa0, 0xa1, 0xa2, 1};
	int len = 4, c;

	if (!image_f)
		return 0;
	b[2] = 1;
	b[3] = 1;
	for (c = 0; c < 4 && len + 11 <= maxlen; c++)
	{
		uint8_t m = 0, s = 0, f = 0;

		if (points[c] == 0xa0)
			m = 1;          /*first track*/
		else if (points[c] == 0xa1)
			m = 1;          /*last track*/
		else if (points[c] == 0xa2)
			lba_to_msf(image_sectors, &m, &s, &f);
		else
			lba_to_msf(0, &m, &s, &f);
		b[len++] = 1;           /*session*/
		b[len++] = 0x14;
		b[len++] = 0;
		b[len++] = points[c];
		b[len++] = 0;
		b[len++] = 0;
		b[len++] = 0;
		b[len++] = 0;
		b[len++] = m;
		b[len++] = s;
		b[len++] = f;
	}
	b[0] = ((len - 2) >> 8) & 0xff;
	b[1] = (len - 2) & 0xff;
	return len;
}

/*Where the drive is: always at the start of the data track, and stopped
  (audio status 13h, as the host drive code reports a stopped drive).*/
static uint8_t image_getcurrentsubchannel(uint8_t *b, int msf)
{
	int pos = 0;

	b[pos++] = 0x14;
	b[pos++] = 1;
	b[pos++] = 0;
	pos = add_address(b, pos, 0, msf);
	if (msf)
	{
		/*relative address 00:00:00, not the absolute 00:02:00*/
		memset(b + pos, 0, 4);
		pos += 4;
	}
	else
		pos = add_address(b, pos, 0, 0);
	return 0x13;
}

/*0 on success; anything else makes the drive report "LBA out of range".*/
static int image_readsector(uint8_t *b, int sector, int count)
{
	if (!image_f || sector < 0 || count < 0 || (uint32_t)sector + (uint32_t)count > image_sectors)
		return -1;
	if (image_stride == SECTOR_SIZE)
	{
		if (cd_fseek(image_f, image_start + (int64_t)sector * SECTOR_SIZE, SEEK_SET))
			return -1;
		if (fread(b, SECTOR_SIZE, count, image_f) != (size_t)count)
			return -1;
		return 0;
	}
	for (; count > 0; count--, sector++, b += SECTOR_SIZE)
	{
		if (cd_fseek(image_f, image_start + (int64_t)sector * image_stride + image_offset, SEEK_SET))
			return -1;
		if (fread(b, SECTOR_SIZE, 1, image_f) != 1)
			return -1;
	}
	return 0;
}

/*A raw 2352-byte Mode 1 sector: sync, header, the 2048 data bytes, then the
  error-correction area (left as zeros: nothing on RISC OS checks it).*/
static void image_readsector_raw(uint8_t *b, int sector)
{
	uint8_t m, s, f;

	if (image_f && image_stride == 2352 && sector >= 0 && (uint32_t)sector < image_sectors &&
	    !cd_fseek(image_f, image_start + (int64_t)sector * 2352, SEEK_SET) && fread(b, 2352, 1, image_f) == 1)
		return;
	memset(b, 0, 2352);
	memset(b + 1, 0xff, 10);
	lba_to_msf(sector, &m, &s, &f);
	b[12] = ((m / 10) << 4) | (m % 10);
	b[13] = ((s / 10) << 4) | (s % 10);
	b[14] = ((f / 10) << 4) | (f % 10);
	b[15] = 1;
	image_readsector(b + 16, sector, 1);
}

static void image_playaudio(uint32_t pos, uint32_t len, int ismsf) { (void)pos; (void)len; (void)ismsf; }
static void image_seek(uint32_t pos) { (void)pos; }
static void image_load(void) { }
static void image_eject(void) { }
static void image_pause(void) { }
static void image_resume(void) { }
static void image_stop(void) { }

/*The last addressable sector, as READ CAPACITY reports it.*/
static uint32_t image_size(void)
{
	return image_sectors ? image_sectors - 1 : 0;
}

static int image_status(void)
{
	return image_f ? CD_STATUS_DATA_ONLY : CD_STATUS_EMPTY;
}

static int image_is_track_audio(uint32_t pos, int ismsf)
{
	(void)pos;
	(void)ismsf;
	return 0;
}

static void image_exit(void)
{
	if (image_f)
		fclose(image_f);
	image_f = NULL;
	image_sectors = 0;
	image_stride = SECTOR_SIZE;
	image_offset = 0;
	image_start = 0;
}

static ATAPI image_atapi =
{
	image_ready,
	image_medium_changed,
	image_readtoc,
	image_readtoc_session,
	image_readtoc_raw,
	image_getcurrentsubchannel,
	image_readsector,
	image_readsector_raw,
	image_playaudio,
	image_seek,
	image_load,
	image_eject,
	image_pause,
	image_resume,
	image_size,
	image_status,
	image_is_track_audio,
	image_stop,
	image_exit
};

int cdrom_image_is_image(const char *path)
{
	const char *dot;

	if (!path)
		return 0;
	dot = strrchr(path, '.');
	if (!dot)
		return 0;
	return !strcasecmp(dot, ".iso") || !strcasecmp(dot, ".cdr") ||
	       !strcasecmp(dot, ".cue") || !strcasecmp(dot, ".bin");
}

/*A raw sector starts with the sync pattern 00, ten FFs, 00; byte 15 is the
  mode: 1 has the data right after the 16-byte header, 2 (Form 1) after a
  further 8-byte subheader.*/
static void detect_raw(void)
{
	static const uint8_t sync[12] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
	uint8_t h[16];

	if (cd_fseek(image_f, image_start, SEEK_SET) || fread(h, 16, 1, image_f) != 1 || memcmp(h, sync, 12))
		return;
	image_stride = 2352;
	image_offset = h[15] == 2 ? 24 : 16;
}

/*mm:ss:ff in a cue sheet, as a count of sectors*/
static int64_t cue_msf(const char *t)
{
	int m = 0, s = 0, f = 0;

	if (sscanf(t, "%d:%d:%d", &m, &s, &f) != 3)
		return -1;
	return ((int64_t)m * 60 + s) * 75 + f;
}

/*Read a cue sheet: the file holding its first data track (written to bin,
  beside the cue sheet unless it gives a full path), that track's sector
  type and start, and where the next track in the same file starts (-1 if
  none). Returns 0 if there is no data track.*/
static int read_cue(const char *path, char *bin, size_t binlen, int64_t *start, int64_t *end)
{
	FILE *f = fopen(path, "r");
	char line[1024], file[1024] = "";
	int in_data = 0, found = 0;

	*start = 0;
	*end = -1;
	if (!f)
		return 0;
	while (fgets(line, sizeof(line), f))
	{
		char *t = line;

		while (*t == ' ' || *t == '\t')
			t++;
		if (!strncasecmp(t, "FILE ", 5))
		{
			char *q = strchr(t, '"'), *e;

			if (found)
				break;
			if (q && (e = strchr(q + 1, '"')))
			{
				*e = 0;
				snprintf(file, sizeof(file), "%s", q + 1);
			}
			in_data = 0;
		}
		else if (!strncasecmp(t, "TRACK ", 6))
		{
			const char *mode = strchr(t + 6, ' ');

			if (found)
			{
				in_data = 2;	/*the next track: its INDEX 01 ends ours*/
				continue;
			}
			in_data = 0;
			if (mode && !strncasecmp(mode + 1, "MODE", 4))
			{
				const char *slash = strchr(mode, '/');
				int size = slash ? atoi(slash + 1) : 2048;

				in_data = 1;
				image_stride = size == 2352 || size == 2336 ? size : SECTOR_SIZE;
				image_offset = image_stride == 2352 ? (!strncasecmp(mode + 1, "MODE2", 5) ? 24 : 16) :
					       image_stride == 2336 ? 8 : 0;
			}
		}
		else if (!strncasecmp(t, "INDEX 01 ", 9) && in_data)
		{
			int64_t at = cue_msf(t + 9);

			if (in_data == 1 && !found && at >= 0)
			{
				*start = at * image_stride;
				found = 1;
			}
			else if (in_data == 2 && at >= 0)
			{
				*end = at * image_stride;
				break;
			}
		}
	}
	fclose(f);
	if (!found || !file[0])
		return 0;
	if (file[0] == '/' || file[0] == '\\' || (file[0] && file[1] == ':'))
	{
		if (snprintf(bin, binlen, "%s", file) >= (int)binlen)
			return 0;
	}
	else
	{
		const char *sep = strrchr(path, '/');
		const char *bs = strrchr(path, '\\');
		int dir;

		if (bs && (!sep || bs > sep))
			sep = bs;
		dir = sep ? (int)(sep - path + 1) : 0;
		if (snprintf(bin, binlen, "%.*s%s", dir, path, file) >= (int)binlen)
			return 0; /*too long a path: refused rather than cut short*/
	}
	return 1;
}

/*Use the image at path as the disc. Returns 1 if path names an image (even
  one that can't be opened, which then reads as an empty drive), 0 if it
  names a real drive, which the host's own CD-ROM code handles.*/
int cdrom_image_attach(const char *path)
{
	int64_t bytes, end = -1;
	char bin[1024];
	const char *dot;

	if (!cdrom_image_is_image(path))
		return 0;
	image_exit();
	atapi = &image_atapi;
	dot = strrchr(path, '.');
	if (dot && !strcasecmp(dot, ".cue"))
	{
		if (!read_cue(path, bin, sizeof(bin), &image_start, &end))
			return 1;
		path = bin;
	}
	image_f = fopen(path, "rb");
	if (!image_f)
		return 1;
	if (image_stride == SECTOR_SIZE)
		detect_raw();
	cd_fseek(image_f, 0, SEEK_END);
	bytes = cd_ftell(image_f);
	if (end > image_start && end < bytes)
		bytes = end;
	bytes -= image_start;
	image_sectors = bytes > 0 ? (uint32_t)(bytes / image_stride) : 0;
	image_changed = 1;
	return 1;
}
