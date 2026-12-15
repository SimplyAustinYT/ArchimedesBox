/*Arculator 2.1 by Sarah Walker
  Main function

  Archimedes' Box changes: command-line options for front ends (a game file,
  --profile, --fullscreen), the user-data folder, and the game library as the
  start screen.*/
#include "wx-app.h"
#include <SDL.h>
#include <string>
#include <thread>
#include <wx/filename.h>
#include "wx-config_sel.h"
#include "wx-launch.h"
extern "C"
{
	#include "abox_gamedb.h"
	#include "abox_update.h"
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
	printf("  --profile=<id>     Machine to use (default: the game's own choice, else %s)\n", abox_profile_default()->id);
	printf("  --no-autoboot      Start at the RISC OS desktop instead of running the game\n");
	printf("  --no-fast-load     Load from floppy at real speed (fast loading is on by default)\n");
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
	printf("\nSupported game files: .adf .adl .apd .hfe .scp .fdi .ssd .dsd, or a .zip holding one\n");
}

int main(int argc, char **argv)
{
	const abox_profile_t *profile = NULL; /*NULL: the game's own machine*/
	const char *target = NULL;
	int c, opt_fullscreen = -1, opt_fast_load = -1, opt_autoboot = -1, opt_screen = -1, opt_monitor = -2;

#ifndef _WIN32
	XInitThreads();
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


	for (c = 1; c < argc; c++)
	{
		if (!strcmp(argv[c], "--help") || !strcmp(argv[c], "-h") || !strcmp(argv[c], "--list-profiles"))
		{
			print_usage();
			return 0;
		}
		else if (!strcmp(argv[c], "--fullscreen") || !strcmp(argv[c], "-f"))
			opt_fullscreen = 1;
		else if (!strcmp(argv[c], "--windowed") || !strcmp(argv[c], "-w"))
			opt_fullscreen = 0;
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
		else if (!strcmp(argv[c], "--no-autoboot"))
			opt_autoboot = 0;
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
		else if (!strncmp(argv[c], "--profile=", 10))
		{
			profile = abox_profile_find(argv[c] + 10);
			if (!profile)
			{
				fprintf(stderr, "Unknown profile '%s'. Use --list-profiles to see the choices.\n", argv[c] + 10);
				AboxShowError("Unknown machine profile '" + wxString(argv[c] + 10) + "'.");
				return -1;
			}
		}
		else if (!strncmp(argv[c], "--", 2))
		{
			fprintf(stderr, "Unknown option '%s'. Use --help to see the options.\n", argv[c]);
			AboxShowError("Unknown option '" + wxString(argv[c]) + "'.");
			return -1;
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
	if (opt_screen >= 0)
		abox_settings.screen = opt_screen;
	if (opt_monitor >= -1)
		abox_settings.monitor = opt_monitor;
	abox_fast_load = opt_fast_load >= 0 ? opt_fast_load : abox_settings.fast_load;
	abox_autoboot = opt_autoboot >= 0 ? opt_autoboot : abox_settings.autoboot;
	abox_start_fullscreen = opt_fullscreen >= 0 ? opt_fullscreen : abox_settings.fullscreen;

	if (target)
	{
		if (abox_is_launchable_file(target))
		{
			if (!AboxPrepareLaunch(wxString::FromUTF8(target), profile, ABOX_LAUNCH_DIRECT))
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
				AboxShowError("'" + wxString(target) + "' is not a game file Archimedes' Box recognises, "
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

	wxApp::SetInstance(new App());
	/*Our own arguments have been handled above; don't pass them on.*/
	int wx_argc = 1;
	wxEntry(wx_argc, argv);

	return 0;
}
