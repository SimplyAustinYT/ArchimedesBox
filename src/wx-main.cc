/*Arculator 2.1 by Sarah Walker
  Main function

  Archimedes' Box changes: command-line options for front ends (a game file,
  --profile, --fullscreen), the user-data folder, and the game library as the
  start screen.*/
#include "wx-app.h"
#include <SDL.h>
#include <string>
#include <clocale>
#ifndef _WIN32
#include <langinfo.h>
#include <strings.h>
#endif
#include <thread>
#include <wx/filename.h>
#include "wx-config_sel.h"
#include "wx-launch.h"
extern "C" {
#include "abox_shader.h"
}
extern "C"
{
	#include "abox_gamedb.h"
	#include "abox_update.h"
	#include "abox_crash.h"
}

extern "C"
{
#ifndef _WIN32
	#include <X11/Xlib.h>
#endif
	#include "arc.h"
	#include "abox.h"
	#include "config.h"
	#include "podules.h"
}

static void print_usage(void)
{
	int c;

	printf("%s %s (emulation by Arculator %s)\n\n", ABOX_NAME, ABOX_VERSION, VERSION_STRING);
	printf("Usage:\n");
	printf("  ArchimedesBox                          Open the game library\n");
	printf("  ArchimedesBox [options] <game file>    Play a game (front ends use this)\n");
	printf("  ArchimedesBox <config name>            Start a saved Arculator configuration\n\n");
	printf("Options:\n");
	printf("  --fullscreen       Start the game fullscreen (the default; see settings)\n");
	printf("  --windowed         Start the game in a window\n");
	printf("  --screen=<shape>   Fullscreen picture: 4:3 (default), stretch, square or integer\n");
	printf("  --monitor=<n>      Monitor for fullscreen: 1, 2, ... (0 = automatic)\n");
	printf("  --bezel=on|off     Show a bezel round the game (or --bezel=<picture>, a PNG\n");
	printf("                     in the bezels folder, such as \"Acorn A3010\")\n");
	printf("  --shader=<name>    Screen effect for this game: a preset in the shaders folder\n");
	printf("                     (\"Archimedes CRT\"...), or none\n");
	printf("  --machine=<id>     Machine to use (default: the game's own choice, else %s);\n", abox_profile_default()->id);
	printf("                     --profile=<id> is the same\n");
	printf("  --card=<id>        Expansion card to fit (none, aka32, ultimatecdrom...)\n");
	printf("  --layouts=on|off   Controller layouts for the game (off: keyboard and mouse,\n");
	printf("                     the controller is only the game's joystick)\n");
	printf("  --autoboot, --no-autoboot\n");
	printf("                     Run the game, or stop at the RISC OS desktop\n");
	printf("  --fast-load, --no-fast-load\n");
	printf("                     Load from floppy at full speed, or at real speed\n");
	printf("  --boot-ff=<ms>     Fast-forward this much emulated time when a game\n");
	printf("                     auto-starts (default %d; 0 = off)\n", ABOX_DEFAULT_BOOT_FF_MS);
	printf("  --no-jfd           Ignore JASPP .jfd discs (their loader is preliminary)\n");
	printf("  --list-profiles    Show the machine profiles\n");
	printf("  --help             Show this help\n\n");
	printf("Machine profiles:\n");
	for (c = 0; c < abox_profile_count(); c++)
	{
		const abox_profile_t *p = abox_profile_get(c);
		printf("  %-12s %s%s\n", p->id, p->label, c ? "" : "  (default)");
	}
	printf("\nController: Guide/PS button = menu, Select = on-screen keyboard,\n");
	printf("Select+Start (hold) = quit, Select+X = fullscreen, right stick = mouse.\n");
	printf("\nOptions given here are for this run only: your saved settings don't change.\n");
	printf("\nGame files: .adf .adl .apd .hfe .scp .fdi .jfd .ssd .dsd, a CD-ROM image (.iso, .cue+.bin),\n");
	printf("a .zip holding one, an application archive (Spark, ArcFS, RISC OS zip), or an\n");
	printf(".m3u playlist of a game's discs (the first starts it; the others are swapped in\n");
	printf("from the in-game menu). Any copy is recognised by its checksum, as in the library.\n");
}

