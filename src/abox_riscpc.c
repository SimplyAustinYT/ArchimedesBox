/*Archimedes' Box - games made for the Risc PC

  Archimedes' Box emulates the Archimedes (A310 to A5000). Software made
  for the Risc PC that came after it (its screen modes, its VIDC20 or its
  StrongARM) runs instead on RPCEmu, a Risc PC emulator (GPL, the source
  is in riscpc/rpcemu/), started as a separate program:

    riscpc/rpcemu[.exe]   RPCEmu, built with the changes in
                          riscpc/archimedes-box-changes.diff (its folders
                          come from ABOX_RPC_* variables)
    riscpc/poduleroms/    RPCEmu's HostFS modules
    riscpc/Modes          the screen modes it offers (tools/riscpc/make_modes.py)
    riscpc/cmos.ram       a Risc PC CMOS set to boot from HostFS
    roms/riscpc/          the player's Risc PC ROM (RISC OS 3.50 or later)

  Each game runs from user/riscpc/hostfs/Games/<its folder>, copied from
  the Archimedes' hard disc the first time, beside a !System copied from
  it and a !Boot written here; RPCEmu keeps its settings in user/riscpc/.*/
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <process.h>
#include <direct.h>
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <SDL.h>
#include "abox.h"
#include "abox_archive.h"
#include "arc.h"

#ifdef _WIN32
#define SEP "\\"
#define ENGINE "rpcemu.exe"
#else
#define SEP "/"
#define ENGINE "rpcemu"
#endif

static void program_path(char *out, size_t size, const char *rel)
{
	const char *dir = abox_program_dir();
	size_t n = strlen(dir);
	snprintf(out, size, "%s%s%s", dir, n && (dir[n - 1] == '/' || dir[n - 1] == '\\') ? "" : SEP, rel);
#ifdef _WIN32
	for (char *c = out; *c; c++)
		if (*c == '/')
			*c = '\\';
#endif
}

/*The version in a ROM's kernel help string ("RISC OS<tab><tab>3.50"),
  as a number (350); 0 if there's none*/
static int rom_version(const char *path)
{
	FILE *f = fopen(path, "rb");
	static unsigned char buf[8 * 1024 * 1024];
	size_t n, i;
	int version = 0;
	if (!f)
		return 0;
	n = fread(buf, 1, sizeof(buf), f);
	fclose(f);
	if (n < 2 * 1024 * 1024)
		return 0; /*the Archimedes ROMs are 512K or 1MB*/
	for (i = 0; i + 13 < n && !version; i++)
	{
		size_t v = i + 7;
		/*("RISC OS 6.16 (19 Apr 2009)" in RISC OS Select 5's: a space, and
		  the date after it, which tells it from "RISC OS 3.1 or later")*/
		if (memcmp(buf + i, "RISC OS", 7) || (buf[v] != '\t' && buf[v] != ' '))
			continue;
		while (v < n && (buf[v] == '\t' || buf[v] == ' '))
			v++;
		if (v + 6 <= n && buf[v] >= '0' && buf[v] <= '9' && buf[v + 1] == '.' &&
		    buf[v + 2] >= '0' && buf[v + 2] <= '9' && buf[v + 3] >= '0' && buf[v + 3] <= '9' &&
		    buf[v + 4] == ' ' && buf[v + 5] == '(')
			version = (buf[v] - '0') * 100 + (buf[v + 2] - '0') * 10 + (buf[v + 3] - '0');
	}
	return version;
}

int abox_riscpc_engine_present(void)
{
	char engine[ABOX_PATH_MAX];
	program_path(engine, sizeof(engine), "riscpc/" ENGINE);
	return abox_file_exists(engine);
}

int abox_riscpc_find(char *engine, size_t engine_size, char *rom, size_t rom_size, int *version)
{
	return abox_riscpc_find_upto(engine, engine_size, rom, rom_size, version, 0);
}

