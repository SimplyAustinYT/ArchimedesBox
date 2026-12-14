/*Unit tests for src/abox.c - build and run with: make -C tests check
  Files are created under tests/test_tmp/, which "make clean" removes.*/
#include <stdio.h>
#include <string.h>
#include "../src/abox.h"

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
	CHECK(abox_prepare_autoboot(a3000, "../", err, sizeof(err)) == 0);
	abox_user_path(path, sizeof(path), "cmos/a3000-autoboot.riscos3_old.cmos.bin");
	CHECK(read_bytes(path, cmos, 256) == 0);
	CHECK(cmos[69] == 153 && (cmos[80] & 0x10) && abox_cmos_checksum(cmos) == cmos[63]);
	abox_user_path(path, sizeof(path), "hostfs/!Boot,feb");
	CHECK(file_contains(path, "desktop filer_run adfs::0.$.!*"));

	/*A profile's own saved CMOS is used as the base when it exists*/
	def[abox_cmos_physical(10)] ^= 0x01; /*change an unrelated setting*/
	abox_user_path(path, sizeof(path), "cmos/a3000.riscos3_old.cmos.bin");
	{
		FILE *f = fopen(path, "wb");
		CHECK(f != NULL);
		if (f) { fwrite(def, 1, 256, f); fclose(f); }
	}
	CHECK(abox_prepare_autoboot(a3000, "../", err, sizeof(err)) == 0);
	abox_user_path(path, sizeof(path), "cmos/a3000-autoboot.riscos3_old.cmos.bin");
	CHECK(read_bytes(path, cmos, 256) == 0);
	CHECK(cmos[abox_cmos_physical(10)] == def[abox_cmos_physical(10)]);
	CHECK(abox_cmos_checksum(cmos) == cmos[63]);

	/*Unsupported OS and missing defaults fail cleanly*/
	CHECK(abox_prepare_autoboot(abox_profile_find("a310-arthur"), "../", err, sizeof(err)) == -1);
	CHECK(abox_prepare_autoboot(a5000, "no_such_dir/", err, sizeof(err)) == -1);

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
	test_write_config();
	if (failures)
	{
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("All %s tests passed\n", ABOX_NAME);
	return 0;
}
