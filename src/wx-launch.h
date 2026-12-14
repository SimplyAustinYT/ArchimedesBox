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

/*Shows an error message box with the program's name as its title.*/
void AboxShowError(const wxString &message, wxWindow *parent = NULL);

#endif
