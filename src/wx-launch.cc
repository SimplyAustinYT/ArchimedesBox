/*Archimedes' Box - preparing a game launch (shared by the command line and
  the game library). Licensed under GPL v2.0, see COPYING.*/
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/utils.h>
#include "wx-launch.h"

extern "C"
{
	#include "arc.h"
	#include "config.h"
	#include "romload.h"
}

void AboxShowError(const wxString &message, wxWindow *parent)
{
	wxMessageBox(message, wxString::FromUTF8(ABOX_NAME), wxOK | wxCENTRE | wxSTAY_ON_TOP | wxICON_ERROR, parent);
}

/*Returns true if the profile's ROM set is installed; otherwise explains
  where to put the ROM files.*/
static bool CheckRoms(const abox_profile_t *profile, wxWindow *parent)
{
	int c;

	if (rom_establish_availability() == 0)
	{
		for (c = 0; c < ROM_MAX; c++)
		{
			if (!strcmp(config_get_romset_name(c), profile->rom_set))
			{
				if (romset_available_mask & (1 << c))
					return true;
				break;
			}
		}
	}

	wxChar sep = wxFileName::GetPathSeparator();
	int answer = wxMessageBox(wxString::Format(
		"This game needs the %s ROM, which isn't installed yet.\n\n"
		"Put the ROM file(s) in this folder:\n%sroms%c%s%c\n\n"
		"%s does not include RISC OS ROMs; use ROM files you own.\n\n"
		"Open that folder now?",
		profile->rom_set, exname, sep, profile->rom_set, sep, wxString::FromUTF8(ABOX_NAME)),
		wxString::FromUTF8(ABOX_NAME), wxYES_NO | wxCENTRE | wxSTAY_ON_TOP | wxICON_WARNING, parent);
	if (answer == wxYES)
		AboxOpenRomFolder(profile);
	return false;
}

static wxString RomFolder(const abox_profile_t *profile)
{
	wxChar sep = wxFileName::GetPathSeparator();
	return wxString(exname) + "roms" + sep + wxString(profile->rom_set);
}

bool AboxRomsInstalled(const abox_profile_t *profile)
{
	if (!profile)
		return false;
	if (!wxDirExists(RomFolder(profile)))
		return false;
	wxDir dir(RomFolder(profile));
	if (!dir.IsOpened())
		return false;
	wxString name;
	for (bool more = dir.GetFirst(&name, wxEmptyString, wxDIR_FILES); more; more = dir.GetNext(&name))
	{
		if (!name.Lower().EndsWith(".txt"))
			return true;
	}
	return false;
}

void AboxOpenRomFolder(const abox_profile_t *profile)
{
	if (!profile)
		profile = abox_profile_default();
	wxString folder = RomFolder(profile);
	if (!wxDirExists(folder))
		wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
	wxLaunchDefaultApplication(folder);
}

bool AboxPrepareLaunch(const wxString &game_path_in, const abox_profile_t *profile,
		       abox_launch_mode_t mode, wxWindow *parent)
{
	char err[1024], save_path[ABOX_PATH_MAX], cfg_path[ABOX_PATH_MAX];
	wxFileName game_file(game_path_in);
	game_file.MakeAbsolute();
	wxString game_path = game_file.GetFullPath();

	if (!abox_file_exists(game_path.mb_str()))
	{
		AboxShowError("Can't find the game file:\n" + game_path, parent);
		return false;
	}
	if (!CheckRoms(profile, parent))
		return false;

	/*Run the game from its protected copy in user/saves so the original
	  file is never modified and saves can be backed up.*/
	if (abox_prepare_save_disc(game_path.mb_str(), save_path, sizeof(save_path), err, sizeof(err)))
	{
		AboxShowError(wxString(err), parent);
		return false;
	}

	abox_user_path(cfg_path, sizeof(cfg_path), "configs/game-launch.cfg");
	if (strlen(cfg_path) >= sizeof(machine_config_file))
	{
		AboxShowError("The program folder path is too long. Move Archimedes' Box to a shorter folder path, e.g. C:\\ArchimedesBox.", parent);
		return false;
	}
	if (abox_write_launch_config(profile, save_path, cfg_path, err, sizeof(err)))
	{
		AboxShowError(wxString(err), parent);
		return false;
	}

	strcpy(machine_config_file, cfg_path);
	strcpy(machine_config_name, "Archimedes Box");
	abox_active_profile = profile;
	abox_launch_mode = mode;

	/*Auto-boot: set the machine up to start the game by itself. If that
	  isn't possible the game still starts, just at the RISC OS desktop.*/
	abox_autoboot_active = 0;
	if (abox_autoboot && abox_profile_can_autoboot(profile))
	{
		if (abox_prepare_autoboot(profile, exname, err, sizeof(err)) == 0)
			abox_autoboot_active = 1;
		else
			rpclog("Archimedes' Box: auto-boot not set up: %s\n", err);
	}
	else
		abox_remove_autoboot_file();
	rpclog("Archimedes' Box launch: profile=%s game=%s copy=%s\n", profile->id, (const char *)game_path.mb_str(), save_path);
	return true;
}
