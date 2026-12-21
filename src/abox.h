/*Archimedes' Box - game-first front end for the Arculator emulator core
  Licensed under GPL v2.0, see COPYING.

  This module holds everything Archimedes' Box adds on top of Arculator that
  does not depend on wxWidgets or SDL: machine profiles, game-file detection,
  the user-data folder, protected save copies, the game library and the
  launch-config writer. It is unit-tested on its own (tests/test_abox.c).*/

#ifndef __ABOX_H__
#define __ABOX_H__

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ABOX_NAME     "Archimedes' Box"
/*Layout sharing relay ("" until one is running: the GitHub form is used)*/
#define ABOX_SHARE_URL ""
#define ABOX_SHARE_FORM_URL "https://github.com/SimplyAustinYT/archimedes-gamedb/issues/new?template=layout.yml"
#define ABOX_VERSION  "0.2.0-dev"

/*Arculator's config parser reads lines of at most 255 characters, so a
  "disc_name_0 = <path>" line must stay below that.*/
#define ABOX_MAX_GAME_PATH 230
#define ABOX_PATH_MAX      512

#ifdef _WIN32
#define ABOX_SEP '\\'
#else
#define ABOX_SEP '/'
#endif

/* ---------------------------------------------------------------- profiles */

typedef struct abox_profile_t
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
} abox_profile_t;

int abox_profile_count(void);
const abox_profile_t *abox_profile_get(int index);
const abox_profile_t *abox_profile_find(const char *id); /*NULL if unknown*/
const abox_profile_t *abox_profile_default(void);

/* ----------------------------------------------------------- launch state */

typedef enum
{
	ABOX_LAUNCH_NONE = 0,  /*Classic Arculator configuration*/
	ABOX_LAUNCH_DIRECT,    /*Game given on the command line / by a front end*/
	ABOX_LAUNCH_LIBRARY    /*Game picked in the built-in library*/
} abox_launch_mode_t;

/*How the running game was started. Direct launches quit when the game is
  closed (what front ends expect); library launches return to the library.*/
extern abox_launch_mode_t abox_launch_mode;
/*Set by --fullscreen (or the library's fullscreen option).*/
extern int abox_start_fullscreen;
/*Profile of the running game; used to name its CMOS file.*/
extern const abox_profile_t *abox_active_profile;

/* ---------------------------------------------------------------- auto-boot */

/*Auto-boot makes RISC OS start the game by itself: the machine's CMOS is set
  to boot from HostFS, and user/hostfs/!Boot runs the game on the floppy:
  the disc's own !Boot, or else its application, chosen by reading the
  disc's directory (see abox_adf_choose_boot). The HostFS-boot method is the
  one used by Archimedes Live (archi.medes.live) and kieranhj/arculator-libretro.
  It needs RISC OS 3, whose extension ROM provides HostFS.*/
#define ABOX_BOOT_COMMAND "desktop filer_run adfs::0.$.!*" /*fallback for non-ADF discs*/
#define ABOX_BOOT_MARKER "| Archimedes' Box auto-start (rewritten for each game)"
#define ABOX_DEFAULT_BOOT_FF_MS 15000

extern int abox_autoboot;          /*User setting: try to auto-boot (default on)*/
extern int abox_autoboot_active;   /*Auto-boot is set up for the running game*/
extern int abox_boot_ff_ms;        /*Fast-forward this long after an auto-boot launch*/

int abox_profile_can_autoboot(const abox_profile_t *profile);
/*Arculator's CMOS set name for a profile ("riscos3_old"/"riscos3_new"), or
  NULL for operating systems auto-boot doesn't support.*/
const char *abox_cmos_set_name(const abox_profile_t *profile);

/*CMOS helpers. Arculator's cmos.bin is the chip's 256 bytes by physical
  address; RISC OS uses logical locations (PRM 5a, CMOS allocation):
  logical 0x00-0xBF are physical 0x40-0xFF, logical 0xC0-0xEF are 0x10-0x3F.
  RISC OS 3 checks a checksum at logical 0xEF: the low byte of 1 + the sum of
  logical 0x00-0xEE. If it is wrong the settings are ignored.*/
int abox_cmos_physical(int logical);
uint8_t abox_cmos_checksum(const uint8_t cmos[256]);
/*Sets FileSystem to HostFS (153) and the Boot flag, and fixes the checksum.*/
void abox_cmos_enable_hostfs_boot(uint8_t cmos[256]);

/*Writes the auto-boot CMOS (derived from the profile's normal CMOS in
  user/cmos, or Arculator's default in <program>/cmos/<set>/cmos.bin) to
  user/cmos/<profile>-autoboot.<set>.cmos.bin, and user/hostfs/!Boot,feb.
  Returns 0 on success; -1 with a message if it can't (the game then starts
  normally, at the desktop).*/
int abox_prepare_autoboot(const abox_profile_t *profile, const char *program_dir,
			  const char *disc_path, char *err, size_t err_size);
/*How a disc is started (see abox_adfs.c), the way a real Archimedes would*/
enum
{
	ABOX_BOOT_UNKNOWN = -1, /*not a readable ADFS floppy*/
	ABOX_BOOT_SHOW = 0,     /*nothing to run: open the disc in the desktop*/
	ABOX_BOOT_DISC,         /*Shift-Break: the disc's boot option and !Boot*/
	ABOX_BOOT_APP,          /*run an application from the desktop*/
	ABOX_BOOT_PROGRAM       /*run a program from the command line*/
};
typedef struct abox_boot_plan_t
{
	int kind;
	char path[96];   /*relative to the disc's root, "." separated*/
	int boot_option; /*the disc's *Opt 4 setting*/
	int disc_format; /*'L', 'D', 'E' or 0*/
} abox_boot_plan_t;
int abox_adf_boot_plan(const uint8_t *data, size_t size, abox_boot_plan_t *plan);
int abox_ro2_start_line(const char *disc_path, char *out, size_t size);
/*types text into the emulated keyboard after delay_ms: "\f" is F12, "\r" Return*/
void abox_autotype_start(const char *text, int delay_ms);
/*A JFD disc (raw or gzipped) laid out as a plain 800K/1.6MB ADFS image, so
  its catalogue can be read before it starts. Returns a malloc'd buffer and
  its size, or NULL if it isn't a standard ADFS disc (abox_gamedb.c).*/
