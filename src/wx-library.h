/*Archimedes' Box - game library window. Licensed under GPL v2.0, see COPYING.*/
#ifndef _WX_LIBRARY_H_
#define _WX_LIBRARY_H_

#include <wx/wx.h>

enum
{
	LIBRARY_PLAY = 0,   /*A game was chosen and its launch prepared*/
	LIBRARY_ADVANCED,   /*Open Arculator's classic configuration picker*/
	LIBRARY_QUIT
};

/*Shows the game library. Returns one of the LIBRARY_* values.*/
int ShowGameLibrary(wxWindow *parent);

#endif
