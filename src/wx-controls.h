/*Archimedes' Box - controller layout editor. Licensed under GPL v2.0, see COPYING.*/
#ifndef _WX_CONTROLS_H_
#define _WX_CONTROLS_H_

#include <wx/wx.h>

/*game_id NULL or "" edits the default layout for all games.*/
void ShowControlsDialog(wxWindow *parent, const wxString &game_name, const char *game_id,
			const wxString &game_path = wxEmptyString);

#endif