uint8_t *abox_jfd_to_adf(const uint8_t *data, size_t size, size_t *out_size);
/*The start-up file a JFD disc carries for JASPP's ADFFS (how the disc is
  meant to be started: patches for its protection, memory settings...),
  rewritten for this machine: ADFFS's IF lines decided (os_version as
  ADFFS gives it, &31100 for RISC OS 3.11; no ARM3 JIT, so its JIT-only
  lines are left out), its own commands left out or swapped for RISC OS
  ones, and lines that load ADFFS's own files left out. Returns the
  length written to out, or 0 if the disc has none.*/
size_t abox_jfd_boot_obey(const uint8_t *data, size_t size, int os_version, char *out, size_t out_size);
/*Does a "."-separated path exist on the disc? 0 no, 1 file, 2 directory,
  -1 can't tell*/
int abox_adf_path_exists(const uint8_t *data, size_t size, const char *path);
/*A file's filetype on a disc (0-&FFF), -2 for a folder, -1 if not there or untyped*/
int abox_adf_file_type(const uint8_t *data, size_t size, const char *path);
/*Older interface: what the plan runs (1), nothing (0), unreadable (-1)*/
int abox_adf_choose_boot(const uint8_t *data, size_t size, char *name, size_t name_size);
/*The auto-boot commands (Obey lines, LF separated) for a disc*/
void abox_autoboot_command(const char *disc_path, char *cmd, size_t size);
/*Games installed to the emulated hard disc. Each game has a folder on
  HostFS (user/hostfs/Games/<abox_install_name>). If an application is in
  it, auto-boot runs that instead of the floppy. If the game needs installing
  (abox_install_wanted, from the game database) and isn't yet, auto-boot
  opens that folder next to the disc's installer, so installing is one drag.*/
extern char abox_install_name[16];
/*How a game installs: by dragging it in the desktop (Wolfenstein 3D), or
  by copying every one of its discs into the folder ("install": "discs":
  games split over several discs that join up on the hard disc)*/
enum { ABOX_INSTALL_DRAG = 1, ABOX_INSTALL_FROM_DISCS = 2 };
extern int abox_install_wanted;
/*Copies the running game's discs (abox_discs) into its HostFS folder.
  Returns the number of files copied, or -1.*/
int abox_install_from_discs(void);
/*Unpacks an archive of application folders into the game's hard disc
  folder (HostFS:$.Games.<name>); returns the files written or -1*/
int abox_install_from_archive(const char *archive, char *err, size_t err_size);
void abox_install_name_for(const char *title, char *out, size_t size);
/*Makes the hard disc folder name (abox_install_name, from
  abox_install_name_for) belong to one copy of a game: two games with the
  same first ten letters (Darren Salt's and M Edwards' Manic Miner) get
  ManicMiner and ManicMine2 instead of sharing a folder, where the second
  ran the first's program. key names the copy (its checksum); app is the
  game's own !App if known ("" if not). Remembered in user/installs.txt.*/
void abox_install_name_claim(const char *key, const char *app);
/*Another program the game needs running beside it (requires.programs):
  found in the library by its database id, unpacked into its own hard disc
  folder the first time, and "seen" by the Filer (Filer_Boot) before the
  game starts, as when it sat on the same hard disc: the game then starts
  it itself (Minerva's games run <Banker$Dir>.!Run). Returns 0 if it's
  ready, -1 if the library doesn't have it (or it couldn't be unpacked).*/
int abox_companion_prepare(const char *id, const char *title);
void abox_companion_clear(void);
extern char abox_companion_lines[512]; /*the AboxStart lines for them*/
/*The installed application's name in the game's HostFS folder, or ""*/
extern int abox_app_name_max;
int abox_installed_app(char *app, size_t size);
/*If set (from the game database), auto-boot runs this application instead,
  when it exists on the disc.*/
extern char abox_boot_run_override[96];
/*Modules from the player's !System to load before the game starts (the
  database's "boot": {"load_modules": ["BASIC"]}), comma separated: a game
  written for a later RISC OS (Tank Duel's GCOL r,g,b needs the newer BASIC
  that RISC OS Open's !System has), as a real machine's !Boot would load*/
extern char abox_boot_load_modules[256];
extern int abox_boot_wimp_mode; /*desktop mode to change to before the game starts, -1 none*/
extern int abox_boot_multisync; /*configure a multisync monitor (VGA modes 25-28) for this game*/
/*The library's choice for a magazine disc or collection, for the next start
  only: "*disc" opens the disc on the desktop, else a program on it to run
  ("!Gyrinus"); "" for the usual start*/
extern char abox_launch_choice[96];
/*What the game database knows about the copy being played, for the in-game
  menu's "About this copy" (lines of text; empty when nothing is known)*/
/*The game's own instructions (its !Help or ReadMe on the disc), wrapped
  for the in-game menu's Instructions page. Filled when a game starts.*/
#define ABOX_HELP_LINES 400
#define ABOX_HELP_WIDTH 64
extern char abox_help_text[ABOX_HELP_LINES][ABOX_HELP_WIDTH + 1];
extern int abox_help_count;
extern char abox_help_file[64]; /*where it came from ("!Game.!Help")*/
/*Reads the instructions from the disc that is starting (after
  abox_autoboot_command). Returns the number of lines.*/
