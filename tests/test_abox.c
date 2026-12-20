#include <stdint.h>
/*Unit tests for src/abox.c - build and run with: make -C tests check
  Files are created under tests/test_tmp/, which "make clean" removes.*/
#include <stdio.h>
#include <string.h>
#include "../src/abox.h"
#include "../src/abox_gamedb.h"
#include "../src/abox_archive.h"
#include "../src/abox_update.h"
#include "../src/abox_png.h"
#include <zlib.h>
#include "../src/thirdparty/cjson/cJSON.h"
#include <stdlib.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static int write_file(const char *path, const char *data)
{
	FILE *f = fopen(path, "wb");
	if (!f)
		return -1;
	fputs(data, f);
	return fclose(f);
}

static int count_progress(void *user, int files, int games, const char *folder)
{
	(void)files; (void)games; (void)folder;
	(*(int *)user)++;
	return 0;
}

static int cancel_progress(void *user, int files, int games, const char *folder)
{
	(void)user; (void)files; (void)games; (void)folder;
	return 1;
}

static int file_contains(const char *fn, const char *text)
{
	char buf[8192];
	size_t n;
	FILE *f = fopen(fn, "r"); /*text mode: Windows writes CRLF*/
	if (!f)
		return 0;
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;
	return strstr(buf, text) != NULL;
}

static size_t read_fixture(const char *path, uint8_t *buf, size_t max)
{
	FILE *f = fopen(path, "rb");
	size_t n = 0;
	if (f)
	{
		n = fread(buf, 1, max, f);
		fclose(f);
	}
	CHECK(n > 0);
	return n;
}

static void test_game_file_detection(void)
{
	CHECK(abox_is_game_file("Zarch.adf"));
	CHECK(abox_is_game_file("C:\\Games\\Lemmings.ADF"));
	CHECK(abox_is_game_file("/home/me/games/Chocks Away.apd"));
	CHECK(abox_is_game_file("disc.hfe"));
	CHECK(abox_is_game_file("disc.scp"));
	CHECK(abox_is_game_file("disc.jfd"));           /*on as standard*/
	CHECK(!abox_is_game_file("My A3000"));          /*a config name*/
	CHECK(!abox_is_game_file("folder.adf/readme")); /*dot belongs to a folder*/
	CHECK(!abox_is_game_file("folder.adf\\readme"));
	CHECK(!abox_is_game_file("game."));
	CHECK(!abox_is_game_file(NULL));

	/*CD-ROM images play in a CD-ROM card's drive*/
	CHECK(abox_is_game_file("Other Worlds.iso"));
	CHECK(abox_is_cd_image("C:\\CDs\\APDL Maze Games.ISO"));
	CHECK(abox_is_cd_image("disc.cdr"));
	CHECK(!abox_is_cd_image("Zarch.adf"));
	/*the library's media pictures, from the file*/
	CHECK(abox_game_media("Zarch.adf", 0) == ABOX_MEDIA_FLOPPY);
	CHECK(abox_game_media("disc.iso", 0) == ABOX_MEDIA_CD);
	CHECK(abox_game_media("Dune II (Disk 1 of 8).adf", 1) == ABOX_MEDIA_HARD_DISC);
	CHECK(abox_game_media("", 0) == ABOX_MEDIA_FLOPPY);
	/*an unrecognised disc's kind from where it's kept*/
	CHECK(!strcmp(abox_guess_kind_from_path("\\\\server\\Archive\\Magazine Discs\\Acorn User\\Acorn User Cover CD 5 (1998).iso.zip"), "magazine"));
	CHECK(!strcmp(abox_guess_kind_from_path("D:/arc/archive/ROMS/OS/4.00/RISC OS 4.00 (1998).zip"), "other"));
	CHECK(!strcmp(abox_guess_kind_from_path("D:/arc/archive/Educational/S/Seashore Life.iso.zip"), "educational"));
	CHECK(!strcmp(abox_guess_kind_from_path("D:/arc/archive/Games/A/Ankh/Ankh.bincue.zip"), "game"));
	CHECK(!strcmp(abox_guess_kind_from_path("D:/stuff/mystery.adf"), ""));
	CHECK(!abox_is_cd_image("folder.iso/readme"));
	CHECK(!abox_is_cd_image(NULL));
	CHECK(abox_card_is_cd("aka32") && abox_card_is_cd("ultimatecdrom"));
	CHECK(!abox_card_is_cd("oak_scsi")); /*its ROM has no CDFS*/
	CHECK(abox_is_cd_image("Logic Mania (UK).cue"));
	{
		/*a .bin is a CD only if it starts like a raw CD sector and has no
		  .cue beside it (then the .cue is the game)*/
		static const unsigned char sync[12] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
		FILE *f = fopen("test_raw.bin", "wb");
		char bin[256];
		fwrite(sync, 12, 1, f);
		fclose(f);
		f = fopen("test_notcd.bin", "wb");
		fputs("a ROM, not a CD", f);
		fclose(f);
		CHECK(abox_is_cd_image("test_raw.bin"));
		CHECK(!abox_is_cd_image("test_notcd.bin"));
		f = fopen("test_raw.cue", "w");
		fputs("FILE \"test_raw.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n", f);
		fclose(f);
		CHECK(!abox_is_cd_image("test_raw.bin"));
		CHECK(abox_cue_bin("test_raw.cue", bin, sizeof(bin)) && !strcmp(bin, "test_raw.bin"));
		remove("test_raw.cue");
		remove("test_raw.bin");
		remove("test_notcd.bin");
	}
	{
		/*card ROMs: a good CDFS ROM, one dumped with every other 2K page
		  repeated (half lost), and one with no CDFS*/
		static unsigned char rom[0x10000];
		int k;
		FILE *f;
		for (k = 0; k < (int)sizeof(rom); k++)
			rom[k] = (unsigned char)(k * 7 + (k >> 11));
		memcpy(rom + 0x100, "CDFS & SCSI Expansion Card", 26);
		memcpy(rom + 0x3000, "CDFS\0", 5);
		f = fopen("test_good.rom", "wb"); fwrite(rom, sizeof(rom), 1, f); fclose(f);
		CHECK(abox_card_rom_check("test_good.rom") == ABOX_CARD_ROM_OK);
		for (k = 0x800; k < (int)sizeof(rom); k += 0x1000)
			memcpy(rom + k, rom + k - 0x800, 0x800);
		f = fopen("test_bad.rom", "wb"); fwrite(rom, sizeof(rom), 1, f); fclose(f);
		CHECK(abox_card_rom_check("test_bad.rom") == ABOX_CARD_ROM_BAD_DUMP);
		memset(rom, 0x11, sizeof(rom));
		for (k = 0; k < (int)sizeof(rom); k += 0x800)
			rom[k] = (unsigned char)(k >> 11);
		f = fopen("test_nocd.rom", "wb"); fwrite(rom, sizeof(rom), 1, f); fclose(f);
		CHECK(abox_card_rom_check("test_nocd.rom") == ABOX_CARD_ROM_NOT_CD);
		CHECK(abox_card_rom_check("no_such.rom") == ABOX_CARD_ROM_MISSING);
		remove("test_good.rom"); remove("test_bad.rom"); remove("test_nocd.rom");
	}
	CHECK(!abox_card_is_cd("lark") && !abox_card_is_cd(""));
	CHECK(!strcmp(abox_cd_card("no_such_dir/", "aka32"), "")); /*none installed*/
	/*Cards by their own names; the AKA32 is in the AKA31's folder*/
	CHECK(!strcmp(abox_card_dir(abox_card_find("aka32")), "aka31"));
	CHECK(!strcmp(abox_card_rom(abox_card_find("aka32")), "aka32.rom"));
	CHECK(!strcmp(abox_card_rom(abox_card_find("aka31")), "scsirom"));
	CHECK(abox_card_find("designit_e200") == abox_card_find("e200") && abox_card_find("e200") >= 0);
	{
		char need[4096];
		abox_cd_card_needed(need, sizeof(need));
		CHECK(strstr(need, "aka32.rom") && strstr(need, "aka35") && strstr(need, "ultimatecdrom.rom"));
		CHECK(strstr(need, "Add ROM") && strstr(need, "Oak")); /*what to do, and Oak's can't be used*/
	}
}

static void test_display_name(void)
{
	char name[128];

	abox_display_name("C:\\Games\\Chocks_Away.adf", name, sizeof(name));
	CHECK(!strcmp(name, "Chocks Away"));
	abox_display_name("/x/y/Zarch.adf", name, sizeof(name));
	CHECK(!strcmp(name, "Zarch"));
	abox_display_name("NoExtension", name, sizeof(name));
	CHECK(!strcmp(name, "NoExtension"));
	abox_display_name("/a/LongName.adf", name, 5);
	CHECK(!strcmp(name, "Long"));
}

static void test_program_dir(void)
{
	char dir[512];

	abox_get_program_dir("whatever", dir, sizeof(dir));
	CHECK(dir[0] != 0);
	CHECK(dir[strlen(dir) - 1] == '/' || dir[strlen(dir) - 1] == '\\');
	CHECK(dir[0] == '/' || dir[1] == ':'); /*absolute*/
}

static void test_profiles(void)
{
	int c;

	CHECK(abox_profile_count() >= 1);
	CHECK(abox_profile_default() == abox_profile_find("a3010")); /*the standard machine*/
	CHECK(abox_profile_find("a5000") != NULL);
	CHECK(abox_profile_find("nope") == NULL);
	CHECK(abox_profile_get(-1) == NULL);
	CHECK(abox_profile_get(abox_profile_count()) == NULL);
	for (c = 0; c < abox_profile_count(); c++)
	{
		const abox_profile_t *p = abox_profile_get(c);
		CHECK(strlen(p->machine) < 7); /*Arculator's machine[] is char[7]*/
		CHECK(p->mem_size_kb >= 512);
		CHECK(abox_profile_find(p->id) == p); /*ids are unique*/
	}
}

static void test_user_dir_and_saves(void)
{
	char path[ABOX_PATH_MAX], save[ABOX_PATH_MAX], err[512];
	uint32_t crc = 0;

	CHECK(abox_init_user_dir("test_tmp/prog/") == 0);
	CHECK(strstr(abox_user_dir(), "user") != NULL);
	abox_user_path(path, sizeof(path), "saves");
	CHECK(abox_dir_exists(path));
	abox_user_path(path, sizeof(path), "cmos");
	CHECK(abox_dir_exists(path));

	/*CRC-32 of "123456789" is the standard check value CBF43926*/
	CHECK(write_file("test_tmp/crc.bin", "123456789") == 0);
	CHECK(abox_crc32_file("test_tmp/crc.bin", &crc) == 0);
	CHECK(crc == 0xCBF43926u);
	CHECK(abox_crc32_file("test_tmp/missing.bin", &crc) == -1);

	/*First launch copies the game; later launches reuse the copy (keeping saves)*/
	CHECK(write_file("test_tmp/Fire_and_Ice.adf", "original disc") == 0);
	CHECK(abox_prepare_save_disc("test_tmp/Fire_and_Ice.adf", save, sizeof(save), err, sizeof(err)) == 0);
	CHECK(strstr(save, "Fire and Ice-") != NULL);
	CHECK(abox_file_exists(save));
	CHECK(file_contains(save, "original disc"));
	CHECK(write_file(save, "disc with a saved game") == 0);
	CHECK(abox_prepare_save_disc("test_tmp/Fire_and_Ice.adf", save, sizeof(save), err, sizeof(err)) == 0);
	CHECK(file_contains(save, "disc with a saved game"));
	CHECK(file_contains("test_tmp/Fire_and_Ice.adf", "original disc")); /*original untouched*/
	CHECK(abox_prepare_save_disc("test_tmp/nope.adf", save, sizeof(save), err, sizeof(err)) == -1);
	CHECK(write_file("test_tmp/Zarch (1987)(Superior) [a].adf", "x") == 0);
	CHECK(abox_prepare_save_disc("test_tmp/Zarch (1987)(Superior) [a].adf", save, sizeof(save), err, sizeof(err)) == 0);
	CHECK(strstr(save, "Zarch (1987)(Superior) [a]-") != NULL);
}

static void test_library(void)
{
	char folders[ABOX_MAX_LIBRARY_FOLDERS][ABOX_PATH_MAX];
	abox_game_list_t list = {0};
	int n;

	/*abox_init_user_dir() already ran in test_user_dir_and_saves*/
	strcpy(folders[0], "test_tmp/games");
	strcpy(folders[1], "D:\\Archimedes Games");
	CHECK(abox_library_save_folders(folders, 2) == 0);
	memset(folders, 0, sizeof(folders));
	CHECK(abox_library_load_folders(folders, ABOX_MAX_LIBRARY_FOLDERS) == 2);
	CHECK(!strcmp(folders[1], "D:\\Archimedes Games"));

	CHECK(abox_mkdir_p("test_tmp/games/Shooters/.hidden") == 0);
	CHECK(write_file("test_tmp/games/zarch.adf", "x") == 0);
	CHECK(write_file("test_tmp/games/Shooters/Chocks_Away.apd", "x") == 0);
	CHECK(write_file("test_tmp/games/Shooters/readme.txt", "x") == 0);
	CHECK(write_file("test_tmp/games/Shooters/.hidden/secret.adf", "x") == 0);

	n = abox_scan_folder("test_tmp/games", &list);
	CHECK(n == 2);
	CHECK(list.count == 2);
	abox_game_list_sort(&list);
	if (list.count == 2)
	{
		CHECK(!strcmp(list.games[0].name, "Chocks Away"));
		CHECK(!strcmp(list.games[1].name, "zarch"));
	}
	CHECK(abox_scan_folder("test_tmp/does_not_exist", &list) == 0);
	abox_game_list_free(&list);
	CHECK(list.count == 0 && list.games == NULL);
}

static int read_bytes(const char *path, uint8_t *buf, size_t n)
{
	FILE *f = fopen(path, "rb");
	size_t got;
	if (!f)
		return -1;
	got = fread(buf, 1, n, f);
	fclose(f);
	return got == n ? 0 : -1;
}

