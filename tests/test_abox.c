#include <stdint.h>
/*Unit tests for src/abox.c - build and run with: make -C tests check
  Files are created under tests/test_tmp/, which "make clean" removes.*/
#include <stdio.h>
#include <string.h>
#include "../src/abox.h"
#include "../src/abox_gamedb.h"
#include "../src/abox_update.h"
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

static void test_game_file_detection(void)
{
	CHECK(abox_is_game_file("Zarch.adf"));
	CHECK(abox_is_game_file("C:\\Games\\Lemmings.ADF"));
	CHECK(abox_is_game_file("/home/me/games/Chocks Away.apd"));
	CHECK(abox_is_game_file("disc.hfe"));
	CHECK(abox_is_game_file("disc.scp"));
	CHECK(!abox_is_game_file("disc.jfd"));          /*loader disabled upstream*/
	CHECK(!abox_is_game_file("My A3000"));          /*a config name*/
	CHECK(!abox_is_game_file("folder.adf/readme")); /*dot belongs to a folder*/
	CHECK(!abox_is_game_file("folder.adf\\readme"));
	CHECK(!abox_is_game_file("game."));
	CHECK(!abox_is_game_file(NULL));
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
	CHECK(abox_profile_default() == abox_profile_get(0));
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

static void test_zip(void)
{
	char out[ABOX_PATH_MAX], err[512], save[ABOX_PATH_MAX];
	uint8_t buf[256];

	CHECK(abox_is_zip_file("Game.ZIP"));
	CHECK(!abox_is_zip_file("Game.adf"));
	CHECK(abox_zip_contains_game("fixtures/stored.zip"));
	CHECK(abox_zip_contains_game("fixtures/deflated.zip"));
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
		CHECK(abox_scan_folder("fixtures", &list) == 4); /*stored, deflated, slip, corrupt*/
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
		CHECK(list.count == 4);
		CHECK(calls > 0);
		CHECK(abox_file_exists(cache));
		CHECK(file_contains(cache, "nogame.zip")); /*remembers zips without games too*/
		abox_game_list_free(&list);

		CHECK(abox_scan_folders(folders, 1, &list, NULL, NULL) == 0);
		CHECK(list.count == 4);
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
		CHECK(list.count == 5);
		abox_game_list_free(&list);

		CHECK(abox_scan_folders(folders, 1, &list, cancel_progress, NULL) == 1);
		abox_game_list_free(&list);
		remove(cache);
	}

	/*JFD only when opted in*/
	CHECK(!abox_is_game_file("x.jfd"));
	abox_experimental_jfd = 1;
	CHECK(abox_is_game_file("x.jfd"));
	abox_experimental_jfd = 0;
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
}

/*Builds a fake E-format root directory at 0x800 with the given entries.*/
static void fake_dir(uint8_t *img, size_t base, const char *const *names, const int *dirs, const int *types, int n, int old)
{
	int c;
	memcpy(img + base + 1, old ? "Hugo" : "Nick", 4);
	for (c = 0; c < n; c++)
	{
		uint8_t *e = img + base + 5 + c * 26;
		uint32_t load = types[c] >= 0 ? 0xfff00000u | ((uint32_t)types[c] << 8) : 0x8000;
		memset(e, 0x0d, 10);
		memcpy(e, names[c], strlen(names[c]));
		e[10] = load & 0xff; e[11] = (load >> 8) & 0xff; e[12] = (load >> 16) & 0xff; e[13] = load >> 24;
		if (old)
			e[3] |= dirs[c] ? 0x80 : 0;
		else
			e[25] = dirs[c] ? 0x08 : 0x03;
	}
}