int abox_read_disc_instructions(void);
#define ABOX_COPY_LINES 8
extern char abox_copy_about[ABOX_COPY_LINES][72];
/*Expansion cards (Arculator podules)*/
extern char abox_card[32];
/*--card on the command line: the card for this run, over the game's own choice*/
extern char abox_cmdline_card[32];
int abox_card_count(void);
const char *abox_card_id(int i);
const char *abox_card_label(int i);
const char *abox_card_rom(int i);
const char *abox_card_dir(int i); /*its folder in podules/*/
int abox_card_find(const char *id);
int abox_card_installed(const char *program_dir, int i);
/*CD-ROM images (.iso, .cdr) and the cards that read them*/
int abox_is_cd_image(const char *path);
int abox_cue_bin(const char *cue, char *bin, size_t len); /*the .bin a .cue names*/
/*Card ROM checks (CD-ROM cards)*/
#define ABOX_CARD_ROM_OK       0
#define ABOX_CARD_ROM_MISSING  1
#define ABOX_CARD_ROM_BAD_DUMP 2 /*every other 2K page repeated: half the ROM lost*/
#define ABOX_CARD_ROM_NOT_CD   3 /*no CDFS in it*/
int abox_card_rom_check(const char *path);
int abox_card_cd_rom(const char *program_dir, int i, char *rom, size_t rom_size);
/*Install a dropped CD-ROM card ROM: 1 installed, 0 not a CD card ROM, -1 unusable*/
int abox_card_rom_import(const char *program_dir, const char *path, char *report, size_t size);
int abox_card_is_cd(const char *id);
const char *abox_cd_card(const char *program_dir, const char *wanted);
void abox_cd_card_needed(char *out, size_t size);
const char *abox_card_for_game(const char *player_choice, const char *db_card);
extern int abox_rma_kb;
int abox_gamedb_drives(int i); /*2 if the game wants its second disc in drive 1*/
int abox_gamedb_write_protect(int i); /*1 if the game wants its discs write-protected*/
extern int abox_write_protect; /*set per launch: the game's discs go in write-protected (not its save disc)*/
extern int abox_two_drives; /*set per launch: put the set's next disc in drive 1*/
extern int abox_sprite_kb; /*game database: system sprite area to reserve, in KB*/ /*game database: module area to reserve, in KB*/
extern int abox_no_icon_click; /*game database: don't click the icon-bar icon*/
extern int abox_no_jfd_obey;   /*start JFDs the usual way, not with their own start-up file*/
extern int abox_jfd_startup;   /*game database: start this JFD with its own start-up file*/
extern int abox_os_version;    /*the ROM's RISC OS version as ADFFS gives it (&31100)*/
int abox_write_click_helper(const char *path, const char *app);
/*If set (from the game database), auto-boot runs these start-up lines from
  the desktop instead (one per line, each passed abox_boot_line_ok), for
  games that wait for a click on their icon bar icon.*/
extern char abox_boot_commands[1024];
/*1 if a database start-up line is one of the few safe kinds: Set or SetEval
  of a game variable, or Run, Filer_Run or Filer_Boot of something on the
  floppy (adfs::0.$.) or under a path variable set to the floppy by an
  earlier line. paths holds those variables' names, separated by spaces.*/
int abox_boot_line_ok(const char *line, char *paths, size_t paths_size);
/*A disc image's name (what FileCore asks for when it wants that disc). 0 if found.*/
int abox_adf_disc_name(const uint8_t *data, size_t size, char out[11]);
/*A file's contents from a disc image by path ("!Game.!Run"); length or -1*/
long abox_adf_read_file(const uint8_t *data, size_t size, const char *path, char *out, size_t max);
/*Before a game starts: the modules its !Run loads from the RISC OS System
  resources (System:Modules...) that neither the ROM (at the version it
  asks for), the disc's own !System nor the player's !System has.
  rom_dir is the machine's ROM folder. Comma-separated in out; returns how
  many.*/
int abox_run_file_missing_modules(const char *rom_dir, char *out, size_t size);
/*The modules in a RISC OS ROM and their versions, read from their help
  strings ("SharedCLibrary\t3.75 (05 Jun 92)"): the version of title, or
  -1 if the ROM hasn't got it. Version as hundredths (3.75 = 375).*/
int abox_rom_module_version(const uint8_t *rom, size_t size, const char *title);
/*The same for a disc image file (ADF, ADL or JFD). 0 if found.*/
int abox_disc_file_name(const char *path, char out[11]);
int abox_adf_root_names(const uint8_t *data, size_t size, char names[][11], int max);
/*Copies everything on an L, D or E format floppy into dest_dir (made if
  needed), as HostFS stores files (",xxx" filetypes). Folders that are there
  already are merged into, so the halves of a split game join up. Returns
  the number of files copied, or -1.*/
int abox_adf_extract(const uint8_t *data, size_t size, const char *dest_dir);
/*A BBC Micro DFS disc (.ssd, or side 0 of a .dsd when dsd is set) as an
  ADFS L-format .adl (655360 bytes, written to adl) that !65Host, Acorn's
  BBC Micro emulator, can read, with a !PlayBBC application that starts it
  on the disc. Returns the sectors used, or -1 if it isn't a DFS disc.*/
int abox_bbc_disc_to_adl(const uint8_t *disc, size_t size, int dsd, uint8_t *adl);
/*Mends new-format (E and F) directories that FileCore would call "Broken
  directory": a sequence number or check byte that doesn't match, as left
  by a write that stopped half way. Returns how many it mended.*/
int abox_adf_repair_dirs(uint8_t *data, size_t size);
/*A disc holding only a Spark or ArcFS archive: its data (to free), name
  and length; NULL otherwise*/
uint8_t *abox_adf_lone_archive(const uint8_t *data, size_t size, char name[11], size_t *length);
/*If the disc at disc_path holds only an archive of applications, writes it
  to the game's save folder and gives its path (played like any application
  archive); 0 if it did*/