int abox_riscpc_find_upto(char *engine, size_t engine_size, char *rom, size_t rom_size, int *version, int max)
{
	char dir[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	DIR *d;
	struct dirent *e;
	int found = 0, best = 0, newest = 0;
	char newest_rom[ABOX_PATH_MAX] = "";
	program_path(engine, engine_size, "riscpc/" ENGINE);
	if (!abox_file_exists(engine))
		return 0;
	program_path(dir, sizeof(dir), "roms/riscpc");
	d = opendir(dir);
	if (!d)
		return 0;
	/*Without a newest version from the game database, RISC OS 4 at most:
	  RISC OS Select 5 (6.16) refuses programs in the older executable
	  format ("This application uses an obsolete executable file format",
	  Blurp and Bounder), while Select 4.39 plays the same games as 4.02
	  and more (riscpc/TESTED.md). A game can still ask for 6.16.*/
	if (!max)
		max = 499;
	/*the newest RISC OS there (a player may keep several), or the
	  newest up to max (350 for 3.50) for a game that needs an older one*/
	while ((e = readdir(d)) != NULL)
	{
		int v;
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "%s" SEP "%s", dir, e->d_name);
		v = rom_version(path);
		/*with a newest version the game runs on (max), the newest ROM up
		  to it; else (or with none that old) the newest ROM there*/
		if (v >= 350 && (!max || v <= max) && v > best)
		{
			best = v;
			snprintf(rom, rom_size, "%s", path);
		}
		if (v >= 350 && v > newest)
		{
			newest = v;
			snprintf(newest_rom, sizeof(newest_rom), "%s", path);
		}
	}
	found = best || newest;
	if (!best && newest)
	{
		best = newest;
		snprintf(rom, rom_size, "%s", newest_rom);
	}
	closedir(d);
	if (version)
		*version = best;
	return found;
}

/*Length of a host file name without its RISC OS file type suffix (",ff8")*/
static size_t ro_len(const char *name)
{
	size_t n = strlen(name);
	if (n > 4 && name[n - 4] == ',' && isxdigit((unsigned char)name[n - 3]) &&
	    isxdigit((unsigned char)name[n - 2]) && isxdigit((unsigned char)name[n - 1]))
		return n - 4;
	return n;
}

/*Same file to RISC OS: "PipeMania,ff8" and "pipemania,ffc" are one name there*/
static int ro_same(const char *a, const char *b)
{
	size_t la = ro_len(a), lb = ro_len(b);
	return la == lb && !strncasecmp(a, b, la);
}

/*The host name in folder dir that RISC OS would see as name, if any*/
static int ro_find(const char *dir, const char *name, char *found, size_t size)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int hit = 0;
	if (!d)
		return 0;
	while (!hit && (e = readdir(d)) != NULL)
		if (e->d_name[0] != '.' && ro_same(e->d_name, name))
		{
			snprintf(found, size, "%s", e->d_name);
			hit = 1;
		}
	closedir(d);
	return hit;
}

/*Copies a folder and everything in it; files already there are kept. Names are
  compared as RISC OS sees them, so a folder that has both "PipeMania,ffc" (a
  floppy's loader) and "PipeMania,ff8" never gives the Risc PC two files of one
  name: of two such files in one folder, the larger one is copied*/
static int copy_tree(const char *from, const char *to)
{
	DIR *d = opendir(from);
	struct dirent *e;
	int bad = 0;
	if (!d)
		return -1;
	abox_mkdir_p(to);
	while ((e = readdir(d)) != NULL)
	{
		char a[ABOX_PATH_MAX], b[ABOX_PATH_MAX], other[ABOX_PATH_MAX];
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		snprintf(a, sizeof(a), "%s" SEP "%s", from, e->d_name);
		snprintf(b, sizeof(b), "%s" SEP "%s", to, e->d_name);
		if (abox_dir_exists(a))
		{
			bad |= copy_tree(a, b);
			continue;
		}
		if (abox_file_exists(b) || ro_find(to, e->d_name, other, sizeof(other)))
			continue;
		{
			/*a twin in the same source folder: copy only the larger*/
			DIR *d2 = opendir(from);
			struct dirent *e2;
			int skip = 0;
			struct stat sa, sb;
			if (d2 && !stat(a, &sa))
			{
				while (!skip && (e2 = readdir(d2)) != NULL)
				{
					char a2[ABOX_PATH_MAX];
					if (e2->d_name[0] == '.' || !strcmp(e2->d_name, e->d_name) || !ro_same(e2->d_name, e->d_name))
						continue;
					snprintf(a2, sizeof(a2), "%s" SEP "%s", from, e2->d_name);
					if (!stat(a2, &sb) && !S_ISDIR(sb.st_mode) &&
					    (sb.st_size > sa.st_size || (sb.st_size == sa.st_size && strcmp(e2->d_name, e->d_name) < 0)))
						skip = 1;
				}
			}
			if (d2)
				closedir(d2);
			if (skip)
				continue;
		}
		bad |= abox_copy_file(a, b) ? -1 : 0;
	}
	closedir(d);
	return bad;
}

/*!System folders that come with a game (AMCOG's CDs carry AMPlayer's and
  RDSP's, to merge into the machine's !System): merged into to, looking
  depth folders down*/