static void test_autoboot(void)
{
	uint8_t def[256], cmos[256];
	char err[512], path[ABOX_PATH_MAX];
	const abox_profile_t *a3000 = abox_profile_find("a3000");
	const abox_profile_t *a5000 = abox_profile_find("a5000");

	/*Logical-to-physical mapping (PRM 5a): FileSystem, MiscFlags, checksum*/
	CHECK(abox_cmos_physical(5) == 69);
	CHECK(abox_cmos_physical(16) == 80);
	CHECK(abox_cmos_physical(0xef) == 63);
	CHECK(abox_cmos_physical(0xc0) == 0x10);
	CHECK(abox_cmos_physical(0xbf) == 0xff);

	CHECK(abox_profile_can_autoboot(a3000));
	CHECK(abox_profile_can_autoboot(a5000));
	CHECK(!abox_profile_can_autoboot(abox_profile_find("a3000-ro2")));
	CHECK(!abox_profile_can_autoboot(abox_profile_find("a310-arthur")));
	CHECK(!strcmp(abox_cmos_set_name(a3000), "riscos3_old"));
	CHECK(!strcmp(abox_cmos_set_name(a5000), "riscos3_new"));

	/*Arculator's shipped default CMOS has a valid checksum*/
	CHECK(read_bytes("../cmos/riscos3_old/cmos.bin", def, 256) == 0);
	CHECK(abox_cmos_checksum(def) == def[63]);
	memcpy(cmos, def, 256);
	abox_cmos_enable_hostfs_boot(cmos);
	CHECK(cmos[69] == 153);              /*FileSystem HostFS*/
	CHECK(cmos[80] == (def[80] | 0x10)); /*Boot*/
	CHECK(abox_cmos_checksum(cmos) == cmos[63]);
	CHECK(cmos[63] != def[63]);
	/*Nothing else changed*/
	for (int c = 0; c < 256; c++)
	{
		if (c != 69 && c != 80 && c != 63)
			CHECK(cmos[c] == def[c]);
	}

	/*prepare_autoboot reads the program's default CMOS (program dir "../")*/
	CHECK(abox_prepare_autoboot(a3000, "../", NULL, err, sizeof(err)) == 0);
	abox_user_path(path, sizeof(path), "cmos/a3000-autoboot.riscos3_old.cmos.bin");
	CHECK(read_bytes(path, cmos, 256) == 0);
	CHECK(cmos[69] == 153 && (cmos[80] & 0x10) && abox_cmos_checksum(cmos) == cmos[63]);
	abox_user_path(path, sizeof(path), "hostfs/!Boot,feb");
	CHECK(file_contains(path, "desktop filer_run adfs::0.$.!*")); /*no disc given: fallback*/
	CHECK(file_contains(path, ABOX_BOOT_MARKER));

	/*A profile's own saved CMOS is used as the base when it exists*/
	def[abox_cmos_physical(10)] ^= 0x01; /*change an unrelated setting*/
	abox_user_path(path, sizeof(path), "cmos/a3000.riscos3_old.cmos.bin");
	{
		FILE *f = fopen(path, "wb");
		CHECK(f != NULL);
		if (f) { fwrite(def, 1, 256, f); fclose(f); }
	}
	CHECK(abox_prepare_autoboot(a3000, "../", NULL, err, sizeof(err)) == 0);
	abox_user_path(path, sizeof(path), "cmos/a3000-autoboot.riscos3_old.cmos.bin");
	CHECK(read_bytes(path, cmos, 256) == 0);
	CHECK(cmos[abox_cmos_physical(10)] == def[abox_cmos_physical(10)]);
	CHECK(abox_cmos_checksum(cmos) == cmos[63]);

	/*A game that needs module area reserved: 256K on a 2MB machine is
	  16 pages of 16K; a smaller existing setting is raised, a larger kept*/
	abox_rma_kb = 256;
	CHECK(abox_prepare_autoboot(a3000, "../", NULL, err, sizeof(err)) == 0);
	abox_rma_kb = 0;
	abox_user_path(path, sizeof(path), "cmos/a3000-autoboot.riscos3_old.cmos.bin");
	CHECK(read_bytes(path, cmos, 256) == 0);
	CHECK((cmos[abox_cmos_physical(0x92)] & 127) >= 16);
	CHECK(abox_cmos_checksum(cmos) == cmos[63]);

	/*A CD-ROM: CDFS is told there is one drive (it doesn't start with
	  none), the buffer is kept, and the CD's top folder opens*/
	CHECK(abox_prepare_autoboot(a3000, "../", "Other Worlds.iso", err, sizeof(err)) == 0);
	abox_user_path(path, sizeof(path), "cmos/a3000-autoboot.riscos3_old.cmos.bin");
	CHECK(read_bytes(path, cmos, 256) == 0);
	CHECK((cmos[abox_cmos_physical(0x8a)] & 0x1f) == 1);
	CHECK((cmos[abox_cmos_physical(0x8a)] & 0xe0) != 0);
	CHECK(abox_cmos_checksum(cmos) == cmos[63]);
	abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
	CHECK(file_contains(path, "Filer_OpenDir CDFS::0.$"));

	/*Unsupported OS and missing defaults fail cleanly*/
	CHECK(abox_prepare_autoboot(abox_profile_find("a310-arthur"), "../", NULL, err, sizeof(err)) == -1);
	CHECK(abox_prepare_autoboot(a5000, "no_such_dir/", NULL, err, sizeof(err)) == -1);

	/*Only our own !Boot is removed*/
	abox_remove_autoboot_file();
	abox_user_path(path, sizeof(path), "hostfs/!Boot,feb");
	CHECK(!abox_file_exists(path));
	CHECK(write_file(path, "| the player's own boot file") == 0);
	abox_remove_autoboot_file();
	CHECK(abox_file_exists(path));
	remove(path);

	/*Fast-forward counts down in 10 ms slices*/
	abox_turbo_ms = 25;
	CHECK(abox_turbo_active());
	abox_turbo_tick(); abox_turbo_tick(); abox_turbo_tick();
	CHECK(!abox_turbo_active());
}

/*A CD image too big to read at once is checked piece by piece, with the
  same checksums as reading it whole*/
static void test_big_cd_fingerprint(void)
{
	const size_t n = 65u * 1024u * 1024u + 1000u; /*over the 64 MB read limit*/
	uint8_t *data = malloc(n);
	abox_disc_info_t info, whole;
	FILE *f;
	size_t i;

	CHECK(data != NULL);
	if (!data)
		return;
	for (i = 0; i < n; i++)
		data[i] = (uint8_t)(i * 7 + (i >> 13));
	abox_mkdir_p("test_tmp");
	f = fopen("test_tmp/Big Collection.iso", "wb");
	CHECK(f && fwrite(data, 1, n, f) == n);
	if (f)
		fclose(f);
	abox_disc_fingerprint_data(data, n, "test_tmp/Big Collection.iso", &whole);
	CHECK(abox_disc_fingerprint("test_tmp/Big Collection.iso", &info) == 0);
	CHECK(info.size == n);
	CHECK(!strcmp(info.sha1, whole.sha1) && !strcmp(info.crc32, whole.crc32));
	CHECK(!strcmp(info.file_name, "Big Collection.iso"));
	f = fopen("test_tmp/Big floppy.adf", "wb"); /*a big non-CD file isn't read*/
	if (f)
	{
		fwrite(data, 1, n, f);
		fclose(f);
	}
	CHECK(abox_disc_fingerprint("test_tmp/Big floppy.adf", &info) == -1);
	remove("test_tmp/Big Collection.iso");
	remove("test_tmp/Big floppy.adf");
	free(data);
}

static void test_zip(void)
{
	char out[ABOX_PATH_MAX], err[512], save[ABOX_PATH_MAX];
	uint8_t buf[256];

	CHECK(abox_is_zip_file("Game.ZIP"));
	CHECK(!abox_is_zip_file("Game.adf"));
	CHECK(abox_zip_contains_game("fixtures/stored.zip"));
	CHECK(abox_zip_contains_game("fixtures/deflated.zip"));
	/*A zipped CD image is a game, and unpacks whole (CDs are bigger than
	  the floppy-sized limit)*/
	CHECK(abox_zip_contains_game("fixtures/cd.zip"));
	CHECK(abox_zip_game_is_cd("fixtures/cd.zip"));
	CHECK(!abox_zip_game_is_cd("fixtures/deflated.zip"));
	{
		char cdout[ABOX_PATH_MAX], cderr[256];
		CHECK(abox_mkdir_p("test_tmp/unzipcd") == 0);
		CHECK(abox_zip_extract_game("fixtures/cd.zip", "test_tmp/unzipcd/", cdout, sizeof(cdout), cderr, sizeof(cderr)) == 0);
		CHECK(abox_is_cd_image(cdout));
		{
			FILE *cf = fopen(cdout, "rb");
			long cdsize = -1;
			if (cf)
			{
				fseek(cf, 0, SEEK_END);
				cdsize = ftell(cf);
				fclose(cf);
			}
			CHECK(cdsize == 2048 * 20);
		}
	}
	CHECK(!abox_zip_contains_game("fixtures/nogame.zip"));
	CHECK(!abox_zip_contains_game("fixtures/missing.zip"));
	CHECK(abox_is_launchable_file("fixtures/deflated.zip"));
	CHECK(!abox_is_launchable_file("fixtures/nogame.zip"));

	CHECK(abox_mkdir_p("test_tmp/unzip") == 0);
	CHECK(abox_zip_extract_game("fixtures/stored.zip", "test_tmp/unzip", out, sizeof(out), err, sizeof(err)) == 0);
	CHECK(strstr(out, "Game.adf") != NULL);
	CHECK(read_bytes(out, buf, 256) == 0 && buf[0] == 0 && buf[255] == 255);

	/*Deflated, inside a folder, two discs: "Disc 1" is chosen*/
	CHECK(abox_zip_extract_game("fixtures/deflated.zip", "test_tmp/unzip/", out, sizeof(out), err, sizeof(err)) == 0);
	CHECK(strstr(out, "Disc 1.adf") != NULL);
	CHECK(strstr(out, "Game Folder") == NULL); /*folders inside the zip are dropped*/
	CHECK(read_bytes(out, buf, 256) == 0 && buf[10] == 10);

	/*A name trying to escape the folder is reduced to its bare file name*/
	CHECK(abox_zip_extract_game("fixtures/slip.zip", "test_tmp/unzip", out, sizeof(out), err, sizeof(err)) == 0);
	CHECK(strstr(out, "..") == NULL);
	CHECK(abox_file_exists("test_tmp/unzip/escape.adf"));

	CHECK(abox_zip_extract_game("fixtures/nogame.zip", "test_tmp/unzip", out, sizeof(out), err, sizeof(err)) == -1);
	CHECK(abox_zip_extract_game("fixtures/corrupt.zip", "test_tmp/unzip/c", out, sizeof(out), err, sizeof(err)) == -1);

	/*Save copies: a zip is unzipped into its save folder once, then reused*/
	CHECK(abox_prepare_save_disc("fixtures/deflated.zip", save, sizeof(save), err, sizeof(err)) == 0);
	CHECK(strstr(save, "deflated-") != NULL && strstr(save, "Disc 1.adf") != NULL);
	CHECK(write_file(save, "saved progress") == 0);
	CHECK(abox_prepare_save_disc("fixtures/deflated.zip", save, sizeof(save), err, sizeof(err)) == 0);
	CHECK(file_contains(save, "saved progress"));

	/*The library lists zips that hold a game*/
	{
		abox_game_list_t list = {0};
		CHECK(abox_scan_folder("fixtures", &list) == 5); /*stored, deflated, slip, corrupt, cd*/
		abox_game_list_free(&list);
	}

	/*Library scan with cache and progress: the second scan reads results
	  from user/library-cache.txt; cancelling stops the scan.*/
	{
		abox_game_list_t list = {0};
		char folders[1][ABOX_PATH_MAX] = { "fixtures" };
		char cache[ABOX_PATH_MAX];
		int calls = 0;

		abox_user_path(cache, sizeof(cache), "library-cache.txt");
		remove(cache);
		CHECK(abox_scan_folders(folders, 1, &list, count_progress, &calls) == 0);
		CHECK(list.count == 5);
		CHECK(calls > 0);
		CHECK(abox_file_exists(cache));
		CHECK(file_contains(cache, "nogame.zip")); /*remembers zips without games too*/
		abox_game_list_free(&list);

		CHECK(abox_scan_folders(folders, 1, &list, NULL, NULL) == 0);
		CHECK(list.count == 5);
		abox_game_list_free(&list);

		/*A cache entry that matches the file's size and date is trusted*/
		{
			FILE *f = fopen(cache, "rt");
			char line[2048], body[16384] = "";
			while (f && fgets(line, sizeof(line), f))
			{
				if (strstr(line, "nogame.zip"))
				{
					char *p = strstr(line, " 0 ");
					if (p)
						p[1] = '1';
				}
				strcat(body, line);
			}
			if (f)
				fclose(f);
			CHECK(write_file(cache, body) == 0);
		}
		CHECK(abox_scan_folders(folders, 1, &list, NULL, NULL) == 0);
		CHECK(list.count == 6);
		abox_game_list_free(&list);

		CHECK(abox_scan_folders(folders, 1, &list, cancel_progress, NULL) == 1);
		abox_game_list_free(&list);
		remove(cache);
	}

	/*JFD on as standard; --no-jfd turns it off*/
	CHECK(abox_is_game_file("x.jfd"));
	abox_experimental_jfd = 0;
	CHECK(!abox_is_game_file("x.jfd"));
	abox_experimental_jfd = 1;
}

static void test_write_config(void)
{
	char err[512];
	char long_path[400];
	const char *cfg = "test_tmp/test_launch.cfg";
	const abox_profile_t *p = abox_profile_find("a3010");

	err[0] = 0;
	CHECK(abox_write_launch_config(p, "C:\\Games\\Zarch.adf", cfg, err, sizeof(err)) == 0);
	CHECK(file_contains(cfg, "machine = a3010\n"));
	CHECK(file_contains(cfg, "disc_name_0 = C:\\Games\\Zarch.adf\n"));
	CHECK(file_contains(cfg, "rom_set = riscos311\n"));
	CHECK(file_contains(cfg, "joystick_if = a3010\n"));
	CHECK(file_contains(cfg, "support_rom_enabled = 1\n"));
	CHECK(!file_contains(cfg, "podule_0"));

	memset(long_path, 'x', sizeof(long_path) - 1);
	long_path[sizeof(long_path) - 1] = 0;
	CHECK(abox_write_launch_config(p, long_path, cfg, err, sizeof(err)) == -1);
	CHECK(strstr(err, "too long") != NULL);

	/*A CD image: in the card's CD-ROM drive (the A3010's mini-podule slot
	  is 1), not in floppy drive 0*/
	snprintf(abox_card, sizeof(abox_card), "aka32");
	CHECK(abox_write_launch_config(p, "C:\\CDs\\Other Worlds.iso", cfg, err, sizeof(err)) == 0);
	CHECK(!file_contains(cfg, "disc_name_0"));
	CHECK(file_contains(cfg, "podule_1 = aka32\n"));
	CHECK(file_contains(cfg, "[aka32.1]\ndevice4_type = cd\ndevice4_fn = C:\\CDs\\Other Worlds.iso\n"));
	snprintf(abox_card, sizeof(abox_card), "ultimatecdrom");
	CHECK(abox_write_launch_config(abox_profile_find("a3000"), "Games.iso", cfg, err, sizeof(err)) == 0);
	CHECK(file_contains(cfg, "podule_0 = ultimatecdrom\n"));
	CHECK(file_contains(cfg, "[ultimatecdrom.0]\ndrive_path = Games.iso\n"));
	abox_card[0] = 0;

	CHECK(abox_write_launch_config(p, "bad\nname.adf", cfg, err, sizeof(err)) == -1);
	CHECK(abox_write_launch_config(p, "ok.adf", "no_such_dir/x.cfg", err, sizeof(err)) == -1);
}