int abox_disc_archive(const char *disc_path, char *out, size_t out_size);
/*Removes user/hostfs/!Boot,feb if (and only if) Archimedes' Box wrote it.*/
void abox_remove_autoboot_file(void);

/* ------------------------------------------------------------- fast-forward */

/*While positive, the emulator runs flat out with sound and video skipped.
  Each 10 ms emulation slice counts it down (see arc_run in main.c).*/
extern volatile int abox_turbo_ms;
void abox_turbo_tick(void);

/*Fast loading: while the floppy motor is on, the emulator also runs flat out,
  so games load in seconds instead of at real 1990s floppy speed. Each
  spin-up may fast-forward at most ABOX_FAST_LOAD_MAX_MS of emulated time,
  so a game that leaves the motor running can't stay sped up. On by default
  for Archimedes' Box launches; --no-fast-load turns it off.*/
#define ABOX_FAST_LOAD_MAX_MS 60000
extern int abox_fast_load;
extern int abox_cli_fast_load; /*--fast-load / --no-fast-load given for this run (1/0), else -1*/
void abox_disc_motor_changed(int on); /*called by disc.c*/
/*The other slow drives count too: a hard disc image (IDE or ST506) and a
  CD (its CD_ReadData SWI). Each read keeps the drive "busy" for a moment;
  a new burst after a pause gets a fresh fast-load allowance, as a floppy
  spin-up does. (HostFS, the program's own folder, reads at PC speed
  already, so it doesn't need it.)*/
enum { ABOX_DRIVE_FLOPPY = 1, ABOX_DRIVE_HARD_DISC, ABOX_DRIVE_CD };
void abox_drive_activity(int drive);
int abox_load_drive(void); /*which drive the current load is from*/

/*Fast loading per game: Always (start-up and every disc load), Start-up
  only (past RISC OS starting, then real speed, so loading music and
  animations play as written), or Off. Chosen in the in-game menu and kept
  in user/games/<layout key>.cfg; the game database can suggest one; the
  library's "Fast loading" box is the default (ticked = Always, else
  Start-up only).*/
enum { ABOX_FAST_DEFAULT = -1, ABOX_FAST_OFF = 0, ABOX_FAST_STARTUP, ABOX_FAST_ALWAYS };
extern int abox_game_fast_mode; /*for the running game*/
int abox_game_fast_load_get(const char *key);           /*ABOX_FAST_DEFAULT if not set*/
int abox_game_fast_load_set(const char *key, int mode);
/*Any per-game setting (user/games/<key>.cfg). get: 0 if set. set: ""/NULL removes it.*/
int abox_game_setting_get(const char *key, const char *setting, char *out, size_t size);
int abox_game_setting_set(const char *key, const char *setting, const char *value);
/*Which machine a game runs on. In order: the player's choice for the game
  (unless "auto" or unknown), the game database's suggestion, the A3010 when
  the game's controls use the A3010 joystick port (only that machine has
  one), else the standard machine. *why says which, for messages.*/
enum { ABOX_MACHINE_WHY_PLAYER, ABOX_MACHINE_WHY_DATABASE, ABOX_MACHINE_WHY_JOYSTICK, ABOX_MACHINE_WHY_STANDARD };
const abox_profile_t *abox_game_profile(const char *player_choice, const char *db_machine, int uses_a3010_port, int *why);
const char *abox_fast_mode_name(int mode);              /*"always", "startup", "off"*/
int abox_fast_mode_from_name(const char *name);         /*ABOX_FAST_DEFAULT if unknown*/

typedef enum abox_turbo_state_t
{
	ABOX_TURBO_OFF = 0,
	ABOX_TURBO_STARTING, /*auto-boot fast-forward*/
	ABOX_TURBO_LOADING   /*fast floppy loading*/
} abox_turbo_state_t;
abox_turbo_state_t abox_turbo_state(void);
int abox_drive_busy(void); /*a drive running or used in the last moment*/
#define abox_turbo_active() (abox_turbo_state() != ABOX_TURBO_OFF)
/*0..1000 for the start-up progress bar.*/
int abox_turbo_progress(void);

/* ------------------------------------------------- settings and controls */

/*Fullscreen picture shapes; the values match Arculator's FULLSCR_SCALE_*.*/
enum
{
	ABOX_SCREEN_STRETCH = 0, /*fill the screen*/
	ABOX_SCREEN_43,          /*4:3, as on a monitor of the time (default)*/
	ABOX_SCREEN_SQUARE,      /*square pixels*/
	ABOX_SCREEN_INTEGER,     /*sharp, whole-number scaling*/
	ABOX_SCREEN_COUNT
};

typedef struct abox_settings_t
{
	char profile[32];
	int fullscreen, autoboot, fast_load;
	int screen;     /*ABOX_SCREEN_*/
	int monitor;    /*-1 automatic, else 0-based monitor number*/
	int smoothing;  /*linear filtering*/
	int vsync;      /*wait for the display refresh (no tearing, may add a little lag)*/
	int borderless; /*game window without its frame, title bar and menu (not in fullscreen)*/
	int ui_scale;   /*the windows' pixel size: 0 = automatic, else 1-4 screen pixels per RISC OS pixel*/
	char shader[96]; /*slang preset file in the shaders folder; "" = none*/
	int bezel_on;      /*draw a bezel picture around the game*/
	int rewind;        /*keep the last 30 s in memory: Select + LB rewinds*/
	char bezel[96];    /*the picture: a PNG in the bezels folder*/
	int update_gamedb; /*fetch signed game database updates at start-up (used from the next start)*/
	int check_updates; /*say once when a newer build of the program is ready to download*/
	int share_auto;    /*share a game's controller layout when it's saved (opt-in)*/
	int ask_reports;   /*after a game, ask how it ran, to send to the game database (opt-in)*/
	char share_url[256]; /*layout relay; "" = use the GitHub form*/
	/*Controller layouts (on by default): the controller presses the game's
	  keys and moves its mouse, by the layout made for each game. Off: it
	  only works as the game's emulated joystick (where the game has one),
	  through Arculator's own joystick mapping - for playing with keyboard,
	  mouse and a real joystick at a desk.*/
	int pad_layouts;
} abox_settings_t;

