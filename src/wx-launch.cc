/*Archimedes' Box - preparing a game launch (shared by the command line and
  the game library). Licensed under GPL v2.0, see COPYING.*/
#include <vector>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/utils.h>
#include "wx-launch.h"
extern "C"
{
	#include "abox_gamedb.h"
	#include "abox_pad.h"
}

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
	wxString report = AboxRefreshRoms(); /*picks up ROMs added since the library opened*/

	if (AboxRomsInstalled(profile))
		return true;

	wxString problem;
	if (!report.empty())
		problem = report + "\n\n";
	wxChar sep = wxFileName::GetPathSeparator();
	int answer = wxMessageBox(problem + wxString::Format(
		"This game needs the %s ROM, which isn't installed yet.\n\n"
		"Put the ROM file(s) - or the .zip/.7z they came in - in this folder:\n%sroms%c%s%c\n"
		"(or use \"Add ROM...\" in the library)\n\n"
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

static int RomSetIndex(const char *name)
{
	for (int c = 0; c < ROM_MAX; c++)
		if (!strcmp(config_get_romset_name(c), name))
			return c;
	return -1;
}

static wxString pending_rom_report;

wxString AboxRefreshRoms()
{
	char report[4096];

	abox_rom_import_folder(exname, report, sizeof(report));
	romset_available_mask = 0;
	rom_establish_availability();
	wxString r = wxString(report).Trim();
	if (!r.empty())
		pending_rom_report = r;
	return r;
}

wxString AboxTakeRomReport()
{
	wxString r = pending_rom_report;
	pending_rom_report.clear();
	return r;
}

wxString AboxImportRomFiles(const wxArrayString &paths, int *installed)
{
	char report[4096];
	std::vector<wxCharBuffer> bufs;
	std::vector<const char *> ptrs;

	for (size_t c = 0; c < paths.size(); c++)
		bufs.push_back(paths[c].mb_str());
	for (size_t c = 0; c < bufs.size(); c++)
		ptrs.push_back(bufs[c].data());
	int n = abox_rom_import_files(exname, ptrs.data(), (int)ptrs.size(), report, sizeof(report));
	if (installed)
		*installed = n;
	romset_available_mask = 0;
	rom_establish_availability();
	return wxString(report).Trim();
}

bool AboxRomsInstalled(const abox_profile_t *profile)
{
	if (!profile)
		return false;
	int set = RomSetIndex(profile->rom_set);
	return set >= 0 && (romset_available_mask & (1 << set));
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

	/*The game's controller layout (user/controls/<game id>.cfg, or the
	  default one); it also decides the emulated joystick interface*/
	if (abox_game_id(game_path.mb_str(), abox_current_game_id, sizeof(abox_current_game_id)))
		abox_current_game_id[0] = 0;
	{
		/*Which game is this? The game database supplies the controller
		  layout (unless the player has made their own) and what to run.*/
		abox_disc_info_t info;
		abox_match_t how = ABOX_MATCH_NONE;
		int entry = -1, own;

		abox_boot_run_override[0] = 0;
		if (abox_disc_fingerprint(game_path.mb_str(), &info) == 0)
			entry = abox_gamedb_identify(&info, &how);
		own = abox_controls_load(&abox_controls, abox_current_game_id) == 1;
		if (!own && entry >= 0)
			abox_gamedb_controls(entry, &abox_controls);
		if (entry >= 0 && abox_gamedb_boot_run(entry)[0])
			snprintf(abox_boot_run_override, sizeof(abox_boot_run_override), "%s", abox_gamedb_boot_run(entry));
		if (own)
			snprintf(abox_launch_note, sizeof(abox_launch_note), "Your own controls for %s",
				 entry >= 0 ? abox_gamedb_title(entry) : "this game");
		else if (entry >= 0)
			snprintf(abox_launch_note, sizeof(abox_launch_note), "%s: controls from the game database (%s)",
				 abox_gamedb_title(entry), abox_match_label(how));
		else
			snprintf(abox_launch_note, sizeof(abox_launch_note),
				 "Not in the game database yet: standard controls (Guide button = menu)");
		rpclog("Archimedes' Box: game database: %s (sha1 %s)\n", abox_launch_note, info.sha1);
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
		if (abox_prepare_autoboot(profile, exname, save_path, err, sizeof(err)) == 0)
			abox_autoboot_active = 1;
		else
			rpclog("Archimedes' Box: auto-boot not set up: %s\n", err);
	}
	else
		abox_remove_autoboot_file();
	rpclog("Archimedes' Box launch: profile=%s game=%s copy=%s\n", profile->id, (const char *)game_path.mb_str(), save_path);
	return true;
}
