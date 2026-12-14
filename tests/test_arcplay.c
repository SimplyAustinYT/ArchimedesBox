/*Unit tests for src/arcplay.c - build and run with: make -C tests*/
#include <stdio.h>
#include <string.h>
#include "../src/arcplay.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void test_game_file_detection(void)
{
	CHECK(arcplay_is_game_file("Zarch.adf"));
	CHECK(arcplay_is_game_file("C:\\Games\\Lemmings.ADF"));
	CHECK(arcplay_is_game_file("/home/me/games/Chocks Away.apd"));
	CHECK(arcplay_is_game_file("disc.hfe"));
	CHECK(arcplay_is_game_file("disc.scp"));
	CHECK(!arcplay_is_game_file("disc.jfd"));          /*loader disabled upstream*/
	CHECK(!arcplay_is_game_file("My A3000"));          /*a config name*/
	CHECK(!arcplay_is_game_file("folder.adf/readme")); /*dot belongs to a folder*/
	CHECK(!arcplay_is_game_file("game."));
	CHECK(!arcplay_is_game_file(NULL));
}

static void test_profiles(void)
{
	int c;

	CHECK(arcplay_profile_count() >= 1);
	CHECK(arcplay_profile_default() == arcplay_profile_get(0));
	CHECK(arcplay_profile_find("a5000") != NULL);
	CHECK(arcplay_profile_find("nope") == NULL);
	CHECK(arcplay_profile_get(-1) == NULL);
	CHECK(arcplay_profile_get(arcplay_profile_count()) == NULL);
	for (c = 0; c < arcplay_profile_count(); c++)
	{
		const arcplay_profile_t *p = arcplay_profile_get(c);
		CHECK(strlen(p->machine) < 7); /*Arculator's machine[] is char[7]*/
		CHECK(p->mem_size_kb >= 512);
		CHECK(arcplay_profile_find(p->id) == p); /*ids are unique*/
	}
}

static int file_contains(const char *fn, const char *text)
{
	char buf[4096];
	size_t n;
	FILE *f = fopen(fn, "r"); /*text mode: Windows writes CRLF*/
	if (!f)
		return 0;
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[n] = 0;
	return strstr(buf, text) != NULL;
}

static void test_write_config(void)
{
	char err[512];
	char long_path[400];
	const char *cfg = "test_launch.cfg";
	const arcplay_profile_t *p = arcplay_profile_find("a3010");

	err[0] = 0;
	CHECK(arcplay_write_launch_config(p, "C:\\Games\\Zarch.adf", cfg, err, sizeof(err)) == 0);
	CHECK(file_contains(cfg, "machine = a3010\n"));
	CHECK(file_contains(cfg, "disc_name_0 = C:\\Games\\Zarch.adf\n"));
	CHECK(file_contains(cfg, "rom_set = riscos311\n"));
	CHECK(file_contains(cfg, "joystick_if = a3010\n"));
	CHECK(file_contains(cfg, "support_rom_enabled = 1\n"));
	CHECK(!file_contains(cfg, "podule_0"));

	memset(long_path, 'x', sizeof(long_path) - 1);
	long_path[sizeof(long_path) - 1] = 0;
	CHECK(arcplay_write_launch_config(p, long_path, cfg, err, sizeof(err)) == -1);
	CHECK(strstr(err, "too long") != NULL);

	CHECK(arcplay_write_launch_config(p, "bad\nname.adf", cfg, err, sizeof(err)) == -1);
	CHECK(arcplay_write_launch_config(p, "ok.adf", "no_such_dir/x.cfg", err, sizeof(err)) == -1);
	remove(cfg);
}

int main(void)
{
	test_game_file_detection();
	test_profiles();
	test_write_config();
	if (failures)
	{
		printf("%d check(s) failed\n", failures);
		return 1;
	}
	printf("All ArcPlay tests passed\n");
	return 0;
}