extern abox_settings_t abox_settings; /*user/settings.cfg*/
extern char abox_bezel_for_game[96]; /*a machine's own bezel for this game ("BBC Micro.png"), or ""*/

/*Bezels: PNG pictures in the program's bezels folder, drawn stretched to
  the whole screen with the game in their see-through middle*/
#define ABOX_MAX_BEZELS 64
void abox_bezel_folder(char *out, size_t size);
int abox_bezel_list(char names[][96], int max); /*file names, sorted*/
/*Command-line choices for this run only (a front end's --screen, --shader,
  --windowed...): abox_settings_keep holds the saved values of the settings
  named in abox_settings_keep_mask, and saving writes those instead, so a
  front end's options never change the player's own settings.*/
enum { ABOX_KEEP_FULLSCREEN = 1, ABOX_KEEP_SCREEN = 2, ABOX_KEEP_MONITOR = 4, ABOX_KEEP_SHADER = 8,
       ABOX_KEEP_PAD_LAYOUTS = 16, ABOX_KEEP_FAST_LOAD = 32, ABOX_KEEP_AUTOBOOT = 64,
       ABOX_KEEP_BEZEL = 128 };
extern abox_settings_t abox_settings_keep;
extern int abox_settings_keep_mask;
void abox_settings_defaults(abox_settings_t *s);
int abox_settings_load(abox_settings_t *s);
int abox_settings_save(const abox_settings_t *s);
const char *abox_screen_mode_name(int mode);   /*file name: "4:3"*/
const char *abox_screen_mode_label(int mode);  /*for menus*/
int abox_screen_mode_from_name(const char *name);

/*Controller buttons. 0-14 are SDL_GameControllerButton values.*/
enum
{
	ABOX_PAD_A = 0, ABOX_PAD_B, ABOX_PAD_X, ABOX_PAD_Y,
	ABOX_PAD_SELECT, ABOX_PAD_GUIDE, ABOX_PAD_START,
	ABOX_PAD_L3, ABOX_PAD_R3, ABOX_PAD_LB, ABOX_PAD_RB,
	ABOX_PAD_UP, ABOX_PAD_DOWN, ABOX_PAD_LEFT, ABOX_PAD_RIGHT,
	ABOX_PAD_LT, ABOX_PAD_RT,
	/*right stick pushed up/down/left/right, when it isn't moving the mouse*/
	ABOX_PAD_RS_UP, ABOX_PAD_RS_DOWN, ABOX_PAD_RS_LEFT, ABOX_PAD_RS_RIGHT,
	ABOX_PAD_COUNT
};

/*What the controller drives: keyboard keys, or an emulated joystick
  interface (the value written as Arculator's joystick_if).*/
enum
{
	ABOX_CTRL_KEYS = 0, ABOX_CTRL_RTFM, ABOX_CTRL_SERIAL_PORT, ABOX_CTRL_A3010, ABOX_CTRL_GAMESPAD,
	ABOX_CTRL_MODE_COUNT
};

/*A controller layout. Each button's action is a key name (SDL scancode
  name, e.g. "Space", "Left Ctrl", "Z"), "Joy Up/Down/Left/Right",
  "Joy Fire 1/2", "Mouse Select/Menu/Adjust", or "" for nothing. Acorn key
  names (Shift, Ctrl, Alt, Copy, Break) are accepted too. One stick (the
  right one unless the layout says otherwise) moves the mouse; the other
  works like the d-pad.*/
enum { ABOX_MOUSE_STICK_RIGHT = 0, ABOX_MOUSE_STICK_LEFT, ABOX_MOUSE_STICK_NONE };
/*Pointer: the stick moves the pointer, faster the further it's pushed.
  Steering: where the stick is, is where the mouse is (from where it was
  when the stick was let go), springing back to the middle - for games
  steered or flown with the mouse (Zarch, E-Type). Like Steam Input's
  "mouse region" and MAME's absolute analogue controls.*/
enum { ABOX_MOUSE_STYLE_POINTER = 0, ABOX_MOUSE_STYLE_STEER };

typedef struct abox_controls_t
{
	int mode;         /*ABOX_CTRL_*/
	int mouse_speed;  /*1-10*/
	int mouse_stick;  /*ABOX_MOUSE_STICK_*: which stick moves the mouse*/
	int mouse_style;  /*ABOX_MOUSE_STYLE_*: how it moves it*/
	char action[ABOX_PAD_COUNT][32];
} abox_controls_t;

#define ABOX_GAME_ID_MAX 96
extern abox_controls_t abox_controls;            /*layout of the running game*/
/*Bigger machine on request: the running machine, and the one to start
  the game again on when it says it needs more memory or a screen mode
  the machine hasn't got (set by abox_game_error, "" if none)*/
extern char abox_machine_running[32];
extern int abox_machine_running_kb, abox_machine_running_ro3;
extern int abox_machine_retry_allowed; /*the player didn't choose the machine*/
extern char abox_machine_retry[32];
/*An error the game reported (OS_GenerateError, Wimp_ReportError): a
  machine too small for it asks for a restart on a bigger one*/
void abox_game_error(const char *text);
/*RISC OS System resources: whether a module ("ABCLib", "Toolbox.Toolbox")
  is in the player's !System (user/hostfs/!System), and the modules a game
  needs that aren't (comma-separated in out; returns how many)*/
