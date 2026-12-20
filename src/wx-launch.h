/*Archimedes' Box - preparing a game launch (shared by the command line and
  the game library). Licensed under GPL v2.0, see COPYING.*/
#ifndef _WX_LAUNCH_H_
#define _WX_LAUNCH_H_

#include <wx/wx.h>

extern "C"
{
	#include "abox.h"
}

/*Checks the profile's ROMs, prepares the game's protected save copy, writes
  the launch config and selects it. Shows a message and returns false on
  failure.*/
bool AboxPrepareLaunch(const wxString &game_path, const abox_profile_t *profile,
		       abox_launch_mode_t mode, wxWindow *parent = NULL);
/*(profile NULL = the game's own machine, see abox_game_profile)*/

/*What the library shows for a game's machine: the game's settings key, the
  player's choice ("auto" or "" = automatic) and the machine Automatic picks.*/
struct AboxGameMachine
{
	char key[ABOX_GAME_ID_MAX];
	char choice[32];
	const abox_profile_t *automatic;
	int why; /*ABOX_MACHINE_WHY_* for the automatic pick*/
	char card[32];    /*the player's expansion card choice ("" = automatic, "none")*/
	char db_card[32]; /*the card the game database asks for, "" = none*/
};
/*Starts the last game again on abox_machine_retry (it said it needs a
  bigger machine). False if it can't.*/
bool AboxRelaunchBigger(wxWindow *parent);
/*After a game: it asked for a System: module that isn't there (abox_missing_module)*/
void AboxSystemModuleMissing(wxWindow *parent);
bool AboxGetGameMachine(const wxString &game_path, AboxGameMachine *out);

/*Installs any ROM archives/files waiting in the roms folder (see
  abox_rom.c) and re-checks which ROMs are available. Returns what happened
  (empty if nothing changed).*/
wxString AboxRefreshRoms();
/*The latest non-empty AboxRefreshRoms result, once (for the library's
  status line), then empty.*/
wxString AboxTakeRomReport();
/*Installs ROMs from files the player picked or dropped. Returns a message.*/
wxString AboxImportRomFiles(const wxArrayString &paths, int *installed = NULL);
void AboxCdRomNeeded(wxWindow *parent);
/*A !System folder, or an archive holding one, merged into the program's
  hard disc folder (user/hostfs/!System); returns the files copied*/
int AboxInstallSystemPack(const wxString &path);
bool AboxGameNeeds(int entry, const char *path, wxString *label, wxString *detail);
wxString AboxInstallSupportFiles(const wxString &path, bool bem_only = false);
void AboxInstallBundledSystem(void);
wxString AboxImportRomsFromFolder(const wxString &folder); /*ROMs found in a games folder, installed*/ /*popup: a CD game but no working CD-ROM card ROM*/

/*True if the profile's ROM set is installed and valid (uses the result of
  the last AboxRefreshRoms / rom_establish_availability).*/
bool AboxRomsInstalled(const abox_profile_t *profile);
/*Creates roms/<set>/ if needed and opens it in the file manager.*/
void AboxOpenRomFolder(const abox_profile_t *profile);

/*Shows an error message box with the program's name as its title.*/
void AboxShowError(const wxString &message, wxWindow *parent = NULL);
void AboxEnsureGui(void);

#endif