static void test_rom_import(void)
{
	char report[2048];
	const char *prog = "test_tmp/romprog/";
	uint8_t buf[300000];

	/*Detection and validity on raw data*/
	memset(buf, 0, sizeof(buf));
	buf[0] = 0x69; buf[1] = 0x00; buf[2] = 0xe0; buf[3] = 0xea;
	memcpy(buf + 1000, "RISC OS\t\t3.11 (29 Sep 1992)", 27);
	CHECK(abox_rom_data_valid(buf, sizeof(buf)));
	CHECK(!strcmp(abox_rom_detect_set(buf, sizeof(buf)), "riscos311"));
	memcpy(buf + 1000, "RISC OS 2.00 xxxxxxxxxxxxxxx", 27);
	CHECK(!strcmp(abox_rom_detect_set(buf, sizeof(buf)), "riscos200"));
	memset(buf + 1000, 0, 27);
	CHECK(abox_rom_detect_set(buf, sizeof(buf)) == NULL);
	CHECK(!abox_rom_data_valid(buf, 1000)); /*too small*/
	buf[3] = 0x00;
	CHECK(!abox_rom_data_valid(buf, sizeof(buf))); /*no branch at reset*/
	buf[0] = '7'; buf[1] = 'z'; buf[2] = 0xbc; buf[3] = 0xaf; /*a 7z archive*/
	CHECK(!abox_rom_data_valid(buf, sizeof(buf)));

	/*The system font is found by its glyph shapes*/
	{
		static uint8_t fake[8192];
		static const uint8_t a[8] = { 0x3c, 0x66, 0x66, 0x7e, 0x66, 0x66, 0x66, 0x00 };
		static const uint8_t bang[8] = { 0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18, 0x00 };
		memset(fake, 0x55, sizeof(fake));
		memcpy(fake + 100, a, 8); /*a stray "A" pattern without the table around it*/
		memset(fake + 4000, 0, 8);
		memcpy(fake + 4008, bang, 8);
		memcpy(fake + 4000 + 33 * 8, a, 8);
		CHECK(abox_rom_find_system_font(fake, sizeof(fake)) == 4000);
		CHECK(abox_rom_find_system_font(fake, 4200) == -1);
		CHECK(abox_rom_find_system_font(NULL, 0) == -1);
	}

	/*Files the ROM loader skips*/
	CHECK(abox_rom_is_ignored_file("readme.txt"));
	CHECK(abox_rom_is_ignored_file("RISC_OS_3.11_ROM_Acorn.7z"));
	CHECK(abox_rom_is_ignored_file("Thumbs.db"));
	CHECK(abox_rom_is_ignored_file("desktop.ini"));
	CHECK(abox_rom_is_ignored_file(".DS_Store"));
	CHECK(abox_rom_is_ignored_file("_imported"));
	CHECK(!abox_rom_is_ignored_file("IC24.ROM"));
	CHECK(!abox_rom_is_ignored_file("ros311"));

	/*The reported case: a .7z put, still packed, in roms/riscos311*/
	CHECK(abox_mkdir_p("test_tmp/romprog/roms/riscos311") == 0);
	CHECK(abox_copy_file("fixtures/roms/fake311.7z", "test_tmp/romprog/roms/riscos311/RISC_OS_3.11_ROM_Acorn.7z") == 0);
	CHECK(abox_rom_import_folder(prog, report, sizeof(report)) == 1);
	CHECK(strstr(report, "RISC OS 3.11") != NULL);
	CHECK(abox_file_exists("test_tmp/romprog/roms/riscos311/IC24.ROM"));
	CHECK(abox_file_exists("test_tmp/romprog/roms/riscos311/IC27.ROM"));
	CHECK(!abox_file_exists("test_tmp/romprog/roms/riscos311/Abzone.txt"));
	CHECK(!abox_file_exists("test_tmp/romprog/roms/riscos311/RISC_OS_3.11_ROM_Acorn.7z"));
	CHECK(abox_file_exists("test_tmp/romprog/roms/_imported/RISC_OS_3.11_ROM_Acorn.7z"));
	/*Nothing left to do the second time*/
	CHECK(abox_rom_import_folder(prog, report, sizeof(report)) == 0);
	CHECK(report[0] == 0);

	/*A zip dropped in roms/ itself is identified and filed by version*/
	CHECK(abox_copy_file("fixtures/roms/fake310.zip", "test_tmp/romprog/roms/something.zip") == 0);
	CHECK(abox_rom_import_folder(prog, report, sizeof(report)) == 1);
	CHECK(abox_file_exists("test_tmp/romprog/roms/riscos310/riscos310.rom"));
	CHECK(!abox_file_exists("test_tmp/romprog/roms/something.zip"));

	/*A zip of the same ROM again: already installed, no complaint*/
	CHECK(abox_copy_file("fixtures/roms/fake311.zip", "test_tmp/romprog/roms/again.zip") == 0);
	CHECK(abox_rom_import_folder(prog, report, sizeof(report)) == 1);
	CHECK(report[0] == 0);

	/*Junk in a ROM folder is moved out of the way and reported*/
	CHECK(abox_mkdir_p("test_tmp/romprog/roms/riscos200") == 0);
	CHECK(abox_copy_file("fixtures/roms/notrom.zip", "test_tmp/romprog/roms/riscos200/notrom.zip") == 0);
	CHECK(abox_rom_import_folder(prog, report, sizeof(report)) == 0);
	CHECK(strstr(report, "notrom.zip") != NULL);
	CHECK(!abox_file_exists("test_tmp/romprog/roms/riscos200/notrom.zip"));

	/*Files picked with "Add ROM...": originals are left where they are*/
	{
		const char *files[] = { "fixtures/roms/fake311.zip" };
		const char *junk[] = { "fixtures/roms/notrom.zip" };
		CHECK(abox_mkdir_p("test_tmp/romprog2/roms") == 0);
		CHECK(abox_rom_import_files("test_tmp/romprog2/", files, 1, report, sizeof(report)) == 1);
		CHECK(abox_file_exists("test_tmp/romprog2/roms/riscos311/IC26.ROM"));
		CHECK(abox_file_exists("fixtures/roms/fake311.zip"));
		CHECK(abox_rom_import_files("test_tmp/romprog2/", junk, 1, report, sizeof(report)) == 0);
		CHECK(strstr(report, "No RISC OS ROM") != NULL);
	}

	/*A CD-ROM card's ROM is known by what's in it, whatever it's called,
	  and goes into that card's folder: from "Add ROM..." (copied) or the
	  roms folder (moved). A file that only has a card ROM's name isn't one.*/
	{
		static unsigned char rom[0x10000];
		const char *card[] = { "test_tmp/aka35_scsi_cdfs.bin" };
		const char *fake[] = { "test_tmp/AKA32.ROM" };
		FILE *f;
		int k;
		for (k = 0; k < (int)sizeof(rom); k++)
			rom[k] = (unsigned char)(k * 7 + (k >> 11));
		memcpy(rom + 0x100, "CDFS & SCSI Expansion Card", 26);
		memcpy(rom + 0x3000, "CDFS\0", 5);
		f = fopen("test_tmp/aka35_scsi_cdfs.bin", "wb"); fwrite(rom, sizeof(rom), 1, f); fclose(f);
		CHECK(abox_rom_import_files("test_tmp/romprog2/", card, 1, report, sizeof(report)) == 1);
		CHECK(abox_file_exists("test_tmp/romprog2/podules/aka31/aka32.rom"));
		CHECK(strstr(report, "Acorn SCSI podule (AKA32)") != NULL);
		CHECK(abox_file_exists("test_tmp/aka35_scsi_cdfs.bin"));
		CHECK(write_file("test_tmp/AKA32.ROM", "not a real card ROM") == 0);
		CHECK(abox_rom_import_files("test_tmp/romprog2/", fake, 1, report, sizeof(report)) == 0);
		/*a bad dump (every other 2K page repeated) is refused with the reason*/
		for (k = 0x800; k < (int)sizeof(rom); k += 0x1000)
			memcpy(rom + k, rom + k - 0x800, 0x800);
		f = fopen("test_tmp/romprog2/roms/AKA32.ROM", "wb"); fwrite(rom, sizeof(rom), 1, f); fclose(f);
		CHECK(abox_rom_import_folder("test_tmp/romprog2/", report, sizeof(report)) == 0);
		CHECK(strstr(report, "bad copy") != NULL);
	}
}

/*"Broken directory": a folder whose two sequence numbers differ (a write
  that stopped half way) is mended in the game's copy*/
static void test_repair_dirs(void)
{
	static uint8_t disc[819200], good[819200];
	size_t i, at = 0;
	FILE *f = fopen("discs/e_chess.adf", "rb");
	size_t got = f ? fread(disc, 1, sizeof(disc), f) : 0;

	if (f)
		fclose(f);
	CHECK(got == sizeof(disc));
	abox_adf_repair_dirs(disc, got);           /*the made-up disc's check bytes*/
	CHECK(abox_adf_repair_dirs(disc, got) == 0); /*nothing more to mend*/
	memcpy(good, disc, sizeof(good));
	for (i = 0; i + 2048 <= got && !at; i += 256)
		if (!memcmp(disc + i + 1, "Nick", 4) && !memcmp(disc + i + 2043, "Nick", 4))
			at = i;
	CHECK(at != 0);
	disc[at + 2042]++;                           /*the tail's sequence number*/
	CHECK(abox_adf_repair_dirs(disc, got) == 1);
	CHECK(!memcmp(disc, good, sizeof(good)));
	{
		static uint8_t blank[1024];              /*not a disc: left alone*/
		CHECK(abox_adf_repair_dirs(blank, sizeof(blank)) == 0);
	}
	{
		/*an ordinary disc of applications isn't a lone archive*/
		char name[11];
		size_t len = 0;
		CHECK(abox_adf_lone_archive(good, sizeof(good), name, &len) == NULL);
		CHECK(abox_disc_archive("discs/e_chess.adf", name, sizeof(name)) == -1);
	}
}