/*"-name", "--name", "/name" or any of those with "=value" (front ends
  write options every way)*/
static bool opt_is(const char *arg, const char *name)
{
	size_t n = strlen(name);
	if (arg[0] == '-' && arg[1] == '-')
		arg += 2;
#ifdef _WIN32
	else if (arg[0] == '-' || arg[0] == '/') /*"/f": Windows style*/
#else
	else if (arg[0] == '-')
#endif
		arg += 1;
	else
		return false;
	return !strncmp(arg, name, n) && (arg[n] == 0 || arg[n] == '=');
}

/*the yes/no after "=", or dflt with none*/
static int opt_value_on(const char *arg, int dflt)
{
	const char *v = strchr(arg, '=');
	if (!v)
		return dflt;
	v++;
	return !(!strcasecmp(v, "0") || !strcasecmp(v, "off") || !strcasecmp(v, "false") || !strcasecmp(v, "no"));
}

int main(int argc, char **argv)
{
	const abox_profile_t *profile = NULL; /*NULL: the game's own machine*/
	const char *target = NULL;
	int c, opt_fullscreen = -1, opt_fast_load = -1, opt_autoboot = -1, opt_screen = -1, opt_monitor = -2, opt_layouts = -1;
	const char *opt_shader = NULL;
	const char *opt_bezel = NULL;

#ifndef _WIN32
	XInitThreads();
#endif
	/*File names in the system's own character set: game files named with
	  accents ("François", "1.00ß") are converted back to the same bytes
	  when they are opened (only the character type, so numbers still use
	  a decimal point)*/
	setlocale(LC_CTYPE, "");
#ifndef _WIN32
	/*With no language set at all (LANG empty, as when started from some
	  front ends, services or scripts) the C library falls back to plain
	  ASCII, and a game file named "QuAda 1.00ß.zip" can't be found. File
	  names on Linux are UTF-8 in practice, so use UTF-8 then.*/
	{
		const char *cs = nl_langinfo(CODESET);
		if (!cs || (strcasecmp(cs, "UTF-8") && strcasecmp(cs, "utf8")))
		{
			const char *cur = setlocale(LC_CTYPE, NULL);
			if (cur && (!strcmp(cur, "C") || !strcmp(cur, "POSIX")))
			{
				if (!setlocale(LC_CTYPE, "C.UTF-8") && !setlocale(LC_CTYPE, "C.utf8"))
					setlocale(LC_CTYPE, "en_US.UTF-8");
			}
		}
	}
#endif

	/*Archimedes' Box: find the program folder as an absolute path. Front
	  ends often start emulators from another working folder, so argv[0]
	  alone (often relative) is not reliable.*/
	abox_get_program_dir(argv[0], exname, 512);

	/*Everything Archimedes' Box writes stays in the user folder next to the
	  program (portable: nothing in AppData, the registry or the folder a
	  front end starts us from), so set it up first.*/
	if (abox_init_user_dir(exname))
	{
		AboxShowError(wxString::Format("Could not create the user data folder:\n%s\n"
			"Move %s out of a protected folder such as Program Files.",
			abox_user_dir(), wxString::FromUTF8(ABOX_NAME)));
		return -1;
	}
	/*the RISC OS System resources that come with the program, before any
	  game is prepared (a game named on the command line is set up next)*/
	AboxInstallBundledSystem();

	for (c = 1; c < argc; c++)
	{
		if (!strcmp(argv[c], "--help") || !strcmp(argv[c], "-h") || !strcmp(argv[c], "--list-profiles"))
		{
			print_usage();
			return 0;
		}
		/*full screen or a window, however a front end asks for it:
		  --fullscreen, -fullscreen, --full-screen, -fs, -f, /f,
		  --fullscreen=1/on/true (0/off/false for a window)...*/
		else if (opt_is(argv[c], "fullscreen") || opt_is(argv[c], "full-screen") || opt_is(argv[c], "full") ||
			 opt_is(argv[c], "fs") || opt_is(argv[c], "f") || opt_is(argv[c], "F"))
			opt_fullscreen = opt_value_on(argv[c], 1);
		else if (opt_is(argv[c], "windowed") || opt_is(argv[c], "window") || opt_is(argv[c], "w"))
			opt_fullscreen = !opt_value_on(argv[c], 1);
		else if (opt_is(argv[c], "bezel"))
			opt_bezel = strchr(argv[c], '=') ? strchr(argv[c], '=') + 1 : "on";
		else if (opt_is(argv[c], "no-bezel"))
			opt_bezel = "off";
		else if (!strncmp(argv[c], "--screen=", 9))
		{
			opt_screen = abox_screen_mode_from_name(argv[c] + 9);
			if (opt_screen < 0)
			{
				AboxShowError("--screen must be 4:3, stretch, square or integer.");
				return -1;
			}
		}
		else if (!strncmp(argv[c], "--monitor=", 10))
		{
			char *end;
			long n = strtol(argv[c] + 10, &end, 10);
			if (*end || n < 0 || n > 16)
			{
				AboxShowError("--monitor needs a monitor number: 1, 2, ... (0 = automatic).");
				return -1;
			}
			opt_monitor = (int)n - 1;
		}
		else if (!strcmp(argv[c], "--experimental-jfd"))
			abox_experimental_jfd = 1;
		else if (!strcmp(argv[c], "--no-jfd"))
			abox_experimental_jfd = 0;
		else if (!strcmp(argv[c], "--no-fast-load"))
			opt_fast_load = 0;
		else if (!strcmp(argv[c], "--fast-load"))
			opt_fast_load = 1;
		else if (!strcmp(argv[c], "--no-autoboot"))
			opt_autoboot = 0;
		else if (!strcmp(argv[c], "--autoboot"))
			opt_autoboot = 1;
		else if (!strncmp(argv[c], "--shader=", 9))
			opt_shader = argv[c] + 9;
		else if (!strncmp(argv[c], "--layouts=", 10))
		{
			if (!strcmp(argv[c] + 10, "on")) opt_layouts = 1;
			else if (!strcmp(argv[c] + 10, "off")) opt_layouts = 0;
			else
			{
				AboxShowError("--layouts must be on or off.");
				return -1;
			}
		}
		else if (!strncmp(argv[c], "--card=", 7))
		{
			const char *id = argv[c] + 7;
			if (strcmp(id, "none") && strcmp(id, "auto") && abox_card_find(id) < 0)
			{
				wxString ids;
				for (int k = 0; k < abox_card_count(); k++)
					ids += (k ? ", " : "") + wxString::FromUTF8(abox_card_id(k));
				AboxShowError("--card: unknown card '" + wxString::FromUTF8(id) + "'. Use none, auto or one of: " + ids + ".");
				return -1;
			}
			snprintf(abox_cmdline_card, sizeof(abox_cmdline_card), "%s", id);
		}
		else if (!strncmp(argv[c], "--boot-ff=", 10))
		{
			char *end;
			long ms = strtol(argv[c] + 10, &end, 10);
			if (*end || ms < 0 || ms > 600000)
			{
				AboxShowError("--boot-ff needs a number of milliseconds between 0 and 600000.");
				return -1;
			}
			abox_boot_ff_ms = (int)ms;
		}
		else if (!strncmp(argv[c], "--profile=", 10) || !strncmp(argv[c], "--machine=", 10))
		{
			profile = abox_profile_find(argv[c] + 10);
			if (!profile)
			{
				fprintf(stderr, "Unknown machine '%s'. Use --list-profiles to see the choices.\n", argv[c] + 10);
				AboxShowError("Unknown machine '" + wxString(argv[c] + 10) + "'. Use --list-profiles to see the choices.");
				return -1;
			}
		}
		else if ((!strncmp(argv[c], "--", 2) || (argv[c][0] == '-' && argv[c][1])) && !wxFileExists(wxString::FromUTF8(argv[c])))
		{
			/*an option this version doesn't know (a front end's own, or a
			  newer one): noted and skipped, so the game still starts*/
			fprintf(stderr, "Archimedes' Box: ignoring unknown option '%s' (--help lists the options)\n", argv[c]);
			rpclog("Archimedes' Box: ignoring unknown option '%s'\n", argv[c]);
		}
		else if (!target)
			target = argv[c];
	}

	/*Saved settings (user/settings.cfg), then command-line overrides*/
	abox_settings_load(&abox_settings);
	abox_gamedb_load_all(exname); /*gamedb/archimedes-games.json + user/gamedb/*.json*/
	if (abox_settings.update_gamedb)
	{
		/*At most once a day, in the background: a plain download of the public,
		  signed database. A newer verified copy is used from the next start.*/
		std::string dir = exname;
		std::thread([dir]() { abox_gamedb_update(dir.c_str(), 0); }).detach();
	}
	if (abox_settings.check_updates && abox_launch_mode == ABOX_LAUNCH_NONE)
	{
		/*Is there a newer build? Only a tiny text file is fetched; the
		  library mentions it once (wx-app.cc), nothing is downloaded*/
		std::string dir = exname;
		std::thread([dir]() {
			/*test scripts: ABOX_TEST_UPDATE=<build> pretends that build is out*/
			const char *t = getenv("ABOX_TEST_UPDATE");
			abox_program_update_found = t ? atol(t) : abox_program_update_check(dir.c_str());
		}).detach();
	}
	/*Options for this run only: the saved settings stay as they were*/
	abox_settings_keep = abox_settings;
	if (opt_screen >= 0)
	{
		abox_settings.screen = opt_screen;
		abox_settings_keep_mask |= ABOX_KEEP_SCREEN;
	}
	if (opt_monitor >= -1)
	{
		abox_settings.monitor = opt_monitor;
		abox_settings_keep_mask |= ABOX_KEEP_MONITOR;
	}
	if (opt_layouts >= 0)
	{
		abox_settings.pad_layouts = opt_layouts;
		abox_settings_keep_mask |= ABOX_KEEP_PAD_LAYOUTS;
	}
	if (opt_shader)
	{
		/*a preset in the shaders folder, by name ("Archimedes CRT", with or
		  without .slangp, any case), or none*/
		static char names[ABOX_MAX_SHADERS][ABOX_SHADER_NAME_MAX];
		char folder[ABOX_PATH_MAX], want[ABOX_SHADER_NAME_MAX];
		int k, count, found = -1;
		snprintf(want, sizeof(want), "%s", opt_shader);
		if (strlen(want) > 7 && !strcasecmp(want + strlen(want) - 7, ".slangp"))
			want[strlen(want) - 7] = 0;
		abox_shader_folder(folder, sizeof(folder));
		count = abox_shader_list(folder, names, ABOX_MAX_SHADERS);
		for (k = 0; k < count && found < 0; k++)
			if (!strncasecmp(names[k], want, strlen(want)) && !strcasecmp(names[k] + strlen(want), ".slangp"))
				found = k;
		if (!strcasecmp(want, "none") || !want[0])
			abox_settings.shader[0] = 0;
		else if (found >= 0)
			snprintf(abox_settings.shader, sizeof(abox_settings.shader), "%s", names[found]);
		else
		{
			AboxShowError("--shader: there's no preset called '" + wxString::FromUTF8(opt_shader) +
				      "' in the shaders folder. Use none, or a preset's name such as \"Archimedes CRT\".");
			return -1;
		}
		abox_settings_keep_mask |= ABOX_KEEP_SHADER;
	}
	if (opt_bezel)
	{
		/*on/off, or a picture in the bezels folder (with or without .png)*/
		abox_settings_keep_mask |= ABOX_KEEP_BEZEL;
		if (!strcasecmp(opt_bezel, "off") || !strcasecmp(opt_bezel, "0") || !strcasecmp(opt_bezel, "none") ||
		    !strcasecmp(opt_bezel, "false") || !strcasecmp(opt_bezel, "no"))
			abox_settings.bezel_on = 0;
		else if (!strcasecmp(opt_bezel, "on") || !strcasecmp(opt_bezel, "1") || !strcasecmp(opt_bezel, "true") ||
			 !strcasecmp(opt_bezel, "yes"))
			abox_settings.bezel_on = 1;
		else
		{
			char want[sizeof(abox_settings.bezel)], path[ABOX_PATH_MAX + 64];
			snprintf(want, sizeof(want), "%s", opt_bezel);
			if (strlen(want) < 4 || strcasecmp(want + strlen(want) - 4, ".png"))
				strncat(want, ".png", sizeof(want) - strlen(want) - 1);
			snprintf(path, sizeof(path), "%sbezels%c%s", exname, ABOX_SEP, want);
			if (!wxFileExists(wxString::FromUTF8(path)))
			{
				AboxShowError("--bezel: there's no picture called '" + wxString::FromUTF8(opt_bezel) +
					      "' in the bezels folder. Use on, off, or a bezel's name such as \"Acorn A3010\".");
				return -1;
			}
			snprintf(abox_settings.bezel, sizeof(abox_settings.bezel), "%s", want);
			abox_settings.bezel_on = 1;
		}
	}
	if (opt_fullscreen >= 0)
		abox_settings_keep_mask |= ABOX_KEEP_FULLSCREEN;
	abox_fast_load = opt_fast_load >= 0 ? opt_fast_load : abox_settings.fast_load;
	abox_cli_fast_load = opt_fast_load;
	abox_autoboot = opt_autoboot >= 0 ? opt_autoboot : abox_settings.autoboot;
	abox_start_fullscreen = opt_fullscreen >= 0 ? opt_fullscreen : abox_settings.fullscreen;

	/*a CD dump's .bin given on its own (a front end listing the .bin): its
	  .cue beside it says how to read it, so the .cue is played*/
	static char cue_target[ABOX_PATH_MAX];
	if (target)
	{
		wxFileName bin(wxString(target, wxConvLibc));
		if (bin.GetExt().Lower() == "bin")
			for (const char *e : { "cue", "CUE", "Cue" })
			{
				wxFileName cue(bin);
				cue.SetExt(e);
				if (cue.FileExists() && strlen(cue.GetFullPath().mb_str()) < sizeof(cue_target))
				{
					strcpy(cue_target, cue.GetFullPath().mb_str());
					target = cue_target;
					break;
				}
			}
	}
	if (target)
	{
		if (abox_is_launchable_file(target) || abox_is_playlist(target))
		{
			if (!AboxPrepareLaunch(wxString(target, wxConvLibc), profile, ABOX_LAUNCH_DIRECT))
				exit(-1);
		}
		else
		{
			wxString config_path = GetConfigPath(target);

			if (wxFileName(config_path).Exists())
			{
				strcpy(machine_config_file, config_path.mb_str());
				strcpy(machine_config_name, target);
			}
			else
			{
				AboxShowError("'" + wxString(target, wxConvLibc) + "' is not a game file Archimedes' Box recognises, "
					"and no Arculator configuration has that name.");
				exit(-1);
			}
		}
	}

	podule_build_list();
	opendlls();
#ifdef _WIN32
	SDL_SetHint(SDL_HINT_WINDOWS_DISABLE_THREAD_NAMING, "1");
#endif

	/*from here on a crash leaves a report, and the next start says how
	  this run ended*/
	abox_crash_init();
	wxApp::SetInstance(new App());
	/*Our own arguments have been handled above; don't pass them on.*/
	int wx_argc = 1;
	wxEntry(wx_argc, argv);

	rpclog("Archimedes' Box: closed\n");
	abox_hard_exit(0);
	return 0;
}