static void merge_systems(const char *dir, const char *to, int depth)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	if (!d)
		return;
	while ((e = readdir(d)) != NULL)
	{
		char sub[ABOX_PATH_MAX];
		if (e->d_name[0] == '.')
			continue;
		snprintf(sub, sizeof(sub), "%s" SEP "%s", dir, e->d_name);
		if (!abox_dir_exists(sub))
		{
			/*a zipped !System (AMCOG's "audio-modules", RDSP's zip,
			  RISC OS file type &A91): unpacked once under
			  user/riscpc/unpack, then merged the same way*/
			size_t n = strlen(e->d_name);
			char rel[ABOX_PATH_MAX], tmp[ABOX_PATH_MAX], err[128];
			if (n > 4 && (!strcasecmp(e->d_name + n - 4, ",a91") || !strcasecmp(e->d_name + n - 4, ".zip")) &&
			    abox_archive_is_system_pack(sub))
			{
				snprintf(rel, sizeof(rel), "riscpc/unpack/%s", e->d_name);
				abox_user_path(tmp, sizeof(tmp), rel);
				if (abox_dir_exists(tmp) || abox_archive_extract(sub, tmp, err, sizeof(err)) > 0)
					merge_systems(tmp, to, 1);
			}
			continue;
		}
		if (!strcasecmp(e->d_name, "!System"))
			copy_tree(sub, to);
		else if (depth > 0)
			merge_systems(sub, to, depth - 1);
	}
	closedir(d);
}

static int write_text(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");
	if (!f)
		return -1;
	fputs(text, f);
	return fclose(f);
}

/*boot.run's path ("!Worms.1PWORM2") as a RISC OS path under the game's folder*/
static void riscos_path(char *out, size_t size, const char *folder, const char *app)
{
	snprintf(out, size, "HostFS:$.Games.%s.%s", folder, app);
}

/*RPCEmu, started*/
typedef struct
{
#ifdef _WIN32
	HANDLE handle;
#else
	pid_t pid;
#endif
	char disc_copy[ABOX_PATH_MAX], disc_back[ABOX_PATH_MAX]; /*floppy: copied back when it closes*/
} riscpc_child_t;

/*When RPCEmu has closed: the floppy it wrote to back to the save disc*/
static void child_done(riscpc_child_t *child)
{
	if (child->disc_copy[0] && abox_file_exists(child->disc_copy))
		abox_copy_file(child->disc_copy, child->disc_back);
}

static int child_running(void *c)
{
	riscpc_child_t *child = (riscpc_child_t *)c;
#ifdef _WIN32
	return WaitForSingleObject(child->handle, 0) == WAIT_TIMEOUT;
#else
	int status;
	return waitpid(child->pid, &status, WNOHANG) == 0;
#endif
}

static int SDLCALL pad_thread(void *c)
{
	abox_riscpc_pad_run(child_running, c);
	child_done((riscpc_child_t *)c);
	return 0;
}