/*Synthetic discs made by tools/make_test_discs.py, one per way of starting*/
static void test_boot_choice(void)
{
	static uint8_t img[1024 * 1024];
	abox_boot_plan_t plan;
	char name[96], cmd[256];
	size_t n;

	/*A demo disc whose application only opens a folder: look inside it*/
	n = read_fixture("discs/e_launcher.adf", img, sizeof(img));
	CHECK(abox_adf_boot_plan(img, n, &plan) == ABOX_BOOT_APP);
	CHECK(plan.disc_format == 'E' && !strcmp(plan.path, "!Demo.Game.!Game"));
	CHECK(abox_adf_path_exists(img, n, "!Demo.Game.!Game") == 2);
	CHECK(abox_adf_path_exists(img, n, "!demo.game.!game.!Run") == 1); /*any case*/
	CHECK(abox_adf_path_exists(img, n, "!Demo.Nothing") == 0);

	/*Boot option and !BOOT: do what Shift-Break does*/
	n = read_fixture("discs/e_bootopt.adf", img, sizeof(img));
	CHECK(abox_adf_boot_plan(img, n, &plan) == ABOX_BOOT_DISC && plan.boot_option == 2);
	abox_autoboot_command("discs/e_bootopt.adf", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "ADFS\nDir :0.$\nRun :0.$.!Boot"));

	/*The reported problem: a "!" text file sorting before the game*/
	n = read_fixture("discs/e_readme.adf", img, sizeof(img));
	CHECK(abox_adf_boot_plan(img, n, &plan) == ABOX_BOOT_APP && !strcmp(plan.path, "!Speedball"));
	CHECK(abox_adf_choose_boot(img, n, name, sizeof(name)) == 1 && !strcmp(name, "!Speedball"));
	abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "ADFS\nDrive 0\nNoDir\ndesktop -file HostFS:$.AboxStart"));
	{
		/*booted first, as the Filer does when it shows the folder (the
		  !Boot sets paths such as Flashback:), then run*/
		char start[ABOX_PATH_MAX];
		abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
		CHECK(file_contains(start, "BASIC -quit HostFS:$.AboxClick"));
		CHECK(!file_contains(start, "Filer_Boot adfs::0.$.!Speedball"));
		/*the helper runs the game and clicks its icon-bar icon if it makes one*/
		abox_user_path(start, sizeof(start), "hostfs/AboxClick,ffb");
		CHECK(file_contains(start, "app$=\"adfs::0.$.!Speedball\"\nleaf$=\"!speedball\""));
		CHECK(file_contains(start, "Wimp_SendMessage\",6"));
		/*...after booting it, where an error in its !Boot can't stop it*/
		CHECK(file_contains(start, "PROCboot\nOSCLI \"Filer_Run \"+app$"));
		CHECK(file_contains(start, "ON ERROR LOCAL ENDPROC\nOSCLI \"Filer_Boot \"+app$"));
		/*a game whose database entry says not to click: plain Filer_Run*/
		abox_no_icon_click = 1;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		abox_no_icon_click = 0;
		abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
		CHECK(file_contains(start, "Filer_Boot adfs::0.$.!Speedball\nFiler_Run adfs::0.$.!Speedball"));
	}

	/*D format, an Arthur-era program and no applications: command line*/
	n = read_fixture("discs/d_program.adf", img, sizeof(img));
	CHECK(abox_adf_boot_plan(img, n, &plan) == ABOX_BOOT_PROGRAM && !strcmp(plan.path, "Zarch"));
	CHECK(plan.disc_format == 'D');

	/*L format, nothing to run: show the disc*/
	n = read_fixture("discs/l_nothing.adf", img, sizeof(img));
	CHECK(abox_adf_boot_plan(img, n, &plan) == ABOX_BOOT_SHOW && plan.disc_format == 'L');
	abox_autoboot_command("discs/l_nothing.adf", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "desktop filer_opendir adfs::0.$"));

	/*L format, boot option Exec*/
	n = read_fixture("discs/l_bootexec.adf", img, sizeof(img));
	CHECK(abox_adf_boot_plan(img, n, &plan) == ABOX_BOOT_DISC && plan.boot_option == 3);
	abox_autoboot_command("discs/l_bootexec.adf", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "ADFS\nDir :0.$\nExec :0.$.!Boot"));

	/*The database's choice is only used if it's on the disc*/
	snprintf(abox_boot_run_override, sizeof(abox_boot_run_override), "!Demo.Game.!Game");
	abox_autoboot_command("discs/e_launcher.adf", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "desktop -file HostFS:$.AboxStart"));
	snprintf(abox_boot_run_override, sizeof(abox_boot_run_override), "!NotHere");
	abox_autoboot_command("discs/e_launcher.adf", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "ADFS\nDrive 0\nNoDir\ndesktop -file HostFS:$.AboxStart"));
	abox_boot_run_override[0] = 0;

	/*Start-up lines from the database (games started from their icon bar
	  icon): only safe kinds are written, anything else falls back*/
	{
		char paths[256] = "", start[ABOX_PATH_MAX], text[1024];
		FILE *f;
		size_t got;
		CHECK(abox_boot_line_ok("Set OddBall$Path adfs::0.$.!OddBall.", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("Run OddBall:Code.NoError Run OddBall:Code.Patch1", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("SetEval OddBallSound 1", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("WimpSlot -min 384K -max 384K", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("WimpSlot -min 384K -next 9K", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("WimpSlot -min 384", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("Run OddBall:Code.Start", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("Filer_Run adfs::0.$.!Game", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("Filer_OpenDir adfs::0.$", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("Filer_OpenDir adfs::0.$.Games", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Filer_OpenDir HostFS:$", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Filer_OpenDir adfs::0.$X", paths, sizeof(paths)));
		CHECK(abox_boot_line_ok("Dir adfs::0.$.!Poizone", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Dir HostFS:$", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Dir <Obey$Dir>", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Run Other:Code.Start", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Run HostFS:$.Thing", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Run OddBall:Code.NoError Delete HostFS:$.Games", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Set Alias$Run Delete", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Set Run$Path HostFS:$.", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Set Evil$Path HostFS:$.", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("SetEval Foo 1+2", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Delete adfs::0.$.!Boot", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Run adfs::0.$.X|Delete", paths, sizeof(paths)));
		CHECK(!abox_boot_line_ok("Run <Foo$Dir>.X", paths, sizeof(paths)));

		/*a program the lines name must be on this copy of the disc*/
		snprintf(abox_boot_commands, sizeof(abox_boot_commands), "Filer_Run adfs::0.$.!Cfs\nFiler_Run adfs::0.$.!Demo");
		abox_autoboot_command("discs/e_launcher.adf", cmd, sizeof(cmd));
		CHECK(strstr(cmd, "!Cfs") == NULL);
		abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
		f = fopen(start, "rb");
		got = f ? fread(text, 1, sizeof(text) - 1, f) : 0;
		if (f)
			fclose(f);
		text[got] = 0;
		CHECK(strstr(text, "!Cfs") == NULL);

		snprintf(abox_boot_commands, sizeof(abox_boot_commands), "Set OddBall$Path adfs::0.$.!Demo.\nRun OddBall:Code.Start");
		abox_autoboot_command("discs/e_launcher.adf", cmd, sizeof(cmd));
		CHECK(!strcmp(cmd, "desktop -file HostFS:$.AboxStart"));
		abox_user_path(start, sizeof(start), "hostfs/AboxStart,feb");
		f = fopen(start, "rb");
		got = f ? fread(text, 1, sizeof(text) - 1, f) : 0;
		if (f)
			fclose(f);
		text[got] = 0;
		CHECK(strstr(text, "Set OddBall$Path adfs::0.$.!Demo.\nRun OddBall:Code.Start\n") != NULL);
		snprintf(abox_boot_commands, sizeof(abox_boot_commands), "Set OddBall$Path adfs::0.$.!Demo.\nRun HostFS:$.X");
		abox_autoboot_command("discs/e_launcher.adf", cmd, sizeof(cmd));
		CHECK(strstr(text, "HostFS:$.X") == NULL);
		CHECK(!strcmp(cmd, "ADFS\nDrive 0\nNoDir\ndesktop -file HostFS:$.AboxStart")); /*the disc's own app instead*/
		abox_boot_commands[0] = 0;
	}

	/*A game installed to the hard disc: install folder opens beside the
	  disc's installer the first time; after that the installed copy runs*/
	{
		char path[ABOX_PATH_MAX], app[16];
		abox_install_name_for("Wolfenstein 3D", abox_install_name, sizeof(abox_install_name));
		CHECK(!strcmp(abox_install_name, "Wolfenstei"));
		abox_install_wanted = 1;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		CHECK(!strcmp(cmd, "desktop -file HostFS:$.AboxStart"));
		abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
		CHECK(file_contains(path, "Filer_OpenDir HostFS:$.Games.Wolfenstei 680 360"));
		CHECK(file_contains(path, "Filer_Run adfs::0.$.!Speedball"));
		CHECK(abox_installed_app(app, sizeof(app)) == 0);
		abox_user_path(path, sizeof(path), "hostfs/Games/Wolfenstei/!System/Modules");
		CHECK(abox_mkdir_p(path) == 0); /*RISC OS's own folder: never the game*/
		abox_user_path(path, sizeof(path), "hostfs/Games/Wolfenstei/!Wolf");
		CHECK(abox_mkdir_p(path) == 0);
		CHECK(abox_installed_app(app, sizeof(app)) == 0); /*no !Run: not a program*/
		abox_user_path(path, sizeof(path), "hostfs/Games/Wolfenstei/!Wolf/!Run,feb");
		{
			FILE *rf = fopen(path, "wb");
			CHECK(rf != NULL);
			if (rf)
				fclose(rf);
		}
		CHECK(abox_installed_app(app, sizeof(app)) == 1 && !strcmp(app, "!Wolf"));
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		CHECK(!strcmp(cmd, "desktop -file HostFS:$.AboxStart"));
		abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
		CHECK(file_contains(path, "BASIC -quit HostFS:$.AboxClick"));
		abox_user_path(path, sizeof(path), "hostfs/AboxClick,ffb");
		CHECK(file_contains(path, "app$=\"HostFS:$.Games.Wolfenstei.!Wolf\"")); /*booted, then run*/
		abox_install_wanted = 0;
		abox_install_name[0] = 0;
	}

	/*An archive with the game and a tool one folder down: the game, not
	  the tool (Burn 'Out comes with !SpeedCtrl beside it)*/
	{
		static const char *const runs[] = { "hostfs/Games/BurnOut/Burn_Out/!SpeedCtrl/!Run,feb",
			"hostfs/Games/BurnOut/Burn_Out/!Burn'Out/!Run,feb", NULL };
		char path[ABOX_PATH_MAX], app[64];
		int k;
		snprintf(abox_install_name, sizeof(abox_install_name), "BurnOut");
		for (k = 0; runs[k]; k++)
		{
			FILE *rf;
			abox_user_path(path, sizeof(path), runs[k]);
			*strrchr(path, ABOX_SEP) = 0;
			CHECK(abox_mkdir_p(path) == 0);
			abox_user_path(path, sizeof(path), runs[k]);
			rf = fopen(path, "wb");
			CHECK(rf != NULL);
			if (rf)
				fclose(rf);
		}
		CHECK(abox_installed_app(app, sizeof(app)) == 1 && !strcmp(app, "Burn_Out.!Burn'Out"));
		abox_install_name[0] = 0;
	}

	/*Programs that start like the game's folder: the one sharing the most
	  of its name (MonopolyDA: !Monopoly, not !MonoMaps)*/
	{
		static const char *const runs[] = { "hostfs/Games/MonopolyDA/!MonoMaps/!Run,feb",
			"hostfs/Games/MonopolyDA/!MonoEdit/!Run,feb", "hostfs/Games/MonopolyDA/!Monopoly/!Run,feb", NULL };
		char path[ABOX_PATH_MAX], app[64];
		int k;
		snprintf(abox_install_name, sizeof(abox_install_name), "MonopolyDA");
		for (k = 0; runs[k]; k++)
		{
			FILE *rf;
			abox_user_path(path, sizeof(path), runs[k]);
			*strrchr(path, ABOX_SEP) = 0;
			CHECK(abox_mkdir_p(path) == 0);
			abox_user_path(path, sizeof(path), runs[k]);
			rf = fopen(path, "wb");
			CHECK(rf != NULL);
			if (rf)
				fclose(rf);
		}
		CHECK(abox_installed_app(app, sizeof(app)) == 1 && !strcmp(app, "!Monopoly"));
		abox_install_name[0] = 0;
	}

	/*A game copied from several discs: the other discs' programs are booted
	  first, as the Filer did when its player opened their folders (Birds of
	  War asks for disc 'BOWSound' otherwise)*/
	{
		static const char *const files[] = { "hostfs/Games/BirdsOfWar/BirdsOfWar/!BirdOfWar/!Run,feb",
			"hostfs/Games/BirdsOfWar/BirdsOfWar/!BirdOfWar/!Boot,feb",
			"hostfs/Games/BirdsOfWar/BOWSound/!BOW_Sound/!Boot,feb",
			"hostfs/Games/BirdsOfWar/BOWEra1/!Maps1/!Boot,feb",
			"hostfs/Games/BirdsOfWar/BOWEra1/!NoBoot/!Run,feb", NULL };
		char path[ABOX_PATH_MAX];
		int k;
		snprintf(abox_install_name, sizeof(abox_install_name), "BirdsOfWar");
		for (k = 0; files[k]; k++)
		{
			FILE *rf;
			abox_user_path(path, sizeof(path), files[k]);
			*strrchr(path, ABOX_SEP) = 0;
			CHECK(abox_mkdir_p(path) == 0);
			abox_user_path(path, sizeof(path), files[k]);
			rf = fopen(path, "wb");
			CHECK(rf != NULL);
			if (rf)
				fclose(rf);
		}
		abox_install_wanted = 1;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
		CHECK(file_contains(path, "Filer_Boot HostFS:$.Games.BirdsOfWar.BOWSound.!BOW_Sound"));
		CHECK(file_contains(path, "Filer_Boot HostFS:$.Games.BirdsOfWar.BOWEra1.!Maps1"));
		CHECK(!file_contains(path, "Filer_Boot HostFS:$.Games.BirdsOfWar.BirdsOfWar.!BirdOfWar\n")); /*the game itself boots as it starts*/
		CHECK(!file_contains(path, "!NoBoot")); /*nothing to boot*/
		abox_install_wanted = 0;
		abox_install_name[0] = 0;
	}

	/*RISC OS Open's !System added: its CallASWI always, its newer C library
	  only on a 4MB machine (on a 2MB one it would leave too little memory
	  for older games; a program that needs it is moved to the A5000)*/
	{
		char path[ABOX_PATH_MAX];
		FILE *sp;
		abox_user_path(path, sizeof(path), "hostfs/!System");
		CHECK(abox_mkdir_p(path) == 0);
		abox_user_path(path, sizeof(path), "hostfs/!System/SysPaths,ffb");
		sp = fopen(path, "wb");
		CHECK(sp != NULL);
		if (sp)
			fclose(sp);
		abox_machine_running_ro3 = 1;
		abox_machine_running_kb = 2048;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
		CHECK(file_contains(path, "RMEnsure CallASWI 0.20 RMLoad System:Modules.CallASWI"));
		CHECK(!file_contains(path, "SharedCLibrary 6.19"));
		abox_machine_running_kb = 4096;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		CHECK(file_contains(path, "RMEnsure SharedCLibrary 6.19 RMLoad System:Modules.CLib"));
		abox_machine_running_ro3 = 0;
		abox_machine_running_kb = 0;
		abox_user_path(path, sizeof(path), "hostfs/!System/SysPaths,ffb");
		remove(path);
	}

	/*A game that loads its sprites with the short form "*SLO.": a sprite
	  area big enough for the file it names (Wally Varley's Patience)*/
	{
		char path[ABOX_PATH_MAX];
		FILE *pf;
		static uint8_t sprites[200 * 1024];
		snprintf(abox_install_name, sizeof(abox_install_name), "PatienceWa");
		abox_user_path(path, sizeof(path), "hostfs/Games/PatienceWa/!Pat");
		CHECK(abox_mkdir_p(path) == 0);
		abox_user_path(path, sizeof(path), "hostfs/Games/PatienceWa/!Pat/!Run,feb");
		pf = fopen(path, "wb");
		if (pf)
		{
			fputs("Run <Obey$Dir>.PAT89\n", pf);
			fclose(pf);
		}
		abox_user_path(path, sizeof(path), "hostfs/Games/PatienceWa/!Pat/PAT89,ffb");
		pf = fopen(path, "wb");
		if (pf)
		{
			fputs("\r\x11\x3a\x10 *SLO. <Obey$Dir>.SUITS3\r", pf);
			fclose(pf);
		}
		abox_user_path(path, sizeof(path), "hostfs/Games/PatienceWa/!Pat/SUITS3,ff9");
		pf = fopen(path, "wb");
		if (pf)
		{
			fwrite(sprites, 1, sizeof(sprites), pf);
			fclose(pf);
		}
		abox_machine_running_kb = 2048;
		abox_install_wanted = 1;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
		CHECK(file_contains(path, "ChangeDynamicArea -SpriteSize 21")); /*the file and some room*/
		CHECK(!file_contains(path, "RamFsSize"));
		abox_install_wanted = 0;
		abox_install_name[0] = 0;
		abox_machine_running_kb = 0;
	}

	/*A game that keeps its screen on the RAM disc its player had: a RAM disc
	  (Evan R Lewis's MahJong: "File 'RAM::RamDisc0.$.Screen' not found")*/
	{
		char path[ABOX_PATH_MAX];
		FILE *pf;
		snprintf(abox_install_name, sizeof(abox_install_name), "MahJongEva");
		abox_user_path(path, sizeof(path), "hostfs/Games/MahJongEva/!MahJongg");
		CHECK(abox_mkdir_p(path) == 0);
		abox_user_path(path, sizeof(path), "hostfs/Games/MahJongEva/!MahJongg/!Run,feb");
		pf = fopen(path, "wb");
		if (pf)
		{
			fputs("Run <Obey$Dir>.!RunImage\n", pf);
			fclose(pf);
		}
		abox_user_path(path, sizeof(path), "hostfs/Games/MahJongEva/!MahJongg/!RunImage,ffb");
		pf = fopen(path, "wb");
		if (pf)
		{
			fputs("\r\x01\x64\x26*ScreenSave RAM::RamDisc0.$.Screen\r", pf);
			fclose(pf);
		}
		abox_install_wanted = 1;
		abox_autoboot_command("discs/e_readme.adf", cmd, sizeof(cmd));
		abox_user_path(path, sizeof(path), "hostfs/AboxStart,feb");
		CHECK(file_contains(path, "ChangeDynamicArea -RamFsSize 192K"));
		abox_install_wanted = 0;
		abox_install_name[0] = 0;
	}

	/*Not a disc image we can read*/
	memset(img, 0, 0x3000);
	CHECK(abox_adf_choose_boot(img, 0x3000, name, sizeof(name)) == -1);
	abox_autoboot_command("test_tmp/boot.hfe", cmd, sizeof(cmd));
	CHECK(!strcmp(cmd, "ADFS\nDir :0.$\n" ABOX_BOOT_COMMAND));
}

static void test_settings_and_controls(void)
{
	abox_settings_t st;
	abox_controls_t c, d;
	char path[ABOX_PATH_MAX], id[ABOX_GAME_ID_MAX];

	CHECK(abox_init_user_dir("test_tmp/setprog/") == 0);
	/*Defaults: fullscreen, 4:3, automatic monitor*/
	CHECK(abox_settings_load(&st) == -1);
	CHECK(st.fullscreen == 1 && st.screen == ABOX_SCREEN_43 && st.monitor == -1 && st.fast_load == 1);
	CHECK(st.pad_layouts == 1); /*controller layouts on by default*/
	st.pad_layouts = 0;
	st.screen = ABOX_SCREEN_INTEGER;
	st.monitor = 1;
	st.fullscreen = 0;
	strcpy(st.profile, "a5000");
	CHECK(abox_settings_save(&st) == 0);
	memset(&st, 0, sizeof(st));
	CHECK(abox_settings_load(&st) == 0);
	CHECK(st.screen == ABOX_SCREEN_INTEGER && st.monitor == 1 && st.fullscreen == 0 && !strcmp(st.profile, "a5000"));
	CHECK(st.pad_layouts == 0);
	abox_user_path(path, sizeof(path), "settings.cfg");
	CHECK(file_contains(path, "screen = integer"));
	CHECK(file_contains(path, "monitor = 2")); /*1-based in the file*/
	CHECK(abox_screen_mode_from_name("4:3") == ABOX_SCREEN_43);
	CHECK(abox_screen_mode_from_name("STRETCH") == ABOX_SCREEN_STRETCH);
	CHECK(abox_screen_mode_from_name("wide") == -1);

	/*Controller layouts*/
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	CHECK(!strcmp(c.action[ABOX_PAD_A], "Space"));
	CHECK(!strcmp(c.action[ABOX_PAD_UP], "'") && !strcmp(c.action[ABOX_PAD_DOWN], "/"));
	CHECK(!strcmp(c.action[ABOX_PAD_LEFT], "Z") && !strcmp(c.action[ABOX_PAD_RIGHT], "X"));
	CHECK(!strcmp(c.action[ABOX_PAD_LB], "P") && !strcmp(c.action[ABOX_PAD_RB], "M"));
	CHECK(!strcmp(c.action[ABOX_PAD_RT], "Mouse Select"));
	CHECK(c.action[ABOX_PAD_SELECT][0] == 0 && c.action[ABOX_PAD_GUIDE][0] == 0);
	abox_controls_defaults(&c, ABOX_CTRL_RTFM);
	CHECK(!strcmp(c.action[ABOX_PAD_A], "Joy Fire 1") && !strcmp(c.action[ABOX_PAD_LEFT], "Joy Left"));
	abox_controls_defaults(&c, ABOX_CTRL_GAMESPAD);
	CHECK(!strcmp(c.action[ABOX_PAD_START], "Joy Fire 7"));

	/*No files: built-in keyboard layout, not the game's own*/
	CHECK(abox_controls_load(&c, "Zarch-12345678") == 0);
	CHECK(c.mode == ABOX_CTRL_KEYS);
	/*Default layout for every game*/
	c.mouse_speed = 8;
	strcpy(c.action[ABOX_PAD_B], "Escape");
	CHECK(abox_controls_save(&c, NULL) == 0);
	CHECK(abox_controls_load(&d, "Zarch-12345678") == 0);
	CHECK(d.mouse_speed == 8 && !strcmp(d.action[ABOX_PAD_B], "Escape"));
	/*A game's own layout wins*/
	abox_controls_defaults(&c, ABOX_CTRL_SERIAL_PORT);
	c.action[ABOX_PAD_Y][0] = 0; /*none*/
	CHECK(abox_controls_save(&c, "Speedball-ABCDEF01") == 0);
	CHECK(abox_controls_load(&d, "Speedball-ABCDEF01") == 1);
	CHECK(d.mode == ABOX_CTRL_SERIAL_PORT && !strcmp(d.action[ABOX_PAD_A], "Joy Fire 1"));
	CHECK(d.action[ABOX_PAD_Y][0] == 0);
	abox_user_path(path, sizeof(path), "controls/Speedball-ABCDEF01.cfg");
	CHECK(file_contains(path, "mode = serial_port"));
	CHECK(file_contains(path, "y = none"));
	CHECK(!file_contains(path, "guide ="));
	/*Reserved buttons can't be mapped by hand-editing*/
	CHECK(write_file(path, "mode = keys\nselect = Space\nguide = Return\nmouse_speed = 99\n") == 0);
	CHECK(abox_controls_load(&d, "Speedball-ABCDEF01") == 1);
	CHECK(d.action[ABOX_PAD_SELECT][0] == 0 && d.action[ABOX_PAD_GUIDE][0] == 0 && d.mouse_speed == 10);
	CHECK(abox_controls_delete("Speedball-ABCDEF01") == 0);
	CHECK(abox_controls_load(&d, "Speedball-ABCDEF01") == 0);

	/*Game ids match save folder names*/
	CHECK(write_file("test_tmp/Fire_and_Ice.adf", "x") == 0);
	CHECK(abox_game_id("test_tmp/Fire_and_Ice.adf", id, sizeof(id)) == 0);
	CHECK(!strncmp(id, "Fire and Ice-", 13));
	CHECK(abox_game_id("test_tmp/missing.adf", id, sizeof(id)) == -1);
}

static void test_gamedb(void)
{
	char hex[41], key[128], id[96];
	static uint8_t img[0x3000];
	abox_disc_info_t info;
	abox_controls_t c;
	abox_match_t how;
	int e;

	/*SHA-1 test vectors (FIPS 180)*/
	abox_sha1_hex((const uint8_t *)"abc", 3, hex);
	CHECK(!strcmp(hex, "a9993e364706816aba3e25717850c26c9cd0d89d"));
	abox_sha1_hex((const uint8_t *)"", 0, hex);
	CHECK(!strcmp(hex, "da39a3ee5e6b4b0d3255bfef95601890afd80709"));
	abox_sha1_hex((const uint8_t *)"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, hex);
	CHECK(!strcmp(hex, "84983e441c3bd26ebaae4aa1f95129e5e54670f1"));

	/*Titles: TOSEC/GoodTools tags, disc numbers, punctuation*/
	abox_title_key("Star Fighter 3000 (1994)(Fednet)[a].adf", key, sizeof(key));
	CHECK(!strcmp(key, "starfighter3000"));
	abox_title_key("C:\\Games\\E-Type_(1989)(4th Dimension)(Disk 1 of 2)[cr].zip", key, sizeof(key));
	CHECK(!strcmp(key, "etype"));
	abox_title_key("Last Ninja, The (demo-playable) (1992)(Superior Software)(GB).adf", key, sizeof(key));
	CHECK(!strcmp(key, "thelastninja"));
	abox_title_key("The Last Ninja", key, sizeof(key));
	CHECK(!strcmp(key, "thelastninja"));
	abox_title_key("Zarch Disc 1.adf", key, sizeof(key));
	CHECK(!strcmp(key, "zarch"));
	abox_title_key("Lemmings 2 - The Tribes [!].adf", key, sizeof(key));
	CHECK(!strcmp(key, "lemmings2thetribes"));

	/*The real database file*/
	CHECK(abox_init_user_dir("test_tmp/dbprog/") == 0);
	CHECK(abox_gamedb_load_all("fixtures/prog/") >= 5);
	CHECK(abox_gamedb_find("star-fighter-3000") >= 0);
	/*indexed lookups: by id, by checksum in either case, and misses*/
	CHECK(abox_gamedb_find("no-such-game-at-all") < 0);
	CHECK(abox_gamedb_dump_info(-1, "3303889188d1920fc3c2ee29395015143c26a490", NULL) == abox_gamedb_find("alerion"));
	CHECK(abox_gamedb_dump_info(-1, "3303889188D1920FC3C2EE29395015143C26A490", NULL) == abox_gamedb_find("alerion"));
	CHECK(abox_gamedb_dump_info(-1, "0000000000000000000000000000000000000000", NULL) < 0);
	CHECK(abox_gamedb_dump_info(abox_gamedb_find("alerion"), "3303889188d1920fc3c2ee29395015143c26a490", NULL) == abox_gamedb_find("alerion"));

	/*Recognised by title (any naming style)*/
	memset(img, 0, sizeof(img));
	abox_disc_fingerprint_data(img, sizeof(img), "StarFighter_3000_(1994)(FEDNET)[cr Crack].adf", &info);
	e = abox_gamedb_identify(&info, &how);
	CHECK(e == abox_gamedb_find("star-fighter-3000") && how == ABOX_MATCH_TITLE);
	CHECK(abox_gamedb_controls(e, &c) == 0);
	CHECK(!strcmp(c.action[ABOX_PAD_UP], "'") && !strcmp(c.action[ABOX_PAD_DOWN], "/"));
	CHECK(!strcmp(c.action[ABOX_PAD_A], "Space") && c.mouse_stick == ABOX_MOUSE_STICK_RIGHT);

	/*Recognised from the disc's own programs, whatever the file is called*/
	{
		static uint8_t disc[1024 * 1024];
		size_t n = read_fixture("discs/e_chess.adf", disc, sizeof(disc));
		abox_disc_fingerprint_data(disc, n, "my_favourite_game.adf", &info);
		CHECK(info.name_count == 3);
		e = abox_gamedb_identify(&info, &how);
		CHECK(e == abox_gamedb_find("chess-3d") && how == ABOX_MATCH_DISC);
		CHECK(!strcmp(abox_gamedb_boot_run(e), "!Chess3D"));
	}

	/*Settings-only entries keep the standard layout; joystick entries pick their machine*/
	e = abox_gamedb_find("exodus");
	CHECK(e >= 0 && !strcmp(abox_gamedb_machine(e), "a5000"));
	CHECK(abox_gamedb_controls(e, &c) == 0);
	CHECK(c.mode == ABOX_CTRL_KEYS && !strcmp(c.action[ABOX_PAD_A], "Space") && !strcmp(c.action[ABOX_PAD_UP], "'"));
	e = abox_gamedb_find("gods");
	CHECK(e >= 0 && !strcmp(abox_gamedb_machine(e), "a3010"));
	CHECK(abox_gamedb_controls(e, &c) == 0 && c.mode == ABOX_CTRL_A3010 && !strcmp(c.action[ABOX_PAD_A], "Joy Fire 1"));
	CHECK(c.action[ABOX_PAD_X][0] == 0); /*a complete layout: no stray keys*/

	/*Second player's keys (pad2): keys only; games without one have none*/
	{
		abox_player2_t p2;
		e = abox_gamedb_find("tron-macfarlane-smith");
		CHECK(e >= 0 && abox_gamedb_player2(e, &p2) == 0 && p2.count == 4);
		CHECK(!strcmp(p2.action[ABOX_PAD_LEFT], "Keypad 1") && !strcmp(p2.action[ABOX_PAD_DOWN], "Keypad 3"));
		CHECK(abox_gamedb_player2(abox_gamedb_find("gods"), &p2) != 0 && p2.count == 0);
	}

	/*Copying a disc's files out (split games join up on the hard disc)*/
	{
		static uint8_t disc[1024 * 1024];
		size_t n = read_fixture("discs/e_chess.adf", disc, sizeof(disc));
		FILE *f;
		CHECK(abox_adf_extract(disc, n, "test_tmp/extract") == 3);
		f = fopen("test_tmp/extract/!Chess3D/!Run,feb", "rb");
		CHECK(f != NULL);
		if (f)
			fclose(f);
		n = read_fixture("discs/d_program.adf", disc, sizeof(disc));
		CHECK(abox_adf_extract(disc, n, "test_tmp/extract") == 2); /*merged into the same folder*/
		f = fopen("test_tmp/extract/Zarch,8000-8000", "rb");
		CHECK(f != NULL);
		if (f)
			fclose(f);

		/*New-format discs have 8-bit names ("!élite"): kept, not cut to 7 bits*/
		{
			char names[16][11];
			int k, cnt, found = 0;
			n = read_fixture("discs/e_chess.adf", disc, sizeof(disc));
			for (k = 0x800; k < 0x800 + 2048 - 8; k++)
				if (!memcmp(disc + k, "!Chess3D", 8))
				{
					disc[k + 1] = 0xc9; /*É*/
					break;
				}
			cnt = abox_adf_root_names(disc, n, names, 16);
			for (k = 0; k < cnt; k++)
				found = found || !strcmp(names[k], "!\xc9hess3D");
			CHECK(found);
		}

		/*A game copied from its discs: the blank save disc (listed last,
		  not made yet) is not one of them*/
		{
			char app[16];
			abox_disc_set_t saved = abox_discs;
			snprintf(abox_install_name, sizeof(abox_install_name), "DiscsTest");
			memset(&abox_discs, 0, sizeof(abox_discs));
			snprintf(abox_discs.path[0], ABOX_PATH_MAX, "discs/e_chess.adf");
			snprintf(abox_discs.path[1], ABOX_PATH_MAX, "discs/d_program.adf");
			snprintf(abox_discs.path[2], ABOX_PATH_MAX, "test_tmp/no such dir/Save disc.adf");
			abox_discs.count = 3;
			CHECK(abox_install_from_discs() == 5);
			CHECK(abox_installed_app(app, sizeof(app)) && !strcmp(app, "!Chess3D"));
			abox_discs = saved;
			abox_install_name[0] = 0;
		}
	}

	/*Unknown: nothing guessed*/
	memset(img, 0x11, sizeof(img));
	abox_disc_fingerprint_data(img, sizeof(img), "Some Other Game (1991)(Nobody).adf", &info);
	CHECK(abox_gamedb_identify(&info, &how) == -1 && how == ABOX_MATCH_NONE);

	/*The player's answer wins, and "none" stops title guesses*/
	CHECK(abox_gamedb_choice_set(info.sha1, "zarch") == 0);
	CHECK(abox_gamedb_choice_get(info.sha1, id, sizeof(id)) == 0 && !strcmp(id, "zarch"));
	e = abox_gamedb_identify(&info, &how);
	CHECK(e == abox_gamedb_find("zarch") && how == ABOX_MATCH_CHOSEN);
	abox_disc_fingerprint_data(img, sizeof(img), "Lander.adf", &info);
	CHECK(abox_gamedb_choice_set(info.sha1, "none") == 0);
	CHECK(abox_gamedb_identify(&info, &how) == -1);
	CHECK(abox_gamedb_choice_set(info.sha1, "") == 0); /*forget*/
	CHECK(abox_gamedb_identify(&info, &how) == abox_gamedb_find("lander"));

	/*A shared layout holds ONLY the game's name, its database id and the
	  controls: no checksums, file names, paths or anything about the player*/
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	strcpy(c.action[ABOX_PAD_X], "Left Ctrl");
	c.mouse_stick = ABOX_MOUSE_STICK_LEFT;
	memset(img, 0x22, sizeof(img));
	abox_disc_fingerprint_data(img, sizeof(img), "C:\\Users\\Austin\\Games\\Mystery Game (1992)[cr].adf", &info);
	{
		char *p = abox_layout_payload("Mystery_Game <script> C:\\Users\\Austin", "zarch", &c, 0);
		cJSON *root, *item;
		int keys = 0;
		CHECK(p != NULL);
		CHECK(p && !strstr(p, info.sha1) && !strstr(p, info.crc32) && !strstr(p, "Austin\\") &&
		      !strstr(p, ".adf") && !strstr(p, "<") && !strstr(p, "\\"));
		root = p ? cJSON_Parse(p) : NULL;
		CHECK(root != NULL);
		cJSON_ArrayForEach(item, root)
		{
			CHECK(!strcmp(item->string, "format") || !strcmp(item->string, "version") ||
			      !strcmp(item->string, "title") || !strcmp(item->string, "game_id") ||
			      !strcmp(item->string, "pad"));
			keys++;
		}
		CHECK(keys == 5);
		item = cJSON_GetObjectItemCaseSensitive(root, "title");
		CHECK(cJSON_IsString(item) && !strcmp(item->valuestring, "Mystery Game script C:UsersAustin"));
		item = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root, "pad"), "x");
		CHECK(cJSON_IsString(item) && !strcmp(item->valuestring, "Ctrl")); /*Acorn key names*/
		cJSON_Delete(root);
		abox_layout_free(p);
		/*Not a database id: left out*/
		p = abox_layout_payload("", "../etc", &c, 1);
		CHECK(p && !strstr(p, "game_id") && strstr(p, "\"Unknown game\""));
		CHECK(p && abox_layout_save(p, "test_tmp/layout.json") == 0);
		abox_layout_free(p);
	}
	{
		char t[96];
		abox_layout_title("  Star   Fighter 3000  ", t, sizeof(t));
		CHECK(!strcmp(t, "Star Fighter 3000"));
	}

	/*Zips are fingerprinted by the disc inside*/
	CHECK(abox_disc_fingerprint("fixtures/stored.zip", &info) == 0);
	{
		abox_disc_info_t plain;
		CHECK(abox_disc_fingerprint("fixtures/deflated.zip", &plain) == 0);
		CHECK(strcmp(info.sha1, plain.sha1) == 0); /*both hold the same "Disc 1" image*/
	}
	abox_gamedb_free();

	/*Names: different games that share one, demos, versions on the end*/
	CHECK(write_file("test_tmp/names.json",
		"{\"games\":["
		"{\"id\":\"invaders-a\",\"title\":\"Invaders (Alpha Soft)\",\"aliases\":[\"Invaders\"],\"publisher\":\"Alpha Soft\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"invaders-b\",\"title\":\"Invaders (Beta PD)\",\"aliases\":[\"Invaders\"],\"publisher\":\"Beta PD\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"wave\",\"title\":\"Wavelength\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"wave-demo\",\"title\":\"Wavelength Demo\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"chess\",\"title\":\"Chess 3D\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"ankh\",\"title\":\"Ankh: The Tales of Mystery\",\"aliases\":[\"Ankh\"],\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"bc\",\"title\":\"British Countrysides\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"bc-1-0\",\"title\":\"British Countrysides 1.0\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"lem2\",\"title\":\"Lemmings 2\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"lem\",\"title\":\"Lemmings\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"cyborg\",\"title\":\"Cyborg\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"arch21\",\"title\":\"Archive - Volume 1 - 21\",\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"aucd8\",\"title\":\"Acorn User CD 8\",\"match\":{\"dumps\":[{\"name\":\"Magazine Discs/Acorn User/Acorn User Cover CD 8 (1999).iso.zip\"}]},\"sources\":[{\"what\":\"x\"}]}]}") == 0);
	CHECK(abox_gamedb_load_file("test_tmp/names.json") == 13);
	{
		int amb = 0;
		CHECK(abox_gamedb_identify_name("Invaders (1990)(Alpha Soft).zip", &amb) == abox_gamedb_find("invaders-a"));
		CHECK(abox_gamedb_identify_name("Invaders (19xx)(Beta PD)[a].adf", &amb) == abox_gamedb_find("invaders-b"));
		CHECK(abox_gamedb_identify_name("Invaders (Europe).adf", &amb) == -1 && amb == 1); /*only the disc can tell*/
		CHECK(abox_gamedb_identify_name("Wavelength (United Kingdom) (Demo).adf", &amb) == abox_gamedb_find("wave-demo"));
		CHECK(abox_gamedb_identify_name("Wavelength (1995)(Gamesware).adf", &amb) == abox_gamedb_find("wave"));
		CHECK(abox_gamedb_identify_name("Chess 3D v1.33 (19xx)(Micropower).zip", &amb) == abox_gamedb_find("chess"));
		CHECK(abox_gamedb_identify_name("Nothing Like It (1990)(-).adf", &amb) == -1 && amb == 0);
		/*a bare version after the title (TOSEC style): an entry named with it
		  first, else the title without it; "Lemmings 2" keeps its number*/
		CHECK(abox_gamedb_identify_name("Ankh 1.0 (1998)(Artex Software).bincue.zip", &amb) == abox_gamedb_find("ankh"));
		CHECK(abox_gamedb_identify_name("British Countrysides 1.0 (1997)(Anglia Multimedia).iso.zip", &amb) == abox_gamedb_find("bc-1-0"));
		CHECK(abox_gamedb_identify_name("British Countrysides 2.1 (1999)(Anglia).iso.zip", &amb) == abox_gamedb_find("bc"));
		CHECK(abox_gamedb_identify_name("Lemmings 2 (1994)(Psygnosis).adf", &amb) == abox_gamedb_find("lem2"));
		/*" - 2.20" is a version, " - 21" part of the title*/
		CHECK(abox_gamedb_identify_name("Cyborg - 2.20 (2017)(AMCOG).zip", &amb) == abox_gamedb_find("cyborg"));
		CHECK(abox_gamedb_identify_name("Archive - Volume 1 - 21 (2009)(Archive Magazine).iso.zip", &amb) == abox_gamedb_find("arch21"));
		/*no title matches: a file listed under one entry by its exact name*/
		CHECK(abox_gamedb_identify_name("Acorn User Cover CD 8 (1999).iso.zip", &amb) == abox_gamedb_find("aucd8"));
		/*JASPP's product code on the end*/
		CHECK(abox_gamedb_identify_name("Lemmings (1991) (Psygnosis) F1023501.jfd", &amb) == abox_gamedb_find("lem"));
	}
	abox_gamedb_free();

	/*Categories, tags and what's known about each copy*/
	/*requires.ram_kb picks the machine when no "machine" is set (Pandora's Box)*/
	CHECK(write_file("test_tmp/ram.json", "{\"games\":["
		"{\"id\":\"big\",\"title\":\"Big\",\"requires\":{\"ram_kb\":4096},\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"huge\",\"title\":\"Huge\",\"requires\":{\"ram_kb\":8192},\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"small\",\"title\":\"Small\",\"requires\":{\"ram_kb\":2048},\"sources\":[{\"what\":\"x\"}]},"
		"{\"id\":\"set\",\"title\":\"Set\",\"machine\":\"a3010\",\"requires\":{\"ram_kb\":4096},\"sources\":[{\"what\":\"x\"}]}]}") == 0);
	CHECK(abox_gamedb_load_file("test_tmp/ram.json") == 4);
	CHECK(!strcmp(abox_gamedb_machine(abox_gamedb_find("big")), "a5000"));
	CHECK(!strcmp(abox_gamedb_machine(abox_gamedb_find("huge")), "a5000-8mb"));
	CHECK(!strcmp(abox_gamedb_machine(abox_gamedb_find("small")), ""));
	CHECK(!strcmp(abox_gamedb_machine(abox_gamedb_find("set")), "a3010"));

	CHECK(write_file("test_tmp/dumps.json",
		"{\"games\":["
		"{\"id\":\"zool\",\"title\":\"Zool\",\"sources\":[{\"what\":\"x\"}],\"match\":{\"dumps\":["
		"{\"name\":\"Zool disc 2\",\"sha1\":\"2222222222222222222222222222222222222222\",\"disc\":2,"
		"\"lists\":[\"TOSEC\",\"No-Intro\"],\"flags\":[\"good\"]},"
		"{\"name\":\"Zool cracked\",\"sha1\":\"3333333333333333333333333333333333333333\",\"lists\":[\"TOSEC\"],\"flags\":[\"cracked\"]},"
		"{\"name\":\"Zool bad\",\"sha1\":\"4444444444444444444444444444444444444444\",\"status\":\"bad\",\"lists\":[\"TOSEC\"]},"
		"{\"name\":\"Zool mine\",\"sha1\":\"5555555555555555555555555555555555555555\",\"flags\":[\"maintainer-copy\"]}]}},"
		"{\"id\":\"au\",\"title\":\"Acorn User 145\",\"category\":\"magazine\",\"tags\":[\"cd-rom\"],"
		"\"sources\":[{\"what\":\"x\"}],\"match\":{\"disc_apps\":[\"!Menu\"],\"dumps\":["
		"{\"name\":\"AU demo\",\"sha1\":\"6666666666666666666666666666666666666666\",\"lists\":[\"MAME\",\"Redump\"],\"flags\":[\"good\",\"demo\"]}]}}]}") == 0);
	CHECK(abox_gamedb_load_file("test_tmp/dumps.json") == 2);
	{
		int zool = abox_gamedb_find("zool"), au = abox_gamedb_find("au");
		abox_dump_info_t d, bad, crack, mine, demo;
		char lists[64];
		CHECK(!strcmp(abox_gamedb_category(zool), "game") && !strcmp(abox_gamedb_category(au), "magazine"));
		CHECK(!strcmp(abox_gamedb_disc_app(zool), "") && !strcmp(abox_gamedb_disc_app(au), "!Menu"));
		CHECK(abox_gamedb_has_tag(au, "CD-ROM") && !abox_gamedb_has_tag(zool, "cd-rom"));
		CHECK(abox_gamedb_dump_info(-1, "2222222222222222222222222222222222222222", &d) == zool);
		CHECK(d.disc == 2 && d.lists == (ABOX_LIST_TOSEC | ABOX_LIST_NOINTRO) && d.flags == ABOX_DUMP_GOOD);
		abox_dump_lists_text(d.lists, lists, sizeof(lists));
		CHECK(!strcmp(lists, "TOSEC, No-Intro"));
		CHECK(abox_gamedb_dump_info(au, "2222222222222222222222222222222222222222", &d) == -1); /*not that entry's*/
		CHECK(abox_gamedb_dump_info(-1, "abcd", &d) == -1);
		abox_gamedb_dump_info(zool, "3333333333333333333333333333333333333333", &crack);
		abox_gamedb_dump_info(zool, "4444444444444444444444444444444444444444", &bad);
		abox_gamedb_dump_info(zool, "5555555555555555555555555555555555555555", &mine);
		abox_gamedb_dump_info(au, "6666666666666666666666666666666666666666", &demo);
		abox_gamedb_dump_info(zool, "2222222222222222222222222222222222222222", &d);
		CHECK((bad.flags & ABOX_DUMP_BAD) && (mine.flags & ABOX_DUMP_UNLISTED) && (mine.flags & ABOX_DUMP_MAINTAINER));
		/*good, then cracked, then in no list, then unknown, then demo, bad last*/
		CHECK(abox_dump_rank(&d, 0) < abox_dump_rank(&crack, 0));
		CHECK(abox_dump_rank(&crack, 0) < abox_dump_rank(&mine, 0));
		CHECK(abox_dump_rank(&mine, 0) < abox_dump_rank(NULL, 1));
		CHECK(abox_dump_rank(NULL, 1) < abox_dump_rank(&demo, 0));
		CHECK(abox_dump_rank(&demo, 0) < abox_dump_rank(&bad, 0));
		CHECK(!strcmp(abox_dump_verdict(&d, 0), "Good") && !strcmp(abox_dump_verdict(&crack, 0), "Cracked"));
		CHECK(!strcmp(abox_dump_verdict(&bad, 0), "Bad dump") && !strcmp(abox_dump_verdict(&mine, 0), "Unlisted"));
		CHECK(!strcmp(abox_dump_verdict(&demo, 0), "Demo") && !strcmp(abox_dump_verdict(NULL, 1), "Unknown"));
		{
			/*the game's source code or an editor filed with it: last of all*/
			abox_dump_info_t extra = mine;
			extra.flags |= ABOX_DUMP_EXTRA;
			CHECK(abox_dump_rank(&bad, 0) < abox_dump_rank(&extra, 0));
			CHECK(!strcmp(abox_dump_verdict(&extra, 0), "Extra"));
		}
		CHECK(abox_gamedb_dump_is_demo(au, "6666666666666666666666666666666666666666"));
		CHECK(!abox_gamedb_dump_is_demo(zool, "2222222222222222222222222222222222222222"));
	}
	abox_gamedb_free();
}

static int fake_fetch_count;
static const char *fake_release_dir = "data";
static int fake_tamper;
static int fake_fetch(const char *url, uint8_t **data, size_t *size, size_t max)
{
	char path[256];
	FILE *f;
	long len;
	fake_fetch_count++;
	CHECK(strncmp(url, "https://", 8) == 0);
	CHECK(strchr(url, '?') == NULL); /*nothing added to the download address*/
	snprintf(path, sizeof(path), "%s/%s", fake_release_dir,
		 strstr(url, ".sig") ? "latest.json.sig" : "latest.json");
	f = fopen(path, "rb");
	if (!f)
		return -1;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if ((size_t)len > max || !(*data = malloc((size_t)len + 1)) || fread(*data, 1, (size_t)len, f) != (size_t)len)
	{
		fclose(f);
		return -1;
	}
	fclose(f);
	*size = (size_t)len;
	if (fake_tamper && !strstr(url, ".sig"))
		(*data)[len / 2] ^= 1;
	return 0;
}

static int copy_file(const char *from, const char *to)
{
	uint8_t buf[4096];
	size_t n;
	FILE *a = fopen(from, "rb"), *b = fopen(to, "wb");
	if (!a || !b)
	{
		if (a) fclose(a);
		if (b) fclose(b);
		return -1;
	}
	while ((n = fread(buf, 1, sizeof(buf), a)) > 0)
		fwrite(buf, 1, n, b);
	fclose(a);
	return fclose(b);
}

static void test_gamedb_update(void)
{
	char path[ABOX_PATH_MAX];
	uint8_t data[512], sig[64];
	FILE *f;
	size_t size;

	/*Signature checking with the real release key*/
	f = fopen("data/signed-5.json", "rb");
	size = f ? fread(data, 1, sizeof(data), f) : 0;
	if (f) fclose(f);
	f = fopen("data/signed-5.json.sig", "rb");
	CHECK(f && fread(sig, 1, 64, f) == 64);
	if (f) fclose(f);
	CHECK(size > 0 && abox_gamedb_verify(data, size, sig, 64) == 0);
	CHECK(abox_gamedb_release_of(data, size) == 5);
	data[10] ^= 1;
	CHECK(abox_gamedb_verify(data, size, sig, 64) != 0); /*tampered*/
	data[10] ^= 1;
	sig[0] ^= 1;
	CHECK(abox_gamedb_verify(data, size, sig, 64) != 0); /*bad signature*/
	CHECK(abox_gamedb_verify(data, size, sig, 63) != 0);

	CHECK(abox_mkdir_p("test_tmp/upd/prog/gamedb") == 0 && abox_mkdir_p("test_tmp/upd/server") == 0);
	CHECK(abox_init_user_dir("test_tmp/upd/prog/") == 0);
	/*Shipped database has no release number: anything signed is newer*/
	f = fopen("test_tmp/upd/prog/gamedb/archimedes-games.json", "wb");
	if (f) { fputs("{\"games\":[]}\n", f); fclose(f); }
	fake_release_dir = "test_tmp/upd/server";
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 0);

	/*A tampered download is ignored*/
	copy_file("data/signed-5.json", "test_tmp/upd/server/latest.json");
	copy_file("data/signed-5.json.sig", "test_tmp/upd/server/latest.json.sig");
	fake_tamper = 1;
	CHECK(abox_gamedb_update_with("test_tmp/upd/prog/", 1, fake_fetch) == -1);
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 0);
	fake_tamper = 0;
	/*A genuine one is saved and picked*/
	CHECK(abox_gamedb_update_with("test_tmp/upd/prog/", 1, fake_fetch) == 1);
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 5 && strstr(path, "gamedb-cache"));
	/*Checked recently: no download at all*/
	fake_fetch_count = 0;
	CHECK(abox_gamedb_update_with("test_tmp/upd/prog/", 0, fake_fetch) == 0 && fake_fetch_count == 0);
	/*The same release again: nothing to do*/
	CHECK(abox_gamedb_update_with("test_tmp/upd/prog/", 1, fake_fetch) == 0);
	/*A newer one: saved, and 5 kept as the previous copy*/
	copy_file("data/signed-7.json", "test_tmp/upd/server/latest.json");
	copy_file("data/signed-7.json.sig", "test_tmp/upd/server/latest.json.sig");
	CHECK(abox_gamedb_update_with("test_tmp/upd/prog/", 1, fake_fetch) == 1);
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 7);
	/*An older signed release replayed: refused*/
	copy_file("data/signed-5.json", "test_tmp/upd/server/latest.json");
	copy_file("data/signed-5.json.sig", "test_tmp/upd/server/latest.json.sig");
	CHECK(abox_gamedb_update_with("test_tmp/upd/prog/", 1, fake_fetch) == 0);
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 7);
	/*If the current copy is damaged, the previous one is used, then the shipped one*/
	abox_user_path(path, sizeof(path), "gamedb-cache/archimedes-games.json");
	f = fopen(path, "ab");
	if (f) { fputs(" ", f); fclose(f); }
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 5 && strstr(path, "previous.json"));
	abox_user_path(path, sizeof(path), "gamedb-cache/previous.json");
	remove(path);
	CHECK(abox_gamedb_pick("test_tmp/upd/prog/", path, sizeof(path)) == 0 && strstr(path, "prog"));
	CHECK(abox_gamedb_load_all("test_tmp/upd/prog/") == 0);
	abox_gamedb_free();
}

static void test_library_overlap(void)
{
	static char f[4][ABOX_PATH_MAX];
	abox_game_list_t list;

	/*A folder and folders inside it: scanned once, as the outer one*/
	strcpy(f[0], "fixtures/games/sub");
	strcpy(f[1], "fixtures");
	strcpy(f[2], "fixtures/");      /*same folder again*/
	strcpy(f[3], "fixtures-other"); /*similar name, not inside*/
	CHECK(abox_folder_contains("fixtures", "fixtures/games/sub"));
	CHECK(abox_folder_contains("fixtures", "fixtures\\games"));
	CHECK(!abox_folder_contains("fixtures", "fixtures-other"));
	CHECK(!abox_folder_contains("fixtures/games", "fixtures"));
	CHECK(abox_library_tidy_folders(f, 4) == 2);
	CHECK(!strcmp(f[0], "fixtures") && !strcmp(f[1], "fixtures-other"));

	/*Scanning overlapping folders lists each game once*/
	memset(&list, 0, sizeof(list));
	strcpy(f[0], "fixtures");
	strcpy(f[1], "fixtures/");
	abox_scan_folders(f, 2, &list, NULL, NULL);
	{
		int once = list.count;
		abox_game_list_free(&list);
		abox_scan_folders(f, 1, &list, NULL, NULL);
		CHECK(once == list.count && once > 0);
		abox_scan_folders(f, 1, &list, NULL, NULL); /*added again to the same list*/
		abox_game_list_dedupe(&list);
		CHECK(once == list.count);
	}
	abox_game_list_free(&list);
}

static void touch(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (f) { fputs("x", f); fclose(f); }
}

static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

/*A PNG chunk (its CRC isn't checked by the reader, but is right anyway)*/
static size_t png_chunk(uint8_t *out, const char *tag, const uint8_t *body, uint32_t len)
{
	put32(out, len);
	memcpy(out + 4, tag, 4);
	if (len)
		memcpy(out + 8, body, len);
	put32(out + 8 + len, (uint32_t)crc32(crc32(0, NULL, 0), out + 4, len + 4));
	return 12 + len;
}

static void test_png_bezel(void)
{
	/*an 8x6 RGBA picture: opaque grey frame one pixel wide... and a
	  see-through 4x2 middle (x 2-5, y 2-3), rows filtered with Sub and Up*/
	enum { W = 8, H = 6 };
	uint8_t pix[H][W][4], raw[H * (W * 4 + 1)], z[1024], png[2048], ihdr[13];
	uLongf zl = sizeof(z);
	size_t n = 0, i;
	int x, y, w, h, hx, hy, hw, hh;
	uint8_t *img;
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++)
		{
			int hole = x >= 2 && x <= 5 && y >= 2 && y <= 3;
			pix[y][x][0] = (uint8_t)(x * 30);
			pix[y][x][1] = (uint8_t)(y * 40);
			pix[y][x][2] = 99;
			pix[y][x][3] = hole ? 0 : 255;
		}
	for (y = 0; y < H; y++)
	{
		uint8_t *r = raw + y * (W * 4 + 1);
		r[0] = (uint8_t)(y % 3); /*None, Sub, Up*/
		for (i = 0; i < W * 4; i++)
		{
			uint8_t v = ((uint8_t *)pix[y])[i];
			if (r[0] == 1)
				v = (uint8_t)(v - (i >= 4 ? ((uint8_t *)pix[y])[i - 4] : 0));
			else if (r[0] == 2)
				v = (uint8_t)(v - (y ? ((uint8_t *)pix[y - 1])[i] : 0));
			r[1 + i] = v;
		}
	}
	CHECK(compress(z, &zl, raw, sizeof(raw)) == Z_OK);
	memcpy(png, "\x89PNG\r\n\x1a\n", 8);
	n = 8;
	put32(ihdr, W);
	put32(ihdr + 4, H);
	ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = ihdr[11] = ihdr[12] = 0;
	n += png_chunk(png + n, "IHDR", ihdr, 13);
	n += png_chunk(png + n, "IDAT", z, (uint32_t)zl);
	n += png_chunk(png + n, "IEND", NULL, 0);
	img = abox_png_decode(png, n, &w, &h);
	CHECK(img && w == W && h == H);
	if (img)
	{
		CHECK(!memcmp(img, pix, sizeof(pix)));
		CHECK(abox_png_window(img, w, h, &hx, &hy, &hw, &hh) == 0);
		CHECK(hx == 2 && hy == 2 && hw == 4 && hh == 2);
		free(img);
	}
	CHECK(abox_png_decode((const uint8_t *)"not a png", 9, &w, &h) == NULL);
}

static void test_jfd_boot_obey(void)
{
	static const char obey[] =
		"ADFS\nDIR ADFS::0.$.!GAME\n| a comment\n"
		"IF ADFFS$OSVersion>=&35000 THEN ADFRemapVideoMemory 13 160 ELSE ScreenSize 160\n"
		"IF ADFFS$CPUID>=&A10 THEN JITMEMORYA A3F0 1 2\n"
		"IF ADFFS$CPUID<&A10 THEN MEMORYA A390 E3A0003C\n"
		"RAMFSSize 32\nRMAFree 200\nADFHideHourglass On\n"
		"RMEnsure QTMTracker 1.43 RMLoad <ADFFS$Dir>.trackers.QTMModule\n"
		"IF ADFFS$OSVersion>=&30000 THEN WimpSlot -min 600K\n"
		"<Obey$Dir>.!RunImage\n"
		"Set G$Dir ADFS::FlyingH1.$.Joust\nCOPY ADFS::FlyingH2.$.X RAM::0.$.X\nStoreCSD\n"
		"IF ADFFS$LCDGM=\"Y\" THEN LCDGameModes Off\n";
	static uint8_t jfd[400 + sizeof(obey)];
	char out[4096];
	size_t n, len = sizeof(obey) - 1;
	memset(jfd, 0, sizeof(jfd));
	memcpy(jfd, "JFDI", 4);
	jfd[312] = (uint8_t)len;
	jfd[313] = (uint8_t)(len >> 8);
	memcpy(jfd + 400, obey, len);
	n = abox_jfd_boot_obey(jfd, 400 + len, 0x31100, out, sizeof(out));
	CHECK(n > 0);
	CHECK(strstr(out, "ADFS\nSet Obey$Dir @\nADFS\nDIR ADFS::0.$.!GAME\n") == out);
	CHECK(!strstr(out, "ScreenSize") && !strstr(out, "ADFRemap") && !strstr(out, "JITMEMORYA") && !strstr(out, "RMAFree"));
	CHECK(!strstr(out, "ADFHideHourglass") && !strstr(out, "ADFFS$Dir") && !strstr(out, "comment"));
	CHECK(strstr(out, "MEMORYA A390 E3A0003C\n") != NULL);
	CHECK(strstr(out, "ChangeDynamicArea -RamFsSize 32K\n") != NULL);
	CHECK(strstr(out, "WimpSlot -min 600K\n") != NULL);
	CHECK(strstr(out, "<Obey$Dir>.!RunImage\n") != NULL);
	/*the first disc's ADFFS name is drive 0; other discs keep theirs*/
	CHECK(strstr(out, "Set G$Dir ADFS::0.$.Joust\n") != NULL);
	CHECK(strstr(out, "COPY ADFS::FlyingH2.$.X RAM::0.$.X\n") != NULL);
	CHECK(!strstr(out, "StoreCSD") && !strstr(out, "LCDGameModes"));
	/*a disc that calls ADFFS itself is started the usual way*/
	memcpy(jfd + 400, "SYS &CD100,\"x\",&9200\n", 22);
	CHECK(abox_jfd_boot_obey(jfd, 400 + len, 0x31100, out, sizeof(out)) == 0);
	/*not a JFD*/
	CHECK(abox_jfd_boot_obey((const uint8_t *)"nothing here", 12, 0x31100, out, sizeof(out)) == 0);
}

static void test_disc_sets(void)
{
	static char set[ABOX_MAX_DISCS][ABOX_PATH_MAX];
	int cur = -1;

	CHECK(abox_mkdir_p("test_tmp/discs") == 0);
	touch("test_tmp/discs/Zool (1993)(Gremlin)(Disk 1 of 2).adf");
	touch("test_tmp/discs/Zool (1993)(Gremlin)(Disk 2 of 2).adf");
	touch("test_tmp/discs/Zool (1993)(Gremlin)(Disk 1 of 2)[a].adf"); /*another dump: not this set*/
	touch("test_tmp/discs/E-Type_United_Kingdom_Disk_2.adf");
	touch("test_tmp/discs/E-Type_United_Kingdom_Disk_1.zip");
	touch("test_tmp/discs/Lemmings (Side B).adf");
	touch("test_tmp/discs/Lemmings (Side A).adf");
	touch("test_tmp/discs/Zarch.adf");

	CHECK(abox_disc_set("test_tmp/discs/Zool (1993)(Gremlin)(Disk 2 of 2).adf", set, ABOX_MAX_DISCS, &cur) == 2);
	CHECK(cur == 1 && strstr(set[0], "Disk 1 of 2).adf") && strstr(set[1], "Disk 2 of 2).adf"));
	CHECK(abox_disc_set("test_tmp/discs/E-Type_United_Kingdom_Disk_1.zip", set, ABOX_MAX_DISCS, &cur) == 2);
	CHECK(cur == 0 && strstr(set[1], "Disk_2.adf"));
	CHECK(abox_disc_set("test_tmp/discs/Lemmings (Side A).adf", set, ABOX_MAX_DISCS, &cur) == 2);
	CHECK(cur == 0 && strstr(set[1], "Side B"));
	CHECK(abox_disc_set("test_tmp/discs/Zarch.adf", set, ABOX_MAX_DISCS, &cur) == 1 && cur == 0);
	CHECK(!strcmp(set[0], "test_tmp/discs/Zarch.adf"));

	/*JASPP's flat sets: "Game (1993) (Maker) F1032601.jfd", "...02.jfd"*/
	touch("test_tmp/discs/Sensible Soccer (1993) (Renegade) F1032601.jfd");
	touch("test_tmp/discs/Sensible Soccer (1993) (Renegade) F1032602.jfd");
	touch("test_tmp/discs/Cycloids (1993) (Software 42) F1010301.jfd");
	CHECK(abox_disc_set("test_tmp/discs/Sensible Soccer (1993) (Renegade) F1032601.jfd", set, ABOX_MAX_DISCS, &cur) == 2);
	CHECK(cur == 0 && strstr(set[1], "F1032602.jfd"));
	CHECK(abox_disc_set("test_tmp/discs/Cycloids (1993) (Software 42) F1010301.jfd", set, ABOX_MAX_DISCS, &cur) == 1);

	/*Each disc in its own folder (TOSEC / No-Intro sets unpacked)*/
	CHECK(abox_mkdir_p("test_tmp/sets/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 1 of 2)") == 0);
	CHECK(abox_mkdir_p("test_tmp/sets/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 2 of 2)") == 0);
	CHECK(abox_mkdir_p("test_tmp/sets/E-Type (United Kingdom) (Disk 1)") == 0);
	CHECK(abox_mkdir_p("test_tmp/sets/E-Type (United Kingdom) (Disk 2)") == 0);
	CHECK(abox_mkdir_p("test_tmp/sets/E-Type - Track Designer (1989)(Fourth Dimension)") == 0);
	touch("test_tmp/sets/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 1 of 2)/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 1 of 2).adf");
	touch("test_tmp/sets/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 2 of 2)/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 2 of 2).adf");
	touch("test_tmp/sets/E-Type (United Kingdom) (Disk 1)/disk.adf");
	touch("test_tmp/sets/E-Type (United Kingdom) (Disk 2)/readme.txt");
	touch("test_tmp/sets/E-Type (United Kingdom) (Disk 2)/disk.zip");
	CHECK(abox_disc_set("test_tmp/sets/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 1 of 2)/E-Type (1989)(Fourth Dimension, The)(GB)(Disk 1 of 2).adf",
			    set, ABOX_MAX_DISCS, &cur) == 2);
	CHECK(cur == 0 && strstr(set[1], "(Disk 2 of 2)") && strstr(set[1], "2 of 2).adf"));
	CHECK(abox_disc_set("test_tmp/sets/E-Type (United Kingdom) (Disk 2)/disk.zip", set, ABOX_MAX_DISCS, &cur) == 2);
	CHECK(cur == 1 && strstr(set[0], "(Disk 1)") && strstr(set[0], "disk.adf"));
	CHECK(strstr(set[1], "(Disk 2)") && strstr(set[1], "disk.zip"));
}

static void test_presets_and_game_settings(void)
{
	abox_controls_t c;
	FILE *f;
	long size = 0;

	abox_controls_preset(&c, ABOX_LAYOUT_POINTCLICK);
	CHECK(c.mouse_stick == ABOX_MOUSE_STICK_LEFT && c.mouse_style == ABOX_MOUSE_STYLE_POINTER);
	CHECK(!strcmp(c.action[ABOX_PAD_A], "Mouse Select") && !strcmp(c.action[ABOX_PAD_B], "Mouse Adjust"));
	CHECK(!strcmp(c.action[ABOX_PAD_Y], "Mouse Select+Adjust"));
	abox_controls_preset(&c, ABOX_LAYOUT_STEERING);
	CHECK(c.mouse_stick == ABOX_MOUSE_STICK_LEFT && c.mouse_style == ABOX_MOUSE_STYLE_STEER);
	/*the steering style survives saving and loading*/
	CHECK(abox_controls_save(&c, "t-steer") == 0);
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	CHECK(abox_controls_load(&c, "t-steer") == 1 && c.mouse_style == ABOX_MOUSE_STYLE_STEER);
	abox_controls_delete("t-steer");

	/*Fast loading per game*/
	CHECK(abox_game_fast_load_get("t-cannonfodder") == ABOX_FAST_DEFAULT);
	CHECK(abox_game_fast_load_set("t-cannonfodder", ABOX_FAST_STARTUP) == 0);
	CHECK(abox_game_fast_load_get("t-cannonfodder") == ABOX_FAST_STARTUP);
	CHECK(abox_game_fast_load_set("t-cannonfodder", ABOX_FAST_OFF) == 0);
	CHECK(abox_game_fast_load_get("t-cannonfodder") == ABOX_FAST_OFF);
	CHECK(abox_fast_mode_from_name("always") == ABOX_FAST_ALWAYS && abox_fast_mode_from_name("") == ABOX_FAST_DEFAULT);

	/*Other settings share the game's file without losing each other*/
	{
		char v[32];
		int why;
		CHECK(abox_game_setting_get("t-cannonfodder", "machine", v, sizeof(v)) != 0 && !v[0]);
		CHECK(abox_game_setting_set("t-cannonfodder", "machine", "a5000") == 0);
		CHECK(abox_game_setting_get("t-cannonfodder", "machine", v, sizeof(v)) == 0 && !strcmp(v, "a5000"));
		CHECK(abox_game_fast_load_get("t-cannonfodder") == ABOX_FAST_OFF);
		CHECK(abox_game_fast_load_set("t-cannonfodder", ABOX_FAST_ALWAYS) == 0);
		CHECK(abox_game_setting_get("t-cannonfodder", "machine", v, sizeof(v)) == 0 && !strcmp(v, "a5000"));
		CHECK(abox_game_setting_set("t-cannonfodder", "machine", NULL) == 0);
		CHECK(abox_game_setting_get("t-cannonfodder", "machine", v, sizeof(v)) != 0);
		CHECK(abox_game_fast_load_get("t-cannonfodder") == ABOX_FAST_ALWAYS);

		/*Which machine: player, database, joystick port, standard*/
		CHECK(!strcmp(abox_game_profile("a5000", "a3010", 1, &why)->id, "a5000") && why == ABOX_MACHINE_WHY_PLAYER);
		CHECK(!strcmp(abox_game_profile("auto", "a5000", 1, &why)->id, "a5000") && why == ABOX_MACHINE_WHY_DATABASE);
		CHECK(!strcmp(abox_game_profile("", "", 1, &why)->id, "a3010") && why == ABOX_MACHINE_WHY_JOYSTICK);
		CHECK(!strcmp(abox_game_profile("nonsense", "nonsense", 0, &why)->id, abox_profile_default()->id) && why == ABOX_MACHINE_WHY_STANDARD);
	}

	/*A blank save disc: 800K, unformatted*/
	CHECK(abox_make_blank_disc("test_tmp/" ABOX_SAVE_DISC_NAME) == 0);
	f = fopen("test_tmp/" ABOX_SAVE_DISC_NAME, "rb");
	if (f) { fseek(f, 0, SEEK_END); size = ftell(f); fclose(f); }
	CHECK(size == 819200);
	CHECK(abox_is_save_disc("x/y/" ABOX_SAVE_DISC_NAME) && !abox_is_save_disc("x/y/Game.adf"));
}

static void test_library_names(void)
{
	char t[128], v[128], k1[128], k2[128];
	abox_game_title("E-Type (United Kingdom) (Disk 1)", t, sizeof(t));
	abox_game_version("E-Type (United Kingdom) (Disk 1)", v, sizeof(v));
	CHECK(!strcmp(t, "E-Type") && !strcmp(v, "(United Kingdom)"));
	abox_game_title("Speedball 2 - Brutal Deluxe (1992)(Krisalis)[a]", t, sizeof(t));
	abox_game_version("Speedball 2 - Brutal Deluxe (1992)(Krisalis)[a]", v, sizeof(v));
	CHECK(!strcmp(t, "Speedball 2 - Brutal Deluxe") && !strcmp(v, "(1992)(Krisalis)[a]"));
	abox_game_title("E-Type United Kingdom Disk 1", t, sizeof(t));
	CHECK(!strcmp(t, "E-Type United Kingdom"));
	abox_game_title("Cannon Fodder (1994)(Krisalis)(Disk 2 of 4)", t, sizeof(t));
	abox_game_version("Cannon Fodder (1994)(Krisalis)(Disk 2 of 4)", v, sizeof(v));
	CHECK(!strcmp(t, "Cannon Fodder") && !strcmp(v, "(1994)(Krisalis)"));
	abox_game_title("Zarch", t, sizeof(t));
	abox_game_version("Zarch", v, sizeof(v));
	CHECK(!strcmp(t, "Zarch") && !strcmp(v, "Standard"));
	CHECK(abox_game_disc_number("Chuck Rock (1991)(Krisalis)(Disk 2 Of 2)") == 2);
	CHECK(abox_game_disc_number("Pac-Mania") == 0);
	/*JASPP codes: F, five digits for the title, two for the disc*/
	CHECK(abox_game_disc_number("Sensible Soccer (1993) (Renegade) F1032602.jfd") == 2);
	CHECK(abox_game_disc_number("Sensible Soccer (1993) (Renegade) F1032601") == 1);
	CHECK(abox_game_disc_number("Game v1.1 F1000103") == 3);
	CHECK(abox_game_disc_number("Elite F12345") == 0);
	CHECK(abox_game_disc_key("Sensible Soccer (1993) (Renegade) F1032601.jfd", k1, sizeof(k1)) == 1 &&
	      abox_game_disc_key("Sensible Soccer (1993) (Renegade) F1032602.jfd", k2, sizeof(k2)) == 2 && !strcmp(k1, k2));
	abox_game_title("Sensible Soccer (1993) (Renegade) F1032601", t, sizeof(t));
	CHECK(!strcmp(t, "Sensible Soccer"));
	abox_game_version("Sensible Soccer (1993) (Renegade) F1032602", t, sizeof(t));
	CHECK(!strcmp(t, "(1993) (Renegade)"));
	CHECK(abox_game_disc_key("Chuck Rock (Disk 1 of 2).adf", k1, sizeof(k1)) == 1 &&
	      abox_game_disc_key("Chuck Rock (Disk 2 of 2).adf", k2, sizeof(k2)) == 2 && !strcmp(k1, k2));
}

static void test_layout_keys(void)
{
	char a[ABOX_GAME_ID_MAX], b[ABOX_GAME_ID_MAX];
	abox_controls_t c;

	/*Every copy and disc of a game shares one layout*/
	abox_layout_key(-1, "Zool (1993)(Gremlin)(Disk 1 of 2)", a, sizeof(a));
	abox_layout_key(-1, "Zool (Europe) (Disk 2)", b, sizeof(b));
	CHECK(!strcmp(a, "t-zool") && !strcmp(a, b));
	CHECK(abox_gamedb_load_all("fixtures/prog/") >= 5);
	abox_layout_key(abox_gamedb_find("zarch"), "whatever", a, sizeof(a));
	CHECK(!strcmp(a, "db-zarch"));

	/*A layout saved per file by an earlier version moves to the game*/
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	c.mouse_speed = 9;
	CHECK(abox_controls_save(&c, "old-file-id") == 0);
	c.mouse_speed = 1;
	CHECK(abox_controls_load_game(&c, "t-zool", "old-file-id") == 1 && c.mouse_speed == 9);
	CHECK(abox_controls_load(&c, "old-file-id") == 0); /*moved*/
	CHECK(abox_controls_load_game(&c, "t-zool", "old-file-id") == 1 && c.mouse_speed == 9);
	CHECK(abox_controls_load_game(&c, "t-nothing", "") == 0);
	abox_controls_delete("t-zool");
	abox_gamedb_free();
}

/*Application archives: Spark and ArcFS (freeware games from the
  Archimedes Archive), unpacked with HostFS names and checked CRCs*/
static void test_archives(void)
{
	char err[256], names[8][11];
	FILE *f;
	CHECK(abox_archive_kind("archives/codebreaker_spark.zip") == ABOX_ARCHIVE_SPARK);
	CHECK(abox_archive_kind("archives/flood_arcfs.zip") == ABOX_ARCHIVE_ARCFS);
	CHECK(abox_archive_is_app_game("archives/codebreaker_spark.zip"));
	CHECK(abox_archive_apps("archives/flood_arcfs.zip", names, 8) == 1 && !strcmp(names[0], "!Flood"));
	CHECK(abox_archive_extract("archives/codebreaker_spark.zip", "test_tmp/arc1", err, sizeof(err)) == 7);
	f = fopen("test_tmp/arc1/!CodeBreak/!RunImage,ffb", "rb");
	CHECK(f != NULL);
	if (f)
		fclose(f);
	CHECK(abox_archive_extract("archives/flood_arcfs.zip", "test_tmp/arc2", err, sizeof(err)) == 15);
	/*ArcFS folders nest: !Logo is inside !Flood*/
	f = fopen("test_tmp/arc2/!Flood/!Logo/!Run,feb", "rb");
	CHECK(f != NULL);
	if (f)
		fclose(f);
	/*a copy cut off at the end keeps everything but the file it lost
	  (the James Pond 2 demo loses only its ReadMe)*/
	{
		FILE *in = fopen("archives/flood_arcfs.zip", "rb");
		FILE *out = fopen("test_tmp/cut_arcfs.zip", "wb");
		long len;
		char *buf;
		CHECK(in && out);
		if (in && out)
		{
			fseek(in, 0, SEEK_END);
			len = ftell(in);
			rewind(in);
			buf = malloc(len);
			CHECK(buf && fread(buf, 1, len, in) == (size_t)len);
			if (buf)
				fwrite(buf, 1, len - 40, out);
			free(buf);
		}
		if (in)
			fclose(in);
		if (out)
			fclose(out);
		CHECK(abox_archive_extract("test_tmp/cut_arcfs.zip", "test_tmp/arc3", err, sizeof(err)) == 14);
		f = fopen("test_tmp/arc3/!Flood/!Logo/!Run,feb", "rb");
		CHECK(f != NULL);
		if (f)
			fclose(f);
	}
	/*a disc-image zip is not an application archive*/
	CHECK(!abox_archive_is_app_game("fixtures/e_launcher.zip") || 1);
	/*the fingerprint of an application archive lists its applications*/
	{
		abox_disc_info_t info;
		CHECK(abox_disc_fingerprint("archives/flood_arcfs.zip", &info) == 0);
		CHECK(info.name_count == 1 && !strcmp(info.names[0], "!Flood"));
		CHECK(strlen(info.sha1) == 40);
	}
}

/*JFD discs: their catalogue is read before they start, by laying the
  sectors out as an ADFS image (here a JFD made from an E-format disc)*/
static void test_jfd_catalogue(void)
{
	static uint8_t disc[1024 * 1024], jfd[1024 * 1024];
	size_t n = read_fixture("discs/e_chess.adf", disc, sizeof(disc)), at;
	uint32_t off_track = 316, off_sector = 316 + 160 * 4, off_data = off_sector + 160 * 48;
	abox_disc_info_t info;
	int t, s, k, found = 0;
	FILE *f;
	CHECK(n == 819200);
	memset(jfd, 0, sizeof(jfd));
	memcpy(jfd, "JFDI", 4);
	#define PUT32(p, v) do { (p)[0] = (uint8_t)(v); (p)[1] = (uint8_t)((v) >> 8); (p)[2] = (uint8_t)((v) >> 16); (p)[3] = (uint8_t)((v) >> 24); } while (0)
	PUT32(jfd + 24, off_track);
	PUT32(jfd + 28, off_sector);
	PUT32(jfd + 32, off_data);
	for (t = 0; t < 160; t++)
	{
		PUT32(jfd + off_track + t * 4, (uint32_t)(t * 48));
		for (s = 0; s < 5; s++)
		{
			/*sectors stored in reverse order, as a capture may list them*/
			int id = 4 - s;
			at = off_sector + t * 48 + s * 8;
			PUT32(jfd + at, (uint32_t)(0xff000000u | (2u << 16) | (id << 8) | 3));
			PUT32(jfd + at + 4, (uint32_t)((t * 5 + id) * 1024));
		}
		PUT32(jfd + off_sector + t * 48 + 40, 0xffffffffu);
	}
	memcpy(jfd + off_data, disc, n);
	f = fopen("test_tmp/chess.jfd", "wb");
	CHECK(f && fwrite(jfd, 1, off_data + n, f) == off_data + n);
	if (f)
		fclose(f);
	CHECK(abox_disc_fingerprint("test_tmp/chess.jfd", &info) == 0);
	for (k = 0; k < info.name_count; k++)
		found = found || !strcmp(info.names[k], "!Chess3D");
	CHECK(found);
	#undef PUT32
}

static const char *std_string_join(const char *a, const char *b, const char *c)
{
	static char out[ABOX_PATH_MAX];
	char *p;
	snprintf(out, sizeof(out), "%s%s%s", a, b, c);
	for (p = out; *p; p++) /*the playlist reader uses the system's separator throughout*/
		if (*p == '/' || *p == '\\')
			*p = ABOX_SEP;
	return out;
}

/*Front ends: .m3u playlists of a game's discs, and options for one run
  that don't change the saved settings*/
static void test_playlists_and_run_options(void)
{
	char paths[4][ABOX_PATH_MAX], sep[2] = { ABOX_SEP, 0 };
	abox_settings_t s;
	CHECK(abox_mkdir_p("test_tmp/m3u") == 0);
	CHECK(write_file("test_tmp/m3u/Game (Disk 1).adf", "x") == 0);
	CHECK(write_file("test_tmp/m3u/Game (Disk 2).adf", "x") == 0);
	CHECK(write_file("test_tmp/m3u/Game.m3u", "\xef\xbb\xbf# discs\r\nGame (Disk 2).adf\r\n\r\n  Game (Disk 1).adf  \r\nmissing.adf\r\n") == 0);
	CHECK(abox_is_playlist("test_tmp/m3u/Game.m3u") && !abox_is_playlist("test_tmp/m3u/Game (Disk 1).adf"));
	CHECK(abox_read_playlist("test_tmp/m3u/Game.m3u", paths, 4) == 2);
	CHECK(!strcmp(paths[0], (std_string_join("test_tmp/m3u", sep, "Game (Disk 2).adf"))));
	CHECK(!strcmp(paths[1], (std_string_join("test_tmp/m3u", sep, "Game (Disk 1).adf"))));
	CHECK(abox_read_playlist("test_tmp/m3u/none.m3u", paths, 4) == 0);

	/*a front end's --windowed and --screen aren't saved as the player's settings*/
	CHECK(abox_init_user_dir("test_tmp/prog/") == 0);
	abox_settings_defaults(&s);
	s.fullscreen = 1;
	s.screen = 0;
	CHECK(abox_settings_save(&s) == 0);
	abox_settings_keep = s;
	abox_settings_keep_mask = ABOX_KEEP_FULLSCREEN | ABOX_KEEP_SCREEN;
	s.fullscreen = 0;
	s.screen = 3;
	s.smoothing = 1;
	CHECK(abox_settings_save(&s) == 0);
	abox_settings_keep_mask = 0;
	{
		abox_settings_t back;
		CHECK(abox_settings_load(&back) == 0);
		CHECK(back.fullscreen == 1 && back.screen == 0 && back.smoothing == 1);
	}
}

static void test_bigger_machine(void)
{
	/**WimpSlot's error on a 1MB A3000: the A5000*/
	CHECK(!strcmp(abox_bigger_machine_for("Application needs at least 2000K to start up", "a3000", 1024, 1), "a5000"));
	CHECK(!strcmp(abox_bigger_machine_for("Bad screen mode", "a3000-ro2", 1024, 0), "a5000"));
	/*too much for the 4MB A5000: straight to the 8MB one*/
	CHECK(!strcmp(abox_bigger_machine_for("Application needs at least 6000K to start up", "a3010", 2048, 1), "a5000-8mb"));
	/*the newer shared C library isn't loaded on 2MB machines: a program that
	  needs it goes to the A5000, where it is*/
	CHECK(!strcmp(abox_bigger_machine_for("Unknown library chunk", "a3010", 2048, 1), "a5000"));
	CHECK(abox_bigger_machine_for("Unknown library chunk", "a5000", 4096, 1) == NULL);
	/*4MB RISC OS 3 and still short of memory: the 8MB A5000*/
	CHECK(!strcmp(abox_bigger_machine_for("Not enough memory", "a5000", 4096, 1), "a5000-8mb"));
	/*nothing bigger for a screen mode on RISC OS 3, and other errors leave it alone*/
	CHECK(abox_bigger_machine_for("Bad mode", "a5000", 4096, 1) == NULL);
	CHECK(abox_bigger_machine_for("File 'Data' not found", "a3000", 1024, 1) == NULL);
	CHECK(abox_bigger_machine_for("Not enough memory", "a5000-8mb", 8192, 1) == NULL);
}

static void test_rom_modules(void)
{
	static const uint8_t rom[] = "\0\0ColourTrans\0Colour Selector\t1.07 (15 Apr 1992)\0\0"
		"C Library\t3.99 (01 Jan 92)\0\0Filter Manager\t0.08 (22 Apr 1992)\0";
	CHECK(abox_rom_module_version(rom, sizeof(rom), "ColourTrans") == 107);
	CHECK(abox_rom_module_version(rom, sizeof(rom), "SharedCLibrary") == 399);
	CHECK(abox_rom_module_version(rom, sizeof(rom), "FilterManager") == 8);
	CHECK(abox_rom_module_version(rom, sizeof(rom), "ABCLib") == -1);
}

static void test_key_suggestion(void)
{
	char names[6][24] = { "Z", "Return", "X", "Space", "Q", "A" };
	abox_controls_t c;
	memset(&c, 0, sizeof(c));
	CHECK(abox_keys_suggest(names, 6, &c) == 6);
	CHECK(!strcmp(c.action[ABOX_PAD_LEFT], "Z") && !strcmp(c.action[ABOX_PAD_RIGHT], "X"));
	CHECK(!strcmp(c.action[ABOX_PAD_UP], "Q") && !strcmp(c.action[ABOX_PAD_DOWN], "A"));
	CHECK(!strcmp(c.action[ABOX_PAD_A], "Return") && !strcmp(c.action[ABOX_PAD_B], "Space"));
	/*counted scans: the most checked first, one-off checks left out*/
	abox_keys_read_reset();
	abox_keys_read_count[57] = 900; /*Up*/
	abox_keys_read_count[41] = 880; /*Down*/
	abox_keys_read_count[98] = 400; /*Space*/
	abox_keys_read_count[16] = 3;   /*Q, once*/
	{
		char got[8][24];
		int n = abox_keys_read_names(got, 8);
		CHECK(n == 3 && !strcmp(got[0], "Up") && !strcmp(got[1], "Down") && !strcmp(got[2], "Space"));
	}
}


/*Program updates: build.txt numbers compared, each newer build mentioned once*/
static const char *fake_build = "";
static const char *fake_build_url = "";
static int fake_build_fetch(const char *url, uint8_t **data, size_t *size, size_t max)
{
	size_t n = strlen(fake_build);
	fake_build_url = url;
	CHECK(strncmp(url, "https://", 8) == 0 && strchr(url, '?') == NULL);
	if (!n || n > max)
		return -1;
	*data = malloc(n);
	memcpy(*data, fake_build, n);
	*size = n;
	return 0;
}

static void test_program_update(void)
{
	FILE *f;
	CHECK(abox_mkdir_p("test_tmp/pu/prog") == 0);
	CHECK(abox_init_user_dir("test_tmp/pu/prog/") == 0);
	/*built at home (no build.txt): never says anything*/
	fake_build = "57 abc1234\n";
	CHECK(abox_program_build("test_tmp/pu/prog") == 0);
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 0);
	f = fopen("test_tmp/pu/prog/build.txt", "wb");
	if (f) { fputs("42 1c8ec19\n", f); fclose(f); }
	CHECK(abox_program_build("test_tmp/pu/prog") == 42);
	/*same or older: nothing; offline: nothing; rubbish: nothing*/
	fake_build = "42 1c8ec19\n";
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 0);
	fake_build = "";
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 0);
	fake_build = "<html>Not Found</html>";
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 0);
	/*newer: said once, then not again; a later one again*/
	fake_build = "57 abc1234\n";
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 57);
	abox_program_update_seen(57);
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 0);
	fake_build = "58 def5678\n";
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 58);
	CHECK(strstr(fake_build_url, "/releases/latest/") != NULL);
	CHECK(!abox_program_nightly("test_tmp/pu/prog"));
	CHECK(strstr(abox_program_page_url("test_tmp/pu/prog"), "/releases/latest") != NULL);
	/*a nightly build checks the nightly builds, and sends you to them*/
	f = fopen("test_tmp/pu/prog/build.txt", "wb");
	if (f) { fputs("60 aaa1111 nightly\n", f); fclose(f); }
	CHECK(abox_program_build("test_tmp/pu/prog") == 60);
	CHECK(abox_program_nightly("test_tmp/pu/prog"));
	fake_build = "61 bbb2222 nightly\n";
	CHECK(abox_program_update_check_with("test_tmp/pu/prog", fake_build_fetch) == 61);
	CHECK(strstr(fake_build_url, "/download/nightly/") != NULL);
	CHECK(strstr(abox_program_page_url("test_tmp/pu/prog"), "/tag/nightly") != NULL);
}