static void test_boot_choice(void)
{
	static uint8_t img[0x3000];
	char name[16], cmd[64];

	/*The reported problem: a "!" text file sorting before the game*/
	{
		const char *n[] = { "!!ReadMe", "!Speedball", "!System" };
		int d[] = { 0, 1, 1 }, t[] = { 0xfff, 0xffd, 0xffd };
		memset(img, 0, sizeof(img));
		fake_dir(img, 0x800, n, d, t, 3, 0);
		CHECK(abox_adf_choose_boot(img, sizeof(img), name, sizeof(name)) == 1);
		CHECK(!strcmp(name, "!Speedball"));
	}
	/*A disc !Boot wins; resource folders are never run*/
	{
		const char *n[] = { "!Boot", "!Game" };
		int d[] = { 0, 1 }, t[] = { 0xfeb, 0xffd };
		memset(img, 0, sizeof(img));
		fake_dir(img, 0x800, n, d, t, 2, 0);
		CHECK(abox_adf_choose_boot(img, sizeof(img), name, sizeof(name)) == 1 && !strcmp(name, "!Boot"));
	}
	{
		const char *n[] = { "!Scrap", "!System", "Zarch" };
		int d[] = { 1, 1, 0 }, t[] = { 0xffd, 0xffd, 0xff8 };
		memset(img, 0, sizeof(img));
		fake_dir(img, 0x400, n, d, t, 3, 0); /*D format*/
		CHECK(abox_adf_choose_boot(img, sizeof(img), name, sizeof(name)) == 1 && !strcmp(name, "Zarch"));
	}
	{
		const char *n[] = { "ReadMe", "Data" };
		int d[] = { 0, 1 }, t[] = { 0xfff, -1 };
		memset(img, 0, sizeof(img));
		fake_dir(img, 0x200, n, d, t, 2, 1); /*L format: nothing runnable*/
		CHECK(abox_adf_choose_boot(img, sizeof(img), name, sizeof(name)) == 0);
	}
	memset(img, 0, sizeof(img));
	CHECK(abox_adf_choose_boot(img, sizeof(img), name, sizeof(name)) == -1);

	/*Commands written to the boot file*/
	{
		const char *n[] = { "!ReadMe", "!Chess3D" };
		int d[] = { 0, 1 }, t[] = { 0xfff, 0xffd };
		FILE *f;
		memset(img, 0, sizeof(img));
		fake_dir(img, 0x800, n, d, t, 2, 0);
		f = fopen("test_tmp/boot.adf", "wb");
		CHECK(f != NULL);
		if (f) { fwrite(img, 1, sizeof(img), f); fclose(f); }
		abox_autoboot_command("test_tmp/boot.adf", cmd, sizeof(cmd));
		CHECK(!strcmp(cmd, "desktop filer_run adfs::0.$.!Chess3D"));
		abox_autoboot_command("test_tmp/boot.hfe", cmd, sizeof(cmd));
		CHECK(!strcmp(cmd, ABOX_BOOT_COMMAND));
	}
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
	st.screen = ABOX_SCREEN_INTEGER;
	st.monitor = 1;
	st.fullscreen = 0;
	strcpy(st.profile, "a5000");
	CHECK(abox_settings_save(&st) == 0);
	memset(&st, 0, sizeof(st));
	CHECK(abox_settings_load(&st) == 0);
	CHECK(st.screen == ABOX_SCREEN_INTEGER && st.monitor == 1 && st.fullscreen == 0 && !strcmp(st.profile, "a5000"));
	abox_user_path(path, sizeof(path), "settings.cfg");
	CHECK(file_contains(path, "screen = integer"));
	CHECK(file_contains(path, "monitor = 2")); /*1-based in the file*/
	CHECK(abox_screen_mode_from_name("4:3") == ABOX_SCREEN_43);
	CHECK(abox_screen_mode_from_name("STRETCH") == ABOX_SCREEN_STRETCH);
	CHECK(abox_screen_mode_from_name("wide") == -1);

	/*Controller layouts*/
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	CHECK(!strcmp(c.action[ABOX_PAD_A], "Space"));
	CHECK(!strcmp(c.action[ABOX_PAD_UP], "Up"));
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
	abox_title_key("Zarch Disc 1.adf", key, sizeof(key));
	CHECK(!strcmp(key, "zarch"));
	abox_title_key("Lemmings 2 - The Tribes [!].adf", key, sizeof(key));
	CHECK(!strcmp(key, "lemmings2thetribes"));

	/*The real database file*/
	CHECK(abox_init_user_dir("test_tmp/dbprog/") == 0);
	CHECK(abox_gamedb_load_all("fixtures/prog/") >= 5);
	CHECK(abox_gamedb_find("star-fighter-3000") >= 0);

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
		const char *n[] = { "!ReadMe", "!Chess3D", "!System" };
		int d[] = { 0, 1, 1 }, t[] = { 0xfff, 0xffd, 0xffd };
		fake_dir(img, 0x800, n, d, t, 3, 0);
		abox_disc_fingerprint_data(img, sizeof(img), "my_favourite_game.adf", &info);
		CHECK(info.name_count == 3);
		e = abox_gamedb_identify(&info, &how);
		CHECK(e == abox_gamedb_find("chess-3d") && how == ABOX_MATCH_DISC);
		CHECK(!strcmp(abox_gamedb_boot_run(e), "!Chess3D"));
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

int main(void)
{
	CHECK(abox_mkdir_p("test_tmp") == 0);
	test_game_file_detection();
	test_display_name();
	test_program_dir();
	test_profiles();
	test_user_dir_and_saves();
	test_library();
	test_autoboot();
	test_zip();
	test_rom_import();
	test_boot_choice();
	test_settings_and_controls();
	test_gamedb();
	test_gamedb_update();
	test_write_config();
	if (failures)
	{
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("All %s tests passed\n", ABOX_NAME);
	return 0;
}