int abox_riscpc_start(const char *folder, const char *app, const char *disc, int max_version, int fullscreen, int wait, char *err, size_t err_size)
{
	/*a floppy (.adf) goes in drive 0, anything else is a CD*/
	const char *dot = disc ? strrchr(disc, '.') : NULL;
	const char *floppy = dot && !strcasecmp(dot, ".adf") ? disc : NULL;
	const char *cd_iso = floppy ? NULL : disc;
	char engine[ABOX_PATH_MAX], roms[ABOX_PATH_MAX], data[ABOX_PATH_MAX], hostfs[ABOX_PATH_MAX];
	char path[ABOX_PATH_MAX], from[ABOX_PATH_MAX], text[4096], run[512], rel[160];
	int version = 0;
	if (!folder)
		folder = "";
	if (!app)
		app = "";
	if (!abox_riscpc_find_upto(engine, sizeof(engine), roms, sizeof(roms), &version, max_version))
	{
		snprintf(err, err_size, "NO RISC PC ROM. Put a RISC OS 3.50 or later ROM in the roms%sriscpc folder.", SEP);
		return -1;
	}
	/*RISC OS 3.50's ROM has no CD filing system (Risc PCs loaded it from
	  their hard disc); 3.60's has*/
	if (cd_iso && version < 360)
	{
		snprintf(err, err_size, "THIS CD NEEDS RISC OS 3.60 OR LATER. RISC OS %d.%02d's ROM has no CD filing system: "
			 "put a RISC OS 3.60 or later Risc PC ROM in the roms%sriscpc folder.", version / 100, version % 100, SEP);
		return -1;
	}
	abox_user_path(data, sizeof(data), "riscpc");
	/*RPCEmu reads every file in its ROM folder as one ROM: it gets a
	  folder holding only the one chosen*/
	{
		char chosen[ABOX_PATH_MAX];
		snprintf(chosen, sizeof(chosen), "%s", roms);
		abox_user_path(roms, sizeof(roms), "riscpc/rom");
		abox_mkdir_p(roms);
		abox_user_path(path, sizeof(path), "riscpc/rom/riscos");
		remove(path);
		if (abox_copy_file(chosen, path))
		{
			snprintf(err, err_size, "CAN'T COPY THE RISC PC ROM. Check that %s can be read.", chosen);
			return -1;
		}
	}
	abox_user_path(hostfs, sizeof(hostfs), "riscpc/hostfs");
	abox_user_path(path, sizeof(path), "riscpc/hostfs/Boot/Choices");
	abox_mkdir_p(path);

	abox_user_path(path, sizeof(path), "riscpc/hostfs/Scrap");
	if (abox_mkdir_p(path))
	{
		snprintf(err, err_size, "CAN'T WRITE TO THE USER FOLDER. Check that the program folder isn't read-only.");
		return -1;
	}
	/*The game, from the Archimedes' hard disc (a CD stays a CD)*/
	snprintf(rel, sizeof(rel), "hostfs/Games/%s", folder);
	abox_user_path(from, sizeof(from), rel);
	snprintf(rel, sizeof(rel), "riscpc/hostfs/Games/%s", folder);
	abox_user_path(path, sizeof(path), rel);
	if (!disc && (!abox_dir_exists(from) || copy_tree(from, path)))
	{
		snprintf(err, err_size, "CAN'T COPY THE GAME TO THE RISC PC. Its folder %s is missing or can't be read.", from);
		return -1;
	}
	/*RISC OS resources (the C library, the Toolbox, CallASWI...)*/
	abox_user_path(from, sizeof(from), "hostfs/!System");
	abox_user_path(path, sizeof(path), "riscpc/hostfs/!System");
	if (abox_dir_exists(from))
		copy_tree(from, path);
	/*and the modules the game brought with it*/
	if (!disc)
	{
		char game[ABOX_PATH_MAX];
		snprintf(rel, sizeof(rel), "riscpc/hostfs/Games/%s", folder);
		abox_user_path(game, sizeof(game), rel);
		merge_systems(game, path, 3);
	}
	/*Screen modes, the CMOS and RPCEmu's settings*/
	program_path(from, sizeof(from), "riscpc/Modes");
	abox_user_path(path, sizeof(path), "riscpc/hostfs/Modes");
	abox_copy_file(from, path);
	/*(a fresh CMOS every time: RISC OS Select marks it while running and
	  warns "The system was not correctly shutdown" at the next start, as
	  closing RPCEmu's window doesn't shut RISC OS down)*/
	abox_user_path(path, sizeof(path), "riscpc/cmos.ram");
	program_path(from, sizeof(from), "riscpc/cmos.ram");
	abox_copy_file(from, path);
	/*(QSettings reads a backslash as an escape: forward slashes, quoted)*/
	char ini_path[ABOX_PATH_MAX + 2] = "";
	riscpc_child_t child;
	memset(&child, 0, sizeof(child));
	if (cd_iso)
	{
		char *c;
		snprintf(ini_path, sizeof(ini_path), "\"%s\"", cd_iso);
		for (c = ini_path; *c; c++)
			if (*c == '\\')
				*c = '/';
	}
	/*RISC OS 3.50 only runs on the ARM710 Risc PC; 3.70 and later on the
	  StrongARM one, which games made for it may need*/
	snprintf(text, sizeof(text),
		 "[General]\nmodel=%s\nmem_size=32\nvram_size=2\nsound_enabled=%d\n"
		 /*a CD in the Risc PC's own CD-ROM drive (an ISO image)*/
		 "cdrom_enabled=%d\ncdrom_type=%d\ncdrom_iso=%s\n"
		 "cpu_idle=0\nmouse_following=1\nmouse_twobutton=0\nnetwork_type=off\nrefresh_rate=60\n"
		 "show_fullscreen_message=0\nstretch_mode=1\n",
		 version >= 370 ? "RPCSA" : "RPC710",
		 /*(the test scripts run where there's no sound device)*/
		 getenv("ABOX_TEST_NO_SOUND") ? 0 : 1, cd_iso ? 1 : 0, cd_iso ? 2 : 0, cd_iso ? ini_path : "");
	abox_user_path(path, sizeof(path), "riscpc/rpc.cfg");
	if (write_text(path, text))
	{
		snprintf(err, err_size, "CAN'T WRITE RPCEMU'S SETTINGS. Check that %s can be written to.", path);
		return -1;
	}
	if (floppy)
	{
		/*RPCEmu puts boot.adf, in the folder it starts in, in drive 0;
		  it's copied back to the game's save disc when it closes*/
		abox_user_path(path, sizeof(path), "riscpc/boot.adf");
		remove(path);
		if (abox_copy_file(floppy, path))
		{
			snprintf(err, err_size, "CAN'T PUT THE DISC IN THE RISC PC. Check that %s can be read.", floppy);
			return -1;
		}
		snprintf(child.disc_back, sizeof(child.disc_back), "%s", floppy);
		snprintf(child.disc_copy, sizeof(child.disc_copy), "%s", path);
		snprintf(run, sizeof(run), "ADFS::0.$.%s", app);
		/*The disc set (Select+RB / Select+LB change discs): this disc's
		  place in it is now boot.adf, which holds what the game writes*/
		{
			int d;
			for (d = 0; d < abox_discs.count; d++)
				if (!strcmp(abox_discs.path[d], floppy))
				{
					snprintf(abox_discs.path[d], ABOX_PATH_MAX, "%s", path);
					abox_discs.current = d;
				}
		}
	}
	else if (cd_iso)
		snprintf(run, sizeof(run), "CDFS::0.$.%s", app);
	else
	{
		/*boot.run's program may be one folder down (Repton 2 ProAction:
		  "Repton 2.!NewRep2")*/
		char where[ABOX_PATH_MAX], found[256] = "";
		snprintf(rel, sizeof(rel), "riscpc/hostfs/Games/%s", folder);
		abox_user_path(where, sizeof(where), rel);
		snprintf(path, sizeof(path), "%s" SEP "%s", where, app);
		if (!strchr(app, '.') && !abox_dir_exists(path))
		{
			DIR *d = opendir(where);
			struct dirent *e;
			while (d && !found[0] && (e = readdir(d)) != NULL)
			{
				if (e->d_name[0] == '.')
					continue;
				snprintf(path, sizeof(path), "%s" SEP "%s" SEP "%s", where, e->d_name, app);
				if (abox_dir_exists(path))
					snprintf(found, sizeof(found), "%s.%s", e->d_name, app);
			}
			if (d)
				closedir(d);
		}
		riscos_path(run, sizeof(run), folder, found[0] ? found : app);
	}
	/*(RISC OS 3.50 has no IfThere: the !System lines are only written
	  when it's there)*/
	abox_user_path(path, sizeof(path), "riscpc/hostfs/!System/SysPaths,ffb");
	{
		const int have_system = abox_file_exists(path);
		abox_user_path(path, sizeof(path), "riscpc/hostfs/!Boot,feb");
		/*RISC OS 3.60's ROM has the Toolbox modules (PRM 5a), so programs
		  made for it may not load them: on 3.50 they come from !System
		  (Abuse loads them from an <Auto$Dir> no one sets). (!System's
		  newer window manager isn't loaded: on 3.50 it stops the desktop
		  with "File 'WindowManager:Templates' not found", and with 3.50's
		  Template3D copied there as Templates the desktop hangs at
		  "Initialising".)*/
		const char *ro36 = have_system && version < 360 ?
			"RMEnsure Toolbox 0.00 RMLoad System:Modules.Toolbox.Toolbox\n"
			"RMEnsure Window 0.00 RMLoad System:Modules.Toolbox.Window\n"
			"RMEnsure Menu 0.00 RMLoad System:Modules.Toolbox.Menu\n"
			"RMEnsure IconBar 0.00 RMLoad System:Modules.Toolbox.Iconbar\n"
			"RMEnsure ProgInfo 0.00 RMLoad System:Modules.Toolbox.ProgInfo\n"
			"RMEnsure FileInfo 0.00 RMLoad System:Modules.Toolbox.FileInfo\n"
			"RMEnsure SaveAs 0.00 RMLoad System:Modules.Toolbox.SaveAs\n"
			"RMEnsure DCS 0.00 RMLoad System:Modules.Toolbox.DCS_Quit\n"
			"RMEnsure FontDbox 0.00 RMLoad System:Modules.Toolbox.FontDbox\n"
			"RMEnsure FontMenu 0.00 RMLoad System:Modules.Toolbox.FontMenu\n"
			"RMEnsure ColourDbox 0.00 RMLoad System:Modules.Toolbox.ColourDbox\n"
			"RMEnsure ColourMenu 0.00 RMLoad System:Modules.Toolbox.ColourMenu\n"
			"RMEnsure PrintDbox 0.00 RMLoad System:Modules.Toolbox.PrintDbox\n"
			"RMEnsure Scale 0.00 RMLoad System:Modules.Toolbox.Scale\n" : "";
		/*modules the game database says the game needs loaded first
		  (boot.load_modules), as on the Archimedes*/
		char wanted[sizeof(abox_boot_load_modules) * 3] = "";
		if (have_system)
		{
			char list[sizeof(abox_boot_load_modules)], *one = list, *next;
			size_t used = 0;
			snprintf(list, sizeof(list), "%s", abox_boot_load_modules);
			for (; one && *one; one = next)
			{
				next = strchr(one, ',');
				if (next)
					*next++ = 0;
				used += snprintf(wanted + used, sizeof(wanted) - used, "RMLoad System:Modules.%s\n", one);
				if (used >= sizeof(wanted))
					break;
			}
		}
		snprintf(text, sizeof(text), "| Archimedes' Box: starts the game on the Risc PC\n%s%s%s"
			 /*as !Scrap's !Boot sets them (Tremor 2: "needs a !Scrap
			   directory (and file)")*/
			 "Set Wimp$ScrapDir HostFS:$.Scrap\n"
			 /*where programs keep their settings, as a Risc PC's !Boot
			   application sets it up (Bubble Impact writes to
			   "<Boot$Dir>.choices.BubImpact")*/
			 "Set Boot$Dir HostFS:$.Boot\n"
			 /*(Emotions demo: "Filing system or path Boot: not present")*/
			 "Set Boot$Path HostFS:$.Boot.\n"
			 "Set Choices$Write HostFS:$.Boot.Choices\n"
			 "Set Choices$Path HostFS:$.Boot.Choices.\n"
			 "LoadModeFile HostFS:$.Modes\n"
			 "Desktop -file HostFS:$.Start\n",
			 have_system ? "Set System$Dir HostFS:$.!System\n"
				       "Run HostFS:$.!System.SysPaths\n"
				       "RMEnsure SharedCLibrary 5.17 RMLoad System:Modules.CLib\n"
				       "RMEnsure CallASWI 0.02 RMLoad System:Modules.CallASWI\n"
				       /*IfThere, X, Repeat...: a Risc PC's !Boot loads them and
				         programs use them (Emotions demo: "File 'IfThere' not
				         found")*/
				       "RMEnsure BootCommands 0.00 RMLoad System:Modules.BootCmds\n" : "", ro36, wanted);
		write_text(path, text);
	}
	/*The game's programs are seen by the Filer first (their !Boot files
	  set paths the game uses), then it runs*/
	{
		char games[ABOX_PATH_MAX];
		DIR *d;
		struct dirent *e;
		size_t used = 0;
		char boots[2048] = "";
		/*!PlayIt, the sample player some games use (Desdemona: "PlayIt
		  resource could not be found"), if the player added it to the
		  Archimedes' hard disc: copied and booted here too*/
		{
			char from_p[ABOX_PATH_MAX], to_p[ABOX_PATH_MAX];
			abox_user_path(from_p, sizeof(from_p), "hostfs/!PlayIt");
			abox_user_path(to_p, sizeof(to_p), "riscpc/hostfs/!PlayIt");
			if (abox_dir_exists(from_p))
			{
				copy_tree(from_p, to_p);
				used += snprintf(boots + used, sizeof(boots) - used, "Filer_Boot HostFS:$.!PlayIt\n");
			}
		}
		/*a !Fonts the player added (Sassoon from HardDisc4): copied and
		  added to Font$Path, as a Risc PC's !Boot adds its !Fonts
		  (Stargate stopped with "Sassoon.Primary font not found")*/
		{
			char from_f[ABOX_PATH_MAX], to_f[ABOX_PATH_MAX];
			abox_user_path(from_f, sizeof(from_f), "hostfs/!Fonts");
			abox_user_path(to_f, sizeof(to_f), "riscpc/hostfs/!Fonts");
			if (abox_dir_exists(from_f))
			{
				copy_tree(from_f, to_f);
				used += snprintf(boots + used, sizeof(boots) - used, "Set Font$Path <Font$Path>,HostFS:$.!Fonts.\n");
			}
		}
		snprintf(rel, sizeof(rel), "riscpc/hostfs/Games/%s", folder);
		abox_user_path(games, sizeof(games), rel);
		d = disc ? NULL : opendir(games);
		/*(and those one folder down: AnkhDemo.!Ankh_Demo)*/
		while (d && (e = readdir(d)) != NULL)
		{
			snprintf(path, sizeof(path), "%s" SEP "%s", games, e->d_name);
			if (e->d_name[0] == '.' || !abox_dir_exists(path))
				continue;
			if (e->d_name[0] == '!' && used + 160 < sizeof(boots))
				used += snprintf(boots + used, sizeof(boots) - used, "Filer_Boot HostFS:$.Games.%s.%s\n", folder, e->d_name);
			else if (e->d_name[0] != '!')
			{
				DIR *d2 = opendir(path);
				struct dirent *e2;
				while (d2 && (e2 = readdir(d2)) != NULL)
				{
					char inner[ABOX_PATH_MAX];
					snprintf(inner, sizeof(inner), "%s" SEP "%s", path, e2->d_name);
					if (e2->d_name[0] == '!' && abox_dir_exists(inner) && used + 200 < sizeof(boots))
						used += snprintf(boots + used, sizeof(boots) - used, "Filer_Boot HostFS:$.Games.%s.%s.%s\n",
								 folder, e->d_name, e2->d_name);
				}
				if (d2)
					closedir(d2);
			}
		}
		if (d)
			closedir(d);
		if (disc && !app[0])
			/*no program named: the disc's window, to start it from*/
			snprintf(text, sizeof(text), "| Archimedes' Box: the disc this Risc PC plays\n%sFiler_OpenDir %s::0.$\n", boots, floppy ? "ADFS" : "CDFS");
		else if (disc)
			snprintf(text, sizeof(text), "| Archimedes' Box: the CD this Risc PC plays\n%sFiler_Boot %s\nFiler_Run %s\n", boots, run, run);
		else
			/*Wimp$Scrap as !Scrap's !Boot sets it (Tremor 2: "needs a !Scrap
			  directory (and file)"); set here, as in !Boot it stops RISC OS
			  3.50 starting*/
			snprintf(text, sizeof(text), "| Archimedes' Box: the game this Risc PC plays\n"
				 "Set Wimp$Scrap <Wimp$ScrapDir>.ScrapFile\n%sFiler_Run %s\n", boots, run);
	}
	abox_user_path(path, sizeof(path), "riscpc/hostfs/Start,feb");
	write_text(path, text);

	/*the Risc PC bezel round the game (full screen, with bezels on), with
	  its DISK light following the Risc PC's drives*/
	{
		char bz[ABOX_PATH_MAX];
		bz[0] = 0;
		if (abox_settings.bezel_on)
		{
			program_path(bz, sizeof(bz), "bezels/Acorn Risc PC.png");
			if (!abox_file_exists(bz))
				bz[0] = 0;
		}
#ifdef _WIN32
		_putenv_s("ABOX_RPC_BEZEL", bz); /*(empty removes it)*/
#else
		if (bz[0])
			setenv("ABOX_RPC_BEZEL", bz, 1);
		else
			unsetenv("ABOX_RPC_BEZEL");
#endif
	}
	/*RPCEmu reads its folders from these (its own copy would look beside
	  the program)*/
	program_path(path, sizeof(path), "riscpc/poduleroms");
	/*Requests from the controller thread (a disc change, quit), a file
	  RPCEmu's window watches*/
	{
		char req[ABOX_PATH_MAX];
		abox_user_path(req, sizeof(req), "riscpc/request.txt");
		remove(req);
#ifdef _WIN32
		_putenv_s("ABOX_RPC_REQUEST", req);
#else
		setenv("ABOX_RPC_REQUEST", req, 1);
#endif
	}
#ifdef _WIN32
	_putenv_s("ABOX_RPC_DATA", data);
	_putenv_s("ABOX_RPC_ROMS", roms);
	_putenv_s("ABOX_RPC_PODULEROMS", path);
	_putenv_s("ABOX_RPC_HOSTFS", hostfs);
	_putenv_s("ABOX_RPC_FULLSCREEN", fullscreen ? "1" : ""); /*(empty removes it)*/
	{
		/*(it starts in its data folder, where it finds boot.adf)*/
		char here[ABOX_PATH_MAX];
		intptr_t r;
		if (!_getcwd(here, sizeof(here)))
			here[0] = 0;
		_chdir(data);
		r = _spawnl(_P_NOWAIT, engine, "rpcemu", NULL);
		if (here[0])
			_chdir(here);
		if (r == -1)
		{
			snprintf(err, err_size, "CAN'T START THE RISC PC. %s didn't start (%s).", engine, strerror(errno));
			return -1;
		}
		child.handle = (HANDLE)r;
	}
#else
	setenv("ABOX_RPC_DATA", data, 1);
	setenv("ABOX_RPC_ROMS", roms, 1);
	setenv("ABOX_RPC_PODULEROMS", path, 1);
	setenv("ABOX_RPC_HOSTFS", hostfs, 1);
	/*full-screen as Archimedes' Box plays (Ctrl-End leaves it)*/
	if (fullscreen)
		setenv("ABOX_RPC_FULLSCREEN", "1", 1);
	else
		unsetenv("ABOX_RPC_FULLSCREEN");
	{
		pid_t pid = fork();
		if (pid < 0)
		{
			snprintf(err, err_size, "CAN'T START THE RISC PC. %s", strerror(errno));
			return -1;
		}
		if (pid == 0)
		{
			if (chdir(data) == 0)
				execl(engine, "rpcemu", (char *)NULL);
			_exit(127);
		}
		child.pid = pid;
	}
#endif
	rpclog("Archimedes' Box: %s started on the Risc PC (RISC OS %d.%02d)\n", run, version / 100, version % 100);
	/*The controller plays the game's layout while it runs: here until it
	  closes (started from a front end), else beside the library*/
	if (wait)
	{
		abox_riscpc_pad_run(child_running, &child);
		child_done(&child);
	}
	else
	{
		static riscpc_child_t bg;
		bg = child;
		SDL_CreateThread(pad_thread, "riscpc pad", &bg);
	}
	return 0;
}