int abox_system_module_present(const char *name);
int abox_system_modules_missing(int entry, char *out, size_t size);
/*A module the running game asked for from System: and didn't find ("" if none)*/
extern char abox_missing_module[40];
/*What an error message asks of the machine: "a5000", "a5000-8mb" or NULL*/
const char *abox_bigger_machine_for(const char *text, const char *running, int kb, int ro3);
extern char abox_current_game_id[ABOX_GAME_ID_MAX]; /*the running game's layout key, "" if none*/
/*Suggested controls: the keys a game checked while it ran (OS_Byte 129
  scans of one key, counted by the CPU), saved per game when it stops as
  user/games/<id>-keys.txt, most-checked first in the Controls window's
  names ("Z", "Return", "Left Shift"...).*/
extern unsigned abox_keys_read_count[128];
void abox_keys_read_reset(void);
int abox_keys_read_names(char names[][24], int max); /*most checked first; returns how many*/
void abox_keys_save(const char *game_id);
int abox_keys_load(const char *game_id, char names[][24], int max);
/*A layout from those keys: arrows or Z/X, O/P, Q/A pairs on the d-pad, the
  rest on A, B, X, Y and the shoulders. Fills c's actions; returns how many
  buttons it set.*/
int abox_keys_suggest(char names[][24], int n, abox_controls_t *c);

const char *abox_pad_button_name(int b);   /*file name, e.g. "lb"*/
const char *abox_pad_button_label(int b);  /*e.g. "Left bumper (LB / L1)"*/
int abox_pad_button_reserved(int b);       /*Select and Guide: not mappable*/
const char *abox_controls_mode_name(int m);
const char *abox_controls_mode_label(int m);
void abox_controls_defaults(abox_controls_t *c, int mode);
/*Loads user/controls/default.cfg, then the game's own file if it has one
  (returns 1 then, else 0). Missing files give the built-in defaults.*/
int abox_controls_load(abox_controls_t *c, const char *game_id);
/*Saves for a game, or as everyone's default when game_id is NULL.*/
int abox_controls_save(const abox_controls_t *c, const char *game_id);
int abox_controls_delete(const char *game_id);
/*A game's own layout by its layout key (moving one saved per file by
  earlier versions). Returns 1 if the game has its own, else 0 with the
  default layout in c.*/
int abox_controls_load_game(abox_controls_t *c, const char *layout_key, const char *file_id);

/*The layouts a running game can switch between from the in-game menu*/
enum { ABOX_LAYOUT_OWN, ABOX_LAYOUT_DATABASE, ABOX_LAYOUT_STANDARD, ABOX_LAYOUT_POINTCLICK, ABOX_LAYOUT_STEERING,
       ABOX_LAYOUT_COUNT };
/*Ready-made layouts for kinds of game (also the game database's templates):
  point and click (Cannon Fodder, Lemmings) and mouse steering (E-Type,
  Zarch).*/
void abox_controls_preset(abox_controls_t *c, int layout);
#define ABOX_MAX_JOBS 24
typedef struct abox_layout_choice_t
{
	int have[ABOX_LAYOUT_COUNT];
	abox_controls_t layout[ABOX_LAYOUT_COUNT];
	int current;
	/*what each key does in this game (from the database), for the guide*/
	int jobs;
	char job_key[ABOX_MAX_JOBS][24];
	char job_name[ABOX_MAX_JOBS][48];
	char game_title[64];
	char status[24]; /*the database's word for how its layout was made: "tested", "from-manual"...*/
} abox_layout_choice_t;
extern abox_layout_choice_t abox_layout_choice;
/*Player 2 on a keyboard game (from the game database's "pad2"): the second
  controller presses these keys and the others stay player 1. count is 0
  when the game has no second-player layout (every pad is then player 1).*/
typedef struct abox_player2_t
{
	int count;
	char action[ABOX_PAD_COUNT][32];
} abox_player2_t;
extern abox_player2_t abox_player2;

/*Library pictures: a snapshot of the game's screen, user/pictures/<title>.bmp
  (title as the library shows it). abox_picture_path is set when a game
  starts; abox_picture_request asks the video code to save the next frame
  (1: only if there's no picture yet, 2: replace it).*/
extern char abox_picture_path[ABOX_PATH_MAX];
extern volatile int abox_picture_request;
/*Automatic pictures: while set (a game with no picture yet), the video
  code scores frames every few seconds and keeps the best one; 0 stops it.*/
extern volatile int abox_picture_auto;
/*The picture file for a library title*/
void abox_picture_file(const char *title, char *out, size_t size);

/*A game's id, "<Title>-<CRC32>": names its save folder and its controller
  layout. Returns 0 on success.*/
int abox_game_id(const char *game_path, char *id, size_t size);

/* ------------------------------------------------------- ROM installation */

/*See abox_rom.c. Unpacks ROM archives (.7z/.zip/.rar) and loose ROM files
  found in <program>/roms/ or inside roms/<set>/, identifies the RISC OS
  version from the ROM itself, writes the files to roms/<set>/ and moves the
  originals to roms/_imported/. Returns how many ROMs were installed; report
  gets one line per ROM installed or problem found.*/
int abox_rom_import_folder(const char *program_dir, char *report, size_t report_size);
/*Same for files the player picked or dropped (the originals are left alone).*/
int abox_rom_import_files(const char *program_dir, const char *const *paths, int count,
			  char *report, size_t report_size);
/*1 for files Arculator's ROM loader must skip (text, archives, Thumbs.db...)*/
int abox_rom_is_ignored_file(const char *name);
int abox_rom_is_archive(const char *name);
int abox_rom_data_valid(const uint8_t *data, size_t size);
const char *abox_rom_detect_set(const uint8_t *data, size_t size);
/*Offset of the 8x8 system font (characters 32-127) in a ROM, or -1.*/
long abox_rom_find_system_font(const uint8_t *rom, size_t size);
int abox_rom_load_system_font(const char *program_dir, const char *set, uint8_t font[96][8]);

/* -------------------------------------------------------------- portability */

