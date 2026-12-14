/*ArcPlay - game-first launcher layer for Arculator
  Licensed under GPL v2.0, see COPYING.

  This module holds everything ArcPlay adds on top of Arculator's emulator
  core that does not depend on wxWidgets, so it can be unit-tested on its own
  (see tests/test_arcplay.c).*/

#ifndef __ARCPLAY_H__
#define __ARCPLAY_H__

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ARCPLAY_VERSION "0.1.0-dev"

/*Name of the machine configuration ArcPlay generates for a quick launch.
  It is written to configs/<name>.cfg next to the executable.*/
#define ARCPLAY_QUICK_CONFIG_NAME "ArcPlay Quick Launch"

/*Arculator's config parser reads lines of at most 255 characters, so a
  "disc_name_0 = <path>" line must stay below that.*/
#define ARCPLAY_MAX_GAME_PATH 230

typedef struct arcplay_profile_t
{
	const char *id;          /*Used on the command line: --profile=<id>*/
	const char *label;       /*Shown to the user*/
	const char *machine;     /*Arculator preset config name, e.g. "a3000"*/
	int cpu_type;            /*Arculator CPU enum (0 = ARM2, 1 = ARM250, 3 = ARM3 25MHz)*/
	int memc_type;           /*Arculator MEMC enum (0 = MEMC1, 1 = MEMC1a 8MHz, 2 = MEMC1a 12MHz)*/
	int fpu_type;            /*0 for ARM3 machines, 1 otherwise (matches the config dialog)*/
	int mem_size_kb;
	const char *rom_set;     /*Folder name under roms/, e.g. "riscos311"*/
	int fdc_type;            /*0 = old IO (WD1770), 1 = new IO (82C711)*/
	int st506_present;
	const char *monitor_type;
	const char *joystick_if; /*"" for none, or "a3010", "gamespad", "rtfm", "serial_port"*/
} arcplay_profile_t;

/*Set when ArcPlay launched straight into a game. Closing the emulator then
  quits the program instead of returning to Arculator's config picker.*/
extern int arcplay_quick_launch;

int arcplay_profile_count(void);
const arcplay_profile_t *arcplay_profile_get(int index);
/*Returns NULL if no profile has that id.*/
const arcplay_profile_t *arcplay_profile_find(const char *id);
const arcplay_profile_t *arcplay_profile_default(void);

/*Returns 1 if the path ends in a disc image extension Arculator can load.*/
int arcplay_is_game_file(const char *path);

/*Returns 1 if path names an existing regular file.*/
int arcplay_file_exists(const char *path);

/*Writes an Arculator machine config that boots the given profile with the
  game in drive 0. Returns 0 on success; on failure returns -1 and writes a
  user-facing explanation into err.*/
int arcplay_write_launch_config(const arcplay_profile_t *profile, const char *game_path,
				const char *cfg_path, char *err, size_t err_size);

#ifdef __cplusplus
}
#endif

#endif /*__ARCPLAY_H__*/