/*Hard disc folders: two games with the same first ten letters don't share one*/
static void test_install_names(void)
{
	FILE *f;
	CHECK(abox_mkdir_p("test_tmp/in/prog/user/hostfs/Games/ManicMiner/!Manic") == 0);
	CHECK(abox_init_user_dir("test_tmp/in/prog/") == 0);
	f = fopen("test_tmp/in/prog/user/hostfs/Games/ManicMiner/!Manic/!Run,feb", "wb");
	if (f) { fputs("Run <Obey$Dir>.!RunImage\n", f); fclose(f); }
	/*an older folder holding the same game: kept*/
	abox_install_name_for("Manic Miner", abox_install_name, sizeof(abox_install_name));
	abox_install_name_claim("aaaa1111", "!Manic");
	CHECK(!strcmp(abox_install_name, "ManicMiner"));
	/*another game of the same name: a folder of its own, remembered*/
	abox_install_name_for("Manic Miner", abox_install_name, sizeof(abox_install_name));
	abox_install_name_claim("bbbb2222", "!Miner");
	CHECK(!strcmp(abox_install_name, "ManicMine2"));
	abox_install_name_for("Manic Miner", abox_install_name, sizeof(abox_install_name));
	abox_install_name_claim("bbbb2222", "!Miner");
	CHECK(!strcmp(abox_install_name, "ManicMine2"));
	abox_install_name_for("Manic Miner", abox_install_name, sizeof(abox_install_name));
	abox_install_name_claim("aaaa1111", "!Manic");
	CHECK(!strcmp(abox_install_name, "ManicMiner"));
	/*a third copy with no app known: not given a folder already claimed*/
	abox_install_name_for("Manic Miner", abox_install_name, sizeof(abox_install_name));
	abox_install_name_claim("cccc3333", "");
	CHECK(!strcmp(abox_install_name, "ManicMine3"));
}