/*Logs and dumps go to user/logs/ next to the program (see abox.c).*/
FILE *abox_fopen_log(const char *name, const char *mode);

/* ------------------------------------------------------------- file helpers */

/*Fills dir with the program's folder as an absolute path ending in a
  separator (front ends may start us from another working folder).*/
void abox_get_program_dir(const char *argv0, char *dir, size_t size);
const char *abox_program_dir(void); /*as found by abox_get_program_dir*/

int abox_is_game_file(const char *path);  /*1 if the extension is a supported disc image*/
/*1 for a disc image, or a .zip that contains one*/
int abox_is_launchable_file(const char *path);
/*Opt-in: also accept JASPP .jfd discs, using Arculator's preliminary JFD
  loader (disabled upstream). Set by --experimental-jfd.*/
extern int abox_experimental_jfd;

/* --------------------------------------------------------------------- zip */

int abox_is_zip_file(const char *path);
/*What a library copy is kept on, for its little picture (ABOX_MEDIA_...
  in abox_media_icons.h), from the file itself: a CD-ROM image (or a zip
  holding one) is a CD; an archive of application folders is played from a
  folder on HostFS; a game the database says is installed on the hard disc
  (install_wanted nonzero) is a hard disc game; anything else is a floppy.*/
enum { ABOX_MEDIA_FLOPPY, ABOX_MEDIA_HARD_DISC, ABOX_MEDIA_CD, ABOX_MEDIA_FOLDER, ABOX_MEDIA_COUNT };
/*how sure a game's controls are (the library's pad picture)*/
enum { ABOX_PADSTATE_CONFIRMED, ABOX_PADSTATE_WORKED_OUT, ABOX_PADSTATE_UNCHECKED, ABOX_PADSTATE_COUNT };

int abox_game_media(const char *path, int install_wanted);
/*The same without opening any file: from what the scan found (known, or
  -1) and the name alone*/
int abox_game_media_quick(const char *path, int known, int install_wanted);
/*What kind of disc a file the database doesn't know is, from the folders
  and name it's kept under ("Magazine Discs", "Acorn User Cover CD 5",
  "Educational", "ROMS\OS"...): a database category ("magazine",
  "educational", "application", "demo", "game", "other"), or "" when they
  don't say*/
const char *abox_guess_kind_from_path(const char *path);
/*A System resources archive (!System, zipped) the last library scan found
  in a games folder, or "": the library installs it rather than listing it*/
extern char abox_system_pack_found[ABOX_PATH_MAX];
int abox_zip_contains_game(const char *zip_path);
int abox_zip_game_is_cd(const char *zip_path);
/*Extracts the game disc image from a zip (the supported image whose name
  sorts first) into dest_dir. Returns 0 and the extracted file's path, or
  -1 with a user-facing message.*/
/*The game in a zip, unzipped into memory (free *data); name: its name in the zip*/
/*ROMs found in a games folder (recognised by their contents): set is the
  ROM set ("riscos311"...) or "cd-card" for a CD-ROM card's ROM*/
typedef struct { char path[1024]; char set[16]; } abox_found_rom_t;
int abox_rom_find_in_folder(const char *dir, abox_found_rom_t *out, int max);
int abox_zip_read_game(const char *zip_path, uint8_t **data, size_t *size, char *name, size_t name_size,
		       char *err, size_t err_size);
int abox_zip_extract_game(const char *zip_path, const char *dest_dir, char *out, size_t out_size,
			  char *err, size_t err_size);
/*Risc PC games run on RPCEmu (riscpc/ in the program folder) with the
  player's Risc PC ROM (roms/riscpc/). abox_riscpc_find: 1 if both are
  there, with the engine's path, the newest ROM's path and its version
  (350 for 3.50). abox_riscpc_start: runs app ("!Blurp", or boot.run's
  path) from the game's hard disc folder on it, or from the CD in its
  drive when cd_iso names an ISO image ("" for app opens the CD's
  window), on the newest ROM up to max_version (0: the newest),
  full-screen if asked; with wait, returns when
  RPCEmu closes. 0, or -1 with a message for the player.*/
int abox_riscpc_engine_present(void); /*RPCEmu is in the program's riscpc folder*/
int abox_riscpc_find(char *engine, size_t engine_size, char *rom, size_t rom_size, int *version);
/*abox_riscpc_pad.c: plays the game's controller layout as PC key presses
  and mouse moves while running(child) says RPCEmu still runs*/
int abox_riscpc_pad_run(int (*running)(void *), void *child);
/*A CD image holding only one zip at its top level: the zip copied to out
  (0), for games sold that way (AMCOG's)*/
int abox_cd_lone_zip(const char *iso, const char *out);
int abox_riscpc_find_upto(char *engine, size_t engine_size, char *rom, size_t rom_size, int *version, int max);
int abox_riscpc_start(const char *folder, const char *app, const char *cd_iso, int max_version, int fullscreen, int wait, char *err, size_t err_size);
int abox_file_exists(const char *path);   /*1 for an existing regular file*/
int abox_dir_exists(const char *path);    /*1 for an existing directory*/
int abox_mkdir_p(const char *path);       /*Create a directory and its parents; 0 on success*/
int abox_copy_file(const char *src, const char *dst); /*0 on success*/
/*Game title from a path: file name without folder or extension, with
  underscores shown as spaces.*/
void abox_display_name(const char *path, char *out, size_t out_size);
/*CRC-32 of a file's contents. Returns 0 on success.*/
int abox_crc32_file(const char *path, uint32_t *crc);

/* --------------------------------------------------------------- user data */

/*All user data lives under one folder so it can be backed up as a unit:
    user/configs/   generated machine configs
    user/cmos/      emulated machines' CMOS memory (per profile)
    user/saves/     protected copies of game discs; games save into these
    user/library.cfg  game folders shown in the library
  abox_init_user_dir() points it at <program folder>/user/ and creates it.*/
