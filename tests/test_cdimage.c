/*Tests for podules/common/cdrom/cdrom-image.c: an ISO image as the disc in an
  emulated CD-ROM drive.*/
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cdrom.h"

ATAPI *atapi;

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

#define SECTORS 300 /*a little over 4 seconds of disc: 300 / 75*/

int main(void)
{
	uint8_t b[4096];
	const char *fn = "test_cd.iso";
	FILE *f = fopen(fn, "wb");
	int s, len;

	if (!f)
	{
		printf("can't write %s\n", fn);
		return 1;
	}
	for (s = 0; s < SECTORS; s++)
	{
		memset(b, s & 0xff, 2048);
		b[0] = s >> 8;
		if (s == 16)
			memcpy(b + 1, "CD001", 5); /*ISO 9660 volume descriptor*/
		fwrite(b, 2048, 1, f);
	}
	fclose(f);

	CHECK(!cdrom_image_is_image(""));
	CHECK(!cdrom_image_is_image("/dev/cdrom"));
	CHECK(!cdrom_image_is_image("D:"));
	CHECK(cdrom_image_is_image("Games.ISO"));
	CHECK(cdrom_image_is_image("disc.cdr"));

	/*a real drive is left to the host CD code*/
	CHECK(!cdrom_image_attach("/dev/cdrom"));
	CHECK(atapi == NULL);

	/*a missing image is an empty drive, not a real one*/
	CHECK(cdrom_image_attach("missing.iso"));
	CHECK(atapi && !atapi->ready());
	CHECK(atapi->status() == CD_STATUS_EMPTY);
	CHECK(atapi->readsector(b, 0, 1) != 0);

	CHECK(cdrom_image_attach(fn));
	CHECK(atapi->ready());
	CHECK(atapi->status() == CD_STATUS_DATA_ONLY);
	CHECK(atapi->medium_changed() == 1);
	CHECK(atapi->medium_changed() == 0);
	CHECK(atapi->size() == SECTORS - 1);

	/*sector 16 holds the volume descriptor; sectors come back in order*/
	CHECK(atapi->readsector(b, 16, 2) == 0);
	CHECK(!memcmp(b + 1, "CD001", 5));
	CHECK(b[2048] == 0 && b[2049] == 17);
	CHECK(atapi->readsector(b, SECTORS - 1, 1) == 0);
	CHECK(atapi->readsector(b, SECTORS - 1, 2) != 0);
	CHECK(atapi->readsector(b, SECTORS, 1) != 0);

	/*TOC: track 1 (data) at 0, lead-out at the end*/
	memset(b, 0xee, sizeof(b));
	len = atapi->readtoc(b, 1, 0, sizeof(b), 0);
	CHECK(len == 20);
	CHECK(b[0] == 0 && b[1] == 18 && b[2] == 1 && b[3] == 1);
	CHECK(b[5] == 0x14 && b[6] == 1);
	CHECK(b[8] == 0 && b[9] == 0 && b[10] == 0 && b[11] == 0);
	CHECK(b[14] == 0xaa);
	CHECK(b[18] == (SECTORS >> 8) && b[19] == (SECTORS & 0xff));

	/*in MSF the disc starts 2 seconds in: 00:02:00, lead-out 00:06:00*/
	len = atapi->readtoc(b, 1, 1, sizeof(b), 0);
	CHECK(len == 20);
	CHECK(b[9] == 0 && b[10] == 2 && b[11] == 0);
	CHECK(b[17] == 0 && b[18] == 6 && b[19] == 0);

	/*from the lead-out on: only the lead-out*/
	len = atapi->readtoc(b, 0xaa, 0, sizeof(b), 0);
	CHECK(len == 12 && b[6] == 0xaa);

	len = atapi->readtoc_session(b, 0, sizeof(b));
	CHECK(len == 12 && b[6] == 1);
	len = atapi->readtoc_raw(b, sizeof(b));
	CHECK(len == 48);
	CHECK(atapi->getcurrentsubchannel(b, 0) == 0x13);
	CHECK(!atapi->is_track_audio(0, 0));

	/*raw sector: sync pattern, header 00:02:16 for sector 16, mode 1*/
	atapi->readsector_raw(b, 16);
	CHECK(b[0] == 0 && b[1] == 0xff && b[10] == 0xff && b[11] == 0);
	CHECK(b[12] == 0 && b[13] == 2 && b[14] == 0x16 && b[15] == 1);
	CHECK(!memcmp(b + 17, "CD001", 5));

	atapi->exit();
	CHECK(!atapi->ready());
	remove(fn);

	/*A raw dump: 2352-byte Mode 1 sectors in a .bin with a cue sheet; the
	  data track ends where the next (audio) track starts*/
	CHECK(cdrom_image_is_image("Game (UK).cue") && cdrom_image_is_image("Game (UK).bin"));
	f = fopen("test_cd.bin", "wb");
	for (s = 0; s < SECTORS + 20; s++)
	{
		uint8_t r[2352];
		memset(r, 0, sizeof(r));
		memset(r + 1, 0xff, 10);
		r[15] = s < SECTORS ? 1 : 0;
		memset(r + 16, s & 0xff, 2048);
		r[16] = s >> 8;
		if (s == 16)
			memcpy(r + 17, "CD001", 5);
		fwrite(r, sizeof(r), 1, f);
	}
	fclose(f);
	f = fopen("test_cd.cue", "w");
	fprintf(f, "FILE \"test_cd.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
		   "  TRACK 02 AUDIO\n    INDEX 01 00:04:00\n");
	fclose(f);
	CHECK(cdrom_image_attach("test_cd.cue"));
	CHECK(atapi->ready());
	CHECK(atapi->size() == SECTORS - 1);
	CHECK(atapi->readsector(b, 16, 2) == 0);
	CHECK(!memcmp(b + 1, "CD001", 5));
	CHECK(b[2048] == 0 && b[2049] == 17);
	atapi->readsector_raw(b, 16);
	CHECK(b[15] == 1 && !memcmp(b + 17, "CD001", 5));
	atapi->exit();
	/*the .bin alone is recognised as raw by its sync pattern*/
	CHECK(cdrom_image_attach("test_cd.bin"));
	CHECK(atapi->readsector(b, 16, 1) == 0 && !memcmp(b + 1, "CD001", 5));
	atapi->exit();
	/*a cue sheet naming no data track reads as an empty drive*/
	f = fopen("test_cd.cue", "w");
	fprintf(f, "FILE \"test_cd.bin\" BINARY\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n");
	fclose(f);
	CHECK(cdrom_image_attach("test_cd.cue"));
	CHECK(!atapi->ready());
	remove("test_cd.cue");
	remove("test_cd.bin");

	if (failures)
	{
		printf("%d failure(s)\n", failures);
		return 1;
	}
	printf("cdimage: all tests passed\n");
	return 0;
}