/*A CD image whose top level holds just one zip (AMCOG's CDs: Cyborg,
  Star Mine...): that zip copied to out. ISO 9660: the primary volume
  descriptor at sector 16 gives the root folder. 0 if found.*/
int abox_cd_lone_zip(const char *iso, const char *out)
{
	unsigned char pvd[2048], *dir = NULL;
	unsigned long root, root_size, at = 0, zip_at = 0, zip_size = 0;
	int files = 0, ok = -1;
	FILE *f = fopen(iso, "rb"), *o;
	if (!f)
		return -1;
	if (fseek(f, 16L * 2048, SEEK_SET) || fread(pvd, 1, sizeof(pvd), f) != sizeof(pvd) ||
	    pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5))
		goto done;
	root = pvd[156 + 2] | pvd[156 + 3] << 8 | (unsigned long)pvd[156 + 4] << 16 | (unsigned long)pvd[156 + 5] << 24;
	root_size = pvd[156 + 10] | pvd[156 + 11] << 8 | (unsigned long)pvd[156 + 12] << 16 | (unsigned long)pvd[156 + 13] << 24;
	if (!root_size || root_size > 1024 * 1024 || !(dir = malloc(root_size)) ||
	    fseek(f, (long)(root * 2048), SEEK_SET) || fread(dir, 1, root_size, f) != root_size)
		goto done;
	while (at < root_size)
	{
		unsigned len = dir[at], name_len;
		const unsigned char *r = dir + at;
		if (!len)
		{
			at = (at / 2048 + 1) * 2048; /*records don't cross sectors*/
			continue;
		}
		if (at + len > root_size || len < 34)
			break;
		name_len = r[32];
		if (!(r[25] & 2) && !(name_len == 1 && r[33] <= 1))
		{
			char name[64];
			unsigned n = name_len < sizeof(name) - 1 ? name_len : sizeof(name) - 1;
			memcpy(name, r + 33, n);
			name[n] = 0;
			name[strcspn(name, ";")] = 0;
			files++;
			n = (unsigned)strlen(name);
			if (n > 4 && (!strcasecmp(name + n - 4, ".zip") || !strcasecmp(name + n - 4, "/zip")))
			{
				zip_at = r[2] | r[3] << 8 | (unsigned long)r[4] << 16 | (unsigned long)r[5] << 24;
				zip_size = r[10] | r[11] << 8 | (unsigned long)r[12] << 16 | (unsigned long)r[13] << 24;
			}
		}
		else if (r[25] & 2 && !(name_len == 1 && r[33] <= 1))
			files++; /*a folder: more than a lone zip*/
		at += len;
	}
	if (files != 1 || !zip_size || fseek(f, (long)(zip_at * 2048), SEEK_SET))
		goto done;
	o = fopen(out, "wb");
	if (!o)
		goto done;
	{
		static unsigned char buf[65536];
		unsigned long left = zip_size;
		ok = 0;
		while (left && !ok)
		{
			size_t want = left < sizeof(buf) ? left : sizeof(buf);
			if (fread(buf, 1, want, f) != want || fwrite(buf, 1, want, o) != want)
				ok = -1;
			left -= want;
		}
	}
	if (fclose(o))
		ok = -1;
done:
	free(dir);
	fclose(f);
	return ok;
}