int abox_init_user_dir(const char *program_dir);
const char *abox_user_dir(void); /*Ends with a separator*/
/*Builds <user dir><rel>; rel uses '/' and is converted for the platform.*/
void abox_user_path(char *out, size_t out_size, const char *rel);

/*Games write their saves back to the floppy image. To keep the user's
  original files untouched, each game runs from a copy in
  user/saves/<title>-<crc>/, made on first launch (for a .zip, the game is
  unzipped there). Returns 0 and the copy's
  path, or -1 with a user-facing message.*/
int abox_prepare_save_disc(const char *game_path, char *out, size_t out_size,
			   char *err, size_t err_size);

/* ----------------------------------------------------------- multi-disc sets */

#define ABOX_MAX_DISCS 8
/*The other discs of a game: files in the same folder whose names differ
  only in the disc number ("Disk 1 of 2", "Disc 2", "Side B"). Fills paths
  in disc order and *current with the game's own place. Returns the count
  (1 for a single disc).*/
int abox_disc_set(const char *game_path, char paths[][ABOX_PATH_MAX], int max, int *current);
/*A playlist (.m3u, as RetroArch and front ends use for games on several
  discs): one disc per line, relative to the playlist's folder; blank lines
  and # comments are skipped. Returns how many discs that exist were read
  (0 if none), in the playlist's order.*/
int abox_is_playlist(const char *path);
int abox_read_playlist(const char *m3u, char paths[][ABOX_PATH_MAX], int max);

/*Every game also gets a blank save disc in its user/saves folder, for games
  that save to a disc of their own (they usually format it first).*/
#define ABOX_SAVE_DISC_NAME "Save disc.adf"
int abox_make_blank_disc(const char *path);
int abox_is_save_disc(const char *path);

/*The running game's disc set (protected copies in user/saves)*/
typedef struct abox_disc_set_t
{
	int count, current;
	char path[ABOX_MAX_DISCS + 1][ABOX_PATH_MAX]; /*the last one is the save disc*/
	int game_count;   /*the game's own discs (0: all but the save disc); add-on discs follow them*/
	char addon_name[ABOX_MAX_DISCS + 1][40]; /*an add-on disc's name for the menu ("Extra Tracks")*/
	char found[ABOX_MAX_DISCS + 1];          /*picked with "Find manually..."*/
	char source_dir[ABOX_PATH_MAX];          /*the folder the game was started from*/
} abox_disc_set_t;
extern abox_disc_set_t abox_discs;
/*Set by the main program: puts a disc in drive 0 (as if swapped by hand)*/
extern void (*abox_insert_disc_hook)(const char *path);

/* ----------------------------------------------------------------- library */

#define ABOX_MAX_LIBRARY_FOLDERS 32

typedef struct abox_game_t
{
	char path[ABOX_PATH_MAX];
	char name[128];
	int media; /*what it's on (ABOX_MEDIA_..., from the file, found while
		     scanning so the library never opens files to draw), -1 not known*/
} abox_game_t;

/*Library names. title: "E-Type (United Kingdom) (Disk 1)" -> "E-Type";
  version: what's left, without the disc ("(United Kingdom)"), or
  "Standard". disc_number: 1, 2... or 0 if the name has no disc marker.
  disc_key: the name with the disc number as '#' (discs of one set share
  it); returns the disc number, 0 if none.*/
void abox_game_title(const char *name, char *out, size_t size);
void abox_game_version(const char *name, char *out, size_t size);
int abox_game_disc_number(const char *name);
int abox_game_disc_key(const char *name, char *out, size_t size);

typedef struct abox_game_list_t
{
	abox_game_t *games;
	int count;
	int capacity;
} abox_game_list_t;

/*Library folders are stored in user/library.cfg, one "folder = <path>" per line.*/
int abox_library_load_folders(char folders[][ABOX_PATH_MAX], int max_folders);
int abox_library_save_folders(char folders[][ABOX_PATH_MAX], int count);
/*1 if inner is outer or a folder inside it ("\\" or "/", any case on Windows)*/
int abox_folder_contains(const char *outer, const char *inner);
/*Drops folders that are inside another listed folder, or listed twice
  (they're scanned with it). Returns the new count.*/
int abox_library_tidy_folders(char folders[][ABOX_PATH_MAX], int count);
/*Removes entries for the same file (any separator, any case on Windows)*/
void abox_game_list_dedupe(abox_game_list_t *list);

/*Adds every supported disc image under dir (searching up to 8 folders
  deep) to list. Returns the number of games added.*/
int abox_scan_folder(const char *dir, abox_game_list_t *list);
/*Progress report during a scan: files looked at so far, games found so far,
  and the folder being entered (NULL between folders). Return nonzero to
  cancel the scan.*/
typedef int (*abox_scan_progress_fn)(void *user, int files_checked, int games_found, const char *folder);
/*Scans all library folders, using and updating user/library-cache.txt so
  zips that haven't changed are not opened again. Returns 1 if cancelled.*/
int abox_scan_folders(char folders[][ABOX_PATH_MAX], int count, abox_game_list_t *list,
		      abox_scan_progress_fn progress, void *user);
void abox_game_list_sort(abox_game_list_t *list);
void abox_game_list_free(abox_game_list_t *list);

/* ------------------------------------------------------------ launch config */

/*Writes an Arculator machine config that boots the given profile with the
  game in drive 0. Returns 0 on success; on failure returns -1 and writes a
  user-facing explanation into err.*/
int abox_write_launch_config(const abox_profile_t *profile, const char *game_path,
			     const char *cfg_path, char *err, size_t err_size);

#ifdef __cplusplus
}
#endif

/*Windows: bring one of our windows to the front with the keyboard (wx-win32.c)*/
#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif
void abox_force_foreground(void *window);
#ifdef __cplusplus
}
#endif
#endif

#endif /*__ABOX_H__*/