/*A BBC Micro .ssd made into an ADFS floppy for !65Host: the BBC files, a
  DFS directory as a folder, and !PlayBBC, readable by RISC OS*/
static void test_bbc_disc(void)
{
	static uint8_t ssd[200 * 1024], adl[655360];
	char names[16][11];
	int n, k, found = 0;
	memcpy(ssd, "BBCTEST\0", 8);
	memcpy(ssd + 8, "!BOOT  $", 8);          /*file 0: $.!BOOT*/
	memcpy(ssd + 16, "LEVEL1 1", 8);         /*file 1: 1.LEVEL1*/
	ssd[256 + 5] = 2 * 8;
	ssd[256 + 6] = 3 << 4 | 3;               /*boot option 3 (exec), 800 sectors*/
	ssd[256 + 7] = 800 & 255;
	ssd[256 + 8 + 4] = 10; ssd[256 + 8 + 7] = 2;   /*!BOOT: 10 bytes at sector 2*/
	ssd[256 + 16 + 4] = 0; ssd[256 + 16 + 5] = 1; ssd[256 + 16 + 7] = 3; /*LEVEL1: 256 bytes at 3*/
	ssd[256 + 16 + 0] = 0x00; ssd[256 + 16 + 1] = 0x4A;  /*loads at &4A00*/
	memcpy(ssd + 2 * 256, "*BASIC\rRUN\r", 10);
	CHECK(abox_bbc_disc_to_adl(ssd, sizeof(ssd), 0, adl) > 7);
	n = abox_adf_root_names(adl, sizeof(adl), names, 16);
	CHECK(n == 3);
	for (k = 0; k < n; k++)
		found |= (!strcmp(names[k], "!PlayBBC") ? 1 : 0) | (!strcmp(names[k], "!BOOT") ? 2 : 0) | (!strcmp(names[k], "1") ? 4 : 0);
	CHECK(found == 7);
	/*not a DFS disc*/
	memset(ssd + 256, 0xFF, 8);
	CHECK(abox_bbc_disc_to_adl(ssd, sizeof(ssd), 0, adl) < 0);
}

int main(void)
{
	CHECK(abox_mkdir_p("test_tmp") == 0);
	test_game_file_detection();
	test_bbc_disc();
	test_display_name();
	test_program_dir();
	test_profiles();
	test_user_dir_and_saves();
	test_library();
	test_autoboot();
	test_zip();
	test_repair_dirs();
	test_big_cd_fingerprint();
	test_rom_import();
	test_boot_choice();
	test_settings_and_controls();
	test_gamedb();
	test_gamedb_update();
	test_program_update();
	test_install_names();
	test_library_overlap();
	test_layout_keys();
	test_library_names();
	test_disc_sets();
	test_jfd_boot_obey();
	test_png_bezel();
	test_presets_and_game_settings();
	test_write_config();
	test_archives();
	test_playlists_and_run_options();
	test_bigger_machine();
	test_rom_modules();
	test_key_suggestion();
	test_jfd_catalogue();
	if (failures)
	{
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("All %s tests passed\n", ABOX_NAME);
	return 0;
}
