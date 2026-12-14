/*Arculator 2.1 by Sarah Walker
  Main function

  ArcPlay changes: a disc image passed on the command line (or dropped onto
  the executable in Windows Explorer) launches straight into that game.*/
#include "wx-app.h"
#include <SDL.h>
#include <wx/filename.h>
#include "wx-config_sel.h"

extern "C"
{
#ifndef _WIN32
	#include <X11/Xlib.h>
#endif
	#include "arc.h"
	#include "arcplay.h"
	#include "config.h"
	#include "podules.h"
	#include "romload.h"
}

static void print_usage(void)
{
	int c;

	printf("ArcPlay %s (based on Arculator %s)\n\n", ARCPLAY_VERSION, VERSION_STRING);
	printf("Usage:\n");
	printf("  arcplay <game.adf>                  Play a game (or drop it onto arcplay.exe)\n");
	printf("  arcplay --profile=<id> <game.adf>   Play a game on a specific machine\n");
	printf("  arcplay <config name>               Start a saved Arculator configuration\n");
	printf("  arcplay                             Open the configuration picker\n\n");
	printf("Machine profiles:\n");
	for (c = 0; c < arcplay_profile_count(); c++)
	{
		const arcplay_profile_t *p = arcplay_profile_get(c);
		printf("  %-12s %s%s\n", p->id, p->label, c ? "" : "  (default)");
	}
}

static void show_error(const wxString &message)
{
	wxMessageBox(message, "ArcPlay", wxOK | wxCENTRE | wxSTAY_ON_TOP | wxICON_ERROR);
}

/*Returns 0 if the selected profile's ROM set is installed; otherwise
  explains where to put the ROM files.*/
static int check_roms_for_profile(const arcplay_profile_t *profile)
{
	int c;

	if (rom_establish_availability() == 0)
	{
		for (c = 0; c < ROM_MAX; c++)
		{
			if (!strcmp(config_get_romset_name(c), profile->rom_set))
			{
				if (romset_available_mask & (1 << c))
					return 0;
				break;
			}
		}
	}

	show_error(wxString::Format(
		"This game needs the %s ROM, which isn't installed yet.\n\n"
		"Put the ROM file(s) in this folder:\n%sroms%c%s%c\n\n"
		"ArcPlay does not include RISC OS ROMs; use ROM files you own.",
		profile->rom_set, exname, wxFileName::GetPathSeparator(), profile->rom_set,
		wxFileName::GetPathSeparator()));
	return -1;
}

static int prepare_quick_launch(const char *game_arg, const arcplay_profile_t *profile)
{
	char err[512];
	wxFileName game_file(wxString::FromUTF8(game_arg));
	game_file.MakeAbsolute();
	wxString game_path = game_file.GetFullPath();

	if (check_roms_for_profile(profile))
		return -1;

	wxString config_path = GetConfigPath(ARCPLAY_QUICK_CONFIG_NAME);
	if (arcplay_write_launch_config(profile, game_path.mb_str(), config_path.mb_str(), err, sizeof(err)))
	{
		show_error(wxString(err));
		return -1;
	}

	strncpy(machine_config_file, config_path.mb_str(), sizeof(machine_config_file) - 1);
	machine_config_file[sizeof(machine_config_file) - 1] = 0;
	strncpy(machine_config_name, ARCPLAY_QUICK_CONFIG_NAME, sizeof(machine_config_name) - 1);
	machine_config_name[sizeof(machine_config_name) - 1] = 0;
	arcplay_quick_launch = 1;
	rpclog("ArcPlay quick launch: profile=%s game=%s\n", profile->id, (const char *)game_path.mb_str());
	return 0;
}

int main(int argc, char **argv)
{
	const arcplay_profile_t *profile = arcplay_profile_default();
	const char *target = NULL;
	int c;

#ifndef _WIN32
	XInitThreads();
#endif

	strncpy(exname, argv[0], 511);
	char *p = (char *)get_filename(exname);
	*p = 0;

	for (c = 1; c < argc; c++)
	{
		if (!strcmp(argv[c], "--help") || !strcmp(argv[c], "-h") || !strcmp(argv[c], "--list-profiles"))
		{
			print_usage();
			return 0;
		}
		else if (!strncmp(argv[c], "--profile=", 10))
		{
			profile = arcplay_profile_find(argv[c] + 10);
			if (!profile)
			{
				fprintf(stderr, "Unknown profile '%s'. Use --list-profiles to see the choices.\n", argv[c] + 10);
				wxMessageBox("Unknown machine profile '" + wxString(argv[c] + 10) + "'.", "ArcPlay", wxOK | wxCENTRE | wxSTAY_ON_TOP);
				return -1;
			}
		}
		else if (!target)
			target = argv[c];
	}

	if (target)
	{
		if (arcplay_is_game_file(target))
		{
			if (!arcplay_file_exists(target))
			{
				show_error("Can't find the game file:\n" + wxString::FromUTF8(target));
				exit(-1);
			}
			if (prepare_quick_launch(target, profile))
				exit(-1);
		}
		else
		{
			wxString config_path = GetConfigPath(target);

			if(wxFileName(config_path).Exists())
			{
				strcpy(machine_config_file, config_path.mb_str());
				strcpy(machine_config_name, target);
			}
			else
			{
				wxMessageBox("'" + wxString(target) + "' is not a game file ArcPlay recognises, "
					"and no configuration has that name.", "ArcPlay", wxOK | wxCENTRE | wxSTAY_ON_TOP);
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
